// SPDX-License-Identifier: GPL-3.0-or-later
// The island map. The game keeps one mini-map per island: 256 x 256 squares of two bytes each, one
// square for 8 x 8 blocks of the world. Layout from public research (Sapphire645's minimap tools,
// turtle-insect's save editor). Every picture here is drawn from scratch; no game art is used.
#pragma once
#include "core/mods/modules/dsmod_module_sdk.h"
#include <array>
#include <vector>

namespace dqb2 {
using namespace dsmod_sdk::int_types;

inline constexpr int MapSide = 256, MapSquares = MapSide * MapSide;
inline constexpr std::size_t MapBytes = MapSquares * 2, MapStride = MapBytes + 4;
using Tiles = std::array<u16, MapSquares>;

enum class Deco : u8 { None, Trees, Palms, Room, Hill };
struct Tile {
    u16 kind{}; // 0-2 water, 3-25 ground, 26 and up water with a drawn shore
    Deco deco{};
    bool seen{};
};
Tile Decode(u16 raw);
bool IsWater(u16 kind);

// The square part of the map worth showing: everything that is not open sea, with a margin.
struct MapView {
    int x{}, y{}, side{};
    bool operator==(const MapView&) const = default;
};
MapView FitView(const Tiles& tiles);
bool LooksLikeMap(const Tiles& tiles); // used before trusting bytes found in memory

struct Picture {
    int side{};
    std::vector<u8> rgba;
};
Picture PaintMap(const Tiles& tiles, const MapView& view);
} // namespace dqb2
