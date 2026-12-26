// SPDX-License-Identifier: GPL-3.0-or-later
//
// The game's UI font for the companion page. The font is a bare OpenType file inside the player's own paks (Fonts/*.ufont); it is
// read at run time, rasterised here with stb_truetype into paged coverage atlases, and handed to the runtime through the module's
// font extension (decode_font) and load_image pages, the way eden-duo-companions' fli_font.* does for FANTASY LIFE i (this file
// is adapted from native/modules/fli_font.cpp: the shelf packer, the paged atlas and the Glyph layout come from there).
//
// Pixel fonts. The game's face is drawn on a coarse pixel grid (MinecraftTen: one design pixel is 70 font units, capitals are
// 10 pixels high). The rasteriser detects that grid from the capital H and renders each glyph with its left edge on a whole atlas
// pixel, N atlas pixels to a design pixel, with whole-pixel bearings and advances, so the runtime's integer text scales draw
// crisp pixels: the runtime scales a glyph by 5 * text_scale / line_height, where line_height is reported as the capital height in
// atlas pixels (10 * N). With N = 2: text_scale 2, 4, 6, 8 draw 1, 2, 3, 4 screen pixels per design pixel.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace McdArt {

// Same layout as EdenDsmodFontGlyph (14 bytes; checked by a static_assert in the module).
struct AtlasGlyph {
    std::uint16_t x, y, w, h;
    std::int16_t bearing_x, bearing_y;
    std::uint16_t advance;
};

struct FontAtlas {
    static constexpr std::uint32_t kPageW = 512;
    static constexpr std::uint32_t kPageH = 512;
    static constexpr std::uint32_t kFirstCodepoint = 0x20;
    static constexpr std::uint32_t kLastCodepoint = 0x2122; // the dense run ends here
    static constexpr std::uint32_t kMaxPages = 8;
    std::uint32_t line_height{};  // capital height in atlas pixels
    std::uint32_t first_codepoint{kFirstCodepoint};
    bool smooth{};                // rasterised as a smooth (anti-aliased) face on request, not by the pixel-grid guess
    int px_per_design_px{};       // N (0: the face is not a pixel font, glyphs are anti-aliased at the capital height)
    int design_unit{};            // font units per design pixel (0: not a pixel font)
    std::vector<AtlasGlyph> glyphs;                // dense: codepoint = first_codepoint + index; absent glyphs have w = h = 0
    std::vector<std::vector<std::uint8_t>> pages;  // kPageW x kPageH coverage, glyph y / kPageH = page
    std::uint32_t present{};      // codepoints the face has
};

// Checks the sfnt table directory of an OpenType / TrueType file (bounds of every table). stb_truetype does no range checking of
// its own, so nothing is passed to it that failed this.
bool ValidateSfnt(const std::uint8_t* data, std::size_t n);

// Rasterises ASCII, Latin-1, Latin Extended-A, general punctuation and a few symbols. `atlas_px` is the atlas pixels per design
// pixel for a pixel font (default 2) or the capital height for another face. False when the file is not a usable Latin font.
// `smooth` says the face is NOT a pixel font whatever its capital H measures: the pixel-grid guess (the gcd of the capital's size) misreads some smooth faces (NotoSans-Regular's
// capital H gives a gcd of 86 and passes for a 17-pixel grid); a smooth face is drawn anti-aliased at a capital height of atlas_px (clamped 8..64).
bool RasteriseFont(const std::uint8_t* data, std::size_t n, FontAtlas& out, int atlas_px = 2, std::string* why = nullptr, bool smooth = false);

// One page as RGBA8: white, coverage in alpha, kPageW x kPageH.
void PageToRgba(const FontAtlas& a, std::uint32_t page, std::vector<std::uint8_t>& rgba);

} // namespace McdArt
