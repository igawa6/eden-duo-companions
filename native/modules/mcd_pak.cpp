// SPDX-License-Identifier: GPL-3.0-or-later
// Pak v8 reader, see mcd_pak.h. The Python reference is art-probe/footer.py, pakidx.py and rd.py.
#include "mcd_pak.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace McdArt {
namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr u32 kPakMagic = 0x5A6F12E1u;
constexpr std::size_t kFooterTail = 512;
// from the end of the file back to the magic: magic 4 + version 4 + offset 8 + size 8 + sha1 20 + 4 x 32 compression names (v8)
constexpr std::size_t kMagicFromEnd = 4 + 4 + 8 + 8 + 20 + 4 * 32;

u32 Le32(const u8* p) { return u32(p[0]) | u32(p[1]) << 8 | u32(p[2]) << 16 | u32(p[3]) << 24; }
u64 Le64(const u8* p) { return u64(Le32(p)) | u64(Le32(p + 4)) << 32; }

// A bounds-checked cursor: every take fails closed and stays failed.
struct Cur {
    const u8* p;
    std::size_t n;
    std::size_t at{0};
    bool ok{true};
    const u8* Take(std::size_t k) {
        if (!ok || k > n - at) {
            ok = false;
            return nullptr;
        }
        const u8* r = p + at;
        at += k;
        return r;
    }
    u32 U32() {
        const u8* r = Take(4);
        return r ? Le32(r) : 0;
    }
    u64 U64() {
        const u8* r = Take(8);
        return r ? Le64(r) : 0;
    }
    u8 U8() {
        const u8* r = Take(1);
        return r ? *r : 0;
    }
    // An Unreal FString: i32 length, positive = that many bytes incl. NUL (Latin-1), negative = -length UTF-16 units incl. NUL.
    bool FStr(std::string& out, std::uint32_t max_chars) {
        out.clear();
        const u32 raw = U32();
        const std::int32_t len = static_cast<std::int32_t>(raw);
        if (!ok)
            return false;
        if (len == 0)
            return true;
        if (len > 0) {
            if (static_cast<u32>(len) > max_chars + 1) {
                ok = false;
                return false;
            }
            const u8* r = Take(static_cast<std::size_t>(len));
            if (!r)
                return false;
            if (r[len - 1] != 0) {
                ok = false;
                return false;
            }
            out.assign(reinterpret_cast<const char*>(r), static_cast<std::size_t>(len) - 1);
            return true;
        }
        const u32 units = static_cast<u32>(-static_cast<std::int64_t>(len));
        if (units > max_chars + 1) {
            ok = false;
            return false;
        }
        const u8* r = Take(static_cast<std::size_t>(units) * 2);
        if (!r)
            return false;
        for (u32 i = 0; i + 1 < units; ++i)
            out += r[2 * i + 1] ? '?' : static_cast<char>(r[2 * i]);
        return true;
    }
};

} // namespace

std::string NormalisePath(std::string_view p) {
    while (p.size() >= 3 && p.substr(0, 3) == "../")
        p.remove_prefix(3);
    while (!p.empty() && p.front() == '/')
        p.remove_prefix(1);
    std::string s(p);
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
        if (c == '\\')
            c = '/';
    }
    return s;
}

bool ParseFooter(const u8* tail, std::size_t tail_size, u64 file_size, PakFooter& out) {
    out = {};
    if (!tail || tail_size < kMagicFromEnd + 1 || file_size < tail_size)
        return false;
    const std::size_t m = tail_size - kMagicFromEnd;
    if (Le32(tail + m) != kPakMagic)
        return false;
    out.version = Le32(tail + m + 4);
    out.index_offset = Le64(tail + m + 8);
    out.index_size = Le64(tail + m + 16);
    out.encrypted = tail[m - 1] != 0;
    if (out.version != 8 || out.encrypted)
        return false;
    // the footer itself sits after the index
    if (file_size < kMagicFromEnd + 17)
        return false;
    const u64 footer_start = file_size - kMagicFromEnd - 17;
    if (out.index_size == 0 || out.index_size > PakLimits::kMaxIndexBytes || out.index_offset > footer_start ||
        out.index_size > footer_start - out.index_offset)
        return false;
    return true;
}

bool ParseIndex(const u8* idx, std::size_t n, u64 data_end, u32 pak_id, KeepFn keep, PakIndex& into, IndexStats& stats) {
    stats = {};
    if (!idx || n < 8)
        return false;
    Cur c{idx, n};
    std::string mount, name;
    if (!c.FStr(mount, 256))
        return false;
    const u32 count = c.U32();
    if (!c.ok || count > PakLimits::kMaxEntries)
        return false;
    stats.declared = count;
    // A record is at least 4 (name length) + 24 + 1 + 20 + 1 + 4 bytes: a count the blob cannot hold is refused before any work.
    if (static_cast<u64>(count) * 54 > n - c.at)
        return false;
    std::vector<std::pair<std::string, PakEntry>> found;
    for (u32 i = 0; i < count; ++i) {
        if (!c.FStr(name, PakLimits::kMaxPath))
            return false;
        const u64 off = c.U64(), csz = c.U64(), usz = c.U64();
        const u8 comp = c.U8();
        if (!c.Take(20))
            return false;
        if (comp != 0) {
            const u32 blocks = c.U32();
            if (!c.ok || blocks > PakLimits::kMaxBlocks || !c.Take(static_cast<std::size_t>(blocks) * 16))
                return false;
        }
        c.U8();
        c.U32();
        if (!c.ok)
            return false;
        // The bytes must lie before the index. 50 is the in-file record of an uncompressed entry; a compressed entry is listed
        // with its own, larger record and never read, so only its start is checked.
        bool good = off <= data_end;
        if (good && comp == 0)
            good = usz == csz && PakLimits::kInDataHeader <= data_end - off && usz <= data_end - off - PakLimits::kInDataHeader;
        if (!good) {
            ++stats.rejected;
            continue;
        }
        const std::string lower = NormalisePath(mount.empty() ? name : mount + name);
        if (keep && !keep(lower))
            continue;
        PakEntry e;
        e.pak = pak_id;
        e.offset = off;
        e.size = usz;
        e.compressed = comp != 0;
        found.emplace_back(lower, e);
    }
    if (c.at != n) // the blob must hold exactly its entries (the probe's `o == len(b)` check)
        return false;
    for (auto& kv : found)
        if (into.Insert(std::move(kv.first), kv.second))
            ++stats.kept;
    return true;
}

