// SPDX-License-Identifier: GPL-3.0-or-later
// DRAGON QUEST MONSTERS: The Dark Prince (0100A77018EA0000), update 1.0.6: where each area's map picture lies in the game's files and
// how it sits in the world. Numbers and object names only; the pictures are read from the player's own files at run time.
#pragma once

#include <cstdint>

namespace dqmdp {

struct Pin { ///< one picture in a map file (offsets into the archive's unpacked data)
    std::uint32_t at, bytes, width, height;
    std::uint8_t block, block_height; ///< ASTC block side; gobs per block
};
struct Part { ///< one picture on a map: centre from the frame's centre and size, in metres
    float x, y, w, h, degrees;
    std::int16_t pin;
    std::int8_t season, floor; ///< -1 = every season; 0 = every floor
    std::int16_t name;         ///< -1 = the ground, otherwise the object the story may hide
};
enum class PointKind : std::uint8_t { Exit, Inn, Bank, Shop, Travel, Ladder, Season, Other };
struct Point {
    float x, y;
    std::uint8_t kind;
    std::int8_t season, floor;
    std::int16_t name;
};
struct Map {
    int id;           ///< the game's eMap value
    const char* file; ///< romfs:/Data/StreamingAssets/AB/2d/map/<file>
    float cx, cz, size;       ///< the square picture frame in world metres
    float x0, z0, x1, z1;     ///< the area's own bounds
    int part, parts, point, points, floors;
    bool fog;                 ///< the game hides what has not been explored
};

const Map* FindMap(int id);
extern const Pin* const kPinTable;
extern const Part* const kPartTable;
extern const Point* const kPointTable;
extern const char* const* const kNameTable;

} // namespace dqmdp
