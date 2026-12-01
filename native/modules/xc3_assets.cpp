// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "xc3_assets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <span>

#include <bc_decoder.h>
#include <fmt/format.h>
#include <zstd.h>

#include "core/mods/modules/dsmod_module_sdk.h"

// stb_image for the streamed pictures (strm_*.wilay hold a JPEG).
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_MAX_DIMENSIONS 4096
#include "stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace xc3 {
namespace {
using namespace dsmod_sdk::int_types;
using dsmod_sdk::Le16;
using dsmod_sdk::Le32;
using dsmod_sdk::Le64;

constexpr const char* ArhPath = "romfs:/bf3.arh";
constexpr const char* ArdPath = "romfs:/bf3.ard";
constexpr u32 KeyXor = 0xF3F35353u;
constexpr u32 MaxEntry = 64u << 20;

// The region maps with a .mi file (base game). Each .mi lists that map's floors.
constexpr const char* Maps[]{"ma01a", "ma04a", "ma07a", "ma09a", "ma11a",
                             "ma14a", "ma15a", "ma17a", "ma21a", "ma22a"};

// The host copies a module image of at most 16 MiB.
constexpr u64 MaxImagePixels = (16u << 20) / 4;
constexpr u32 MaxImageSide = 4096;
constexpr u32 TilePx = 256;

bool ReadRomfs(const EdenDsmodHostApi& host, const char* path, u64 offset, void* out, size_t n) {
    return host.read_romfs && host.read_romfs(host.userdata, path, offset, out, n) == n;
}

/// Tegra X1 block-linear byte offset of (x bytes, y rows) in a surface `wgobs` GOBs wide.
size_t GobOffset(u32 x, u32 y, u32 block_h, u32 wgobs) {
    const u32 bh_rows = 8 * block_h;
    return size_t(y / bh_rows) * 512 * block_h * wgobs + size_t(x / 64) * 512 * block_h +
           size_t((y % bh_rows) / 8) * 512 + ((x % 64) / 32) * 256 + ((y % 8) / 2) * 64 +
           ((x % 32) / 16) * 32 + (y % 2) * 16 + (x % 16);
}

/// The block height (in GOBs) the Tegra X1 picks for a surface `rows` rows tall: the largest
/// power of two whose GOB rows do not exceed one and a half times the surface.
u32 BlockHeightMip0(u32 rows) {
    const u32 tall = rows + rows / 2;
    return tall >= 128 ? 16 : tall >= 64 ? 8 : tall >= 32 ? 4 : tall >= 16 ? 2 : 1;
}

/// Area-weighted downscale of `src` into `dw` x `dh`.
Image Downscale(const Image& src, u32 dw, u32 dh) {
    Image out{dw, dh, std::vector<u8>(size_t(dw) * dh * 4)};
    const double sx = double(src.w) / dw, sy = double(src.h) / dh;
    for (u32 y = 0; y < dh; ++y) {
        const u32 y0 = u32(y * sy), y1 = std::max(y0 + 1, std::min(src.h, u32((y + 1) * sy)));
        for (u32 x = 0; x < dw; ++x) {
            const u32 x0 = u32(x * sx), x1 = std::max(x0 + 1, std::min(src.w, u32((x + 1) * sx)));
            u32 acc[4]{}, n = 0;
            for (u32 yy = y0; yy < y1; ++yy)
                for (u32 xx = x0; xx < x1; ++xx, ++n) {
                    const u8* p = &src.rgba[(size_t(yy) * src.w + xx) * 4];
                    for (int c = 0; c < 4; ++c)
                        acc[c] += p[c];
                }
            u8* d = &out.rgba[(size_t(y) * dw + x) * 4];
            for (int c = 0; c < 4; ++c)
                d[c] = u8(acc[c] / n);
        }
    }
    return out;
}

struct SegHeader {
    u32 cols = 0, rows = 0, pad_x = 0, pad_z = 0;
};

std::optional<SegHeader> ReadSeg(const Archive& ar, const EdenDsmodHostApi& host,
                                 std::string_view floor, std::string_view level) {
    const auto b = ar.Read(host, fmt::format("/menu/minimap/{}{}_map.seg", floor, level));
    if (!b || b->size() < 0x14 || Le32(b->data()) != TilePx || Le32(b->data() + 4) != TilePx)
        return std::nullopt;
    SegHeader s{Le32(b->data() + 8), Le32(b->data() + 12), Le16(b->data() + 16),
                Le16(b->data() + 18)};
    if (!s.cols || !s.rows || s.cols > 128 || s.rows > 128)
        return std::nullopt;
    return s;
}

/// Tile levels: base 2 map px per world unit, then each halves the scale.
constexpr std::string_view Levels[]{"", "_s2", "_s3"};

struct Level {
    size_t index;
    SegHeader seg;
};

// mnu.bdat floor list: floor id (string), title (u16 row of the English titles).
constexpr u32 FloorListTable = 0xAA6D70CA, FloorListId = 0x2E5761D4, FloorListTitle = 0x5EBFB0FB;
// gb/game/menu.bdat floor titles: name (string).
constexpr u32 FloorTitleTable = 0x5DFDA895, FloorTitleName = 0xDBAF43F0;

/// Floor id -> English title, with the whole-region suffix ", Full" dropped.
std::vector<std::pair<std::string, std::string>> ReadFloorTitles(const Archive& ar,
                                                                 const EdenDsmodHostApi& host) {
    std::vector<std::pair<std::string, std::string>> out;
    const auto list = ar.Read(host, "/bdat/mnu.bdat");
    const auto text = ar.Read(host, "/bdat/gb/game/menu.bdat");
    const auto floors = list ? FindBdatTable(*list, FloorListTable) : std::nullopt;
    const auto titles = text ? FindBdatTable(*text, FloorTitleTable) : std::nullopt;
    if (!floors || !titles)
        return out;
    const auto id = floors->Column(FloorListId, 7), title = floors->Column(FloorListTitle, 2);
    const auto name = titles->Column(FloorTitleName, 7);
    if (!id || !title || !name)
        return out;
    for (u32 r = 0; r < floors->rows; ++r) {
        const u8* row = floors->Row(r);
        const u32 t = Le16(row + *title);
        if (t < titles->base || t - titles->base >= titles->rows)
            continue;
        std::string s(titles->String(Le32(titles->Row(t - titles->base) + *name)));
        if (s.ends_with(", Full"))
            s.resize(s.size() - 6);
        out.emplace_back(std::string(floors->String(Le32(row + *id))), std::move(s));
    }
    return out;
}

// The floor list's variants: tile set name (string) and its condition (a row id hash).
constexpr u32 FloorListVariant[]{0x7AFAE3E0, 0x1F4510F2, 0xF5261447, 0x411AE120};
constexpr u32 FloorListVariantCondition[]{0x978FD389, 0xF34ECD53, 0x6EE6BBBF, 0xF363CBB5};

/// Floor id -> its variants, for the floors that have any.
std::vector<std::pair<std::string, std::vector<FloorVariant>>> ReadFloorVariants(
    const Archive& ar, const EdenDsmodHostApi& host) {
    std::vector<std::pair<std::string, std::vector<FloorVariant>>> out;
    const auto list = ar.Read(host, "/bdat/mnu.bdat");
    const auto floors = list ? FindBdatTable(*list, FloorListTable) : std::nullopt;
    const auto id = floors ? floors->Column(FloorListId, 7) : std::nullopt;
    if (!id)
        return out;
    for (u32 r = 0; r < floors->rows; ++r) {
        const u8* row = floors->Row(r);
        std::vector<FloorVariant> variants;
        for (size_t i = 0; i < std::size(FloorListVariant); ++i) {
            const auto name = floors->Column(FloorListVariant[i], 7);
            const auto condition = floors->Column(FloorListVariantCondition[i], 9);
            if (!name || !condition)
                continue;
            std::string s(floors->String(Le32(row + *name)));
            if (!s.empty())
                variants.push_back({std::move(s), Le32(row + *condition)});
        }
        if (!variants.empty())
            out.emplace_back(std::string(floors->String(Le32(row + *id))), std::move(variants));
    }
    return out;
}

/// The tile (x, z) of a floor at a level. The game redraws only the tiles a variant changes:
/// the last variant in `variants` (bit i = the floor's variant i) that has the tile gives it,
/// two that both have it give their shared one, and the floor's own is the rest.
std::optional<std::vector<u8>> ReadTile(const Archive& ar, const EdenDsmodHostApi& host,
                                        std::string_view floor, const Floor* f,
                                        std::string_view level, u32 x, u32 z, u32 variants) {
    const auto read = [&](std::string_view set) {
        return ar.Read(host, fmt::format("/menu/image/{}{}_map_{:02}{:02}.wilay", set, level, x, z));
    };
    if (f && variants) {
        std::vector<const FloorVariant*> on;
        for (size_t i = 0; i < f->variants.size() && i < 32; ++i)
            if (variants >> i & 1)
                on.push_back(&f->variants[i]);
        const std::string prefix = f->name + "_";
        for (size_t i = 0; i < on.size(); ++i)
            for (size_t j = i + 1; j < on.size(); ++j)
                if (on[j]->name.starts_with(prefix))
                    if (auto w = read(on[i]->name + "_" + on[j]->name.substr(prefix.size())))
                        return w;
        for (size_t i = on.size(); i-- > 0;)
            if (auto w = read(on[i]->name))
                return w;
    }
    return read(floor);
}

/// The finest level whose full grid fits the image limit after at most a 2x reduction (the
/// coarsest one regardless). The floor's picture and its world box both use this level.
std::optional<Level> ChooseLevel(const Archive& ar, const EdenDsmodHostApi& host,
                                 std::string_view floor) {
    std::optional<Level> last;
    for (size_t li = 0; li < std::size(Levels); ++li) {
        const auto seg = ReadSeg(ar, host, floor, Levels[li]);
        if (!seg)
            continue;
        last = Level{li, *seg};
        if (u64(seg->cols) * seg->rows * TilePx * TilePx <= MaxImagePixels * 4)
            return last;
    }
    return last;
}
} // namespace