std::uint32_t PakIndex::AddPakName(const std::string& path) {
    paks_.push_back(path);
    data_end_.push_back(0);
    return static_cast<std::uint32_t>(paks_.size() - 1);
}

bool PakIndex::Insert(std::string lower_path, const PakEntry& e) {
    if (map_.size() >= PakLimits::kMaxKept)
        return false;
    return map_.emplace(std::move(lower_path), e).second; // the first (highest priority) pak wins
}

bool PakIndex::AddPak(const ReadFn& read, const std::string& path, KeepFn keep, std::string* error, IndexStats* stats) {
    auto fail = [&](const char* why) {
        if (error)
            *error = path + ": " + why;
        return false;
    };
    const std::size_t fsize = read(path, 0, nullptr, 0);
    if (fsize < kFooterTail / 2)
        return fail("not readable");
    const std::size_t tn = std::min<std::size_t>(fsize, kFooterTail);
    std::vector<u8> tail(tn);
    if (read(path, fsize - tn, tail.data(), tn) != tn)
        return fail("footer read failed");
    PakFooter f;
    if (!ParseFooter(tail.data(), tn, fsize, f))
        return fail("footer is not a plain version 8 pak");
    std::vector<u8> idx(static_cast<std::size_t>(f.index_size));
    if (read(path, f.index_offset, idx.data(), idx.size()) != idx.size())
        return fail("index read failed");
    const std::uint32_t id = AddPakName(path);
    data_end_[id] = f.index_offset;
    IndexStats local;
    if (!ParseIndex(idx.data(), idx.size(), f.index_offset, id, keep, *this, local)) {
        paks_.pop_back(); // entries are only added after a whole index parsed, so none refer to this id
        data_end_.pop_back();
        return fail("index is malformed");
    }
    if (stats)
        *stats = local;
    return true;
}

const PakEntry* PakIndex::Find(std::string_view path) const {
    const auto it = map_.find(NormalisePath(path));
    return it == map_.end() ? nullptr : &it->second;
}

bool PakIndex::Locate(std::string_view path, Located& out) const {
    const PakEntry* e = Find(path);
    if (!e || e->pak >= paks_.size())
        return false;
    out.e = *e;
    out.pak_path = paks_[e->pak];
    out.data_end = data_end_[e->pak];
    return true;
}

bool PakIndex::ReadLocated(const ReadFn& read, const Located& l, std::vector<u8>& out, u64 max_bytes) {
    out.clear();
    const PakEntry& e = l.e;
    if (e.compressed || e.size > max_bytes || e.offset > l.data_end || PakLimits::kInDataHeader > l.data_end - e.offset ||
        e.size > l.data_end - e.offset - PakLimits::kInDataHeader)
        return false;
    // the in-file record repeats the sizes and the compression: check them against the index
    u8 head[PakLimits::kInDataHeader];
    if (read(l.pak_path, e.offset, head, sizeof head) != sizeof head)
        return false;
    if (Le64(head + 8) != e.size || Le64(head + 16) != e.size || head[24] != 0)
        return false;
    out.resize(static_cast<std::size_t>(e.size));
    if (!out.empty() && read(l.pak_path, e.offset + PakLimits::kInDataHeader, out.data(), out.size()) != out.size()) {
        out.clear();
        return false;
    }
    return true;
}

bool PakIndex::ReadRange(const ReadFn& read, const PakEntry& e, u64 at, std::size_t n, std::vector<u8>& out) const {
    out.clear();
    if (e.compressed || e.pak >= paks_.size() || at > e.size || n > e.size - at)
        return false;
    const u64 end = data_end_[e.pak];
    if (e.offset > end || PakLimits::kInDataHeader > end - e.offset || e.size > end - e.offset - PakLimits::kInDataHeader)
        return false;
    out.resize(n);
    if (n != 0 && read(paks_[e.pak], e.offset + PakLimits::kInDataHeader + at, out.data(), n) != n) {
        out.clear();
        return false;
    }
    return true;
}

bool PakIndex::Read(const ReadFn& read, const PakEntry& e, std::vector<u8>& out, u64 max_bytes) const {
    out.clear();
    if (e.pak >= paks_.size())
        return false;
    Located l;
    l.e = e;
    l.pak_path = paks_[e.pak];
    l.data_end = data_end_[e.pak];
    return ReadLocated(read, l, out, max_bytes);
}

} // namespace McdArt
