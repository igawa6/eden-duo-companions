// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
// FANTASY LIFE i: the module's file-format readers on a host without the game, all on small synthetic byte buffers built
// here in the formats the readers expect (no game data, no network, no device):
//  - FliIo::Container, the UE 4.27 IoStore .utoc/.ucas reader (TOC versions 3 and 6): the chunk table, the directory index
//    (paths, UTF-16 names, the mount point), sibling chunks, block reads across partitions, and damaged tables;
//  - FliText::Texts::Load, which reads a zen package's name map and its text rows out of such a container;
//  - FliTex, the cooked Texture2D reader and decoder: inline and bulk mips, mip choice, downscale, and damaged packages.
// The readers are fed through FliIo::FileReader served from a std::map of in-memory files.

#include "fli_iostore.h"
#include "fli_text.h"
#include "fli_texture.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <vector>

// The largest single heap request since the last reset. Requests over 256 MiB fail as bad_alloc, so a reader that asks
// for gigabytes from a damaged file shows up here instead of zero-filling them.
static size_t g_largest_alloc = 0;
void* operator new(size_t n) {
    if (n > g_largest_alloc) g_largest_alloc = n;
    if (n > (size_t{256} << 20)) throw std::bad_alloc();
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"  // GCC sees malloc behind the inlined new above, not a mismatch
#endif
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

// The Oodle decoder (third_party/ooz) is not linked into this test: a stand-in that "decodes" a block stored as is, which
// is enough to take the compressed-block path of the container reader.
int Kraken_Decompress(const std::uint8_t* src, std::size_t src_len, std::uint8_t* dst, std::size_t dst_len) {
    if (src_len != dst_len) return -1;
    std::memcpy(dst, src, src_len);
    return static_cast<int>(dst_len);
}

namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using Bytes = std::vector<u8>;

int failures = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);                                 \
            ++failures;                                                                                                \
        }                                                                                                              \
    } while (0)

constexpr u32 None = 0xFFFFFFFF;

// ---- byte building ----

struct Buf {
    Bytes v;
    Buf& Le(u64 x, int k) {
        for (int i = 0; i < k; ++i) v.push_back(static_cast<u8>(x >> (8 * i)));
        return *this;
    }
    Buf& Be(u64 x, int k) {
        for (int i = k - 1; i >= 0; --i) v.push_back(static_cast<u8>(x >> (8 * i)));
        return *this;
    }
    Buf& Zeros(size_t k) {
        v.insert(v.end(), k, 0);
        return *this;
    }
    Buf& Raw(const Bytes& b) {
        v.insert(v.end(), b.begin(), b.end());
        return *this;
    }
    Buf& Text(const std::string& t) {
        v.insert(v.end(), t.begin(), t.end());
        return *this;
    }
    // A UE FString: int32 length with the NUL counted, ASCII; or a negative length of UTF-16 units when a name has
    // non-ASCII characters (written here from UTF-8).
    Buf& FStr(const std::string& s) {
        bool wide = false;
        for (const char c : s) wide = wide || static_cast<u8>(c) >= 0x80;
        if (!wide) return Le(s.size() + 1, 4), Text(s), Zeros(1);
        std::vector<unsigned> units;
        for (size_t i = 0; i < s.size();) {
            const u8 c = static_cast<u8>(s[i]);
            const int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
            unsigned cp = n == 1 ? c : c & (0xFFu >> (n + 1));
            for (int k = 1; k < n; ++k) cp = cp << 6 | (static_cast<u8>(s[i + k]) & 0x3Fu);
            i += n;
            if (cp >= 0x10000) {
                cp -= 0x10000;
                units.push_back(0xD800 + (cp >> 10)), units.push_back(0xDC00 + (cp & 0x3FF));
            } else {
                units.push_back(cp);
            }
        }
        Le(static_cast<u32>(-static_cast<std::int32_t>(units.size() + 1)), 4);
        for (const unsigned u : units) Le(u, 2);
        return Le(0, 2);
    }
    void Patch32(size_t at, u32 x) {
        for (int i = 0; i < 4; ++i) v[at + i] = static_cast<u8>(x >> (8 * i));
    }
};

Bytes Pattern(size_t n, unsigned seed) {
    Bytes b(n);
    for (size_t i = 0; i < n; ++i) b[i] = static_cast<u8>(seed + i * 7);
    return b;
}

// ---- an IoStore container (.utoc + .ucas) in memory ----

using Files = std::map<std::string, Bytes>;

FliIo::FileReader Serve(const Files& files) {
    return [&files](const std::string& file, u64 offset, void* out, size_t size) -> size_t {
        const auto it = files.find(file);
        if (it == files.end()) return 0;
        if (!out) return it->second.size();
        if (offset >= it->second.size()) return 0;
        const size_t n = std::min<size_t>(size, it->second.size() - static_cast<size_t>(offset));
        std::memcpy(out, it->second.data() + offset, n);
        return n;
    };
}

struct Chunk {
    std::string path;  // below the mount point; empty: no directory entry (a BulkData chunk)
    std::array<u8, 12> id{};
    Bytes data;
    u64 fake_length = ~u64{0};  // what the TOC claims as the length, when it is not the data's
    u8 method = 0;              // compression method index of its blocks (1: the first listed, "Oodle")
};

struct TocOptions {
    int version = 3;
    u32 block_size = 64;
    u64 partition_size = 0;
    std::string mount = "../../../";
};

struct Layout {
    size_t blocks_at = 0, dir_at = 0, dir_size = 0;
};