bool Archive::Open(const EdenDsmodHostApi& host) {
    if (!host.read_romfs)
        return false;
    const size_t size = host.read_romfs(host.userdata, ArhPath, 0, nullptr, 0);
    if (size < 0x30 || size > MaxEntry)
        return false;
    std::vector<u8> d(size);
    if (!ReadRomfs(host, ArhPath, 0, d.data(), size) || std::memcmp(d.data(), "arh1", 4) != 0)
        return false;
    const u32 nodes = Le32(&d[8]), st_off = Le32(&d[12]), st_len = Le32(&d[16]),
              pd_off = Le32(&d[20]), pd_len = Le32(&d[24]), ft_off = Le32(&d[28]),
              ft_cnt = Le32(&d[32]), key = Le32(&d[36]) ^ KeyXor;
    if (u64(st_off) + st_len > size || u64(pd_off) + pd_len > size || u64(nodes) * 8 > pd_len ||
        u64(ft_off) + u64(ft_cnt) * 24 > size)
        return false;
    const auto unmask = [&](u32 off, u32 len) {
        std::vector<u8> v(d.begin() + off, d.begin() + off + len);
        for (size_t i = 0; i + 4 <= v.size(); i += 4)
            for (int k = 0; k < 4; ++k)
                v[i + k] ^= u8(key >> (8 * k));
        return v;
    };
    strings_ = unmask(st_off, st_len);
    strings_.push_back(0);
    const auto pd = unmask(pd_off, pd_len);
    dict_.resize(nodes);
    for (u32 i = 0; i < nodes; ++i)
        dict_[i] = {s32(Le32(&pd[8 * i])), s32(Le32(&pd[8 * i + 4]))};
    files_.resize(ft_cnt);
    for (u32 i = 0; i < ft_cnt; ++i) {
        const u8* e = &d[ft_off + 24 * size_t(i)];
        files_[i] = {Le64(e), Le32(e + 8), Le32(e + 12)};
    }
    return !dict_.empty();
}

