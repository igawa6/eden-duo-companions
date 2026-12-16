// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Challenges section's pictures: the game's red board with the medals' cells and the info box's parts.
#pragma once

#include "mlb_art.h"

namespace MlbChallengeArt {

using MlbArt::Image;
using MlbArt::Rgba;

// the board as the game's material draws it (UiM_MainMenu_Challenge_BadgeBase): the red gradient `color`, the diamond
// tile `pattern` and the star between laurels `mark` darkening it, in a frame of the gold gradient `gold`
// (UiTX_Menu_Challenge_BadgeBase_Color, _Pattern, _IconMask, _Gr), w x h
Image Board(const Image& color, const Image& gold, const Image& pattern, const Image& mark, std::uint32_t w, std::uint32_t h);
// a locked challenge's cell: its base (UiTX_Menu_Challenge_LockBase, a mask) in the board's dark red, the padlock
// (UiTX_Menu_Challenge_Lock) on it, `size` across
Image LockCell(const Image& base, const Image& lock, std::uint32_t size);
// the dotted line under the info box's title: the game's dot (UiTX_Common_DotLine) every `gap` px in `color`
Image DotLine(const Image& dot, std::uint32_t w, float dot_px, float gap, Rgba color);
// the info box's caption bar ("Rewards")
Image Caption(std::uint32_t w, std::uint32_t h);

} // namespace MlbChallengeArt