// The directory index: a tree of directories (first child, next sibling, first file) and files (next file, TOC entry).
struct DirTree {
    struct D {
        u32 name, child, sibling, file;
    };
    struct F {
        u32 name, next, entry;
    };
    std::vector<D> dirs{{None, None, None, None}};
    std::vector<F> files;
    std::vector<std::string> strings;
    u32 Str(const std::string& s) {
        strings.push_back(s);
        return static_cast<u32>(strings.size() - 1);
    }
    void Add(const std::string& path, u32 entry) {
        u32 dir = 0;
        size_t pos = 0;
        for (size_t slash; (slash = path.find('/', pos)) != std::string::npos; pos = slash + 1) {
            const std::string part = path.substr(pos, slash - pos);
            u32 c = dirs[dir].child;
            while (c != None && strings[dirs[c].name] != part) c = dirs[c].sibling;
            if (c == None) {
                const u32 name = Str(part), sibling = dirs[dir].child;
                dirs.push_back({name, None, sibling, None});
                c = dirs[dir].child = static_cast<u32>(dirs.size() - 1);
            }
            dir = c;
        }
        const u32 name = Str(path.substr(pos));
        files.push_back({name, dirs[dir].file, entry});
        dirs[dir].file = static_cast<u32>(files.size() - 1);
    }
};

// Writes <base>.utoc and <base>.ucas (split into <base>_sN.ucas partitions when asked) into `files`. Blocks are stored
// as they are (the stand-in "Oodle" takes them the same way); every chunk starts on a block boundary.
Layout BuildContainer(Files& files, const std::string& base, const std::vector<Chunk>& chunks, const TocOptions& o) {
    struct Block {
        u64 offset;
        u32 compressed, size;
        u8 method;
    };
    Bytes ucas;
    std::vector<Block> blocks;
    std::vector<std::pair<u64, u64>> offlen;
    for (const Chunk& c : chunks) {
        offlen.push_back({blocks.size() * o.block_size, c.fake_length != ~u64{0} ? c.fake_length : c.data.size()});
        for (size_t at = 0; at < c.data.size(); at += o.block_size) {
            const u32 n = static_cast<u32>(std::min<size_t>(o.block_size, c.data.size() - at));
            while (ucas.size() % 16) ucas.push_back(0);
            if (o.partition_size && ucas.size() % o.partition_size + n > o.partition_size)
                while (ucas.size() % o.partition_size) ucas.push_back(0);
            blocks.push_back({ucas.size(), n, n, c.method});
            ucas.insert(ucas.end(), c.data.begin() + at, c.data.begin() + at + n);
        }
    }
    if (!o.partition_size) {
        files[base + ".ucas"] = ucas;
    } else {
        for (size_t k = 0, at = 0; at < ucas.size() || k == 0; ++k, at += o.partition_size)
            files[base + (k ? "_s" + std::to_string(k) : std::string{}) + ".ucas"] =
                Bytes(ucas.begin() + at, ucas.begin() + std::min<size_t>(ucas.size(), at + o.partition_size));
    }

    DirTree tree;
    for (size_t i = 0; i < chunks.size(); ++i)
        if (!chunks[i].path.empty()) tree.Add(chunks[i].path, static_cast<u32>(i));
    Buf dir;
    dir.FStr(o.mount).Le(tree.dirs.size(), 4);
    for (const auto& d : tree.dirs) dir.Le(d.name, 4).Le(d.child, 4).Le(d.sibling, 4).Le(d.file, 4);
    dir.Le(tree.files.size(), 4);
    for (const auto& f : tree.files) dir.Le(f.name, 4).Le(f.next, 4).Le(f.entry, 4);
    dir.Le(tree.strings.size(), 4);
    for (const auto& s : tree.strings) dir.FStr(s);

    const u32 n = static_cast<u32>(chunks.size());
    const u32 seeds = o.version >= 4 ? 2 : 0, nohash = o.version >= 4 ? 1 : 0;
    Buf toc;
    toc.Text("-==--==--==--==-").Le(o.version, 1).Zeros(3);  // magic, version, reserved
    toc.Le(0x90, 4).Le(n, 4).Le(blocks.size(), 4).Le(12, 4).Le(1, 4).Le(32, 4).Le(o.block_size, 4).Le(dir.v.size(), 4);
    toc.Zeros(0x50 - toc.v.size()).Le(8, 4).Le(seeds, 4).Le(o.partition_size, 8).Le(nohash, 4);  // flags: indexed
    toc.Zeros(0x90 - toc.v.size());
    for (const Chunk& c : chunks) toc.v.insert(toc.v.end(), c.id.begin(), c.id.end());
    for (const auto& [off, len] : offlen) toc.Be(off, 5).Be(len, 5);
    toc.Zeros(4 * (seeds + nohash));
    Layout layout;
    layout.blocks_at = toc.v.size();
    for (const Block& b : blocks) toc.Le(b.offset, 5).Le(b.compressed, 3).Le(b.size, 3).Le(b.method, 1);
    toc.Text("Oodle").Zeros(27);  // the one compression method name, 32 bytes
    layout.dir_at = toc.v.size();
    layout.dir_size = dir.v.size();
    toc.Raw(dir.v);
    files[base + ".utoc"] = toc.v;
    return layout;
}

std::array<u8, 12> Id(unsigned package, u8 chunk_index, u8 type) {
    std::array<u8, 12> id{};
    for (int i = 0; i < 8; ++i) id[i] = static_cast<u8>(package + 17 * i);
    id[8] = chunk_index;
    id[11] = type;
    return id;
}

const char* const Base = "Paks/pakchunk0-Switch";

// ---- FliIo::Container ----

