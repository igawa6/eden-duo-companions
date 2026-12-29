// SPDX-License-Identifier: GPL-3.0-or-later
// Cooked texture reader, see mcd_tex.h. Python reference: art-probe/tex.py.
#include "mcd_tex.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace McdArt {
namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

u32 Le32(const u8* p) { return u32(p[0]) | u32(p[1]) << 8 | u32(p[2]) << 16 | u32(p[3]) << 24; }

bool Fail(std::string* why, const char* text) {
    if (why)
        *why = text;
    return false;
}

u32 Pow2Ceil(u32 v) {
    u32 p = 1;
    while (p < v)
        p <<= 1;
    return p;
}

// The block height (GOBs) the game's textures are stored with. 4-byte pixels (BGRA8): a block of 1, 2, 4, 8 or 16 GOBs picked from the row count with the 1.5 factor of the Tegra layout
// (rows + rows / 2 >= 16, 32, 64, 128 give 2, 4, 8, 16). the earlier rule, the next power of two of the GOB count, gave 16 for 65 to 88 rows and 8 for 33 to 40 rows, so every such texture
// came out torn (dungeon_door.uexp, 70 x 84: the door's arch in pieces; T_Buff_Wither_Icon, 40 x 40). Checked on the pictures: 70 x 84, 40 x 40 and 55 x 66 read right with 8, 4 and 8 and are
// torn with the old 16, 8 and 16. Block-compressed formats keep the earlier rule (their sizes decode right with it; not re-measured).
u32 BlockHeightFor(u32 rows, u32 bytes_per_block, u32 cap_bh) {
    u32 bh;
    if (bytes_per_block == 4) {
        const u64 r = u64(rows) + rows / 2;
        bh = r >= 128 ? 16 : r >= 64 ? 8 : r >= 32 ? 4 : r >= 16 ? 2 : 1;
    } else {
        bh = Pow2Ceil((rows + 7) / 8);
    }
    return std::min(cap_bh, bh);
}

u32 BytesPerBlock(PixelFormat f) {
    switch (f) {
    case PixelFormat::BGRA8: return 4;
    case PixelFormat::DXT1: return 8;
    case PixelFormat::DXT5: return 16;
    case PixelFormat::ASTC6x6: return 16;
    default: return 0;
    }
}
u32 BlockSide(PixelFormat f) {
    switch (f) {
    case PixelFormat::BGRA8: return 1;
    case PixelFormat::ASTC6x6: return 6;
    default: return 4;
    }
}

} // namespace

