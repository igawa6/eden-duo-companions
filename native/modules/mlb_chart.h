// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Ocean Map section's chart: the game's currents, connections, seas and islands (the drift tables) on the game's
// chart paper, how much of the sea a save has explored, what the chart shows over the sea, and where world points land
// on the chart picture.
#pragma once

#include <array>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mlb_art.h"
#include "mlb_tables.h"

namespace MlbChart {

using Vec2 = std::array<float, 2>;

// the chart paper (DrTX_NauticalChart_Paper_01, 4096 x 2880) as the game lays it: NauticalChart3D's PlaneBG, a plane
// 20000 units wide, under DrMI_NauticalChart3DBG's U scale 1.8 and V scale 2.55 (offsets -0.4 and 2.0430329): world y
// -5555.6..5555.6 across and x 3930.6 (top) .. -3912.6 (bottom) down; checked on the game's chart at all three zoom levels
constexpr float WorldY0 = -5555.56f, WorldY1 = 5555.56f, WorldX0 = -3912.6f, WorldX1 = 3930.6f;

// The game's three chart zoom levels (NauticalChart3DCameraComponent): level 1 an orthographic view of the five seas'
// boxes (x -3550..3550, y -5000..5000) with WideCameraMargin 1000 around them, fitted to the view; levels 2 and 3 a camera
// with a 51 degree field of view, 5000 and 3000 units away and pitched 30 degrees from straight down, which across the
// middle of the game's 1280 px screen shows these many world units. The chart opens at level 3.
constexpr float SeasWidth = 10000, SeasHeight = 7100, WideMargin = 1000;
constexpr float LevelWidths[2] = {4769.8f, 2861.9f};
constexpr int Levels = 3, OpeningLevel = 3;
// the world units across a view `w` x `h` px at a zoom level (1..3), as the game shows them
float LevelWidth(int level, float w, float h);

struct Data {
    std::vector<MlbTables::DriftLine> lines;
    std::vector<MlbTables::DriftConnect> connects;
    std::vector<MlbTables::DriftSea> seas;
    std::vector<MlbTables::DriftIsland> islands;
    std::vector<MlbTables::DriftUnique> uniques;
    std::vector<MlbTables::DriftIcon> icons;
};

// a current's closed spline: straight spans as they are, curved ones `per_span` points each (world units)
std::vector<Vec2> Sampled(const MlbTables::DriftLine& line, int per_span = 24);
// the point `distance` world units along a current from its first point
Vec2 AtDistance(const MlbTables::DriftLine& line, float distance);
// a world point on a chart picture `w` x `h`
Vec2 ToChart(Vec2 world, float w, float h);

// The explored sea as the game keeps it (UDriftAutoMapping's bytes, stamped as the ship sails): MaskSide x MaskSide over
// world x and y -MaskSpan/2..MaskSpan/2, rows from the chart's top (x 6000) down, each from the left (y -6000); 0
// explored, 255 not.
constexpr int MaskSide = 2048;
constexpr float MaskSpan = 12000;
// how explored a world point is, 0..1, sampled smoothly as the game's chart does (an empty mask: all explored)
float Explored(std::span<const std::uint8_t> mask, Vec2 world);

// How a save's chart draws a current (the game's NauticalChart3DLineActor): not found yet, found but not sailable yet (a
// faded band) or sailable; the stretches the ship has sailed are light cyan.
enum class Look { Hidden, Unavailable, Open };
struct Line {
    Look look = Look::Open;
    bool all_sailed{};
    // sailed stretches: distances along the current from its first point (an end before its start runs through it)
    std::vector<std::array<float, 2>> sailed;
};
// a connection between two currents (the game's NauticalChart3DConnectActor): not found yet, not usable (grey) or usable
enum class Link { Hidden, Unavailable, Open };
// What a save's chart depends on: its game flags, its currents and connections, its drift objects' statuses by label
// (the game's EDriftIslandStatus: 3 shown, 4 and up known in detail; -1 when the save has no such object) and its
// explored sea. Without `line` every current is sailable; without `link` a connection is usable between sailable
// currents and hidden otherwise.
struct State {
    std::function<bool(std::string_view)> flag;
    std::function<Line(std::string_view)> line;
    std::function<Link(std::string_view)> link;
    std::function<int(std::string_view)> status;
    // a drift object's live place (none: where its table puts it)
    std::function<std::optional<Vec2>(std::string_view)> place;
    // an island known in detail: its picture (UiTX_Icon_Island_Large cell, -1: unknown) and world size (0: the default)
    std::function<std::pair<int, float>(std::string_view)> island;
    std::span<const std::uint8_t> mask;
};

// the chart's explored look: the game's explored paper scaled to `w` x `h` with the sea's wave marks (the game's tile
// `waves`, a mask) and its soft outer edge (the game's `edge` mask: black on the paper, white off it)
MlbArt::Image Lit(const MlbArt::Image& paper, const MlbArt::Image* waves, const MlbArt::Image* edge, std::uint32_t w, std::uint32_t h);
// the currents and the connections between sailable ones, drawn over a chart picture as a save shows them (no
// `state.line`: all sailable)
void Currents(MlbArt::Image& chart, const Data& data, const State& state);
// the unexplored look: the game's unexplored paper with the soft outer edge
MlbArt::Image Dark(const MlbArt::Image& paper, const MlbArt::Image* edge, std::uint32_t w, std::uint32_t h);
// the chart as a save shows it: the explored look where `mask` says so and the unexplored one elsewhere, mixed in linear
// light where they meet as the game's chart material does (both looks the same size)
MlbArt::Image Explore(const MlbArt::Image& lit, const MlbArt::Image& dark, std::span<const std::uint8_t> mask);

// a mark's colouring: its picture as it is, or a name board's mask (white letters in a grey rim) as the chart tints a
// sea's name or the world's
enum class Tint { None, SeaName, WorldName };
// what a mark is: a landmark reef (flat on the sea), an island or a pin (billboards, bigger in the overview), a name
// board (flat on the sea)
enum class Kind { Reef, Island, Pin, Board };
// A picture the chart lays over the sea, upright (the chart's up), `width` x `height` world units around `at` (width 0:
// the picture's own shape).
struct Mark {
    std::string art;                     // a texture under Resources/UI/, without ".uasset"
    std::array<std::uint32_t, 4> cell{}; // its region: x, y, w, h (w 0: all of it)
    Vec2 at{};
    float width{}, height{}, opacity = 1;
    Tint tint{};
    Kind kind{};
};
// a save's marks at a zoom `level` (1..3), bottom to top as the game sorts them: the landmark reefs, the islands, the
// hint icons, the name boards; `lang` is the module's language (the title logo's)
std::vector<Mark> Marks(const Data& data, const State& state, int level, std::string_view lang);
// a mark's picture coloured as the chart shows it
MlbArt::Image Tinted(const MlbArt::Image& picture, Tint tint);

// how far along a current a world point lies (its nearest point on the current)
float DistanceAlong(const MlbTables::DriftLine& line, Vec2 world);
// the current a tap at a world point picks, as the game's chart cursor does: one whose loop holds the point or whose
// band passes within `reach` world units, the nearest band first (empty: none; found currents only)
std::string LineAt(const Data& data, const State& state, Vec2 world, float reach);
// the way the ship would sail from `at` world units along the current `from` (currents are sailed forward) to the
// current `to`: through usable connections, the shortest in world units; the world points it passes (empty: no way, or
// already there). `connects` given: the game's own plan, the connections in order.
std::vector<Vec2> Route(const Data& data, const State& state, std::string_view from, float at, std::string_view to,
                        const std::vector<std::string>* connects = nullptr);
// a mark laid on a chart picture at the picture's own scale
void Lay(MlbArt::Image& chart, const Mark& mark, const MlbArt::Image& picture);

// The way to a picked current lit up as the game's chart lights a planned route: the picked current white all round, the
// route a faint yellow until the trip is confirmed, then glowing. A world box: x down (its top is x1), y across.
struct Box {
    float x0{}, x1{}, y0{}, y1{};
};
// the box the light covers, glow included (none: nothing to light; `route` from Route, may be empty)
std::optional<Box> GlowBox(const Data& data, std::span<const Vec2> route, std::string_view picked);
// the light over `box`, `px` picture pixels per world unit
MlbArt::Image Highlight(const Data& data, std::span<const Vec2> route, std::string_view picked, bool trip, const Box& box,
                        float px);

} // namespace MlbChart