constexpr u8 Export = static_cast<u8>(FliIo::ChunkType::ExportBundleData), Bulk = static_cast<u8>(FliIo::ChunkType::BulkData);

std::vector<Chunk> SampleChunks() {
    std::vector<Chunk> c(5);
    c[0] = {"Game/Content/a.uasset", Id(1, 5, Export), Pattern(100, 1)};  // two blocks (64 + 36)
    c[1] = {"", Id(1, 0, Bulk), Pattern(40, 9), ~u64{0}, 1};              // a BulkData chunk stored via "Oodle"
    c[2] = {"Game/Content/Sub/b.uasset", Id(2, 0, Export), Pattern(70, 3)};
    c[3] = {"Game/Content/caf\xC3\xA9.uasset", Id(3, 0, Export), Pattern(5, 4)};         // UTF-16 in the index
    c[4] = {"Game/Content/\xF0\x9F\x98\x80.uasset", Id(4, 0, Export), Pattern(6, 5)};    // a surrogate pair
    return c;
}

void CheckSampleContainer(int version, u64 partition, const std::string& prefix) {
    Files files;
    TocOptions o;
    o.version = version;
    o.partition_size = partition;
    o.mount = "../../../" + prefix;
    const auto chunks = SampleChunks();
    BuildContainer(files, Base, chunks, o);
    if (partition) CHECK(files.count(std::string{Base} + "_s1.ucas") == 1);

    FliIo::Container c;
    CHECK(c.Open(Serve(files), Base));
    CHECK(c.Version() == version);
    CHECK(c.Entries() == 5);
    CHECK(c.Type(0) == Export && c.Type(1) == Bulk);
    CHECK(c.Size(0) == 100 && c.Size(1) == 40 && c.Size(2) == 70);

    // paths below the mount point, the mount's "../../../" stripped
    CHECK(c.Find(prefix + "Game/Content/a.uasset") == 0u);
    CHECK(c.Find(prefix + "Game/Content/Sub/b.uasset") == 2u);
    CHECK(c.Find(prefix + "Game/Content/caf\xC3\xA9.uasset") == 3u);
    CHECK(c.Find(prefix + "Game/Content/\xF0\x9F\x98\x80.uasset") == 4u);
    CHECK(!c.Find(prefix + "Game/Content/missing.uasset"));
    CHECK(!c.Find(prefix + "Game/Nope/a.uasset"));
    CHECK(!c.Find(prefix + "Game/Content/"));
    CHECK(!c.Find(prefix + "Game/Content/Sub/a.uasset"));
    CHECK(!c.Find(""));
    if (!prefix.empty()) CHECK(!c.Find("Game/Content/a.uasset"));

    // the BulkData chunk of the package (chunk index and type differ; the package id decides)
    CHECK(c.Sibling(0, FliIo::ChunkType::BulkData) == 1u);
    CHECK(c.Sibling(1, FliIo::ChunkType::BulkData) == 1u);
    CHECK(!c.Sibling(2, FliIo::ChunkType::BulkData));
    CHECK(!c.Sibling(99, FliIo::ChunkType::BulkData));

    // whole chunks, across block boundaries, from the partition files, through the "Oodle" blocks
    Bytes out;
    CHECK(c.Read(0, out) && out == chunks[0].data);
    CHECK(c.Read(1, out) && out == chunks[1].data);
    CHECK(c.Read(2, out) && out == chunks[2].data);
    CHECK(c.Read(3, out) && out == chunks[3].data);
    CHECK(c.Read(4, out) && out == chunks[4].data);
    Bytes part(20);
    CHECK(c.ReadRange(0, 60, 20, part.data()) && std::memcmp(part.data(), &chunks[0].data[60], 20) == 0);
    CHECK(c.ReadRange(2, 64, 6, part.data()) && std::memcmp(part.data(), &chunks[2].data[64], 6) == 0);
    CHECK(c.ReadRange(0, 100, 0, part.data()));  // an empty range at the very end
    Bytes all(101);
    CHECK(c.ReadRange(0, 0, 100, all.data()) && std::memcmp(all.data(), chunks[0].data.data(), 100) == 0);

    // out of range: refused, not clipped
    CHECK(!c.ReadRange(0, 101, 0, part.data()));
    CHECK(!c.ReadRange(0, 90, 11, part.data()));
    CHECK(!c.ReadRange(0, 0, 101, all.data()));
    CHECK(!c.ReadRange(0, ~u64{0}, 2, part.data()));
    CHECK(!c.ReadRange(0, 1, ~u64{0}, part.data()));
    CHECK(!c.ReadRange(99, 0, 1, part.data()));
    CHECK(!c.Read(99, out));

    // Walk lists every file once, with the mount point in front
    std::map<std::string, u32> seen;
    c.Walk([&](const std::string& path, u32 entry) { seen[path] = entry; });
    CHECK(seen.size() == 4);
    CHECK(seen[prefix + "Game/Content/a.uasset"] == 0 && seen[prefix + "Game/Content/Sub/b.uasset"] == 2);
    CHECK(seen[prefix + "Game/Content/\xF0\x9F\x98\x80.uasset"] == 4);
}

