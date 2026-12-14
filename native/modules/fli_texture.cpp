// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "fli_texture.h"

#include <algorithm>
#include <cstring>
#include <string_view>

#include <bc_decoder.h>

namespace FliTex {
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
    const Format* format{};
    u32 w{}, h{};
    std::vector<Mip> mips;
};

u32 MipBytes(const Format& f, u32 w, u32 h) {
    return (w + f.block - 1) / f.block * ((h + f.block - 1) / f.block) * f.bytes;
}

// One FTexture2DMipMap whose pixels are inline. The bulk data header of this game's cooked textures is not the stock
// 4.27 one, so instead of trusting it the payload is located by its known length: it must be followed by the mip's
// own SizeX, SizeY, SizeZ(=1). `next` is the offset after those three ints.
bool ScanInlineMip(std::span<const u8> pkg, std::size_t at, const Format& f, u32 w, u32 h, Mip& out, std::size_t& next) {
    const std::size_t len = MipBytes(f, w, h);
    for (std::size_t head = 0; head <= 64; head += 4) {
        const std::size_t data = at + head, dims = data + len;
        if (dims + 12 > pkg.size())
            break;
        u32 v[3];
        std::memcpy(v, pkg.data() + dims, 12);
        if (v[0] == w && v[1] == h && v[2] == 1) {
            out = {w, h, pkg.subspan(data, len)};
            next = dims + 12;
            return true;
        }
    }
    return false;
}

// Stock layout: bCooked, flags, count, size, offset [, inline payload], SizeX, SizeY, SizeZ.
bool StockMip(std::span<const u8> pkg, std::span<const u8> bulk, std::size_t at, const Format& f, Mip& out,
              std::size_t& next) {
    Reader q{pkg, at};
    q.I32();
    const u32 flags = static_cast<u32>(q.I32());
    const std::int64_t count = flags & Size64Bit ? q.I64() : q.I32();
    const std::int64_t size = flags & Size64Bit ? q.I64() : q.I32();
    const std::int64_t offset = q.I64();
    std::span<const u8> data;
    if (flags & Unused) {
    } else if (flags & InlinePayload) {
        if (const u8* d = q.Take(static_cast<std::size_t>(size)))
            data = {d, static_cast<std::size_t>(size)};
    } else if (offset >= 0 && size >= 0 && static_cast<u64>(offset) + size <= bulk.size()) {
        data = bulk.subspan(static_cast<std::size_t>(offset), static_cast<std::size_t>(size));
    }
    const u32 w = static_cast<u32>(q.I32()), h = static_cast<u32>(q.I32());
    q.I32();
    if (!q.ok || count != size || !w || !h || (!data.empty() && data.size() != MipBytes(f, w, h)))
        return false;
    out = {w, h, data};
    next = q.at;
    return true;
}

// FTexturePlatformData: SizeX, SizeY, PackedData, FString PixelFormat, FirstMipToSerialize, mips. It is found by its
// pixel format string (length prefix first), which also occurs in the name map but without the length.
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
        if (!p.format || !p.w || !p.h || static_cast<u64>(p.w) * p.h > MaxPixels)
            continue;
        if ((packed & 0x3FFFFFFF) != 1 || (packed & (1 << 30)))
            return std::nullopt; // cube / array textures, optional data
        const s32 first = r.I32();
        const s32 mips = r.I32();
        if (!r.ok || first != 0 || mips < 1 || mips > 16)
            continue;
        for (s32 m = 0; m < mips; ++m) {
            Mip mip{};
            std::size_t next{};
            if (!ScanInlineMip(pkg, r.at, *p.format, std::max<u32>(1, p.w >> m), std::max<u32>(1, p.h >> m), mip, next) &&
                !StockMip(pkg, bulk, r.at, *p.format, mip, next))
                break;
            r.at = next;
            p.mips.push_back(mip);
        }
        if (!p.mips.empty())
            return p;
    }
    return std::nullopt;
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

// Block by block through a tile, so the edges of sizes that are not multiples of 4 clip cleanly.
std::optional<Image> Decode(const Format& f, const Mip& m) {
    const u32 bw = (m.w + f.block - 1) / f.block, bh = (m.h + f.block - 1) / f.block;
    if (!m.w || !m.h || static_cast<u64>(bw) * bh * f.bytes != m.data.size())
        return std::nullopt;
    Image img{m.w, m.h, std::vector<u8>(static_cast<std::size_t>(m.w) * m.h * 4)};
    const u8* s = m.data.data();
    u8 tile[64];
    for (u32 by = 0; by < bh; ++by)
        for (u32 bx = 0; bx < bw; ++bx, s += f.bytes) {
            DecodeBlock(f, s, tile);
            const u32 n = std::min(f.block, m.w - bx * f.block);
            for (u32 ty = 0; ty < f.block && by * f.block + ty < m.h; ++ty)
                std::memcpy(&img.rgba[(static_cast<std::size_t>(by * f.block + ty) * m.w + bx * f.block) * 4],
                            &tile[ty * f.block * 4], std::size_t{n} * 4);
        }
    return img;
}

} // namespace

std::optional<TextureInfo> InspectTexture(std::span<const u8> package) {
    const auto p = Parse(package, {});
    if (!p)
        return std::nullopt;
    return TextureInfo{std::string{p->format->name}, p->w, p->h, static_cast<u32>(p->mips.size())};
}

void Downscale(Image& img, u32 max_side) {
    while (max_side && std::max(img.w, img.h) > max_side && img.w >= 2 && img.h >= 2) {
        const u32 nw = img.w / 2, nh = img.h / 2;
        std::vector<u8> out(static_cast<std::size_t>(nw) * nh * 4);
        for (u32 y = 0; y < nh; ++y)
            for (u32 x = 0; x < nw; ++x) {
                u32 sum[3]{}, alpha = 0;
                for (u32 k = 0; k < 4; ++k) {
                    const u8* s = &img.rgba[(static_cast<std::size_t>(y * 2 + k / 2) * img.w + x * 2 + k % 2) * 4];
                    for (int c = 0; c < 3; ++c)
                        sum[c] += s[c] * s[3];
                    alpha += s[3];
                }
                u8* d = &out[(static_cast<std::size_t>(y) * nw + x) * 4];
                for (int c = 0; c < 3; ++c)
                    d[c] = alpha ? static_cast<u8>((sum[c] + alpha / 2) / alpha) : 0;
                d[3] = static_cast<u8>((alpha + 2) / 4);
            }
        img = {nw, nh, std::move(out)};
    }
}

std::optional<Image> DecodeTexture(std::span<const u8> package, std::span<const u8> bulk, u32 max_side) {
    const auto p = Parse(package, bulk);
    if (!p)
        return std::nullopt;
    // a stored mip that already fits is used as is
    if (max_side)
        for (std::size_t i = 1; i < p->mips.size(); ++i)
            if (!p->mips[i].data.empty() && std::max(p->mips[i].w, p->mips[i].h) <= max_side &&
                std::max(p->mips[i - 1].w, p->mips[i - 1].h) > max_side)
                return Decode(*p->format, p->mips[i]);
    if (p->mips[0].data.empty())
        return std::nullopt;
    auto img = Decode(*p->format, p->mips[0]);
    if (img)
        Downscale(*img, max_side);
    return img;
}

} // namespace FliTex
