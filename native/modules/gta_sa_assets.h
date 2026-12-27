// SPDX-License-Identifier: GPL-3.0-or-later
// Grand Theft Auto: San Andreas - The Definitive Edition 1.0.8: the radar map, icons, lettering and district names, decoded at
// run time from the player's own pakchunk0-Switch.pak. The package ships none of them; gta_sa_pins.inc says where they are.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace gta_sa {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using s16 = std::int16_t;

inline constexpr int kMaterials = 17;

/// Reads part of the pak: true when all of it was read.
using PakRead = std::function<bool(u64 offset, void* out, std::size_t size)>;

/// The map's triangles, in drawing order, with lists of the ones that touch each tile.
struct RadarMap {
    struct Level {
        u32 side = 0, n = 0;           ///< tile side in metres, tiles per row
        std::vector<u32> start, list;  ///< triangles of tile t: list[start[t]] to list[start[t + 1] - 1]
    };
    std::vector<s16> points;  ///< six per triangle, in decimetres
    std::vector<u8> material;
    std::array<Level, 2> levels;
};

/// A letter (fill and outline coverage, two bytes per pixel) or a picture (RGBA).
struct Glyph {
    int w = 0, h = 0, advance = 0;
    bool picture = false;
    std::vector<u8> pixels;
};
using Glyphs = std::unordered_map<std::string, Glyph>;

struct District {
    float x0, y0, x1, y1;
    std::string key;  ///< the game's text key
};

struct Image {
    int w = 0, h = 0;
    std::vector<u8> rgba;
};

bool LoadMap(const PakRead& read, RadarMap& map);
bool LoadLettering(const PakRead& read, Glyphs& glyphs);  ///< letters, the waypoint and the steering wheel
bool LoadWeapon(const PakRead& read, int weapon, Glyph& out);
bool LoadBlip(const PakRead& read, int blip, Image& out);  ///< 56 x 56
bool LoadDistricts(const PakRead& read, std::vector<District>& out);
/// The names of the districts in one of the game's languages (English for a missing one, or when the lettering does not cover
/// it).
bool LoadNames(const PakRead& read, std::string_view locale, const std::vector<District>& districts,
               std::vector<std::string>& out);

}  // namespace gta_sa
