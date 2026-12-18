// SPDX-License-Identifier: GPL-3.0-or-later
// UI font rasteriser, see mcd_font.h. Adapted from eden-duo-companions native/modules/fli_font.cpp (Rasterise, PageRgba).
#include "mcd_font.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

#if defined(__clang__)
#pragma clang fp contract(off)
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#endif
#include "third_party/stb_truetype.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace McdArt {
namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;

u32 Be32(const u8* p) { return u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | u32(p[3]); }
u32 Be16(const u8* p) { return u32(p[0]) << 8 | u32(p[1]); }

bool Fail(std::string* why, const char* text) {
    if (why)
        *why = text;
    return false;
}

struct Range {
    u32 lo, hi;
};
constexpr Range kRanges[] = {
    {0x20, 0x7E},     // ASCII
    {0xA0, 0x17F},    // Latin-1 and Latin Extended-A
    {0x2010, 0x2027}, // dashes, quotes, bullet, ellipsis
    {0x2030, 0x203A}, // per mille ... single angle quotes
    {0x20AC, 0x20AC}, // euro
    {0x2122, 0x2122}, // trade mark
};

} // namespace

bool ValidateSfnt(const u8* d, std::size_t n) {
    if (!d || n < 12 || n > (8u << 20))
        return false;
    const bool otto = std::memcmp(d, "OTTO", 4) == 0;
    const bool ttf = Be32(d) == 0x00010000u || std::memcmp(d, "true", 4) == 0;
    if (!otto && !ttf)
        return false;
    const u32 tables = Be16(d + 4);
    if (tables < 4 || tables > 64 || 12 + std::size_t(tables) * 16 > n)
        return false;
    bool has_cmap = false, has_head = false, has_glyphs = false;
    for (u32 i = 0; i < tables; ++i) {
        const u8* r = d + 12 + i * 16;
        const u32 off = Be32(r + 8), len = Be32(r + 12);
        if (off > n || len > n - off)
            return false;
        has_cmap = has_cmap || std::memcmp(r, "cmap", 4) == 0;
        has_head = has_head || std::memcmp(r, "head", 4) == 0;
        has_glyphs = has_glyphs || std::memcmp(r, "CFF ", 4) == 0 || std::memcmp(r, "glyf", 4) == 0;
    }
    return has_cmap && has_head && has_glyphs;
}

