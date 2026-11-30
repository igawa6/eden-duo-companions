// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The battle page's drawn pieces (as the page's design has them): the brothers' logbooks, the
// sticky note over a stat a battle change has moved, the lifebuoy that fills to an ailment's chance of ending, and the
// face washed in an ailment's colour.
#pragma once

#include <cstdint>

#include "mlb_art.h"

namespace MlbBattleArt {

using MlbArt::Image;
using MlbArt::Rgba;

constexpr Rgba Outline{0x33, 0x01, 0x01}, Ink{0x3A, 0x22, 0x12}, Faded{0x8C, 0x6E, 0x52};

// a logbook w x h: leather from `top` to `bottom` with a stitched edge, brass corners and the spine's straps, the pages'
// edges right and below, a parchment page ruled from `rows_top` every `row_h` with a faint compass rose
Image Logbook(std::uint32_t w, std::uint32_t h, Rgba top, Rgba bottom, float rows_top, float row_h);
// a sticky note (186 x 88, upright: the caller turns it) with a strip of tape, nothing written on it
Image Note();
// the lifebuoy: white ring with its ropes, red as far as `percent` clockwise from the top
Image Lifebuoy(int percent);
// `face` washed in `tint` by `k` (0-1): its grey value times the colour, the dark outline kept
Image Tinted(Image face, Rgba tint, float k);
// `img` in grey, its brightness times `dim`
Image Grey(Image img, float dim);

} // namespace MlbBattleArt