std::optional<u32> Archive::Lookup(std::string_view path) const {
    size_t i = 0;
    u32 node = 0;
    while (dict_[node].next >= 0) {
        if (i == path.size()) {
            if (s64(node) == dict_[node].prev)
                break;
            return std::nullopt;
        }
        const u32 next = u32(dict_[node].next) ^ u8(path[i]);
        if (next >= dict_.size() || dict_[next].prev != s32(node))
            return std::nullopt;
        node = next;
        ++i;
    }
    size_t so = size_t(-s64(dict_[node].next));
    if (so >= strings_.size())
        return std::nullopt;
    do {
        if (i >= path.size() || so + 1 >= strings_.size() || u8(path[i]) != strings_[so])
            return std::nullopt;
        ++so;
        ++i;
    } while (strings_[so] != 0);
    if (i != path.size() || so + 5 > strings_.size())
        return std::nullopt;
    const u32 id = Le32(&strings_[so + 1]);
    if (id >= files_.size())
        return std::nullopt;
    return id;
}

std::optional<std::vector<u8>> Archive::Read(const EdenDsmodHostApi& host,
                                             std::string_view path) const {
    if (dict_.empty())
        return std::nullopt;
    const auto id = Lookup(path);
    if (!id)
        return std::nullopt;
    const Entry& e = files_[*id];
    if (!e.uncompressed) {
        if (e.compressed > MaxEntry)
            return std::nullopt;
        std::vector<u8> out(e.compressed);
        if (!ReadRomfs(host, ArdPath, e.offset, out.data(), out.size()))
            return std::nullopt;
        return out;
    }
    u8 h[0x30];
    if (!ReadRomfs(host, ArdPath, e.offset, h, sizeof h) || std::memcmp(h, "xbc1", 4) != 0)
        return std::nullopt;
    const u32 type = Le32(h + 4), dsize = Le32(h + 8), csize = Le32(h + 12);
    if (type != 3 || dsize > MaxEntry || csize > MaxEntry)
        return std::nullopt; // the map assets are all zstd
    std::vector<u8> body(csize), out(dsize);
    if (!ReadRomfs(host, ArdPath, e.offset + sizeof h, body.data(), body.size()))
        return std::nullopt;
    const size_t got = ZSTD_decompress(out.data(), out.size(), body.data(), body.size());
    if (ZSTD_isError(got) || got != dsize)
        return std::nullopt;
    return out;
}

u32 WilayTextureCount(const std::vector<u8>& w) {
    // LAHD (layout) and LAGP (layout parts) share the texture table at +0x24.
    if (w.size() < 0x28 ||
        (std::memcmp(w.data(), "LAHD", 4) != 0 && std::memcmp(w.data(), "LAGP", 4) != 0))
        return 0;
    const u32 toff = Le32(&w[0x24]);
    if (!toff || u64(toff) + 8 > w.size())
        return 0;
    return Le32(&w[toff + 4]);
}

