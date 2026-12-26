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

namespace {
constexpr u32 SizedSpace = 0, SizedGap = 95;                                          // places in a block: the space, and what a plain space lacks
constexpr u32 SizedMarks[] = {0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026}; // from place 192

/// Its place in a block, or -1.
int SizedPlace(u32 c) {
    if (c >= 0x20 && c <= 0x7E) return static_cast<int>(c - 0x20);
    if (c >= 0xA0 && c <= 0xFF) return static_cast<int>(c - 0xA0 + 96);
    for (std::size_t i = 0; i < std::size(SizedMarks); ++i)
        if (SizedMarks[i] == c) return static_cast<int>(192 + i);
    return -1;
}
} // namespace

std::string Sized(std::string_view text, int scale) {
    const auto size = std::find(std::begin(kFontSizes), std::end(kFontSizes), scale);
    if (size == std::end(kFontSizes)) return std::string(text);
    const u32 block = kSizedFirst + kSizedBlock * static_cast<u32>(size - std::begin(kFontSizes));
    std::string out;
    out.reserve(text.size() * 2);
    const auto put = [&](u32 c) { out += static_cast<char>(0xC0 | c >> 6), out += static_cast<char>(0x80 | (c & 0x3F)); };
    for (std::size_t i = 0; i < text.size();) {
        const u8 b = static_cast<u8>(text[i]);
        const std::size_t n = std::min<std::size_t>(text.size() - i, b < 0xC0 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4);
        u32 c = b < 0x80 ? b : n == 2 ? b & 0x1Fu : n == 3 ? b & 0x0Fu : 0xFFFFFFFu;
        for (std::size_t k = 1; k < n; ++k) c = c << 6 | (static_cast<u8>(text[i + k]) & 0x3Fu);
        const int place = SizedPlace(c);
        if (c == ' ' && scale > 4)
            put(block + SizedGap), out += ' '; // (lines are broken at plain spaces only)
        else if (place >= 0)
            put(block + static_cast<u32>(place));
        else
            out.append(text, i, n);
        i += n;
    }
    return out;
}

int TextWidth(const FontAtlas& font, std::string_view text, int scale) {
    int width = 0;
    const std::string drawn = Sized(text, scale);
    for (std::size_t i = 0; i < drawn.size();) {
        const u8 b = static_cast<u8>(drawn[i]);
        const std::size_t n = std::min<std::size_t>(drawn.size() - i, b < 0xC0 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4);
        u32 c = b < 0x80 ? b : n == 2 ? b & 0x1Fu : n == 3 ? b & 0x0Fu : 0xFFFFFFFu;
        for (std::size_t k = 1; k < n; ++k) c = c << 6 | (static_cast<u8>(drawn[i + k]) & 0x3Fu);
        if (c >= kFontFirst && c - kFontFirst < font.glyphs.size()) width += font.glyphs[c - kFontFirst].advance;
        i += n;
    }
    return width;
}

int LineCount(const FontAtlas& font, const std::string& text, int scale, int width) {
    int lines = 1;
    std::string line;
    for (std::size_t at = 0; at < text.size();) {
        const auto end = std::min(text.find(' ', at), text.size());
        const auto word = text.substr(at, end - at);
        const auto longer = line.empty() ? word : line + " " + word;
        if (!line.empty() && TextWidth(font, longer, scale) > width) ++lines, line = word;
        else line = longer;
        at = end + 1;
    }
    return lines;
}

std::pair<std::string, std::string> InTwo(const FontAtlas& font, const std::string& text, int scale) {
    std::pair<std::string, std::string> out{text, ""};
    int best = 1 << 30;
    for (auto gap = text.find(' '); gap != std::string::npos; gap = text.find(' ', gap + 1)) {
        auto top = text.substr(0, gap), foot = text.substr(gap + 1);
        const int wide = std::max(TextWidth(font, top, scale), TextWidth(font, foot, scale));
        if (wide < best) best = wide, out = {std::move(top), std::move(foot)};
    }
    return out;
}

