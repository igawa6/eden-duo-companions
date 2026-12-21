// SPDX-License-Identifier: GPL-3.0-or-later
// Disney Dreamlight Valley companion: a villager's pin for the bottom-screen map, drawn on the
// device: a dot with the villager's short name under it in a cream pill. The name comes from the
// player's own files (ddv_text.h); the letters are Exo 2 Bold (SIL OFL 1.1), the same face as the
// package's font, kept as small greyscale glyphs in ddv_pin_font.inc (made by
// tools/disney-dreamlight-valley/gen_pin_font.py).
#pragma once
#include "chained_echoes_unity.h"
#include <string>
#include <string_view>

namespace ddv {
inline constexpr int PinSize = 128;       // the picture; the map draws it at 104 px
inline constexpr int PinDot = 11;         // the dot's radius (a 3 px white ring round it)
inline constexpr int PinPillTop = 82, PinPillHeight = 32;

// The name a pin shows: "The" dropped; after a title (Prince, Uncle, ...) the last word; after a
// possessive ("X's") what follows it; a name longer than ten letters cut to its first word.
std::string PinName(std::string_view name);
// Whether the pin font has a letter; the width in pixels of a line of text at the font's size.
bool PinFontHas(char32_t c);
int PinTextWidth(std::string_view utf8);
// Draws the pin for a villager's name (UTF-8, as ddv::CleanText gives it) into `out`, PinSize
// square, RGBA8. False when nothing of the name can be drawn.
bool DrawPin(std::string_view name, ce_unity::Image& out);
} // namespace ddv
