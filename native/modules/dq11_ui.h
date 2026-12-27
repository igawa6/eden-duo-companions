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
#include <utility>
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

/// A picture in the middle of a square of one colour (0xRRGGBB) as wide as its longer side: the map widget shows squares, the world map is wider than tall.
Image OnSquare(const Image& picture, u32 rgb = 0);

/// A picture in grey, darker and a little see-through: what the hero already has.
void Grey(Image& picture);

/// Someone who fights along for a while has no portrait like the companions', only a wide picture ("guest-<id>" in kUi): where the head is in it.
struct GuestHead {
    const char* id;
    std::uint16_t left, top, side;
};
inline constexpr GuestHead kGuests[]{{"GN00002", 272, 6, 150}, {"GN00003", 276, 0, 178}, {"GN00009", 262, 4, 140}, {"GN00010", 278, 0, 160},
                                     {"GN00016", 268, 4, 142}, {"GN00018", 290, 0, 165}, {"GN00021", 268, 4, 142}, {"GN00038", 270, 26, 192}};
/// The guest with this id, or nothing.
const GuestHead* FindGuest(std::string_view id);
/// The head alone, fading out at the sides and below where the picture goes on. Empty if it is not all inside.
Image HeadOf(const Image& picture, const GuestHead& head);

/// Same layout as EdenDsmodFontGlyph.
struct Glyph {
    std::uint16_t x, y, w, h;
    std::int16_t bearing_x, bearing_y;
    std::uint16_t advance;
};
inline constexpr int kFontCap = 20;          ///< cap height in atlas pixels: text_scale 4 draws 1:1
inline constexpr u32 kFontSide = 1024;       ///< a square page; the manifest's font_page_h
inline constexpr u32 kFontPages = 3;         ///< pages, one under the other
inline constexpr u32 kFontFirst = 0x20;
/// The host enlarges a font by repeating its pixels, so only text_scale 4 is smooth. The other sizes the pages use have letters of their
/// own, drawn at that size and handed over as if they were letters of scale 4, under code points the font has no use for:
/// a block of kSizedBlock for each of kFontSizes, from kSizedFirst (two bytes each in UTF-8). gen_manifest.py does the same to the words of the pages.
inline constexpr int kFontSizes[] = {3, 5, 6, 7, 8, 9};
inline constexpr u32 kSizedFirst = 0x180, kSizedBlock = 200;
/// `text` (UTF-8) in the letters of `scale`; a letter without one, or another scale, stays as it is.
std::string Sized(std::string_view text, int scale);
struct FontAtlas {
    std::vector<Glyph> glyphs; ///< code point = kFontFirst + index; missing ones have no picture
    std::vector<u8> coverage;  ///< kFontSide x kFontSide x kFontPages
};
/// Latin letters and punctuation of a TrueType font at cap height kFontCap; nothing if it cannot be read or does not fit.
/// `ttf` must be a file whose checksum was checked: stb_truetype does not guard against damaged ones.
std::optional<FontAtlas> RasteriseFont(std::span<const u8> ttf);
/// How wide `text` is in the letters of `scale`, in canvas pixels.
int TextWidth(const FontAtlas& font, std::string_view text, int scale);
/// How many lines `text` takes where it is broken at `width`.
int LineCount(const FontAtlas& font, const std::string& text, int scale, int width);
/// `text` as two lines, broken where the longer one is shortest; the second is empty if there is no space in it.
std::pair<std::string, std::string> InTwo(const FontAtlas& font, const std::string& text, int scale);
/// One page: white, with the coverage as alpha. Empty if there is no such page.
Image FontPage(const FontAtlas& font, u32 page);

} // namespace dq11
