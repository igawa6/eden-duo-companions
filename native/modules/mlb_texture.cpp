// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_texture.h"

#include <cstring>
#include <string_view>

#include <bc_decoder.h>

namespace MlbUe {
namespace {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using s32 = std::int32_t;
using u64 = std::uint64_t;

constexpr u32 InlinePayload = 0x40, Unused = 0x20, Size64Bit = 0x2000;
constexpr u64 MaxPixels = 4096 * 4096;

struct Format {
    std::string_view name;
    u32 block, bytes; // block edge in pixels, bytes per block (or per pixel)
};
constexpr Format Formats[]{{"PF_DXT1", 4, 8},  {"PF_DXT3", 4, 16}, {"PF_DXT5", 4, 16},     {"PF_BC4", 4, 8},
                           {"PF_BC5", 4, 16},  {"PF_BC7", 4, 16},  {"PF_B8G8R8A8", 1, 4}, {"PF_R8G8B8A8", 1, 4},
                           {"PF_G8", 1, 1}};

struct Reader {
    std::span<const u8> d;
    std::size_t at;
    bool ok{true};
    const u8* Take(std::size_t n) {
        if (!ok || n > d.size() - at)
            return ok = false, nullptr;
        const u8* p = d.data() + at;
        at += n;
        return p;
    }
    s32 I32() {
        s32 v{};
        if (const u8* p = Take(4))
            std::memcpy(&v, p, 4);
        return v;
    }
    std::int64_t I64() {
        std::int64_t v{};
        if (const u8* p = Take(8))
            std::memcpy(&v, p, 8);
        return v;
    }
};

struct Mip {
    u32 w, h;
    std::span<const u8> data;
};

struct Parsed {
    const Format* format;
    u32 w, h;
    std::vector<Mip> mips;
};

// FTexturePlatformData: SizeX, SizeY, PackedData, FString PixelFormat, FirstMipToSerialize, mips. It is found by its
// pixel format string, which only occurs there.
std::optional<Parsed> Parse(std::span<const u8> pkg, std::span<const u8> bulk) {
    for (std::size_t at = 12; at + 8 < pkg.size(); ++at) {
        if (std::memcmp(pkg.data() + at + 4, "PF_", 3) != 0)
            continue;
        Reader r{pkg, at - 12};
        Parsed p{};
        p.w = static_cast<u32>(r.I32());
        p.h = static_cast<u32>(r.I32());
        const s32 packed = r.I32(), len = r.I32();
        if (len < 4 || len > 32)
            continue;
        const u8* name = r.Take(static_cast<std::size_t>(len));
        if (!name || name[len - 1] != 0)
            continue;
        const std::string_view fmt{reinterpret_cast<const char*>(name), static_cast<std::size_t>(len - 1)};
        for (const Format& f : Formats)
            if (f.name == fmt)
                p.format = &f;
        if (!p.format)
            continue;
        if (!p.w || !p.h || static_cast<u64>(p.w) * p.h > MaxPixels || (packed & 0x3FFFFFFF) != 1)
            return std::nullopt; // cube or array textures
        if (packed & (1 << 30))
            return std::nullopt; // optional data (not used by this game's UI)
        r.I32(); // first mip to serialize
        const s32 mips = r.I32();
        for (s32 m = 0; r.ok && m >= 0 && m < mips && m < 16; ++m) {
            r.I32(); // cooked
            const u32 flags = static_cast<u32>(r.I32());
            const std::int64_t count = flags & Size64Bit ? r.I64() : r.I32();
            const std::int64_t size = flags & Size64Bit ? r.I64() : r.I32();
            const std::int64_t offset = r.I64();
            std::span<const u8> data;
            if (flags & Unused) {
            } else if (flags & InlinePayload) {
                if (const u8* d = r.Take(static_cast<std::size_t>(size)))
                    data = {d, static_cast<std::size_t>(size)};
            } else if (offset >= 0 && size >= 0 && static_cast<u64>(offset) + size <= bulk.size()) {
                data = bulk.subspan(static_cast<std::size_t>(offset), static_cast<std::size_t>(size));
            }
            const u32 w = static_cast<u32>(r.I32()), h = static_cast<u32>(r.I32());
            r.I32(); // depth
            if (count != size)
                data = {};
            p.mips.push_back({w, h, data});
        }
        if (!r.ok)
            return std::nullopt;
        return p;
    }
    return std::nullopt;
}

std::optional<Image> Decode(const Format& f, const Mip& m) {
    const u32 bw = (m.w + f.block - 1) / f.block, bh = (m.h + f.block - 1) / f.block;
    if (!m.w || !m.h || static_cast<u64>(bw) * bh * f.bytes != m.data.size())
        return std::nullopt;
    Image img{m.w, m.h, std::vector<u8>(static_cast<std::size_t>(m.w) * m.h * 4)};
    const u8* s = m.data.data();
    if (f.block == 1) {
        for (std::size_t i = 0; i < static_cast<std::size_t>(m.w) * m.h; ++i, s += f.bytes) {
            u8* d = &img.rgba[i * 4];
            if (f.name == "PF_G8")
                d[0] = d[1] = d[2] = s[0], d[3] = 255;
            else if (f.name == "PF_B8G8R8A8")
                d[0] = s[2], d[1] = s[1], d[2] = s[0], d[3] = s[3];
            else
                std::memcpy(d, s, 4);
        }
        return img;
    }
    // BC4/BC5 decode to one or two channels: widen them to RGBA afterwards
    const u32 channels = f.name == "PF_BC4" ? 1 : f.name == "PF_BC5" ? 2 : 4;
    std::vector<u8> plane(channels == 4 ? 0 : static_cast<std::size_t>(m.w) * m.h * channels);
    for (u32 y = 0; y < bh; ++y)
        for (u32 x = 0; x < bw; ++x, s += f.bytes) {
            u8* d = channels == 4 ? &img.rgba[(static_cast<std::size_t>(y) * 4 * m.w + x * 4) * 4]
                                  : &plane[(static_cast<std::size_t>(y) * 4 * m.w + x * 4) * channels];
            if (f.name == "PF_DXT1")
                bcn::DecodeBc1(s, d, x * 4, y * 4, m.w, m.h);
            else if (f.name == "PF_DXT3")
                bcn::DecodeBc2(s, d, x * 4, y * 4, m.w, m.h);
            else if (f.name == "PF_DXT5")
                bcn::DecodeBc3(s, d, x * 4, y * 4, m.w, m.h);
            else if (f.name == "PF_BC4")
                bcn::DecodeBc4(s, d, x * 4, y * 4, m.w, m.h, false);
            else if (f.name == "PF_BC5")
                bcn::DecodeBc5(s, d, x * 4, y * 4, m.w, m.h, false);
            else
                bcn::DecodeBc7(s, d, x * 4, y * 4, m.w, m.h);
        }
    if (channels != 4)
        for (std::size_t i = 0; i < static_cast<std::size_t>(m.w) * m.h; ++i) {
            u8* d = &img.rgba[i * 4];
            d[0] = plane[i * channels];
            d[1] = channels == 2 ? plane[i * 2 + 1] : d[0];
            d[2] = channels == 2 ? 0 : d[0];
            d[3] = 255;
        }
    return img;
}

// One block (or pixel) decoded to RGBA into a 4x4 (or 1x1) tile.
void DecodeBlock(const Format& f, const u8* s, u8* tile) {
    if (f.block == 1) {
        if (f.name == "PF_G8")
            tile[0] = tile[1] = tile[2] = s[0], tile[3] = 255;
        else if (f.name == "PF_B8G8R8A8")
            tile[0] = s[2], tile[1] = s[1], tile[2] = s[0], tile[3] = s[3];
        else
            std::memcpy(tile, s, 4);
        return;
    }
    if (f.name == "PF_BC4" || f.name == "PF_BC5") {
        u8 plane[32]{};
        const u32 channels = f.name == "PF_BC4" ? 1 : 2;
        if (channels == 1)
            bcn::DecodeBc4(s, plane, 0, 0, 4, 4, false);
        else
            bcn::DecodeBc5(s, plane, 0, 0, 4, 4, false);
        for (int i = 0; i < 16; ++i) {
            u8* d = tile + i * 4;
            d[0] = plane[i * channels];
            d[1] = channels == 2 ? plane[i * 2 + 1] : d[0];
            d[2] = channels == 2 ? 0 : d[0];
            d[3] = 255;
        }
        return;
    }
    if (f.name == "PF_DXT1")
        bcn::DecodeBc1(s, tile, 0, 0, 4, 4);
    else if (f.name == "PF_DXT3")
        bcn::DecodeBc2(s, tile, 0, 0, 4, 4);
    else if (f.name == "PF_DXT5")
        bcn::DecodeBc3(s, tile, 0, 0, 4, 4);
    else
        bcn::DecodeBc7(s, tile, 0, 0, 4, 4);
}

} // namespace

std::optional<TextureInfo> InspectTexture(std::span<const u8> package) {
    const auto p = Parse(package, {});
    if (!p)
        return std::nullopt;
    return TextureInfo{std::string{p->format->name}, p->w, p->h, static_cast<u32>(p->mips.size())};
}

std::optional<Image> DecodeTexture(std::span<const u8> package, std::span<const u8> bulk, u32 max_w) {
    const auto p = Parse(package, bulk);
    if (!p)
        return std::nullopt;
    for (const Mip& m : p->mips)
        if (!m.data.empty() && (!max_w || m.w <= max_w))
            return Decode(*p->format, m);
    return std::nullopt;
}

std::optional<Image> DecodeTextureRegion(std::span<const u8> package, std::span<const u8> bulk, u32 x, u32 y, u32 w, u32 h) {
    const auto p = Parse(package, bulk);
    if (!p || p->mips.empty() || p->mips[0].data.empty() || !w || !h)
        return std::nullopt;
    const Format& f = *p->format;
    const Mip& m = p->mips[0];
    const u32 bw = (m.w + f.block - 1) / f.block, bh = (m.h + f.block - 1) / f.block;
    if (static_cast<u64>(bw) * bh * f.bytes != m.data.size() || x + w > m.w || y + h > m.h)
        return std::nullopt;
    Image img{w, h, std::vector<u8>(static_cast<std::size_t>(w) * h * 4)};
    u8 tile[64];
    for (u32 by = y / f.block; by <= (y + h - 1) / f.block; ++by)
        for (u32 bx = x / f.block; bx <= (x + w - 1) / f.block; ++bx) {
            DecodeBlock(f, m.data.data() + (static_cast<std::size_t>(by) * bw + bx) * f.bytes, tile);
            for (u32 ty = 0; ty < f.block; ++ty)
                for (u32 tx = 0; tx < f.block; ++tx) {
                    const u32 px = bx * f.block + tx, py = by * f.block + ty;
                    if (px >= x && py >= y && px < x + w && py < y + h)
                        std::memcpy(&img.rgba[(static_cast<std::size_t>(py - y) * w + (px - x)) * 4], &tile[(ty * f.block + tx) * 4], 4);
                }
        }
    return img;
}

} // namespace MlbUe
