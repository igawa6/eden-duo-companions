// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Battle Plugs section's pictures in the game's Set Plugs look (UI/Plug, sampled from its screen): the plug box with
// the game's list frame, the plug cells, the Snoutlet's power strip turned upright with its outlets facing right, the
// plugs as they sit in an outlet (the game's plug turned to point right, its icon kept upright), and the set effect.
#pragma once

#include <span>

#include "mlb_art.h"

namespace MlbPlugArt {

using MlbArt::Image;
using MlbArt::Rgba;

// the plug box, BoxW x BoxH: the game's list frame (white rim, dark red outline going teal at the bottom right, an orange
// band going yellow to the right) round the cream page, Frame px in all
constexpr std::uint32_t BoxW = 936, BoxH = 766, Frame = 20;
Image Box();

// a plug cell, CellW x CellH, in the game's list row look: normal cream, picked the game's yellow, off greyed; its edge
// dark at the top left going violet at the bottom right, a brown shadow under it; `icon` at the top left, `name` (drawn by
// the caller, one or two lines) centred at its foot
enum class Look { Normal, Picked, Off };
constexpr std::uint32_t CellW = 140, CellH = 140, CellShadow = 4;
constexpr float CellIconPx = 88, CellIconX = 8, CellIconY = 8, CellNameFoot = 10;
Image Cell(const Image& icon, const Image& name, Look look);

// The power strip (UiTX_Plug_PowerStrip, five blocks seen from above, sockets on top) turned upright: `n` outlets (1..5)
// stacked OutletPitch apart, the sockets on the right. StripW x (n * OutletPitch).
constexpr float StripScale = 0.86f;
constexpr std::uint32_t StripW = 131;
constexpr float OutletPitch = 152;
// how deep a plug's base sits in a socket (from the strip's left)
constexpr float PlugSeat = 110;
Image Strip(const Image& blocks, int n);
// an outlet's socket middle from the strip's top: the game's blocks are seen from above the middle one, so each socket
// sits a little toward the strip's middle
float OutletMid(int n, int k);

// A plug as it sits in an outlet: the game's plug (UiTX_Plug_PlugIcon: body, outline masks, shadow) turned to point
// right, `icon` upright in its arch; PlugW x PlugH, its base's left edge PlugBase px from its left, its middle PlugH / 2
// down. Lit: the game's yellow outline (its plug is the one picked); armed: red, for removal; ghost: the game's hatched
// shadow of a plug about to go in.
enum class PlugLook { Normal, Lit, Armed, Ghost };
constexpr float PlugScale = 0.84f;
constexpr std::uint32_t PlugW = 168, PlugH = 134;
constexpr float PlugBase = 17;
Image Plug(const Image& sheet, const Image& icon, PlugLook look);
// its two prongs (UiTX_Plug_PlugIcon02) as they show while it comes in or goes out: `out` px of them left of its base
// (0..ProngsLen); ProngsW x PlugH, their tips at the left, the base's edge at ProngsW
constexpr std::uint32_t ProngsW = 40;
constexpr float ProngsLen = 36;
Image Prongs(const Image& pins, float out);
// a white copy of the plug's shape, faded over it as it lands (PlugW x PlugH)
Image Flash(const Image& sheet);
// the landing's starburst (UiTX_Plug_TapInEF) and the bolts flying off it (UiTX_Plug_EF), as the game colours them
Image Burst(const Image& burst);
Image Bolt(const Image& bolt);

// the E the game puts on a set plug (UiTX_Plug_Equip), EPx across
constexpr std::uint32_t EPx = 28;

// the bar's charges pill, PillW x PillH: dark red, `text` (drawn by the caller) centred
constexpr std::uint32_t PillW = 372, PillH = 36;
Image Pill(const Image& text);

} // namespace MlbPlugArt
