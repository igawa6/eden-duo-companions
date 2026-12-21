// SPDX-License-Identifier: GPL-3.0-or-later
#include "w3_files.h"
#include "third_party/ooz/ooz.h"
#include <algorithm>
#include <cstring>
#include <zstd.h>

namespace w3 {
namespace {
std::uint32_t U32(const std::uint8_t* p) {
    return std::uint32_t{p[0]} | std::uint32_t{p[1]} << 8 | std::uint32_t{p[2]} << 16 |
           std::uint32_t{p[3]} << 24;
}
constexpr std::size_t BundleHeader = 0x20, BundleEntrySize = 0x140;
constexpr std::size_t CacheFooter = 32, CacheEntrySize = 52;
// Caps on sizes read from the files, so a damaged file can't make the module reserve gigabytes.
// The real files are far below them: the largest file read is the world map screen (3.4 MiB
// unpacked), the largest texture cache holds 9,303 entries and 0.65 MiB of names.
constexpr std::uint32_t MaxBundleTable = 64u << 20, MaxUnpacked = 32u << 20;
constexpr std::uint64_t MaxCacheEntries = 1u << 17, MaxCacheNames = 16u << 20;
} // namespace

std::optional<Bytes> ReadRange(const Romfs& romfs, std::string_view path, std::uint64_t offset,
                               std::size_t n) {
    if (!romfs.read || !romfs.size)
        return std::nullopt;
    const auto size = romfs.size(path);
    if (!size || offset > *size || n > *size - offset)
        return std::nullopt;
    Bytes out(n);
    if (n && !romfs.read(path, offset, out.data(), n))
        return std::nullopt;
    return out;
}

std::optional<Bytes> Unpack(std::span<const std::uint8_t> packed, std::uint32_t size,
                            std::uint32_t comp) {
    if (size > MaxUnpacked)
        return std::nullopt;
    if (comp == 0) {
        if (packed.size() != size)
            return std::nullopt;
        return Bytes(packed.begin(), packed.end());
    }
    Bytes out(std::size_t{size} + OOZ_SAFE_SPACE);
    if (packed.size() >= 4 && U32(packed.data()) == 0xFD2FB528u) {
        const std::size_t got = ZSTD_decompress(out.data(), size, packed.data(), packed.size());
        if (ZSTD_isError(got) || got != size)
            return std::nullopt;
    } else {
        const int got = ooz_decompress(packed.data(), packed.size(), out.data(), size);
        if (got != static_cast<int>(size))
            return std::nullopt;
    }
    out.resize(size);
    return out;
}

std::vector<BundleEntry> ListBundle(const Romfs& romfs, std::string_view bundle) {
    std::vector<BundleEntry> list;
    const auto head = ReadRange(romfs, bundle, 0, BundleHeader);
    if (!head || std::memcmp(head->data(), "POTATO70", 8) != 0)
        return list;
    const std::uint32_t table = U32(head->data() + 16);
    if (table % BundleEntrySize != 0 || table > MaxBundleTable)
        return list;
    const auto t = ReadRange(romfs, bundle, BundleHeader, table);
    if (!t)
        return list;
    list.reserve(table / BundleEntrySize);
    for (std::size_t at = 0; at < table; at += BundleEntrySize) {
        const std::uint8_t* e = t->data() + at;
        BundleEntry b;
        b.name.assign(reinterpret_cast<const char*>(e), strnlen(reinterpret_cast<const char*>(e), 0x100));
        b.size = U32(e + 0x114);
        b.packed = U32(e + 0x118);
        b.offset = U32(e + 0x11c);
        b.comp = U32(e + 0x13c);
        list.push_back(std::move(b));
    }
    return list;
}

std::optional<Bytes> ReadBundleFile(const Romfs& romfs, std::string_view bundle,
                                    std::string_view name) {
    for (const auto& e : ListBundle(romfs, bundle)) {
        if (e.name != name)
            continue;
        if (e.packed > MaxUnpacked || e.size > MaxUnpacked)
            return std::nullopt;
        const auto packed = ReadRange(romfs, bundle, e.offset, e.packed);
        if (!packed)
            return std::nullopt;
        return Unpack(*packed, e.size, e.comp);
    }
    return std::nullopt;
}

std::unordered_map<std::string, TileEntry> MapTiles(const Romfs& romfs,
                                                    std::span<const std::string> caches) {
    std::unordered_map<std::string, TileEntry> tiles;
    for (const auto& cache : caches) {
        const auto size = romfs.size ? romfs.size(cache) : std::nullopt;
        if (!size || *size < CacheFooter)
            continue;
        const auto foot = ReadRange(romfs, cache, *size - CacheFooter, CacheFooter);
        if (!foot || std::memcmp(foot->data() + 24, "HCXT", 4) != 0 || U32(foot->data() + 28) != 6)
            continue;
        const std::uint64_t count = U32(foot->data() + 12), names = U32(foot->data() + 16);
        if (count > MaxCacheEntries || names > MaxCacheNames ||
            count * CacheEntrySize + names + CacheFooter > *size)
            continue;
        const std::uint64_t entries_at = *size - CacheFooter - count * CacheEntrySize;
        const auto e = ReadRange(romfs, cache, entries_at, count * CacheEntrySize);
        const auto s = ReadRange(romfs, cache, entries_at - names, names);
        if (!e || !s)
            continue;
        for (std::uint64_t i = 0; i < count; ++i) {
            const std::uint8_t* p = e->data() + i * CacheEntrySize;
            const std::uint32_t name_at = U32(p + 4);
            if (name_at >= names)
                continue;
            const char* n = reinterpret_cast<const char*>(s->data() + name_at);
            const std::string name(n, strnlen(n, names - name_at));
            if (name.find("gui_new\\maps\\") == std::string::npos)
                continue;
            TileEntry t;
            t.cache = cache;
            t.offset = std::uint64_t{U32(p + 8)} * 4096;
            t.packed = U32(p + 12);
            t.size = U32(p + 16);
            t.width = U32(p + 24) & 0xFFFF;
            t.height = U32(p + 24) >> 16;
            tiles[name] = std::move(t);
        }
    }
    return tiles;
}

std::uint32_t BlockHeightFor(std::uint32_t rows) {
    const std::uint32_t gob_rows = (rows + 7) / 8;
    std::uint32_t bh = 1;
    while (bh < 16 && bh < gob_rows)
        bh *= 2;
    return bh;
}

std::size_t SwizzledSize(std::uint32_t blocks_w, std::uint32_t blocks_h, std::uint32_t gobs) {
    const std::size_t gobs_x = (std::size_t{blocks_w} * 16 + 63) / 64;
    const std::size_t block_rows = 8 * std::size_t{gobs};
    const std::size_t bands = (blocks_h + block_rows - 1) / block_rows;
    return gobs_x * 64 * bands * block_rows;
}

Bytes Deswizzle(std::span<const std::uint8_t> src, std::uint32_t blocks_w, std::uint32_t blocks_h,
                std::uint32_t gobs) {
    const std::size_t row_bytes = std::size_t{blocks_w} * 16, gobs_x = (row_bytes + 63) / 64;
    Bytes out(row_bytes * blocks_h);
    for (std::size_t y = 0; y < blocks_h; ++y) {
        const std::size_t band = y / (8 * gobs), gob_y = (y % (8 * gobs)) / 8, yy = y % 8;
        const std::size_t base = band * gobs_x * gobs * 512 + gob_y * 512;
        for (std::size_t xb = 0; xb < row_bytes; xb += 16) {
            const std::size_t x = xb % 64;
            const std::size_t o = base + (xb / 64) * gobs * 512 + (x / 32) * 256 + (yy / 2) * 64 +
                                  ((x % 32) / 16) * 32 + (yy % 2) * 16;
            if (o + 16 <= src.size())
                std::memcpy(out.data() + y * row_bytes + xb, src.data() + o, 16);
        }
    }
    return out;
}

std::optional<Bytes> ReadTileBlocks(const Romfs& romfs, const TileEntry& tile) {
    const std::uint32_t bw = (tile.width + 5) / 6, bh = (tile.height + 5) / 6;
    const std::uint32_t gobs = BlockHeightFor(bh);
    if (!bw || !bh || tile.size != SwizzledSize(bw, bh, gobs) || tile.packed > MaxUnpacked)
        return std::nullopt;
    const auto stored = ReadRange(romfs, tile.cache, tile.offset, tile.packed);
    if (!stored)
        return std::nullopt;
    std::optional<Bytes> swz;
    if (tile.packed == tile.size) {
        swz = std::move(*stored);
    } else {
        if (stored->size() < 10 || U32(stored->data() + 4) != tile.size)
            return std::nullopt;
        swz = Unpack(std::span{*stored}.subspan(10), tile.size, 8);
    }
    if (!swz)
        return std::nullopt;
    return Deswizzle(*swz, bw, bh, gobs);
}

} // namespace w3