std::optional<Image> DecodeWilay(const std::vector<u8>& w, u32 index) {
    if (index >= WilayTextureCount(w))
        return std::nullopt;
    const u32 toff = Le32(&w[0x24]);
    const u32 list = Le32(&w[toff]);
    if (u64(toff) + list + (u64(index) + 1) * 12 > w.size())
        return std::nullopt;
    const u8* t = &w[toff + list + index * 12];
    const u64 moff = u64(toff) + Le32(t + 4), msize = Le32(t + 8);
    if (msize < 0x28 || moff + msize > w.size())
        return std::nullopt;
    const u8* m = &w[moff];
    const u8* f = m + msize - 0x28;
    if (std::memcmp(f + 0x24, "LBIM", 4) != 0)
        return std::nullopt;
    const u32 width = Le32(f + 8), height = Le32(f + 12), format = Le32(f + 24);
    if (!width || !height || width > 4096 || height > 4096)
        return std::nullopt;
    Image img{width, height, std::vector<u8>(size_t(width) * height * 4)};
    // BC1 66, BC2 67, BC3 68, BC4 73 (a coverage mask: white, alpha = red), BC7 77.
    const u32 block_bytes = format == 66 || format == 73 ? 8
                            : format == 67 || format == 68 || format == 77 ? 16
                                                                            : 0;
    if (block_bytes) {
        const u32 bw = (width + 3) / 4, bh = (height + 3) / 4, row = bw * block_bytes;
        u32 block_h = BlockHeightMip0(bh), wgobs = (row + 63) / 64;
        // A volume (the world map's drifting cloud): its first slice. Each block holds
        // block_depth slices, so a slice's GOBs are that many apart; the block height is the
        // one the data size fits.
        if (const u32 depth = Le32(f + 16); depth > 1) {
            const u32 deep = depth + depth / 2, gob_rows = (bh + 7) / 8;
            const u32 block_d = deep >= 16 ? 16 : deep >= 8 ? 8 : deep >= 4 ? 4 : deep >= 2 ? 2 : 1;
            block_h = 0;
            for (u32 h = 16; h && !block_h; h >>= 1)
                if (u64(512) * h * block_d * wgobs * ((gob_rows + h - 1) / h) *
                        ((depth + block_d - 1) / block_d) == Le32(f))
                    block_h = h;
            if (!block_h)
                return std::nullopt;
            wgobs *= block_d; // GobOffset strides by 512 * block_h per GOB column
        }
        std::vector<u8> linear(size_t(row) * bh);
        const u32 stride = wgobs / ((row + 63) / 64);
        for (u32 y = 0; y < bh; ++y)
            for (u32 x = 0; x < row; x += block_bytes) {
                const size_t o = stride == 1 ? GobOffset(x, y, block_h, wgobs)
                                             : GobOffset(x % 64, y, block_h, wgobs) +
                                                   size_t(x / 64) * 512 * block_h * stride;
                if (o + block_bytes > msize - 0x28)
                    return std::nullopt;
                std::memcpy(&linear[size_t(y) * row + x], m + o, block_bytes);
            }
        std::vector<u8> mask(format == 73 ? size_t(width) * height : 0);
        for (u32 y = 0; y < bh; ++y)
            for (u32 x = 0; x < bw; ++x) {
                const u8* src = &linear[(size_t(y) * bw + x) * block_bytes];
                u8* dst = &img.rgba[(size_t(y) * 4 * width + x * 4) * 4];
                switch (format) {
                case 66: bcn::DecodeBc1(src, dst, x * 4, y * 4, width, height); break;
                case 67: bcn::DecodeBc2(src, dst, x * 4, y * 4, width, height); break;
                case 68: bcn::DecodeBc3(src, dst, x * 4, y * 4, width, height); break;
                case 73:
                    bcn::DecodeBc4(src, &mask[size_t(y) * 4 * width + x * 4], x * 4, y * 4, width,
                                   height, false);
                    break;
                default: bcn::DecodeBc7(src, dst, x * 4, y * 4, width, height); break;
                }
            }
        for (size_t i = 0; i < mask.size(); ++i) {
            u8* d = &img.rgba[i * 4];
            d[0] = d[1] = d[2] = 255;
            d[3] = mask[i];
        }
        return img;
    }
    if (format == 37) { // R8G8B8A8
        const u32 row = width * 4, block_h = BlockHeightMip0(height), wgobs = (row + 63) / 64;
        for (u32 y = 0; y < height; ++y)
            for (u32 x = 0; x < row; x += 16) {
                const size_t o = GobOffset(x, y, block_h, wgobs);
                if (o + 16 > msize - 0x28)
                    return std::nullopt;
                std::memcpy(&img.rgba[size_t(y) * row + x], m + o, 16);
            }
        return img;
    }
    return std::nullopt;
}

