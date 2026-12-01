// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The field page's pictures (the overworld's bottom screen): section tabs, the bar under them and its buttons, the
// objective pill, the island map and the brothers' markers. The design's colours, drawn the way the game draws its
// menus: a dark outer edge, a lit rim, a body lit from the top, a white glint.
#pragma once

#include <cstdint>

#include "mlb_art.h"

namespace MlbFieldArt {

using MlbArt::Image;

// tab sizes, idle and selected: their lower part goes under the bar
constexpr std::uint32_t TabW = 100, TabH = 112, TabSelW = 270, TabSelH = 126;

struct Box {
    std::uint32_t x, y, w, h;
};
// the island's box in a GuideMap mask (everything brighter than black), `pad` pixels wider on every side
Box IslandBox(const Image& mask, std::uint32_t pad);
// the pause map's island (GuideMap mask: white ground, grey shores and stairs, black around) as cream ground with
// brown shores on transparent, scaled to w x h
Image GuideMap(const Image& mask, std::uint32_t w, std::uint32_t h);
// a brother's face (the game's 128 px icon) `size` wide, with an arrow in his colour pointing `degrees` clockwise
// from up
Image BroMarker(const Image& face, bool luigi, float degrees, float size);
// `icon` on the halo the game's map glows around Connie's nests with (a still frame of its Emphasis_Glowing), `size`
// px square
Image Glowing(const Image& icon, std::uint32_t size);
// a section tab with its icon; the selected one is wider and darker, with `name` beside the icon (its row `name_mid`,
// the middle of its capitals, goes level with the icon's middle; below 0: the name's own middle)
Image Tab(const Image& icon, const Image* name, bool selected, float name_mid = -1);
// A tab as the page animates it: its body `w` px wide (TabW..TabMaxW) on the left of a TabMaxW-wide picture, idle or
// selected (darker, TabSelH tall); its icon in a TabIconBox square (TabIconBox px in the selected tab, TabIconIdle in an
// idle one), at most `max_h` tall; its name (one line, or two when it has two words) laid over the picked tab by
// TabName. A picked tab is TabSelW wide, wider only for a name that does not fit it. In a tab grown by `p` (0 idle ..
// 1 selected) the icon's middle is TabIconX(p) from the tab's left and TabIconY(p) from the selected tab's top.
constexpr std::uint32_t TabMaxW = 420, TabIconBox = 84, TabIconIdle = 70, TabNameH = 100;
// the steps a tab's body is drawn at while it grows or shrinks, TabW to its picked width (TabStepW: to TabSelW)
constexpr int TabSteps = 10;
constexpr std::uint32_t TabStepW(int step) { return TabW + (TabSelW - TabW) * static_cast<std::uint32_t>(step) / TabSteps; }
constexpr float TabIconX(float p) { return 50 + 12 * p; }
constexpr float TabIconY(float p) { return 60 - 8 * p; }
Image TabBody(std::uint32_t w, bool selected, std::uint32_t canvas_w = TabMaxW);
Image TabIcon(const Image& icon, float max_h = TabIconBox);
// a picked tab's name over it, a TabMaxW x TabNameH picture laid TabNameY below the picked tab's top: the tab as wide as
// the name needs (TabSelW, wider only when a one-line name does not fit it, as far as `room` and TabMaxW; a name still
// too long is narrowed to 80%, then made smaller; a two-line name is made to fit a TabSelW tab), the name centred across
// between the icon's ink (`icon`, as TabIcon makes it) and the tab's inner edge and down in the face under the light
// rim; the tab's width in `width`
constexpr float TabNameY = 2;
Image TabName(const Image& name, const Image& icon, float room, bool two_lines, std::uint32_t& width);
// the bar along the bottom of the page
Image Bar(std::uint32_t w, std::uint32_t h);
// a touched button's or tab's scale over the ticks since the touch: in, then back out
constexpr double PushScale(std::uint64_t tick, std::uint64_t pushed) {
    const auto q = static_cast<double>(tick - pushed);
    return tick < pushed || q >= 8 ? 1 : q < 3 ? 1 - 0.08 * q / 3 : 0.92 + 0.08 * (q - 3) / 5;
}
// a button on the bar: `icon` in the middle, or above `count`; an off one is grey with its icon faded, a lit one
// pale with a white frame (the pin button while a pin is dragged out of it)
enum class Look { Normal, Off, Lit };
Image SquareButton(const Image& icon, const Image* count, std::uint32_t w, std::uint32_t h, Look look = Look::Normal);
// a switch's value on the bar, w x h, `label` centred on its face: the value in force raised in the bar buttons' blue, the
// other sunk in the bar's own navy; in red (Hard Mode's values) the one in force bright red, the others maroon
enum class Tone { Blue, Red };
Image Toggle(const Image& label, std::uint32_t w, std::uint32_t h, bool on, Tone tone = Tone::Blue);
// its label's ink: yellow ringed in the buttons' dark blue in force, white otherwise; in red, white ringed in dark red
constexpr MlbArt::Rgba ToggleOn{0xFF, 0xE1, 0x4A}, ToggleOff{0xFF, 0xFF, 0xFF}, ToggleRing{0x0B, 0x2A, 0x6E};
constexpr MlbArt::Rgba RedToggleOn{0xFF, 0xFF, 0xFF}, RedToggleOff{0xF2, 0xD8, 0xD8}, RedToggleRing{0x5C, 0x08, 0x08};
// pins (`pin`: the drawn push pin, upright), in `size` squares with the needle's tip at TipY of the height: planted
// over a small shadow; picked (the first tap) with a white outline and an orange arrow above, asking for the second
constexpr float PinTipY = 0.9f;
Image PlantedPin(const Image& pin, std::uint32_t size);
Image PickedPin(const Image& pin, std::uint32_t size);
// the pin being dragged, w x h: above the "+" that marks where it lands, CrossLift px above the finger, which is at the
// bottom middle
constexpr std::uint32_t CrossLift = 70;
Image DraggedPin(const Image& pin, std::uint32_t w, std::uint32_t h);
// the objective pill's spacing in rows (a one-line pill's height), as the sketch has it: the pin half a row in, the
// text close after it
constexpr float GoalPad = 0.47f, GoalPin = 0.72f, GoalGap = 0.42f, GoalEnd = 0.5f;
// the current objective: the destination pin and the text (one or more lines) on a dark pill `h` tall, its ends as
// round as a one-line pill `row` tall, at least `min_w` wide
Image GoalPill(const Image& pin, const Image& text, std::uint32_t row, std::uint32_t h, std::uint32_t min_w = 0);

} // namespace MlbFieldArt
