// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: what the map shows each tick, from the hub, Geralt and the map's view.
//
// The map has one area, "hub": the current hub's square scaled to [-0.5, 0.5]^2 (world / size),
// so every hub shares one tile grid and the manifest's overlay slots fit them all. The base
// picture is BaseSide across; past that the module picks one detail level from the view
// (the coarsest whose 512-texel tiles are stretched no more than MaxMagnify) and names only the
// tiles in view at that level and at the detail level before it (drawn underneath while the
// finer ones load). Pins: those in view, at most PinSlots. The home view (the map's view before a
// pinch) holds still while Geralt walks around its middle, so the runtime redraws only his arrow.
#pragma once
#include "w3_art.h"
#include "w3_reader.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace w3 {

inline constexpr double FollowRadius = 300.0; // world units around Geralt in the home view
inline constexpr std::uint32_t TileTexels = 512;
inline constexpr double MaxMagnify = 1.5;
inline constexpr std::size_t PinSlots = 400;
inline constexpr const char* AreaName = "hub";

/// The map as last drawn ("@map_view_*:hub"): centre and canvas px per unit, widget size.
struct View {
    double cx{}, cy{}, ppw{}, w{}, h{};
};
struct Planned {
    std::string area, base;
    double me_x{}, me_y{}, yaw{};
    std::array<double, 4> home{}; // x0, y0, x1, y1: FollowRadius around Geralt
    struct Overlay {
        std::string name, key;
    };
    std::vector<Overlay> overlays; // coarse first
    struct PinOut {
        double x{}, y{};
        std::string icon;
    };
    std::vector<PinOut> pins;
};
using Home = std::array<double, 4>; // x0, y0, x1, y1

inline constexpr double MarkerStepPx = 2.0;  // map px Geralt moves before his arrow does
inline constexpr double MarkerStepDeg = 4.0; // degrees he turns before his arrow does
inline constexpr std::uint64_t MarkerMinMs = 250; // the arrow changes at most 4 times a second
struct Marker {
    double x{}, y{}, yaw{};
    std::uint64_t at_ms{}; // when this place and facing were taken, in ms
};
/// Geralt's arrow as published. Each change of the bottom screen is a whole-screen copy and
/// upload in the host, so the arrow keeps its last place and facing until he has moved
/// MarkerStepPx on the map (ppw: the view's px per hub width) or turned MarkerStepDeg, and changes
/// at most once every MarkerMinMs (on horseback or zoomed in, 2 px come many times a second); with
/// no last arrow or no view drawn yet, it is where he is.
Marker SteadyMarker(const std::optional<Marker>& last, const Marker& now, std::optional<double> ppw);

std::string OverlayName(int level, int x, int y); // "w3.ov.<L>.<x>.<y>"
/// last_home: the home view published last tick. It is kept while Geralt stays in its middle half
/// (a still view redraws only his arrow, not the whole map); otherwise it is re-centred on him.
Planned Plan(const HubArt& art, const Pose& geralt, const std::optional<View>& view,
             const std::optional<Home>& last_home = std::nullopt);

} // namespace w3