std::optional<Image> DecodeWilayPicture(const std::vector<u8>& w) {
    // A LAHD's table at +0x44 lists its pictures: offset, size, width, height (file offsets).
    if (w.size() < 0x48 || std::memcmp(w.data(), "LAHD", 4) != 0)
        return std::nullopt;
    const u32 table = Le32(&w[0x44]);
    if (!table || u64(table) + 8 > w.size())
        return std::nullopt;
    const u32 list = Le32(&w[table]), count = Le32(&w[table + 4]);
    if (!count || u64(list) + 16 > w.size())
        return std::nullopt;
    const u32 at = Le32(&w[list]), size = Le32(&w[list + 4]);
    if (size < 4 || size > 0x4000000 || u64(at) + size > w.size() || w[at] != 0xFF ||
        w[at + 1] != 0xD8)
        return std::nullopt;
    int width = 0, height = 0, channels = 0;
    stbi_uc* px = stbi_load_from_memory(&w[at], int(size), &width, &height, &channels, 4);
    if (!px)
        return std::nullopt;
    Image img;
    if (width > 0 && height > 0) {
        img.w = u32(width);
        img.h = u32(height);
        img.rgba.assign(px, px + size_t(width) * size_t(height) * 4);
    }
    stbi_image_free(px);
    return img.w ? std::optional(std::move(img)) : std::nullopt;
}

std::optional<u32> BdatTable::Column(u32 hash, u8 type) const {
    static constexpr u8 Sizes[]{0, 1, 2, 4, 1, 2, 4, 4, 4, 4, 1, 4, 1, 2};
    u32 at = 0;
    for (u32 c = 0; c < cols; ++c) {
        const u8* col = &t[col_off + c * 3];
        if (col[0] >= std::size(Sizes))
            return std::nullopt;
        const u32 name = Le16(col + 1);
        if (name + 4 <= str_size && Le32(&t[str_off + name]) == hash)
            return col[0] == type ? std::optional(at) : std::nullopt;
        at += Sizes[col[0]];
    }
    return std::nullopt;
}

u32 BdatTable::U16(u32 r, u32 at) const {
    return Le16(Row(r) + at);
}

std::string_view BdatTable::String(u32 off) const {
    if (off >= str_size)
        return {};
    const char* s = reinterpret_cast<const char*>(&t[str_off + off]);
    return {s, strnlen(s, str_size - off)};
}

std::string_view BdatTable::Text(u32 id, u32 at) const {
    return id >= base && id - base < rows ? String(Le32(Row(id - base) + at)) : std::string_view{};
}

std::optional<BdatTable> FindBdatTable(const std::vector<u8>& f, u32 name_hash) {
    if (f.size() < 16 || std::memcmp(f.data(), "BDAT", 4) != 0)
        return std::nullopt;
    const u32 count = Le32(&f[8]);
    for (u32 i = 0; i < count && 16 + (i + 1) * 4ull <= f.size(); ++i) {
        const u32 off = Le32(&f[16 + i * 4]);
        if (u64(off) + 48 > f.size() || std::memcmp(&f[off], "BDAT", 4) != 0)
            continue;
        const u8* h = &f[off];
        BdatTable t{{}, Le32(h + 8), Le32(h + 12), Le32(h + 16), Le32(h + 24),
                    Le32(h + 32), Le32(h + 36), Le32(h + 40), Le32(h + 44)};
        t.t = std::span<const u8>(f).subspan(off);
        // Hashed names: the strings start with a 0 byte and the table's name hash.
        if (u64(t.str_off) + t.str_size > t.t.size() || t.str_size < 5 || t.t[t.str_off] != 0 ||
            Le32(&t.t[t.str_off + 1]) != name_hash ||
            u64(t.row_off) + u64(t.rows) * t.row_size > t.t.size() ||
            u64(t.col_off) + u64(t.cols) * 3 > t.t.size())
            continue;
        return t;
    }
    return std::nullopt;
}

Image Crop(const Image& src, u32 x, u32 y, u32 w, u32 h) {
    Image out{w, h, std::vector<u8>(size_t(w) * h * 4)};
    for (u32 r = 0; r < h && y + r < src.h; ++r)
        if (x < src.w)
            std::memcpy(&out.rgba[size_t(r) * w * 4], &src.rgba[(size_t(y + r) * src.w + x) * 4],
                        size_t(std::min(w, src.w - x)) * 4);
    return out;
}

namespace {
constexpr u32 FontTexW = 512, FontCellW = 37, FontCellH = 42, FontCols = FontTexW / FontCellW;
constexpr u32 FontBaseline = 32;
// The baked glow adds about 3 px to each side of every advance.
constexpr int FontTracking = -6;
constexpr u32 FontFirst = 0x20, FontLast = 0xFF;

struct FontHeader {
    u32 glyphs, count, tex, tex_size;
};

std::optional<FontHeader> ReadFontHeader(const u8* b, size_t size) {
    if (!b || size < 0x30 || std::memcmp(b, "LAFT", 4) != 0)
        return std::nullopt;
    const FontHeader h{Le32(b + 0x0C), Le32(b + 0x14), Le32(b + 0x24), Le32(b + 0x28)};
    const u32 rows = h.tex_size / FontTexW;
    if (!h.count || u64(h.glyphs) + u64(h.count) * 4 > size || u64(h.tex) + h.tex_size > size ||
        rows < FontCellH || u64(h.count) > u64(FontCols) * (rows / FontCellH))
        return std::nullopt;
    return h;
}

/// Glyph coverage, one byte per pixel: the body and its rim, not the glow around them.
std::vector<u8> FontCoverage(const u8* b, const FontHeader& h) {
    const u32 rows = h.tex_size / FontTexW, block_h = BlockHeightMip0(rows);
    std::vector<u8> out(size_t(FontTexW) * rows);
    for (u32 y = 0; y < rows; ++y)
        for (u32 x = 0; x < FontTexW; ++x) {
            const size_t o = GobOffset(x, y, block_h, FontTexW / 64);
            const int v = o < h.tex_size ? b[h.tex + o] : 0;
            out[size_t(y) * FontTexW + x] = u8(std::clamp((v - 64) * 4, 0, 255));
        }
    return out;
}
} // namespace

