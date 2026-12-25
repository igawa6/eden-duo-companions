// DRAGON QUEST XI S: the game's own interface pictures (window, icons, item pictures) and its English serif font, read at run
// time from the player's own game files so the companion looks like the game's menus. dq11_ui.inc holds numbers and ids only.
// The pictures are cooked Texture2Ds like the maps (dq11_tex.h) but PF_BC7: {width, height, 1, 7}, "PF_BC7\0", 16 bytes, the
// bulk header, the blocks, {width, height}.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "dq11_pak.h"

namespace dq11 {
#include "dq11_ui.inc"

/// Index into kUi of the picture with this name, or -1.
int FindUi(std::string_view name);

/// A whole BC7 interface picture.
std::optional<Image> DecodeUiTexture(std::span<const u8> uexp, const TexPin& pin, std::string* why = nullptr);

inline constexpr u32 kPointerSide = 160;
/// The mark over a tapped pickup: the game's pointer at half size, its tip just above the middle of a kPointerSide square
/// (a marker is centred on its spot). Empty if `arrow` is too large.
Image PointerPicture(const Image& arrow);

/// A picture in the middle of a black square as wide as its longer side: the map widget shows squares, the world map is wider than tall.
Image OnSquare(const Image& picture);

/// A picture in grey, darker and a little see-through: what the hero already has.
void Grey(Image& picture);

/// Same layout as EdenDsmodFontGlyph.
struct Glyph {
    std::uint16_t x, y, w, h;
    std::int16_t bearing_x, bearing_y;
    std::uint16_t advance;
};
inline constexpr int kFontCap = 20;          ///< cap height in atlas pixels: text_scale 4 draws 1:1
inline constexpr u32 kFontSide = 1024;       ///< one square page; the manifest's font_page_h
inline constexpr u32 kFontFirst = 0x20;
struct FontAtlas {
    std::vector<Glyph> glyphs; ///< code point = kFontFirst + index; missing ones have no picture
    std::vector<u8> coverage;  ///< kFontSide x kFontSide
};
/// Latin letters and punctuation of a TrueType font at cap height kFontCap; nothing if it cannot be read or does not fit.
/// `ttf` must be a file whose checksum was checked: stb_truetype does not guard against damaged ones.
std::optional<FontAtlas> RasteriseFont(std::span<const u8> ttf);
/// White, with the coverage as alpha.
Image FontPage(const FontAtlas& font);

} // namespace dq11