bool ParseCooked(const u8* d, std::size_t n, CookedTexture& out, std::string* why) {
    out = {};
    if (!d || n < 64)
        return Fail(why, "too small");
    // The platform data starts after the tagged properties: find the pixel format string "PF_xxx" preceded by its i32 length and
    // by sizeX, sizeY, packed (i32 each) and an i64 skip offset (probe: parse_tex).
    const std::size_t scan = std::min<std::size_t>(n, TexLimits::kHeaderScan);
    std::size_t o = 0; // offset of the format string length
    bool found = false;
    for (std::size_t i = 24; i + 8 < scan && !found; ++i) {
        if (d[i] != 'P' || d[i + 1] != 'F' || d[i + 2] != '_')
            continue;
        o = i - 4;
        const u32 len = Le32(d + o);
        if (len < 5 || len > 40 || i + len > n || d[i + len - 1] != 0)
            continue;
        bool printable = true;
        for (u32 k = 0; k + 1 < len; ++k)
            printable = printable && d[i + k] >= 0x20 && d[i + k] < 0x7f;
        if (!printable)
            continue;
        const u32 sx = Le32(d + o - 12), sy = Le32(d + o - 8);
        if (sx == 0 || sy == 0 || sx > 16384 || sy > 16384)
            continue;
        found = true;
    }
    if (!found)
        return Fail(why, "no pixel format");
    const u32 len = Le32(d + o);
    out.w = Le32(d + o - 12);
    out.h = Le32(d + o - 8);
    out.format_name.assign(reinterpret_cast<const char*>(d + o + 4), len - 1);
    if (out.format_name == "PF_B8G8R8A8")
        out.format = PixelFormat::BGRA8;
    else if (out.format_name == "PF_DXT1")
        out.format = PixelFormat::DXT1;
    else if (out.format_name == "PF_DXT5")
        out.format = PixelFormat::DXT5;
    else if (out.format_name == "PF_ASTC_6x6")
        out.format = PixelFormat::ASTC6x6;
    std::size_t p = o + 4 + len;
    if (p + 8 > n)
        return Fail(why, "truncated after the format");
    const std::int32_t first = static_cast<std::int32_t>(Le32(d + p));
    const std::int32_t nm = static_cast<std::int32_t>(Le32(d + p + 4));
    p += 8;
    if (first < 0 || nm < 1 || static_cast<u32>(nm) > TexLimits::kMaxMips)
        return Fail(why, "bad mip count");
    for (std::int32_t k = 0; k < nm; ++k) {
        // bCooked i32, bulk flags i32, element count i32, size on disk i32, offset i64 = 24 bytes
        if (n - std::min(p, n) < 24)
            return Fail(why, "truncated mip header");
        const u32 flags = Le32(d + p + 4);
        const u32 cnt = Le32(d + p + 8);
        p += 24;
        Mip m;
        const bool inline_data = (flags & 0x40u) != 0 || (!(flags & 0x1u) && !(flags & 0x100u));
        if (inline_data) {
            if (cnt > n - p)
                return Fail(why, "mip bytes past the end");
            m.offset = p;
            m.size = cnt;
            m.inline_data = true;
            p += cnt;
        }
        if (n - std::min(p, n) < 12)
            return Fail(why, "truncated mip size");
        m.w = Le32(d + p);
        m.h = Le32(d + p + 4);
        p += 12; // x, y, z
        if (m.w == 0 || m.h == 0 || m.w > TexLimits::kMaxSide || m.h > TexLimits::kMaxSide)
            return Fail(why, "mip dimensions out of range");
        out.mips.push_back(m);
    }
    return true;
}

bool Deswizzle(const u8* src, std::size_t size, u32 wb, u32 hb, u32 bpb, u32 cap_bh, std::vector<u8>& out) {
    out.clear();
    if (!src || wb == 0 || hb == 0 || bpb == 0 || cap_bh == 0 || wb > 65536 || hb > 65536)
        return false;
    const u32 bh = BlockHeightFor(hb, bpb, cap_bh);
    const u64 gh = (u64(hb) + 8ull * bh - 1) / (8ull * bh) * bh * 8; // padded rows
    const u64 row_bytes = u64(wb) * bpb;
    if (gh * 64 == 0 || size % (gh * 64) != 0)
        return false;
    const u64 wg = size / (gh * 64); // gob columns
    if (wg == 0 || wg * 64 < row_bytes)
        return false;
    if (row_bytes * hb > (64ull << 20))
        return false;
    out.resize(static_cast<std::size_t>(row_bytes * hb));
    for (u32 y = 0; y < hb; ++y) {
        const u64 gob_row = (y / (8ull * bh)) * bh * 512 * wg + ((y % (8ull * bh)) / 8) * 512;
        const u64 in_y = ((y % 8) / 2) * 64 + (y % 2) * 16;
        u8* dst = out.data() + static_cast<std::size_t>(y * row_bytes);
        for (u64 x = 0; x < row_bytes; ++x) {
            const u64 a = gob_row + (x / 64) * bh * 512 + ((x % 64) / 32) * 256 + in_y + ((x % 32) / 16) * 32 + (x % 16);
            dst[x] = src[a]; // a < size: gob_row + col <= (gh/8 * wg) * 512 = size
        }
    }
    return true;
}

