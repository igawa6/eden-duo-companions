// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Items and Gear sections' pictures in the game's menu colours (UI/MainMenu/Item and Equip, sampled from their
// screens): the box with its category tabs, the cells, the brothers' panels, their gauges, gear slots and stat badges, the
// slider and the effects.
#pragma once

#include <span>

#include "mlb_art.h"

namespace MlbItemArt {

using MlbArt::Image;
using MlbArt::Rgba;

// the item box, BoxW x BoxH: its four category tabs TabW x TabH, TabStep apart from TabX along its top, its body from
// BodyY, a Frame px frame round the cream page
constexpr std::uint32_t BoxW = 688, BoxH = 766, TabW = 157, TabH = 84, TabStep = 165, TabX = 18, BodyY = 70, Frame = 16;
// the box with the tabs' `icons` (mushroom, bean, bag, star) spread across its top: tab `picked` one shape with the
// frame (its orange, one dark outline round both, rounded where they meet), the others beige behind it
Image Box(const Image (&icons)[4], int picked);

enum class Look { Normal, Picked, Off };
// an item cell, w x h: a rounded square, `icon` near its top, `name` (one or two lines, drawn by the caller) centred at
// its foot; picked: golden with a dark edge; off: the game's greyed tone, the icon faded
Image Cell(const Image& icon, const Image& name, Look look, std::uint32_t w, std::uint32_t h);

// a brother's panel, PanelW x PanelH: the frame in his colours (Mario red, Luigi green), his name (`name`: the game's
// ChName mask, R the fill and G the rim) on the header band, his `picture` (the game's full body) cut at the chest, the
// stats area with a row per `rows` entry (its icon and label at the left), dotted lines between them (`dot`: the
// game's dot). A row's values go right of PanelValueX (HP and BP: PanelGaugeX, their gauge under them).
struct Row {
    Image icon, label;
};
constexpr std::uint32_t PanelW = 244, PanelH = 766;
constexpr float PanelRowsY = 330, PanelRowH = 71, PanelValueX = 160, PanelGaugeX = 100, PanelGaugeW = 128, PanelGaugeH = 14;
Image Panel(bool luigi, const Image& picture, const Image& name, std::span<const Row> rows, const Image& dot);

// the HP (blue) or BP (yellow) gauge, w x h, filled `fill` of the way (0..1)
Image Gauge(bool bp, float fill, std::uint32_t w, std::uint32_t h);
// the slider's track and thumb, w x h each
Image Track(std::uint32_t w, std::uint32_t h);
Image Thumb(std::uint32_t w, std::uint32_t h);
// a dragged item's icon, GhostPx across, over its soft shadow (GhostW x GhostH)
constexpr std::uint32_t GhostPx = 84, GhostW = 92, GhostH = 94;
Image Ghost(const Image& icon);
// The light an item sets off once the game took it: pink where it healed HP, green where it restored BP, light blue on
// the stat a bean raised; the photo's light stronger than a gauge's or a stat icon's, on the same times. Each glow fades
// in and out over the runtime's anim (FxFadeMs) and stays FxHoldMs; its sparkles (✨) grow and shrink smoothly over
// SparkLifeMs each, rising SparkRise px, at their keys' places and times.
enum class Fx { Hp = 0, Bp = 1, Up = 2 };
constexpr float FxFadeMs = 350, FxHoldMs = 1250, SparkLifeMs = 750, SparkRise = 16;
// the photo's glow: a halo FxHalo px round the panel's photo window (PhotoX, PhotoY, PhotoW x PhotoH), a light rim and veil
// over the photo; (PhotoW + 2 FxHalo) x (PhotoH + 2 FxHalo)
constexpr std::uint32_t PhotoX = 13, PhotoY = 74, PhotoW = 218, PhotoH = 246, FxHalo = 46;
Image PhotoGlow(Fx fx);
// a gauge's glow: a halo BarHalo px round it and a sheen on it; (PanelGaugeW + 2 BarHalo) x (PanelGaugeH + 2 BarHalo)
constexpr std::uint32_t BarHalo = 22;
Image BarGlow(Fx fx);
// a stat icon's glow: a ring round the row's icon (IconPx across, its middle at PanelIconX), its middle left clear;
// (IconPx + 2 IconHalo) square
constexpr std::uint32_t IconPx = 40, IconHalo = 28;
constexpr float PanelIconX = 38;
Image IconGlow(Fx fx);
// a sparkle: a four-pointed star with a white heart and a soft halo, PhotoSparkPx across over the photo, StatSparkPx over
// the stats
constexpr std::uint32_t PhotoSparkPx = 80, StatSparkPx = 64;
Image Spark(Fx fx, bool photo);
// a sparkle's place from its element's middle (px), its size (of its SparkPx) and its start (ms into the effect)
struct SparkKey {
    float dx, dy, size, start;
};
constexpr SparkKey PhotoSparks[]{{-76, -86, 0.95f, 0}, {66, -46, 1, 70},       {-20, 40, 0.8f, 140},  {86, 76, 0.9f, 210},
                                 {-104, 18, 0.7f, 280}, {30, -118, 0.75f, 350}, {-50, 104, 0.85f, 420}, {112, -96, 0.65f, 490},
                                 {8, -14, 0.6f, 560},   {120, 22, 0.7f, 630}};
constexpr SparkKey BarSparks[]{{-52, -12, 0.6f, 40}, {8, 14, 0.55f, 200}, {56, -10, 0.65f, 360}, {-18, -16, 0.5f, 520}, {38, 16, 0.5f, 680}};
constexpr SparkKey IconSparks[]{{-24, -22, 0.6f, 40}, {26, -14, 0.5f, 200}, {18, 24, 0.6f, 360}, {-26, 16, 0.45f, 520}, {2, -30, 0.45f, 680}};
// a sparkle's size (0..1 of its own) and turn (degrees) `ms` into its life
float SparkScale(float ms);
float SparkTurn(float ms);
// The Gear section: a brother's panel, PanelW x PanelH: the frame in his colours, his name on its band, his photo (cut at
// the chest) from GearPhotoY, GearPhotoH tall, the "Gear" band over the boots, hammer and wear slots and the "Gloves &
// Accessories" band over the two accessory slots (`gear`, `accessories`: their titles); the slots are drawn apart
// (GearSlot) at GearSlotX, GearSlotY[k]
constexpr float GearPhotoY = 58, GearPhotoH = 204, GearSlotX = 18, GearSlotW = 208, GearSlotH = 66;
constexpr float GearSlotY[5]{322, 396, 470, 592, 666}, GearBandY[2]{268, 546}, GearBandH[2]{46, 38};
Image GearPanel(bool luigi, const Image& picture, const Image& name, const Image& gear, const Image& accessories);
enum class SlotLook { Worn, Locked, Armed };
// a slot, GearSlotW x GearSlotH, flat as the game's: worn or empty (an icon, `name` from GearTextX, at most GearTextW wide:
// the gear's or the game's "No Gear" with the slot type's icon), locked (the padlock, `icon`, on khaki) or armed for
// removal (in red)
constexpr float GearIconPx = 46, GearTextX = GearIconPx + 22, GearTextW = GearSlotW - GearTextX - 10;
Image GearSlot(SlotLook look, const Image& icon, const Image& name);
// a stat change, BadgeH tall: the stat's `icon`, a red up or blue down arrow and the change (`number`, drawn by the caller in
// the arrow's colour)
constexpr std::uint32_t BadgeH = 40;
constexpr Rgba BadgeUp{0xE6, 0x1E, 0x2A}, BadgeDown{0x1E, 0x5E, 0xE6};
Image Badge(const Image& icon, const Image& number, bool up);
// the air puffed out at a slot's landing, PuffW x PuffH laid PuffX left of the slot with its foot at PuffFoot: at each lower
// corner three clouds rolling out and up, growing and fading; frame k of PuffFrames over PuffMs
constexpr std::uint32_t PuffX = 30, PuffW = static_cast<std::uint32_t>(GearSlotW) + 2 * PuffX, PuffH = 64;
constexpr float PuffFoot = 36;
constexpr int PuffFrames = 10;
constexpr float PuffMs = 360;
Image Puff(int frame);
// a slot's hop when it takes a gear: up HopPx over HopUpMs (easing out), back down over HopDownMs (easing in); the puffs
// start as it lands
constexpr float HopPx = 22, HopUpMs = 170, HopDownMs = 150;
float HopLift(float ms);
// the warm light round a brother's panel that can take the picked item (Glow px round a w x h panel, laid under it),
// and the shade over one that cannot (w x h)
constexpr std::uint32_t Glow = 14;
Image Lit(std::uint32_t w, std::uint32_t h);
Image Shade(std::uint32_t w, std::uint32_t h);

} // namespace MlbItemArt