std::optional<FontAtlas> RasteriseFont(std::span<const u8> ttf) {
    static constexpr u8 kTrueType[4]{0, 1, 0, 0};
    if (ttf.size() < 1024 || std::memcmp(ttf.data(), kTrueType, 4) != 0) return std::nullopt;
    stbtt_fontinfo f;
    int x0, y0, x1, y1;
    if (!stbtt_InitFont(&f, ttf.data(), 0) || !stbtt_GetCodepointBox(&f, 'H', &x0, &y0, &x1, &y1) || y1 <= 0) return std::nullopt;
    const float cap = static_cast<float>(y1);
    static constexpr struct { u32 lo, hi; } ranges[] = {{0x20, 0x7E}, {0xA0, 0x17F}, {0x2010, 0x2026}, {0x2665, 0x2665}};
    static_assert(kSizedFirst > ranges[1].hi && kSizedFirst + kSizedBlock * std::size(kFontSizes) <= 0x800);
    FontAtlas out;
    out.glyphs.assign(ranges[3].hi - kFontFirst + 1, Glyph{0, 0, 0, 0, 0, 0, kFontCap / 2});
    out.coverage.assign(std::size_t{kFontSide} * kFontSide * kFontPages, 0);
    constexpr int side = static_cast<int>(kFontSide), pad = 2;
    int px = pad, py = pad, row = 0, drawn = 0;
    // the letter `cp` with capitals `tall` pixels high, as the glyph of `as`
    const auto draw = [&](u32 cp, int tall, u32 as) {
        const int c = static_cast<int>(cp);
        if (!stbtt_FindGlyphIndex(&f, c)) return true;
        const float scale = static_cast<float>(tall) / cap;
        int advance = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&f, c, &advance, &lsb);
        stbtt_GetCodepointBitmapBox(&f, c, scale, scale, &x0, &y0, &x1, &y1);
        Glyph& g = out.glyphs[as - kFontFirst];
        g.advance = static_cast<std::uint16_t>(std::max(0L, std::lround(static_cast<float>(advance) * scale)));
        const int w = x1 - x0, h = y1 - y0;
        if (w <= 0 || h <= 0) return true;
        if (w > 256 || h > 256) return false;
        if (px + w + pad > side) px = pad, py += row + pad, row = 0;
        if (py % side + h + pad > side) px = pad, py = (py / side + 1) * side + pad, row = 0; // no letter on two pages
        if (py >= side * static_cast<int>(kFontPages)) return false;
        stbtt_MakeCodepointBitmap(&f, &out.coverage[static_cast<std::size_t>(py) * kFontSide + static_cast<std::size_t>(px)], w, h, side,
                                  scale, scale, c);
        g.x = static_cast<std::uint16_t>(px), g.y = static_cast<std::uint16_t>(py);
        g.w = static_cast<std::uint16_t>(w), g.h = static_cast<std::uint16_t>(h);
        g.bearing_x = static_cast<std::int16_t>(x0), g.bearing_y = static_cast<std::int16_t>(-y0); // (stb counts down)
        px += w + pad;
        row = std::max(row, h);
        ++drawn;
        return true;
    };
    for (const auto& range : ranges)
        for (u32 cp = range.lo; cp <= range.hi; ++cp)
            if (!draw(cp, kFontCap, cp)) return std::nullopt;
    if (drawn < 90) return std::nullopt; // not a Latin font
    u32 block = kSizedFirst;
    for (const int size : kFontSizes) {
        const auto each = [&](u32 lo, u32 hi) {
            for (u32 cp = lo; cp <= hi; ++cp)
                if (const int place = SizedPlace(cp); place >= 0 && !draw(cp, size * kFontCap / 4, block + static_cast<u32>(place))) return false;
            return true;
        };
        if (!each(0x20, 0x7E) || !each(0xA0, 0xFF) || !each(0x2013, 0x2026)) return std::nullopt;
        const int plain = out.glyphs[' ' - kFontFirst].advance, own = out.glyphs[block + SizedSpace - kFontFirst].advance;
        out.glyphs[block + SizedGap - kFontFirst] = {0, 0, 0, 0, 0, 0, static_cast<std::uint16_t>(std::max(0, own - plain))};
        block += kSizedBlock;
    }
    return out;
}

Image FontPage(const FontAtlas& font, u32 page) {
    constexpr std::size_t size = std::size_t{kFontSide} * kFontSide;
    if (page >= kFontPages || font.coverage.size() < size * (page + 1)) return {};
    Image out{kFontSide, kFontSide, std::vector<u8>(size * 4, 255)};
    for (std::size_t i = 0; i < size; ++i) out.rgba[i * 4 + 3] = font.coverage[size * page + i];
    return out;
}

} // namespace dq11