bool DecodeBgra8(const u8* lin, std::size_t size, u32 w, u32 h, Image& out) {
    out = {};
    if (!lin || w == 0 || h == 0 || u64(w) * h > TexLimits::kMaxPixels || size < std::size_t(w) * h * 4)
        return false;
    out.w = w;
    out.h = h;
    out.rgba.resize(std::size_t(w) * h * 4);
    for (std::size_t i = 0; i < std::size_t(w) * h; ++i) {
        out.rgba[i * 4 + 0] = lin[i * 4 + 2];
        out.rgba[i * 4 + 1] = lin[i * 4 + 1];
        out.rgba[i * 4 + 2] = lin[i * 4 + 0];
        out.rgba[i * 4 + 3] = lin[i * 4 + 3];
    }
    return true;
}

namespace {
void Rgb565(u32 v, int rgb[3]) {
    rgb[0] = static_cast<int>((v >> 11 & 31) * 255 / 31);
    rgb[1] = static_cast<int>((v >> 5 & 63) * 255 / 63);
    rgb[2] = static_cast<int>((v & 31) * 255 / 31);
}

// One 8-byte colour block into 16 RGBA pixels (4x4, row major). `dxt1`: 3-colour mode with a transparent index when c0 <= c1.
void ColourBlock(const u8* b, bool dxt1, u8 px[16][4]) {
    const u32 c0 = u32(b[0]) | u32(b[1]) << 8, c1 = u32(b[2]) | u32(b[3]) << 8;
    int p[4][3];
    Rgb565(c0, p[0]);
    Rgb565(c1, p[1]);
    const bool four = !dxt1 || c0 > c1;
    for (int k = 0; k < 3; ++k) {
        if (four) {
            p[2][k] = (2 * p[0][k] + p[1][k]) / 3;
            p[3][k] = (p[0][k] + 2 * p[1][k]) / 3;
        } else {
            p[2][k] = (p[0][k] + p[1][k]) / 2;
            p[3][k] = 0;
        }
    }
    const u32 bits = Le32(b + 4);
    for (int i = 0; i < 16; ++i) {
        const u32 ci = bits >> (2 * i) & 3;
        for (int k = 0; k < 3; ++k)
            px[i][k] = static_cast<u8>(p[ci][k]);
        px[i][3] = (!four && ci == 3) ? 0 : 255;
    }
}
} // namespace

bool DecodeDxt1(const u8* lin, std::size_t size, u32 w, u32 h, Image& out) {
    out = {};
    if (!lin || w == 0 || h == 0 || u64(w) * h > TexLimits::kMaxPixels)
        return false;
    const u32 bx = (w + 3) / 4, by = (h + 3) / 4;
    if (size < std::size_t(bx) * by * 8)
        return false;
    out.w = w;
    out.h = h;
    out.rgba.assign(std::size_t(w) * h * 4, 0);
    for (u32 y = 0; y < by; ++y)
        for (u32 x = 0; x < bx; ++x) {
            u8 px[16][4];
            ColourBlock(lin + (std::size_t(y) * bx + x) * 8, true, px);
            for (u32 i = 0; i < 16; ++i) {
                const u32 X = x * 4 + i % 4, Y = y * 4 + i / 4;
                if (X < w && Y < h)
                    std::memcpy(&out.rgba[(std::size_t(Y) * w + X) * 4], px[i], 4);
            }
        }
    return true;
}

