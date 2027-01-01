// SPDX-License-Identifier: GPL-3.0-or-later
// DRAGON QUEST MONSTERS: The Dark Prince (0100A77018EA0000): puts an area's map picture together and hides unexplored ground.
#pragma once

#include <string_view>

#include "dqmdp_bundle.h"
#include "dqmdp_maps.h"

namespace dqmdp {

struct Image {
    u32 width{}, height{};
    std::vector<u8> rgba; ///< straight RGBA8, top row first
};

/// What the picture thread needs to know, all of it in the image key: "<map>/<season>/<floor>/<hidden>/<fog>".
struct PictureKey {
    int map = -1, season = 0, floor = 0;
    std::vector<bool> hidden;     ///< per part of the map
    std::optional<std::vector<bool>> seen; ///< explored grid, column by column; nothing = no fog here
    int columns = 0, rows = 0;    ///< the grid's zero point (cells left of / below world 0)
    int wide = 0, high = 0;       ///< the grid's size
    bool operator==(const PictureKey&) const = default;
};
std::string WriteKey(const PictureKey& key);
std::optional<PictureKey> ReadKey(std::string_view text);

inline constexpr float kFogCell = 20.f; ///< metres between two cells of the explored grid

/// Draws `part` (bottom row first, as Unity stores it) over `out`, whose square frame is `size` metres.
void DrawPart(Image& out, float size, const Part& part, const Image& picture);

/// Clears everything farther than about 18 m from an explored cell; the game does the same.
void HideUnexplored(Image& out, const Map& map, const PictureKey& key);

/// How visible a spot is, 0..1.
float Visible(const PictureKey& key, float world_x, float world_z);

struct Bounds {
    float x0, z0, x1, z1; ///< world metres
};
/// What the map shows before the player zooms: the explored ground, or the whole area where nothing is hidden.
Bounds ViewOf(const Map& map, const PictureKey& key);

/// Is this part of the map drawn for the key's season and floor and not hidden?
bool PartShown(const Map& map, int index, const PictureKey& key);

} // namespace dqmdp
