// The game's English font as a one-page atlas (see dq11_ui.h), after the FANTASY LIFE i companion's fli_font.cpp.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "dq11_ui.h"

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__GNUC__) // stb_truetype's own warnings stay out of -Werror
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wcast-qual"
#endif
#include "third_party/stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace dq11 {

std::optional<FontAtlas> RasteriseFont(std::span<const u8> ttf) {
    static constexpr u8 kTrueType[4]{0, 1, 0, 0};
    if (ttf.size() < 1024 || std::memcmp(ttf.data(), kTrueType, 4) != 0) return std::nullopt;
    stbtt_fontinfo f;
    int x0, y0, x1, y1;
    if (!stbtt_InitFont(&f, ttf.data(), 0) || !stbtt_GetCodepointBox(&f, 'H', &x0, &y0, &x1, &y1) || y1 <= 0) return std::nullopt;
    const float scale = static_cast<float>(kFontCap) / static_cast<float>(y1);
    static constexpr struct { u32 lo, hi; } ranges[] = {{0x20, 0x7E}, {0xA0, 0x17F}, {0x2010, 0x2026}, {0x2665, 0x2665}};
    FontAtlas out;
    out.glyphs.assign(ranges[3].hi - kFontFirst + 1, Glyph{0, 0, 0, 0, 0, 0, kFontCap / 2});
    out.coverage.assign(std::size_t{kFontSide} * kFontSide, 0);
    constexpr int side = static_cast<int>(kFontSide), pad = 2;
    int px = pad, py = pad, row = 0, drawn = 0;
    for (const auto& range : ranges)
        for (u32 cp = range.lo; cp <= range.hi; ++cp) {
            const int c = static_cast<int>(cp);
            if (!stbtt_FindGlyphIndex(&f, c)) continue;
            int advance = 0, lsb = 0;
            stbtt_GetCodepointHMetrics(&f, c, &advance, &lsb);
            stbtt_GetCodepointBitmapBox(&f, c, scale, scale, &x0, &y0, &x1, &y1);
            Glyph& g = out.glyphs[cp - kFontFirst];
            g.advance = static_cast<std::uint16_t>(std::max(0L, std::lround(static_cast<float>(advance) * scale)));
            const int w = x1 - x0, h = y1 - y0;
            if (w <= 0 || h <= 0) continue;
            if (w > 256 || h > 256) return std::nullopt;
            if (px + w + pad > side) px = pad, py += row + pad, row = 0;
            if (py + h + pad > side) return std::nullopt;
            stbtt_MakeCodepointBitmap(&f, &out.coverage[static_cast<std::size_t>(py) * kFontSide + static_cast<std::size_t>(px)], w, h, side,
                                      scale, scale, c);
            g.x = static_cast<std::uint16_t>(px), g.y = static_cast<std::uint16_t>(py);
            g.w = static_cast<std::uint16_t>(w), g.h = static_cast<std::uint16_t>(h);
            g.bearing_x = static_cast<std::int16_t>(x0), g.bearing_y = static_cast<std::int16_t>(-y0); // (stb counts down)
            px += w + pad;
            row = std::max(row, h);
            ++drawn;
        }
    if (drawn < 90) return std::nullopt; // not a Latin font
    return out;
}

Image FontPage(const FontAtlas& font) {
    Image page{kFontSide, kFontSide, std::vector<u8>(font.coverage.size() * 4, 255)};
    for (std::size_t i = 0; i < font.coverage.size(); ++i) page.rgba[i * 4 + 3] = font.coverage[i];
    return page;
}

} // namespace dq11