std::optional<FontMetrics> ParseFont(const u8* bytes, size_t size) {
    const auto h = ReadFontHeader(bytes, size);
    if (!h)
        return std::nullopt;
    FontMetrics out;
    out.first = FontFirst;
    out.glyphs.assign(FontLast - FontFirst + 1, EdenDsmodFontGlyph{});
    std::optional<u32> cap_cell;
    for (u32 i = 0; i < h->count; ++i) {
        const u8* g = bytes + h->glyphs + i * 4;
        const u32 cp = Le16(g);
        if (cp == 'H')
            cap_cell = i;
        if (cp < FontFirst || cp > FontLast)
            continue;
        EdenDsmodFontGlyph& m = out.glyphs[cp - FontFirst];
        m.x = u16((i % FontCols) * FontCellW);
        m.y = u16((i / FontCols) * FontCellH);
        m.w = FontCellW;
        m.h = FontCellH;
        m.bearing_x = s16(-int(g[2]));
        m.bearing_y = FontBaseline;
        m.advance = u16(std::max(0, int(g[3]) + FontTracking));
    }
    const u16 space = out.glyphs[' ' - FontFirst].advance;
    for (auto& g : out.glyphs)
        if (!g.w && !g.advance)
            g.advance = space;
    if (!cap_cell)
        return std::nullopt;
    // The cap height: from the top of 'H' to the baseline.
    const auto cov = FontCoverage(bytes, *h);
    const u32 cx = (*cap_cell % FontCols) * FontCellW, cy = (*cap_cell / FontCols) * FontCellH;
    for (u32 r = 0; r < FontBaseline && !out.line_height; ++r)
        for (u32 c = 0; c < FontCellW; ++c)
            if (cov[size_t(cy + r) * FontTexW + cx + c] >= 128) {
                out.line_height = FontBaseline - r;
                break;
            }
    if (!out.line_height)
        return std::nullopt;
    return out;
}

std::optional<Image> FontAtlas(const std::vector<u8>& wifnt) {
    const auto h = ReadFontHeader(wifnt.data(), wifnt.size());
    if (!h)
        return std::nullopt;
    const auto cov = FontCoverage(wifnt.data(), *h);
    Image img{FontTexW, u32(cov.size() / FontTexW), std::vector<u8>(cov.size() * 4, 255)};
    for (size_t i = 0; i < cov.size(); ++i)
        img.rgba[i * 4 + 3] = cov[i];
    return img;
}

std::optional<std::vector<u8>> Assets::ReadFile(const EdenDsmodHostApi& host,
                                                std::string_view path) {
    std::scoped_lock lock(mutex_);
    if (!Ready(host))
        return std::nullopt;
    return archive_.Read(host, path);
}

std::optional<Image> Assets::UiImage(const EdenDsmodHostApi& host, std::string_view name) {
    const auto w = ReadFile(host, fmt::format("/menu/image/{}.wilay", name));
    if (!w)
        return std::nullopt;
    auto img = DecodeWilay(*w);
    return img ? img : DecodeWilayPicture(*w);
}

std::optional<Image> AssembleSet(const std::vector<Image>& parts) {
    const auto paste = [](Image& dst, const Image& src, u32 x, u32 y) {
        for (u32 r = 0; r < src.h && y + r < dst.h; ++r)
            if (x < dst.w)
                std::memcpy(&dst.rgba[(size_t(y + r) * dst.w + x) * 4], &src.rgba[size_t(r) * src.w * 4],
                            size_t(std::min(src.w, dst.w - x)) * 4);
    };
    const auto blank = [](u32 w, u32 h) { return Image{w, h, std::vector<u8>(size_t(w) * h * 4)}; };
    const bool whole = std::all_of(parts.begin(), parts.end(), [](const Image& p) { return p.w && p.h; });
    if (whole && parts.size() == 9) {
        const Image &t = parts[0], &b = parts[1], &l = parts[2], &r = parts[3], &c = parts[4],
                    &tl = parts[5], &bl = parts[6], &tr = parts[7], &br = parts[8];
        if (t.w == c.w && b.w == c.w && l.h == c.h && r.h == c.h && tl.h == t.h && tr.h == t.h &&
            bl.h == b.h && br.h == b.h && tl.w == l.w && bl.w == l.w && tr.w == r.w && br.w == r.w) {
            Image out = blank(l.w + c.w + r.w, t.h + c.h + b.h);
            paste(out, tl, 0, 0);
            paste(out, t, l.w, 0);
            paste(out, tr, l.w + c.w, 0);
            paste(out, l, 0, t.h);
            paste(out, c, l.w, t.h);
            paste(out, r, l.w + c.w, t.h);
            paste(out, bl, 0, t.h + c.h);
            paste(out, b, l.w, t.h + c.h);
            paste(out, br, l.w + c.w, t.h + c.h);
            return out;
        }
    }
    if (whole && parts.size() == 3 && parts[0].h == parts[1].h && parts[0].h == parts[2].h) {
        Image out = blank(parts[0].w + parts[2].w + parts[1].w, parts[0].h);
        paste(out, parts[0], 0, 0);
        paste(out, parts[2], parts[0].w, 0);
        paste(out, parts[1], parts[0].w + parts[2].w, 0);
        return out;
    }
    const Image* best = nullptr;
    for (const Image& p : parts)
        if (p.w && p.h && (!best || u64(p.w) * p.h > u64(best->w) * best->h))
            best = &p;
    return best ? std::optional(*best) : std::nullopt;
}