// Damaged containers: Open (or the read) must fail cleanly, and never ask for a buffer the file cannot back.
void CheckDamagedContainer() {
    const auto chunks = SampleChunks();
    Files good;
    const Layout layout = BuildContainer(good, Base, chunks, TocOptions{});
    const std::string utoc = std::string{Base} + ".utoc", ucas = std::string{Base} + ".ucas";
    auto opens = [&](const Files& f) {
        FliIo::Container c;
        return c.Open(Serve(f), Base);
    };
    auto damaged = [&](auto&& edit) {
        Files f = good;
        edit(f[utoc]);
        return f;
    };
    auto set32 = [](size_t at, u32 x) {
        return [at, x](Bytes& b) { Buf t; t.v = b; t.Patch32(at, x); b = t.v; };
    };
    CHECK(opens(good));

    g_largest_alloc = 0;
    CHECK(!opens(Files{}));                                                         // no files
    CHECK(!opens(damaged([](Bytes& b) { b.resize(0x8F); })));                       // shorter than the header
    CHECK(!opens(damaged([](Bytes& b) { b[0] ^= 1; })));                            // magic
    for (const u8 version : {u8{0}, u8{2}, u8{4}, u8{5}, u8{7}, u8{255}})
        CHECK(!opens(damaged([&](Bytes& b) { b[16] = version; })));                 // only 3 and 6
    CHECK(!opens(damaged(set32(0x18, 0x7FFFFFFF))));                                // entries the file cannot hold
    CHECK(!opens(damaged(set32(0x18, 0xFFFFFFFF))));
    CHECK(!opens(damaged(set32(0x1C, 0xFFFFFFFF))));                                // blocks
    CHECK(!opens(damaged(set32(0x20, 16))));                                        // block entry size
    CHECK(!opens(damaged(set32(0x2C, 0))));                                         // block size 0
    CHECK(!opens(damaged(set32(0x24, 0xFFFFFFFF))));                                // compression methods
    CHECK(!opens(damaged(set32(0x28, 0xFFFFFFFF))));
    CHECK(!opens(damaged(set32(0x30, 0xFFFFFFF0))));                                // directory index bigger than the file
    CHECK(!opens(damaged([](Bytes& b) { b[0x50] = 8 | 2; })));                      // encrypted
    CHECK(!opens(damaged([](Bytes& b) { b[0x50] = 8 | 4; })));                      // signed
    CHECK(!opens(damaged([](Bytes& b) { b[0x50] = 0; })));                          // no directory index
    CHECK(!opens(damaged([&](Bytes& b) { b.resize(layout.dir_at + layout.dir_size - 1); })));  // index cut short
    CHECK(!opens(damaged([&](Bytes& b) { b.resize(layout.blocks_at + 5); })));      // block table cut short
    CHECK(!opens(damaged(set32(layout.dir_at, 0x7FFFFFFF))));                       // mount string far longer than the index
    CHECK(!opens(damaged(set32(layout.dir_at, 0xFFFFF000))));                       // negative: too many UTF-16 units
    CHECK(!opens(damaged(set32(layout.dir_at + 14, 0x7FFFFFFF))));                  // directory count the index cannot hold
    CHECK(!opens(damaged(set32(layout.dir_at + 14, 0))));                           // no root directory
    for (size_t cut = 0; cut < good[utoc].size(); cut += 7) {                       // every prefix of the TOC: no crash
        Files f = good;
        f[utoc].resize(cut);
        (void)opens(f);
    }
    {  // version 6 with absurd perfect-hash counts
        Files f;
        TocOptions o;
        o.version = 6;
        BuildContainer(f, Base, chunks, o);
        CHECK(opens(f));
        f[utoc][0x54] = 0xF0, f[utoc][0x55] = f[utoc][0x56] = f[utoc][0x57] = 0xFF;
        CHECK(!opens(f));
    }
    CHECK(g_largest_alloc < (size_t{1} << 20));

    // chunk reads on a container whose TOC opens but whose data is wrong
    Bytes out;
    {
        Files f = good;  // the .ucas is gone
        f.erase(ucas);
        FliIo::Container c;
        CHECK(c.Open(Serve(f), Base));
        CHECK(!c.Read(0, out) && !c.Read(2, out));
    }
    {
        Files f = good;  // the .ucas ends in the middle of the second block of entry 0
        f[ucas].resize(80);
        FliIo::Container c;
        CHECK(c.Open(Serve(f), Base));
        CHECK(!c.Read(0, out));
        CHECK(c.ReadRange(0, 0, 64, Bytes(64).data()));  // the first block was whole
        CHECK(!c.Read(2, out));
    }
    {
        Files f = damaged([&](Bytes& b) { b[layout.blocks_at + 5] -= 1; });  // stored block: compressed != size
        FliIo::Container c;
        CHECK(c.Open(Serve(f), Base));
        CHECK(!c.Read(0, out));
        CHECK(c.Read(2, out));  // another chunk is unaffected
    }
    {
        Files f = damaged([&](Bytes& b) { b[layout.blocks_at + 11] = 2; });  // a compression method that was never listed
        FliIo::Container c;
        CHECK(c.Open(Serve(f), Base));
        CHECK(!c.Read(0, out));
    }
    {
        Files f = damaged([&](Bytes& b) {  // the stand-in decoder reports a size mismatch: compressed 8, decoded 64
            const size_t e = layout.blocks_at;
            b[e + 5] = 8, b[e + 6] = b[e + 7] = 0, b[e + 11] = 1;
        });
        FliIo::Container c;
        CHECK(c.Open(Serve(f), Base));
        CHECK(!c.Read(0, out));
    }
    {
        Files f = damaged([&](Bytes& b) {  // a block larger than the container's block size
            const size_t e = layout.blocks_at;
            b[e + 8] = 0xFF, b[e + 9] = 0xFF, b[e + 10] = 0xFF;
        });
        FliIo::Container c;
        CHECK(c.Open(Serve(f), Base));
        CHECK(!c.Read(0, out));
    }
    {
        // a chunk that claims 300 MiB (or more than its blocks hold) is refused before a buffer of that size exists
        auto big = chunks;
        big[0].fake_length = u64{300} << 20;
        big[2].fake_length = 5000;
        Files f;
        BuildContainer(f, Base, big, TocOptions{});
        FliIo::Container c;
        CHECK(c.Open(Serve(f), Base));
        g_largest_alloc = 0;
        bool read = true;
        try {
            read = c.Read(0, out);
        } catch (const std::bad_alloc&) {
        }
        CHECK(!read);
        CHECK(!c.Read(2, out));  // blocks run out before the claimed length does
        CHECK(!c.ReadRange(0, 0, u64{300} << 20, out.data()));
        CHECK(g_largest_alloc < (size_t{1} << 20));
    }
}

