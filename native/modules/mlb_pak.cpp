// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_pak.h"

#include <algorithm>
#include <cstring>

int Kraken_Decompress(const std::uint8_t* src, std::size_t src_len, std::uint8_t* dst, std::size_t dst_len);

namespace MlbUe {
namespace {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr u32 FooterSize = 0xDD, Magic = 0x5A6F12E1;
constexpr u64 MaxIndex = 64u << 20, MaxFile = 64u << 20;
constexpr std::size_t OodleSlack = 64;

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
    template <class T>
    T Get() {
        T v{};
        if (const u8* r = Take(sizeof(T)))
            std::memcpy(&v, r, sizeof(T));
        return v;
    }
    bool String(std::string& out) {
        const auto len = Get<std::int32_t>();
        if (len < -4096 || len > 4096)
            return ok = false;
        if (len < 0) { // a UTF-16 path: skipped, the game's files are ASCII
            Take(std::size_t{2} * -len);
            out = "\x01";
            return ok;
        }
        if (const u8* s = Take(static_cast<std::size_t>(len)))
            out.assign(reinterpret_cast<const char*>(s), len ? len - 1 : 0);
        return ok;
    }
};

} // namespace

bool Pak::Open(FileReader reader, const std::string& file) {
    read = std::move(reader);
    path = file;
    const std::size_t size = read(path, 0, nullptr, 0);
    if (size < FooterSize)
        return false;
    u8 foot[FooterSize];
    if (read(path, size - FooterSize, foot, FooterSize) != FooterSize)
        return false;
    Cursor f{foot, FooterSize, 16};
    const u8 encrypted = f.Get<u8>();
    const u32 magic = f.Get<u32>(), version = f.Get<u32>();
    const auto index_at = f.Get<std::int64_t>(), index_size = f.Get<std::int64_t>();
    if (encrypted || magic != Magic || version != 11 || index_at < 0 || index_size <= 0 || static_cast<u64>(index_size) > MaxIndex)
        return false;
    oodle.assign(6, false);
    for (u32 i = 0; i < 5; ++i)
        oodle[i + 1] = std::string_view{reinterpret_cast<const char*>(foot + 0x3D + 32 * i), 5} == "Oodle";

    std::vector<u8> index(static_cast<std::size_t>(index_size));
    if (read(path, static_cast<u64>(index_at), index.data(), index.size()) != index.size())
        return false;
    Cursor x{index.data(), index.size()};
    x.String(mount);
    x.Get<std::int32_t>(); // entries
    x.Get<u64>();          // path hash seed
    if (x.Get<std::int32_t>())
        x.Take(8 + 8 + 20);
    if (!x.Get<std::int32_t>())
        return false; // no full directory index
    const auto dir_at = x.Get<std::int64_t>(), dir_size = x.Get<std::int64_t>();
    x.Take(20);
    const auto encoded_size = x.Get<std::int32_t>();
    const u8* e = encoded_size >= 0 ? x.Take(static_cast<std::size_t>(encoded_size)) : nullptr;
    if (!x.ok || !e || dir_at < 0 || dir_size <= 0 || static_cast<u64>(dir_size) > MaxIndex)
        return false;
    encoded.assign(e, e + encoded_size);

    std::vector<u8> dir(static_cast<std::size_t>(dir_size));
    if (read(path, static_cast<u64>(dir_at), dir.data(), dir.size()) != dir.size())
        return false;
    Cursor d{dir.data(), dir.size()};
    const auto ndirs = d.Get<std::int32_t>();
    std::string dname, fname;
    for (std::int32_t i = 0; d.ok && i >= 0 && i < ndirs && d.String(dname); ++i) {
        const auto nfiles = d.Get<std::int32_t>();
        for (std::int32_t k = 0; d.ok && k >= 0 && k < nfiles && d.String(fname); ++k) {
            const auto at = d.Get<std::int32_t>();
            if (at >= 0)
                files.emplace_back(dname + fname, static_cast<u32>(at));
        }
    }
    while (mount.starts_with("../"))
        mount.erase(0, 3);
    std::sort(files.begin(), files.end());
    return d.ok;
}

std::optional<Pak::Entry> Pak::Decode(u32 at) const {
    Cursor c{encoded.data(), encoded.size(), at};
    const u32 v = c.Get<u32>();
    Entry e{};
    e.block_size = (v & 0x3F) == 0x3F ? c.Get<u32>() : (v & 0x3F) << 11;
    e.method = (v >> 23) & 0x3F;
    auto num = [&](bool safe) { return safe ? u64{c.Get<u32>()} : c.Get<u64>(); };
    e.offset = num(v & 1u << 31);
    e.usize = num(v & 1u << 30);
    e.size = e.method ? num(v & 1u << 29) : e.usize;
    const bool crypt = v & 1u << 22;
    const u32 nblocks = (v >> 6) & 0xFFFF;
    if (!c.ok || crypt || e.method >= oodle.size())
        return std::nullopt;
    // the entry's own header precedes its data in the pak
    const u64 header = 8 * 3 + 4 + 20 + 1 + 4 + (e.method ? 4 + u64{16} * nblocks : 0);
    if (e.method && nblocks == 1) {
        e.blocks.emplace_back(header, header + e.size);
    } else if (e.method) {
        u64 start = header;
        for (u32 i = 0; i < nblocks && c.ok; ++i) {
            const u32 size = c.Get<u32>();
            e.blocks.emplace_back(start, start + size);
            start += size;
        }
    } else {
        e.blocks.emplace_back(header, header + e.usize);
    }
    return c.ok ? std::optional{e} : std::nullopt;
}

bool Pak::Read(std::string_view file, std::vector<u8>& out) const {
    if (!file.starts_with(mount))
        return false;
    file.remove_prefix(mount.size());
    const auto it = std::lower_bound(files.begin(), files.end(), file,
                                     [](const auto& f, std::string_view k) { return f.first < k; });
    if (it == files.end() || it->first != file)
        return false;
    const auto e = Decode(it->second);
    if (!e || e->usize > MaxFile)
        return false;
    out.assign(static_cast<std::size_t>(e->usize), 0);
    if (!e->method)
        return read(path, e->offset + e->blocks[0].first, out.data(), out.size()) == out.size();
    if (!oodle[e->method] || !e->block_size)
        return false;
    // no block gives more than the file's own size (at most MaxFile), so the buffer never needs to be larger than that,
    // whatever block size the index claims
    std::vector<u8> packed, unpacked(static_cast<std::size_t>(std::min<u64>(e->block_size, e->usize)) + OodleSlack);
    u64 done = 0;
    for (const auto& [from, to] : e->blocks) {
        const u64 n = std::min<u64>(e->block_size, e->usize - done);
        if (to <= from || to - from > MaxFile || !n)
            return false;
        packed.resize(static_cast<std::size_t>(to - from));
        if (read(path, e->offset + from, packed.data(), packed.size()) != packed.size() ||
            Kraken_Decompress(packed.data(), packed.size(), unpacked.data(), n) != static_cast<int>(n))
            return false;
        std::memcpy(out.data() + done, unpacked.data(), n);
        done += n;
    }
    return done == e->usize;
}

std::vector<std::string> Pak::List() const {
    std::vector<std::string> out;
    for (const auto& f : files)
        out.push_back(mount + f.first);
    return out;
}

} // namespace MlbUe