std::optional<Image> Assets::UiSet(const EdenDsmodHostApi& host, std::string_view name) {
    const auto w = ReadFile(host, fmt::format("/menu/image/{}.wilay", name));
    if (!w)
        return std::nullopt;
    const u32 count = WilayTextureCount(*w);
    if (!count)
        return DecodeWilayPicture(*w);
    std::vector<Image> parts(count);
    for (u32 i = 0; i < count; ++i)
        if (auto img = DecodeWilay(*w, i))
            parts[i] = std::move(*img);
    return AssembleSet(parts);
}

bool Assets::Ready(const EdenDsmodHostApi& host) {
    if (!opened_ && !open_failed_) {
        opened_ = archive_.Open(host);
        open_failed_ = !opened_;
    }
    return opened_;
}

const std::vector<Floor>& Assets::Floors(const EdenDsmodHostApi& host) {
    std::scoped_lock lock(mutex_);
    if (floors_read_ || !Ready(host))
        return floors_;
    floors_read_ = true;
    const auto titles = ReadFloorTitles(archive_, host);
    const auto variants = ReadFloorVariants(archive_, host);
    const auto title_of = [&](std::string_view floor) {
        for (const auto& [id, title] : titles)
            if (id == floor)
                return title;
        return std::string();
    };
    for (const char* map : Maps) {
        const auto mi = archive_.Read(host, fmt::format("/menu/minimap/{}.mi", map));
        if (!mi || mi->size() < 8 || std::memcmp(mi->data(), "mi  ", 4) != 0)
            continue;
        struct Entry {
            std::string name;
            float box[6];
        };
        std::vector<Entry> entries;
        const u32 count = Le32(mi->data() + 4);
        for (u32 i = 0; i < count && 8 + (i + 1) * 0x48ull <= mi->size(); ++i) {
            const u8* e = mi->data() + 8 + i * 0x48;
            Entry& entry = entries.emplace_back();
            entry.name.assign(reinterpret_cast<const char*>(e),
                              strnlen(reinterpret_cast<const char*>(e), 16));
            std::memcpy(entry.box, e + 0x20, sizeof entry.box);
        }
        const size_t first = floors_.size();
        for (const Entry& e : entries) {
            const auto level = ChooseLevel(archive_, host, e.name);
            if (e.name.empty() || !level || !(e.box[3] > e.box[0]) || !(e.box[5] > e.box[2]))
                continue;
            // The grid starts at the world box minimum; the padding is all right and below.
            const float units = 0.5f * float(1u << level->index);
            const auto base = level->index ? ReadSeg(archive_, host, e.name, Levels[0])
                                           : std::optional(level->seg);
            floors_.push_back({e.name, map, title_of(e.name), e.box[0], e.box[2],
                               e.box[0] + level->seg.cols * TilePx * units,
                               e.box[2] + level->seg.rows * TilePx * units, u32(level->index),
                               base ? base->cols : 0, base ? base->rows : 0, e.box[3], e.box[5],
                               {}});
            for (const auto& [id, list] : variants)
                if (id == e.name)
                    floors_.back().variants = list;
        }
        for (const Entry& e : entries) {
            // The floor itself, or the longest floor name that prefixes a _coli box.
            std::optional<size_t> owner;
            for (size_t f = first; f < floors_.size(); ++f)
                if (e.name.starts_with(floors_[f].name) &&
                    (!owner || floors_[f].name.size() > floors_[*owner].name.size()))
                    owner = f;
            if (owner && e.box[3] >= e.box[0] && e.box[4] >= e.box[1] && e.box[5] >= e.box[2]) {
                Zone& z = zones_.emplace_back();
                z.floor = *owner;
                std::memcpy(z.box, e.box, sizeof z.box);
            }
        }
    }
    floors_ready_.store(true, std::memory_order_release);
    return floors_;
}