// ---- FliText::Texts (the zen package's name map, and the rows) ----

struct NameSpec {
    std::string text;
    bool wide;
};

// A zen package of a text table: name map (count at 0x34, blob size at 0x38, hashes, big-endian length headers with 0x8000
// for UTF-16, the characters), the header size at +4, then rows of  key 00*5 05 key  followed by the row's strings.
Bytes TextPackage(const std::vector<NameSpec>& names, const std::vector<std::pair<u32, std::string>>& rows,
                  std::optional<u32> count_override = std::nullopt, std::optional<u32> blob_override = std::nullopt) {
    Buf b;
    b.Zeros(0x34);
    u32 blob = 0;
    for (const auto& n : names) blob += static_cast<u32>(n.text.size() * (n.wide ? 2 : 1));
    b.Le(count_override.value_or(static_cast<u32>(names.size())), 4).Le(blob_override.value_or(blob), 4);
    b.Zeros(8);  // hash algorithm id
    b.Zeros(8 * names.size());
    for (const auto& n : names) b.Be(n.text.size() | (n.wide ? 0x8000 : 0), 2);
    for (const auto& n : names) {
        for (const char c : n.text) {
            b.Le(static_cast<u8>(c), n.wide ? 2 : 1);
        }
    }
    b.Patch32(4, static_cast<u32>(b.v.size()));  // header size: the rows follow
    for (const auto& [key, text] : rows) {
        b.Le(key, 4).Zeros(5).Le(5, 1).Le(key, 4);
        b.Le(0x01FE, 2).Le(0xFF, 1);  // something before the text that is not a string
        b.FStr(text);
    }
    return b.v;
}

const char* const LifeTable = "Game/Content/GameData/Life/GDSLifeText_Noun.uasset";

std::vector<NameSpec> LifeNames() {
    return {{"None", false}, {"name_life0004", false}, {"name_life0005", false}, {"desc_life0004", false}, {"name_life0006", true}};
}

bool LoadTexts(const Bytes& package, FliText::Texts& t) {
    Files files;
    std::vector<Chunk> chunks(1);
    chunks[0] = {LifeTable, Id(7, 0, Export), package};
    BuildContainer(files, Base, chunks, TocOptions{});
    return t.Load(Serve(files), Base);
}

void CheckTexts() {
    // the name map, then the rows whose key starts with "name_": the key's text is the row's first ASCII string
    FliText::Texts t;
    const Bytes good = TextPackage(LifeNames(), {{1, "Magician"}, {2, "Sorcerer"}, {3, "ignored"}, {4, "Wide"}});
    CHECK(LoadTexts(good, t));
    CHECK(t.HasNames() && t.NameCount() == 3 && t.LifeCount() == 3);
    CHECK(t.LifeName("life0004") == "Magician");
    CHECK(t.LifeName("name_life0004") == "Magician");
    CHECK(t.LifeName("life0005") == "Sorcerer");
    CHECK(t.LifeName("life0006") == "Wide");  // a UTF-16 name in the map
    CHECK(t.LifeName("life9999").empty());
    CHECK(t.LifeName("desc_life0004").empty() && t.LifeName("").empty());
    CHECK(t.CharaName("para_chr002500").empty() && !t.HasExp());

    // not a name map: refused, nothing loaded
    g_largest_alloc = 0;
    const auto names = LifeNames();
    const std::vector<std::pair<u32, std::string>> rows{{1, "Magician"}};
    auto fails = [&](const Bytes& package) {
        FliText::Texts x;
        const bool loaded = LoadTexts(package, x);
        return !loaded && !x.HasNames() && x.NameCount() == 0 && x.LifeName("life0004").empty();
    };
    CHECK(fails({}));
    CHECK(fails(Bytes(0x4F)));                                  // shorter than the fixed fields
    CHECK(fails(Bytes(0x200)));                                 // all zero: no names
    CHECK(fails(TextPackage(names, rows, 0)));                  // count 0
    CHECK(fails(TextPackage(names, rows, 200001)));             // more names than any table has
    CHECK(fails(TextPackage(names, rows, 0xFFFFFFFF)));
    CHECK(fails(TextPackage(names, rows, 199999)));             // within the cap, but the package cannot hold them
    CHECK(fails(TextPackage(names, rows, std::nullopt, 0x7FFFFFFF)));  // a blob bigger than the header
    CHECK(fails(TextPackage(names, rows, std::nullopt, 1000)));
    {
        Bytes p = good;  // header size beyond the package
        Buf b;
        b.v = p;
        b.Patch32(4, static_cast<u32>(p.size() + 1));
        CHECK(fails(b.v));
    }
    {
        Bytes p = good;  // the name map cut in the middle of the characters
        p.resize(0x44 + 8 * 5 + 2 * 5 + 20);
        Buf b;
        b.v = p;
        CHECK(fails(b.v));
    }
    for (size_t cut = 0; cut < good.size(); cut += 5) {  // every prefix: no crash, and never more names than it has
        Bytes p(good.begin(), good.begin() + cut);
        FliText::Texts x;
        (void)LoadTexts(p, x);
        CHECK(x.NameCount() <= 3);
    }
    CHECK(g_largest_alloc < (size_t{1} << 20));

    // a container with none of the tables, and none at all
    FliText::Texts none;
    Files empty;
    std::vector<Chunk> other(1);
    other[0] = {"Game/Content/Other.uasset", Id(8, 0, Export), good};
    BuildContainer(empty, Base, other, TocOptions{});
    CHECK(!none.Load(Serve(empty), Base) && !none.HasNames());
    FliText::Texts nothing;
    CHECK(!nothing.Load(Serve(Files{}), Base));
}