bool DecodeDxt5(const u8* lin, std::size_t size, u32 w, u32 h, Image& out) {
    out = {};
    if (!lin || w == 0 || h == 0 || u64(w) * h > TexLimits::kMaxPixels)
        return false;
    const u32 bx = (w + 3) / 4, by = (h + 3) / 4;
    if (size < std::size_t(bx) * by * 16)
        return false;
    out.w = w;
    out.h = h;
    out.rgba.assign(std::size_t(w) * h * 4, 0);
    for (u32 y = 0; y < by; ++y)
        for (u32 x = 0; x < bx; ++x) {
            const u8* b = lin + (std::size_t(y) * bx + x) * 16;
            int a[8];
            a[0] = b[0];
            a[1] = b[1];
            if (a[0] > a[1]) {
                for (int k = 1; k < 7; ++k)
                    a[k + 1] = ((7 - k) * a[0] + k * a[1]) / 7;
            } else {
                for (int k = 1; k < 5; ++k)
                    a[k + 1] = ((5 - k) * a[0] + k * a[1]) / 5;
                a[6] = 0;
                a[7] = 255;
            }
            u64 abits = 0;
            for (int k = 0; k < 6; ++k)
                abits |= u64(b[2 + k]) << (8 * k);
            u8 px[16][4];
            ColourBlock(b + 8, false, px);
            for (u32 i = 0; i < 16; ++i) {
                px[i][3] = static_cast<u8>(a[abits >> (3 * i) & 7]);
                const u32 X = x * 4 + i % 4, Y = y * 4 + i / 4;
                if (X < w && Y < h)
                    std::memcpy(&out.rgba[(std::size_t(Y) * w + X) * 4], px[i], 4);
            }
        }
    return true;
}

bool DecodeMip(const u8* file, std::size_t file_size, const CookedTexture& tex, std::size_t mip, Image& out, std::string* why) {
    out = {};
    if (mip >= tex.mips.size())
        return Fail(why, "no such mip");
    const Mip& m = tex.mips[mip];
    if (!m.inline_data || m.offset > file_size || m.size > file_size - m.offset)
        return Fail(why, "mip bytes not in the file");
    if (u64(m.w) * m.h > TexLimits::kMaxPixels)
        return Fail(why, "mip too large");
    const u32 bpb = BytesPerBlock(tex.format), side = BlockSide(tex.format);
    if (bpb == 0)
        return Fail(why, "unknown format");
    if (tex.format == PixelFormat::ASTC6x6)
        return Fail(why, "ASTC is not supported");
    const u32 wb = (m.w + side - 1) / side, hb = (m.h + side - 1) / side;
    const u32 cap = tex.format == PixelFormat::BGRA8 ? 16 : 8;
    std::vector<u8> lin;
    if (!Deswizzle(file + m.offset, m.size, wb, hb, bpb, cap, lin))
        return Fail(why, "layout does not match the byte count");
    bool ok = false;
    switch (tex.format) {
    case PixelFormat::BGRA8: ok = DecodeBgra8(lin.data(), lin.size(), m.w, m.h, out); break;
    case PixelFormat::DXT1: ok = DecodeDxt1(lin.data(), lin.size(), m.w, m.h, out); break;
    case PixelFormat::DXT5: ok = DecodeDxt5(lin.data(), lin.size(), m.w, m.h, out); break;
    default: break;
    }
    return ok || Fail(why, "decode failed");
}