std::string_view Assets::FloorAt(std::string_view region, float x, float y, float z,
                                 std::string_view keep) const {
    if (!floors_ready_.load(std::memory_order_acquire))
        return {};
    std::string_view best;
    float best_volume = 0;
    for (const Zone& zone : zones_) {
        const Floor& f = floors_[zone.floor];
        const float* b = zone.box;
        if (f.region != region || x < b[0] || y < b[1] || z < b[2] || x > b[3] || y > b[4] ||
            z > b[5])
            continue;
        const float volume = (b[3] - b[0]) * (b[4] - b[1]) * (b[5] - b[2]);
        if (best.empty() || volume < best_volume) {
            best = f.name;
            best_volume = volume;
        }
    }
    if (!best.empty())
        return best;
    std::string_view first;
    for (const Floor& f : floors_)
        if (f.region == region) {
            if (f.name == keep)
                return f.name;
            if (first.empty())
                first = f.name;
        }
    return first;
}

std::string_view Assets::FloorTitle(std::string_view floor) const {
    if (!floors_ready_.load(std::memory_order_acquire))
        return {};
    for (const Floor& f : floors_)
        if (f.name == floor)
            return f.title;
    return {};
}

std::string Assets::AreasJson(const EdenDsmodHostApi& host,
                              const std::function<std::string(const Floor&)>& image,
                              const std::function<std::string(const Floor&)>& extra) {
    std::string json = "{";
    for (const auto& f : Floors(host)) {
        if (json.size() > 1)
            json += ',';
        json += fmt::format(R"("{}":{{"image":"{}","min":[{},{}],"max":[{},{}]{}}})", f.name,
                            image(f), f.min_x, -f.max_z, f.max_x, -f.min_z, extra(f));
    }
    return json + "}";
}

const Floor* Assets::FindFloor(std::string_view floor) const {
    if (!floors_ready_.load(std::memory_order_acquire))
        return nullptr;
    for (const Floor& f : floors_)
        if (f.name == floor)
            return &f;
    return nullptr;
}

std::optional<Image> Assets::DetailImage(const EdenDsmodHostApi& host, std::string_view floor,
                                         u32 cx, u32 cz, u32 variants) {
    const Floor* f = FindFloor(floor);
    if (!f || !f->base_cols)
        return std::nullopt;
    const u32 n = DetailTiles(*f), side = n * TilePx;
    std::scoped_lock lock(mutex_);
    if (!Ready(host))
        return std::nullopt;
    Image out{side, side, std::vector<u8>(size_t(side) * side * 4)};
    bool any = false;
    for (u32 tx = 0; tx < n; ++tx)
        for (u32 tz = 0; tz < n; ++tz) {
            const u32 x = cx * n + tx, z = cz * n + tz;
            if (x >= f->base_cols || z >= f->base_rows)
                continue;
            const auto w = ReadTile(archive_, host, floor, f, Levels[0], x, z, variants);
            const auto tile = w ? DecodeWilay(*w) : std::nullopt;
            if (!tile || tile->w != TilePx || tile->h != TilePx)
                continue;
            any = true;
            for (u32 r = 0; r < TilePx; ++r)
                std::memcpy(&out.rgba[((size_t(tz) * TilePx + r) * side + size_t(tx) * TilePx) * 4],
                            &tile->rgba[size_t(r) * TilePx * 4], TilePx * 4);
        }
    if (!any)
        return std::nullopt;
    return out;
}

std::optional<Image> Assets::FloorImage(const EdenDsmodHostApi& host, std::string_view floor,
                                        u32 variants) {
    const Floor* f = FindFloor(floor);
    std::scoped_lock lock(mutex_);
    if (!Ready(host))
        return std::nullopt;
    if (const auto level = ChooseLevel(archive_, host, floor)) {
        const SegHeader* seg = &level->seg;
        const std::string_view suffix = Levels[level->index];
        const u64 gw = u64(seg->cols) * TilePx, gh = u64(seg->rows) * TilePx;
        Image full{u32(gw), u32(gh), std::vector<u8>(gw * gh * 4)};
        bool any = false;
        for (u32 x = 0; x < seg->cols; ++x)
            for (u32 z = 0; z < seg->rows; ++z) {
                const auto w = ReadTile(archive_, host, floor, f, suffix, x, z, variants);
                if (!w)
                    continue;
                const auto tile = DecodeWilay(*w);
                if (!tile || tile->w != TilePx || tile->h != TilePx)
                    continue;
                any = true;
                for (u32 r = 0; r < TilePx; ++r)
                    std::memcpy(&full.rgba[((u64(z) * TilePx + r) * gw + u64(x) * TilePx) * 4],
                                &tile->rgba[size_t(r) * TilePx * 4], TilePx * 4);
            }
        if (!any)
            return std::nullopt;
        const double s = std::min({1.0, std::sqrt(double(MaxImagePixels) / double(gw * gh)),
                                   double(MaxImageSide) / gw, double(MaxImageSide) / gh});
        if (s >= 1.0)
            return full;
        return Downscale(full, std::max<u32>(1, u32(gw * s)), std::max<u32>(1, u32(gh * s)));
    }
    return std::nullopt;
}

} // namespace xc3