bool RasteriseFont(const u8* data, std::size_t n, FontAtlas& out, int atlas_px, std::string* why, bool smooth) {
    out = {};
    if (!ValidateSfnt(data, n))
        return Fail(why, "not a valid OpenType file");
    stbtt_fontinfo f;
    if (!stbtt_InitFont(&f, data, stbtt_GetFontOffsetForIndex(data, 0)))
        return Fail(why, "stb_truetype refused the font");
    int bx0, by0, bx1, by1;
    if (!stbtt_GetCodepointBox(&f, 'H', &bx0, &by0, &bx1, &by1) || by1 <= 0 || bx1 <= bx0)
        return Fail(why, "no capital H");
    // The design pixel: the largest unit that divides the capital's height and width (70 units for MinecraftTen).
    const int unit = std::gcd(by1 - by0, bx1 - bx0);
    out.smooth = smooth;
    const bool pixel_font = !smooth && unit >= 20 && unit <= 250 && (by1 - by0) / unit >= 4 && (by1 - by0) / unit <= 24;
    float scale;
    int cap_px;
    if (pixel_font) {
        out.px_per_design_px = std::clamp(atlas_px, 1, 8); // was 1..4, which turned the loading screen title (asked for 6) into 4: 40 px capitals instead of 60
        out.design_unit = unit;
        scale = static_cast<float>(out.px_per_design_px) / static_cast<float>(unit);
        cap_px = (by1 - by0) / unit * out.px_per_design_px;
    } else {
        cap_px = std::clamp(atlas_px, 8, 64);
        scale = static_cast<float>(cap_px) / static_cast<float>(by1 - by0);
    }
    out.line_height = static_cast<u32>(cap_px);

    struct Item {
        u32 cp;
        int x0, y0, x1, y1, adv;
        std::vector<u8> bmp;
    };
    std::vector<Item> items;
    for (const Range& r : kRanges)
        for (u32 cp = r.lo; cp <= r.hi; ++cp) {
            if (!stbtt_FindGlyphIndex(&f, static_cast<int>(cp)))
                continue;
            Item it{cp, 0, 0, 0, 0, 0, {}};
            int adv = 0, lsb = 0, gx0, gy0, gx1, gy1;
            stbtt_GetCodepointHMetrics(&f, static_cast<int>(cp), &adv, &lsb);
            float shift_x = 0.0f;
            if (pixel_font) {
                // left edge of the outline on a whole atlas pixel (the outline's points lie on the design grid from there)
                if (stbtt_GetCodepointBox(&f, static_cast<int>(cp), &gx0, &gy0, &gx1, &gy1)) {
                    const float edge = static_cast<float>(gx0) * scale;
                    shift_x = std::floor(edge + 0.001f) - edge;
                }
                it.adv = static_cast<int>(std::lround(static_cast<float>(adv) / static_cast<float>(unit))) * out.px_per_design_px;
            } else {
                it.adv = static_cast<int>(std::lround(static_cast<float>(adv) * scale));
            }
            stbtt_GetCodepointBitmapBoxSubpixel(&f, static_cast<int>(cp), scale, scale, shift_x, 0.0f, &it.x0, &it.y0, &it.x1, &it.y1);
            const int w = it.x1 - it.x0, h = it.y1 - it.y0;
            if (w > 0 && h > 0 && w < 256 && h < 256) {
                it.bmp.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);
                stbtt_MakeCodepointBitmapSubpixel(&f, it.bmp.data(), w, h, w, scale, scale, shift_x, 0.0f, static_cast<int>(cp));
                if (pixel_font) // whole pixels only: the face is drawn on a grid, anything between is rounding noise
                    for (u8& v : it.bmp)
                        v = v >= 128 ? 255 : 0;
            } else {
                it.x1 = it.x0;
                it.y1 = it.y0;
            }
            items.push_back(std::move(it));
        }
    if (items.size() < 90)
        return Fail(why, "not a Latin font");
    out.present = static_cast<u32>(items.size());
    const u32 last = std::min(items.back().cp, FontAtlas::kLastCodepoint);
    out.glyphs.assign(last - FontAtlas::kFirstCodepoint + 1, AtlasGlyph{0, 0, 0, 0, 0, 0, static_cast<std::uint16_t>(cap_px / 2)});
    // shelf packing, two pixels apart, never across a page boundary
    constexpr int kPad = 2;
    int px = kPad, py = kPad, row_h = 0;
    u32 page = 0;
    out.pages.emplace_back(std::size_t{FontAtlas::kPageW} * FontAtlas::kPageH, 0);
    for (Item& it : items) {
        if (it.cp > last)
            continue;
        const int w = it.x1 - it.x0, h = it.y1 - it.y0;
        AtlasGlyph& g = out.glyphs[it.cp - FontAtlas::kFirstCodepoint];
        g.advance = static_cast<std::uint16_t>(std::clamp(it.adv, 0, 255));
        if (w <= 0 || h <= 0)
            continue;
        if (px + w + kPad > static_cast<int>(FontAtlas::kPageW)) {
            px = kPad;
            py += row_h + kPad;
            row_h = 0;
        }
        if (py + h + kPad > static_cast<int>(FontAtlas::kPageH)) {
            if (++page >= FontAtlas::kMaxPages)
                return Fail(why, "atlas needs too many pages");
            out.pages.emplace_back(std::size_t{FontAtlas::kPageW} * FontAtlas::kPageH, 0);
            px = kPad;
            py = kPad;
            row_h = 0;
        }
        std::vector<u8>& pg = out.pages[page];
        for (int y = 0; y < h; ++y)
            std::memcpy(&pg[static_cast<std::size_t>(py + y) * FontAtlas::kPageW + static_cast<std::size_t>(px)], &it.bmp[static_cast<std::size_t>(y) * static_cast<std::size_t>(w)],
                        static_cast<std::size_t>(w));
        g.x = static_cast<std::uint16_t>(px);
        g.y = static_cast<std::uint16_t>(page * FontAtlas::kPageH + static_cast<u32>(py));
        g.w = static_cast<std::uint16_t>(w);
        g.h = static_cast<std::uint16_t>(h);
        g.bearing_x = static_cast<std::int16_t>(it.x0);
        g.bearing_y = static_cast<std::int16_t>(-it.y0); // stb: y0 is negative above the baseline
        px += w + kPad;
        row_h = std::max(row_h, h);
    }
    return true;
}

void PageToRgba(const FontAtlas& a, u32 page, std::vector<u8>& rgba) {
    rgba.assign(std::size_t{FontAtlas::kPageW} * FontAtlas::kPageH * 4, 255);
    if (page >= a.pages.size())
        return;
    const std::vector<u8>& src = a.pages[page];
    for (std::size_t i = 0; i < src.size(); ++i)
        rgba[i * 4 + 3] = src[i];
}

} // namespace McdArt