// ---- FliTex ----

struct MipSpec {
    MipSpec(u32 width, u32 height, Bytes data = {}, bool in_package = true, u64 offset = 0)
        : w(width), h(height), pixels(std::move(data)), inline_data(in_package), bulk_offset(offset) {}
    u32 w, h;
    Bytes pixels;
    bool inline_data;
    u64 bulk_offset;
    std::optional<std::int32_t> size_field;  // count and size as written (default: the pixels')
    std::optional<std::int32_t> count_field;
};

// A cooked texture package: a name map that mentions the format without the length prefix (which the reader must skip),
// then FTexturePlatformData: SizeX, SizeY, PackedData, FString PixelFormat, FirstMipToSerialize, the mips.
Bytes TexturePackage(const std::string& format, u32 w, u32 h, const std::vector<MipSpec>& mips, std::int32_t packed = 1,
                     std::int32_t first = 0, std::optional<std::int32_t> mip_count = std::nullopt) {
    Buf b;
    b.Zeros(20).Text(format).Zeros(1);  // the name map's copy of the format
    b.Le(w, 4).Le(h, 4).Le(static_cast<u32>(packed), 4).FStr(format).Le(static_cast<u32>(first), 4);
    b.Le(static_cast<u32>(mip_count.value_or(static_cast<std::int32_t>(mips.size()))), 4);
    for (const MipSpec& m : mips) {
        const auto size = m.size_field.value_or(static_cast<std::int32_t>(m.pixels.size()));
        const auto count = m.count_field.value_or(size);
        b.Le(1, 4).Le(m.inline_data ? 0x40 : 0, 4).Le(static_cast<u32>(count), 4).Le(static_cast<u32>(size), 4);
        b.Le(m.bulk_offset, 8);
        if (m.inline_data) b.Raw(m.pixels);
        b.Le(m.w, 4).Le(m.h, 4).Le(1, 4);
    }
    return b.v;
}

// B, G, R, A of pixel i of a w x h image: distinct per pixel and channel
Bytes Bgra(u32 w, u32 h, unsigned seed) {
    Bytes px;
    for (u32 i = 0; i < w * h; ++i) px.insert(px.end(), {static_cast<u8>(seed + i), static_cast<u8>(seed + 20 + i), static_cast<u8>(seed + 40 + i), static_cast<u8>(200 + i)});
    return px;
}

bool SameRgba(const FliTex::Image& img, u32 i, u8 r, u8 g, u8 b, u8 a) {
    const u8* p = &img.rgba[size_t{i} * 4];
    return p[0] == r && p[1] == g && p[2] == b && p[3] == a;
}

// One 2x2 box of `img`'s quad at (x, y) alpha weighted: what Downscale documents.
void ExpectedBox(const FliTex::Image& img, u32 x, u32 y, u8 out[4]) {
    unsigned sum[3]{}, alpha = 0;
    for (u32 k = 0; k < 4; ++k) {
        const u8* s = &img.rgba[(size_t{y * 2 + k / 2} * img.w + x * 2 + k % 2) * 4];
        for (int c = 0; c < 3; ++c) sum[c] += s[c] * s[3];
        alpha += s[3];
    }
    for (int c = 0; c < 3; ++c) out[c] = static_cast<u8>(alpha ? (sum[c] + alpha / 2) / alpha : 0);
    out[3] = static_cast<u8>((alpha + 2) / 4);
}

