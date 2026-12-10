// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "fli_iostore.h"

#include <algorithm>
#include <cstring>

// third_party/ooz (Kraken, Mermaid, Selkie, Leviathan); writes up to 64 bytes past dst_len
int Kraken_Decompress(const std::uint8_t* src, std::size_t src_len, std::uint8_t* dst, std::size_t dst_len);

namespace FliIo {
namespace {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr u32 None = 0xFFFFFFFF;
constexpr std::size_t OodleSlack = 64;

u32 Le32(const u8* p) {
    return p[0] | p[1] << 8 | p[2] << 16 | static_cast<u32>(p[3]) << 24;
}
u64 Le(const u8* p, int n) {
    u64 v = 0;
    for (int i = n - 1; i >= 0; --i)
        v = v << 8 | p[i];
    return v;
}
u64 Be(const u8* p, int n) {
    u64 v = 0;
    for (int i = 0; i < n; ++i)
        v = v << 8 | p[i];
    return v;
}

// A little-endian cursor over a byte span that fails closed.
struct Cursor {
    const u8* p;
    std::size_t n, at{};
    bool ok{true};
    const u8* Take(std::size_t k) {
        if (!ok || k > n - at)
            return ok = false, nullptr;
        const u8* r = p + at;
        at += k;
        return r;
    }
    std::int32_t I32() {
        const u8* r = Take(4);
        return r ? static_cast<std::int32_t>(Le32(r)) : 0;
    }
};

} // namespace

bool Container::Open(FileReader reader, const std::string& path) {
    read = std::move(reader);
    base = path;
    const std::string toc = base + ".utoc";
    const std::size_t size = read(toc, 0, nullptr, 0);
    if (size < 0x90 || size > 128u << 20)
        return false;
    std::vector<u8> d(size);
    if (read(toc, 0, d.data(), size) != size || std::memcmp(d.data(), "-==--==--==--==-", 16) != 0 || (d[16] != 3 && d[16] != 6))
        return false;
    version = d[16];
    const u32 header = Le32(&d[0x14]), n = Le32(&d[0x18]), nblocks = Le32(&d[0x1C]), block_entry = Le32(&d[0x20]);
    const u32 nmethods = Le32(&d[0x24]), method_len = Le32(&d[0x28]), dir_size = Le32(&d[0x30]);
    block_size = Le32(&d[0x2C]);
    partition_size = Le(&d[0x58], 8);
    const u8 flags = d[0x50];
    // compressed + indexed, not encrypted or signed
    if (block_entry != 12 || !block_size || (flags & 6) != 0 || !(flags & 8))
        return false;
    // v6 (perfect hash): seed count at 0x54, no-hash count at 0x60; both int32 arrays follow the offset table
    const u32 extra = version >= 4 ? 4 * (Le32(&d[0x54]) + Le32(&d[0x60])) : 0;
    if (extra > d.size())
        return false;
    Cursor c{d.data(), d.size(), header};
    const u8* id = c.Take(std::size_t{12} * n);
    const u8* ol = c.Take(std::size_t{10} * n);
    c.Take(extra);
    const u8* bl = c.Take(std::size_t{12} * nblocks);
    const u8* names = c.Take(std::size_t{method_len} * nmethods);
    const u8* dir = c.Take(dir_size);
    if (!c.ok)
        return false;
    ids.resize(n);
    offlen.resize(n);
    for (u32 i = 0; i < n; ++i) {
        std::memcpy(ids[i].data(), id + 12 * i, 12);
        offlen[i] = {Be(ol + 10 * i, 5), Be(ol + 10 * i + 5, 5)};
    }
    blocks.resize(nblocks);
    for (u32 i = 0; i < nblocks; ++i) {
        const u8* e = bl + 12 * i;
        blocks[i] = {Le(e, 5), static_cast<u32>(Le(e + 5, 3)), static_cast<u32>(Le(e + 8, 3)), e[11]};
    }
    oodle.assign(nmethods + 1, false);
    for (u32 i = 0; i < nmethods; ++i)
        oodle[i + 1] = std::string_view{reinterpret_cast<const char*>(names + method_len * i)}.substr(0, 5) == "Oodle";

    Cursor x{dir, dir_size};
    auto fstring = [&](std::string& out) {
        const std::int32_t len = x.I32();
        if (len < -4096 || len > 4096)
            return x.ok = false;
        if (len >= 0) {
            if (const u8* s = x.Take(len))
                out.assign(reinterpret_cast<const char*>(s), len ? len - 1 : 0);
            return x.ok;
        }
        // UTF-16 (a few non-ASCII names), kept as UTF-8
        const u8* s = x.Take(std::size_t{2} * -len);
        out.clear();
        for (std::int32_t i = 0; s && i < -len - 1; ++i) {
            u32 c = s[2 * i] | s[2 * i + 1] << 8;
            if (c >= 0xD800 && c < 0xDC00 && i + 1 < -len - 1) {
                const u32 lo = s[2 * i + 2] | s[2 * i + 3] << 8;
                c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
                ++i;
            }
            if (c < 0x80) {
                out += static_cast<char>(c);
            } else if (c < 0x800) {
                out += static_cast<char>(0xC0 | c >> 6), out += static_cast<char>(0x80 | (c & 0x3F));
            } else if (c < 0x10000) {
                out += static_cast<char>(0xE0 | c >> 12), out += static_cast<char>(0x80 | (c >> 6 & 0x3F));
                out += static_cast<char>(0x80 | (c & 0x3F));
            } else {
                out += static_cast<char>(0xF0 | c >> 18), out += static_cast<char>(0x80 | (c >> 12 & 0x3F));
                out += static_cast<char>(0x80 | (c >> 6 & 0x3F)), out += static_cast<char>(0x80 | (c & 0x3F));
            }
        }
        return x.ok;
    };
    if (!fstring(mount))
        return false;
    const std::int32_t ndirs = x.I32();
    for (std::int32_t i = 0; x.ok && i >= 0 && i < ndirs; ++i)
        if (const u8* e = x.Take(16))
            dirs.push_back({Le32(e), Le32(e + 4), Le32(e + 8), Le32(e + 12)});
    const std::int32_t nfiles = x.I32();
    for (std::int32_t i = 0; x.ok && i >= 0 && i < nfiles; ++i)
        if (const u8* e = x.Take(12))
            files.push_back({Le32(e), Le32(e + 4), Le32(e + 8)});
    const std::int32_t nstrings = x.I32();
    std::string s;
    for (std::int32_t i = 0; x.ok && i >= 0 && i < nstrings && fstring(s); ++i) {
        strings.emplace_back(static_cast<u32>(string_data.size()), static_cast<u32>(s.size()));
        string_data += s;
    }
    if (!x.ok || dirs.empty())
        return false;
    // strip the mount point's "../../../"
    while (mount.starts_with("../"))
        mount.erase(0, 3);
    return true;
}

std::string_view Container::Name(u32 i) const {
    if (i >= strings.size())
        return {};
    return std::string_view{string_data}.substr(strings[i].first, strings[i].second);
}

std::optional<u32> Container::Find(std::string_view path) const {
    if (dirs.empty() || !path.starts_with(mount))
        return std::nullopt;
    path.remove_prefix(mount.size());
    u32 dir = 0;
    for (std::size_t slash; (slash = path.find('/')) != std::string_view::npos; path.remove_prefix(slash + 1)) {
        const std::string_view part = path.substr(0, slash);
        u32 child = dirs[dir].child;
        while (child != None && child < dirs.size() && Name(dirs[child].name) != part)
            child = dirs[child].sibling;
        if (child == None || child >= dirs.size())
            return std::nullopt;
        dir = child;
    }
    for (u32 f = dirs[dir].file; f != None && f < files.size(); f = files[f].next)
        if (Name(files[f].name) == path)
            return files[f].entry < offlen.size() ? std::optional<u32>{files[f].entry} : std::nullopt;
    return std::nullopt;
}

std::optional<u32> Container::Sibling(u32 entry, ChunkType type) const {
    if (entry >= ids.size())
        return std::nullopt;
    auto want = ids[entry];
    want[8] = want[9] = 0; // chunk index 0
    want[11] = static_cast<u8>(type);
    for (u32 i = 0; i < ids.size(); ++i)
        if (ids[i] == want)
            return i;
    return std::nullopt;
}

const u8* Container::BlockData(u64 b) const {
    Slot* victim = &cache[0];
    for (Slot& s : cache) {
        if (s.block == b) {
            s.stamp = ++clock;
            return s.data.data();
        }
        if (s.stamp < victim->stamp)
            victim = &s;
    }
    if (b >= blocks.size())
        return nullptr;
    const Block& blk = blocks[b];
    if (blk.method >= oodle.size() || blk.size > block_size || (blk.method && !oodle[blk.method]))
        return nullptr;
    if (!blk.method && blk.compressed != blk.size)
        return nullptr;
    const std::string file = base + (partition_size && blk.offset >= partition_size
                                         ? "_s" + std::to_string(blk.offset / partition_size) + ".ucas"
                                         : ".ucas");
    const u64 at = partition_size ? blk.offset % partition_size : blk.offset;
    packed.resize(blk.compressed);
    if (read(file, at, packed.data(), packed.size()) != packed.size())
        return nullptr;
    victim->block = ~0ull;
    if (blk.method) {
        victim->data.resize(blk.size + OodleSlack);
        if (Kraken_Decompress(packed.data(), packed.size(), victim->data.data(), blk.size) != static_cast<int>(blk.size))
            return nullptr;
    } else {
        victim->data.assign(packed.begin(), packed.end());
    }
    victim->block = b;
    victim->stamp = ++clock;
    return victim->data.data();
}

bool Container::ReadRange(u32 entry, u64 start, u64 size, u8* out) const {
    if (entry >= offlen.size() || !block_size)
        return false;
    const auto [offset, length] = offlen[entry];
    if (start > length || size > length - start)
        return false;
    u64 done = 0;
    while (done < size) {
        const u64 pos = offset + start + done;
        const u64 b = pos / block_size, from = pos % block_size;
        const u8* data = BlockData(b);
        if (!data || b >= blocks.size() || from >= blocks[b].size)
            return false;
        const u64 take = std::min<u64>(blocks[b].size - from, size - done);
        std::memcpy(out + done, data + from, take);
        done += take;
    }
    return true;
}

bool Container::Read(u32 entry, std::vector<u8>& out) const {
    if (entry >= offlen.size())
        return false;
    const u64 length = offlen[entry].second;
    if (length > 256u << 20)
        return false;
    out.assign(length, 0);
    return ReadRange(entry, 0, length, out.data());
}

void Container::Walk(const std::function<void(const std::string&, u32)>& visit) const {
    if (!dirs.empty())
        WalkDir(0, mount, visit);
}

void Container::WalkDir(u32 dir, const std::string& prefix, const std::function<void(const std::string&, u32)>& visit) const {
    const std::string path = dirs[dir].name == None ? prefix : prefix + std::string{Name(dirs[dir].name)} + "/";
    for (u32 f = dirs[dir].file; f != None && f < files.size(); f = files[f].next)
        visit(path + std::string{Name(files[f].name)}, files[f].entry);
    for (u32 c = dirs[dir].child; c != None && c < dirs.size(); c = dirs[c].sibling)
        WalkDir(c, path, visit);
}

} // namespace FliIo