bool BoxResample(const Image& src, u32 w, u32 h, Image& out) {
    out = {};
    if (!src.Valid() || w == 0 || h == 0 || w > TexLimits::kMaxSide || h > TexLimits::kMaxSide)
        return false;
    if (std::uint64_t(w) * h > TexLimits::kMaxPixels)
        return false; // the output is bounded like every decoded mip
    // The columns pass keeps w x src.h floats. When that is more than a decoded mip may be (a large upscale of a tall source), the rows
    // pass runs first into a (src.w x h) image, whose own columns pass is then bounded by w x h.
    if (std::uint64_t(w) * src.h > TexLimits::kMaxPixels && h != src.h) {
        Image mid;
        if (!BoxResample(src, src.w, h, mid))
            return false;
        return BoxResample(mid, w, h, out);
    }
    out.w = w;
    out.h = h;
    out.rgba.resize(std::size_t(w) * h * 4);
    // Separable area average in premultiplied alpha: columns first into floats, then rows. Every output pixel is the exact coverage
    // weighted mean of the source texels under it, so a downscale by any ratio keeps edges soft instead of dropping texels.
    std::vector<float> tmp(std::size_t(w) * src.h * 4);
    const double sx = double(src.w) / w, sy = double(src.h) / h;
    for (u32 y = 0; y < src.h; ++y)
        for (u32 x = 0; x < w; ++x) {
            const double x0 = x * sx, x1 = (x + 1) * sx;
            double acc[4] = {0, 0, 0, 0}, wt = 0;
            for (u32 i = static_cast<u32>(x0); i < src.w && i < x1; ++i) {
                const double cover = std::min<double>(x1, i + 1) - std::max<double>(x0, i);
                if (cover <= 0)
                    continue;
                const u8* p = &src.rgba[(std::size_t(y) * src.w + i) * 4];
                const double a = p[3] / 255.0;
                acc[0] += cover * a * p[0];
                acc[1] += cover * a * p[1];
                acc[2] += cover * a * p[2];
                acc[3] += cover * a;
                wt += cover;
            }
            float* t = &tmp[(std::size_t(y) * w + x) * 4];
            for (int k = 0; k < 4; ++k)
                t[k] = wt > 0 ? static_cast<float>(acc[k] / wt) : 0.0f;
        }
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x) {
            const double y0 = y * sy, y1 = (y + 1) * sy;
            double acc[4] = {0, 0, 0, 0}, wt = 0;
            for (u32 j = static_cast<u32>(y0); j < src.h && j < y1; ++j) {
                const double cover = std::min<double>(y1, j + 1) - std::max<double>(y0, j);
                if (cover <= 0)
                    continue;
                const float* t = &tmp[(std::size_t(j) * w + x) * 4];
                for (int k = 0; k < 4; ++k)
                    acc[k] += cover * t[k];
                wt += cover;
            }
            u8* o = &out.rgba[(std::size_t(y) * w + x) * 4];
            const double a = wt > 0 ? acc[3] / wt : 0;
            if (a <= 1e-6) {
                o[0] = o[1] = o[2] = o[3] = 0;
                continue;
            }
            for (int k = 0; k < 3; ++k)
                o[k] = static_cast<u8>(std::clamp(std::lround(acc[k] / wt / a), 0l, 255l));
            o[3] = static_cast<u8>(std::clamp(std::lround(a * 255.0), 0l, 255l));
        }
    return true;
}

void GreyDim(Image& img, unsigned percent) {
    if (!img.Valid())
        return;
    percent = std::clamp(percent, 1u, 100u);
    for (std::size_t i = 0; i + 3 < img.rgba.size(); i += 4) {
        const unsigned luma = (77u * img.rgba[i] + 150u * img.rgba[i + 1] + 29u * img.rgba[i + 2] + 128u) >> 8; // Rec. 601 weights
        const u8 v = static_cast<u8>(luma * percent / 100u);
        img.rgba[i] = img.rgba[i + 1] = img.rgba[i + 2] = v;
    }
}

int PickMip(const CookedTexture& tex, u32 tw, u32 th) {
    const bool format_ok = tex.format != PixelFormat::ASTC6x6 && tex.format != PixelFormat::Unknown;
    int fit = -1, biggest = -1; // smallest mip that covers the target; largest mip of all
    for (std::size_t i = 0; i < tex.mips.size() && format_ok; ++i) {
        const Mip& m = tex.mips[i];
        if (!m.inline_data)
            continue;
        const u64 area = u64(m.w) * m.h;
        if (m.w >= tw && m.h >= th && (fit < 0 || area < u64(tex.mips[std::size_t(fit)].w) * tex.mips[std::size_t(fit)].h))
            fit = static_cast<int>(i);
        if (biggest < 0 || area > u64(tex.mips[std::size_t(biggest)].w) * tex.mips[std::size_t(biggest)].h)
            biggest = static_cast<int>(i);
    }
    return fit >= 0 ? fit : biggest;
}

} // namespace McdArt