void CheckTexture() {
    using FliTex::DecodeTexture;
    using FliTex::InspectTexture;

    // inline BGRA pixels come out as RGBA, whole
    const Bytes px = Bgra(4, 4, 10);
    const Bytes inl = TexturePackage("PF_B8G8R8A8", 4, 4, {{4, 4, px}});
    const auto info = InspectTexture(inl);
    CHECK(info && info->format == "PF_B8G8R8A8" && info->w == 4 && info->h == 4 && info->mips == 1);
    const auto img = DecodeTexture(inl, {});
    CHECK(img && img->w == 4 && img->h == 4 && img->rgba.size() == 64);
    if (img) {
        for (u32 i = 0; i < 16; ++i) CHECK(SameRgba(*img, i, static_cast<u8>(10 + 40 + i), static_cast<u8>(10 + 20 + i), static_cast<u8>(10 + i), static_cast<u8>(200 + i)));
        const auto same = DecodeTexture(inl, {}, 8);  // a limit above the size changes nothing
        CHECK(same && same->w == 4 && same->rgba == img->rgba);
        const auto half = DecodeTexture(inl, {}, 2);  // box-filtered down by one power of two
        CHECK(half && half->w == 2 && half->h == 2 && half->rgba.size() == 16);
        if (half)
            for (u32 y = 0; y < 2; ++y)
                for (u32 x = 0; x < 2; ++x) {
                    u8 e[4];
                    ExpectedBox(*img, x, y, e);
                    CHECK(SameRgba(*half, y * 2 + x, e[0], e[1], e[2], e[3]));
                }
        const auto one = DecodeTexture(inl, {}, 1);
        CHECK(one && one->w == 1 && one->h == 1 && one->rgba.size() == 4);
    }

    // pixels in the bulk chunk (a header, then the mip at an offset)
    {
        Bytes bulk(16, 0xEE);
        bulk.insert(bulk.end(), px.begin(), px.end());
        MipSpec m{4, 4, px, false, 16};
        const Bytes pkg = TexturePackage("PF_B8G8R8A8", 4, 4, {m});
        const auto b = DecodeTexture(pkg, bulk);
        CHECK(b && b->w == 4 && img && b->rgba == img->rgba);
        CHECK(InspectTexture(pkg) && InspectTexture(pkg)->mips == 1);  // inspecting needs no pixels
        CHECK(!DecodeTexture(pkg, {}));                                  // no bulk data given
        CHECK(!DecodeTexture(pkg, std::span<const u8>{bulk.data(), bulk.size() - 1}));  // bulk data one byte short
        m.bulk_offset = u64{0x7FFFFFFFFFFFFFF0};
        CHECK(!DecodeTexture(TexturePackage("PF_B8G8R8A8", 4, 4, {m}), bulk));         // an offset that overflows
        m.bulk_offset = ~u64{0};
        CHECK(!DecodeTexture(TexturePackage("PF_B8G8R8A8", 4, 4, {m}), bulk));         // a negative offset
    }

    // block-compressed: DXT1 whole blocks and clipped edges, BC4 (one channel), G8
    {
        Bytes red;  // color0 = 0xF800 (red), color1 = 0, all indices 0
        Buf blk;
        blk.Le(0xF800, 2).Le(0, 2).Le(0, 4);
        const Bytes one_block = blk.v;
        const auto d1 = DecodeTexture(TexturePackage("PF_DXT1", 4, 4, {{4, 4, one_block}}), {});
        CHECK(d1 && d1->w == 4 && d1->rgba.size() == 64);
        if (d1)
            for (u32 i = 0; i < 16; ++i) CHECK(SameRgba(*d1, i, 255, 0, 0, 255));
        Bytes four;  // 5 x 5 is 2 x 2 blocks; the image is clipped to 5 x 5
        for (int i = 0; i < 4; ++i) four.insert(four.end(), one_block.begin(), one_block.end());
        const auto d5 = DecodeTexture(TexturePackage("PF_DXT1", 5, 5, {{5, 5, four}}), {});
        CHECK(d5 && d5->w == 5 && d5->h == 5 && d5->rgba.size() == 100);
        if (d5)
            for (u32 i = 0; i < 25; ++i) CHECK(SameRgba(*d5, i, 255, 0, 0, 255));
        // too few blocks for the size: the payload is found by its known length and not by the declared one, so a short
        // mip is not refused as such; whatever comes out must still be a whole 5 x 5 picture
        const auto short5 = DecodeTexture(TexturePackage("PF_DXT1", 5, 5, {{5, 5, one_block}}), {});
        CHECK(!short5 || (short5->w == 5 && short5->h == 5 && short5->rgba.size() == 100));
        Buf bc4;
        bc4.Le(200, 1).Le(100, 1).Zeros(6);
        const auto d4 = DecodeTexture(TexturePackage("PF_BC4", 4, 4, {{4, 4, bc4.v}}), {});
        CHECK(d4 && d4->rgba.size() == 64 && SameRgba(*d4, 0, 200, 200, 200, 255));
        const auto g8 = DecodeTexture(TexturePackage("PF_G8", 4, 4, {{4, 4, Bytes(16, 77)}}), {});
        CHECK(g8 && g8->rgba.size() == 64 && SameRgba(*g8, 15, 77, 77, 77, 255));
    }

    // two mips: a limit that a stored mip meets uses that mip as it is, not a filtered mip 0
    {
        const Bytes small = Bgra(2, 2, 100);
        const Bytes pkg = TexturePackage("PF_B8G8R8A8", 4, 4, {{4, 4, px}, {2, 2, small}});
        CHECK(InspectTexture(pkg) && InspectTexture(pkg)->mips == 2);
        const auto m1 = DecodeTexture(pkg, {}, 2);
        CHECK(m1 && m1->w == 2 && m1->h == 2 && SameRgba(*m1, 0, 140, 120, 100, 200) && SameRgba(*m1, 3, 143, 123, 103, 203));
        const auto m0 = DecodeTexture(pkg, {}, 4);
        CHECK(m0 && m0->w == 4 && img && m0->rgba == img->rgba);
        const auto m00 = DecodeTexture(pkg, {});
        CHECK(m00 && m00->w == 4);
        const auto tiny = DecodeTexture(pkg, {}, 1);  // below every stored mip: mip 0 filtered down
        CHECK(tiny && tiny->w == 1 && tiny->h == 1);
    }

    // Downscale: alpha weighted (a transparent pixel adds nothing to the colour), stops at one pixel, never loops
    {
        FliTex::Image a{2, 2, {100, 0, 0, 255, 100, 0, 0, 255, 100, 0, 0, 255, 200, 200, 200, 0}};
        FliTex::Downscale(a, 1);
        CHECK(a.w == 1 && a.h == 1 && SameRgba(a, 0, 100, 0, 0, (255 * 3 + 2) / 4));
        FliTex::Image t{1, 8, Bytes(32, 9)};
        FliTex::Downscale(t, 2);  // cannot be halved: unchanged
        CHECK(t.w == 1 && t.h == 8 && t.rgba.size() == 32);
        FliTex::Image z{4, 4, Bytes(64, 5)};
        FliTex::Downscale(z, 0);  // no limit
        CHECK(z.w == 4 && z.h == 4);
        FliTex::Image clear{2, 2, Bytes(16, 0)};
        FliTex::Downscale(clear, 1);
        CHECK(clear.w == 1 && SameRgba(clear, 0, 0, 0, 0, 0));
    }

    // damaged packages: no picture, no crash, and no big buffers
    g_largest_alloc = 0;
    auto refused = [](const Bytes& pkg, std::span<const u8> bulk = {}) {
        return !FliTex::InspectTexture(pkg) && !FliTex::DecodeTexture(pkg, bulk) && !FliTex::DecodeTexture(pkg, bulk, 2);
    };
    CHECK(refused({}));
    CHECK(refused(Bytes(11)));
    CHECK(refused(Bytes(512)));
    CHECK(refused(Bytes(512, 0xFF)));
    for (size_t cut = 0; cut < inl.size(); ++cut)  // every truncation of a one-mip package
        CHECK(refused(Bytes(inl.begin(), inl.begin() + cut)));
    {
        const Bytes two = TexturePackage("PF_B8G8R8A8", 4, 4, {{4, 4, px}, {2, 2, Bgra(2, 2, 100)}});
        for (size_t cut = 0; cut < two.size(); ++cut) {  // mip 0 may survive a cut in mip 1; nothing else may come out
            const Bytes p(two.begin(), two.begin() + cut);
            const auto i = FliTex::InspectTexture(p);
            const auto d = FliTex::DecodeTexture(p, {});
            CHECK(!d || (d->w == 4 && d->rgba == img->rgba));
            CHECK(!i || (i->w == 4 && i->mips == 1));
        }
    }
    CHECK(refused(TexturePackage("PF_B8G8R8A8", 8192, 8192, {{8192, 8192, {}}})));  // over the pixel cap
    {  // at the cap but with no pixels: nothing to decode, and no 64 MiB buffer for it
        const Bytes empty_mip = TexturePackage("PF_B8G8R8A8", 4096, 4096, {{4096, 4096, {}}});
        CHECK(!FliTex::DecodeTexture(empty_mip, {}) && !FliTex::DecodeTexture(empty_mip, {}, 64));
    }
    CHECK(refused(TexturePackage("PF_B8G8R8A8", 0, 4, {{0, 4, {}}})));
    CHECK(refused(TexturePackage("PF_B8G8R8A8", 4, 0, {{4, 0, {}}})));
    CHECK(refused(TexturePackage("PF_FloatRGBA", 4, 4, {{4, 4, Bytes(128)}})));      // a format it does not decode
    CHECK(refused(TexturePackage("PF_B8G8R8A8", 4, 4, {{4, 4, px}}, 6)));            // cube map: six faces
    CHECK(refused(TexturePackage("PF_B8G8R8A8", 4, 4, {{4, 4, px}}, 1 | (1 << 30)))); // optional data present
    CHECK(refused(TexturePackage("PF_B8G8R8A8", 4, 4, {{4, 4, px}}, 1, 1)));         // first mip not 0
    CHECK(refused(TexturePackage("PF_B8G8R8A8", 4, 4, {{4, 4, px}}, 1, 0, 0)));      // no mips
    CHECK(refused(TexturePackage("PF_B8G8R8A8", 4, 4, {{4, 4, px}}, 1, 0, 17)));     // more mips than a texture has
    CHECK(refused(TexturePackage("PF_B8G8R8A8", 4, 4, {{4, 4, px}}, 1, 0, -1)));
    {
        // Wrong or absurd size fields in a mip header. The inline payload is located by its known length (the header of
        // this game's textures is not trusted), so such a mip may still decode, from the bytes where its dimensions
        // follow; what must hold is that nothing reads outside the package and that any picture is a whole 4 x 4.
        auto sane = [](const Bytes& pkg) {
            const auto img = FliTex::DecodeTexture(pkg, {});
            return !img || (img->w == 4 && img->h == 4 && img->rgba.size() == 64);
        };
        CHECK(sane(TexturePackage("PF_B8G8R8A8", 4, 4, {{4, 4, Bytes(60, 1)}})));  // pixel bytes of the wrong size
        MipSpec huge{4, 4, px};
        huge.size_field = 0x7FFFFFFF;
        CHECK(sane(TexturePackage("PF_B8G8R8A8", 4, 4, {huge})));
        huge.size_field = -1;
        CHECK(sane(TexturePackage("PF_B8G8R8A8", 4, 4, {huge})));
        MipSpec mismatch{4, 4, px};
        mismatch.count_field = 68;
        CHECK(sane(TexturePackage("PF_B8G8R8A8", 4, 4, {mismatch})));
        // with the dimensions missing too, there is nothing to find the payload by
        Bytes cut = TexturePackage("PF_B8G8R8A8", 4, 4, {huge});
        cut.resize(cut.size() - 12);
        CHECK(refused(cut));
    }
    CHECK(g_largest_alloc < (size_t{1} << 20) + (size_t{1} << 18));
}

}  // namespace

int main() {
    CheckSampleContainer(3, 0, "");
    CheckSampleContainer(6, 0, "");
    CheckSampleContainer(3, 128, "Pre/");  // a mount point below the root, and the container split in partitions
    CheckSampleContainer(6, 128, "");
    CheckDamagedContainer();
    CheckTexts();
    CheckTexture();
    if (failures == 0) std::puts("dsmod-fli: ok");
    return failures == 0 ? 0 : 1;
}
