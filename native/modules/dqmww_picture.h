// SPDX-License-Identifier: GPL-3.0-or-later
// DRAGON QUEST MONSTERS: The Withered World (01000F1021FB0000): turns the area picture the game has in memory into 16 tiles and hides the
// ground the player has not uncovered. Everything here is measured in the picture: 0..1 from its left and top edge.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dqmww {

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

struct Image {
    u32 width{}, height{};
    std::vector<u8> rgba; ///< straight RGBA8, top row first
};

// --- The console's picture format: ASTC 6 x 6 in block-linear order --------------------------------------------------------------------
inline constexpr u32 kBlock = 6;      ///< pixels to a side of an ASTC block
inline constexpr u32 kLargest = 2048; ///< a bigger picture is halved until it fits

/// How many 8-row gobs the console stacked, judging by the picture's size in memory; nothing if the size makes no sense.
std::optional<u32> BlockHeight(u32 blocks_wide, u32 blocks_high, u64 bytes);

/// 16-byte blocks from block-linear (gobs of 64 x 8 bytes, `block_height` gobs high) to row order; nothing if `in` is short.
std::optional<std::vector<u8>> Untile(std::span<const u8> in, u32 blocks_wide, u32 blocks_high, u32 block_height);

using Decoder = std::function<bool(u32 width, u32 height, const u8* in, std::size_t in_size, u8* out, std::size_t out_size)>;
/// The whole picture from `tiled`, decoded strip by strip and halved while a side is longer than `largest`.
std::optional<Image> DecodePicture(const Decoder& decode, std::span<const u8> tiled, u32 width, u32 height, u32 largest = kLargest);

// --- Explored ground --------------------------------------------------------------------------------------------------------------------
inline constexpr int kCells = 100; ///< the game keeps 100 x 100 squares per area
using Cells = std::vector<bool>;   ///< row by row; empty = this area hides nothing

/// How clearly a spot shows, 0..1. `reach` = the radius of the game's round brush, in squares.
float Visible(const Cells& cells, float reach, float x, float y);

// --- Tiles ------------------------------------------------------------------------------------------------------------------------------
inline constexpr int kAcross = 4, kTiles = kAcross * kAcross;

/// All the picture thread needs, as text: "<generation>/<tile>" or "<generation>/<tile>/<reach in hundredths>/<squares near the tile>".
struct TileKey {
    int generation = 0, tile = 0;
    float reach = 0;
    Cells cells;
};
std::string WriteTile(int generation, int tile, float reach, const Cells& cells);
std::optional<TileKey> ReadTile(std::string_view text);

/// False if nothing of the tile is uncovered: then it is never even asked for.
bool TileSeen(int tile, float reach, const Cells& cells);

Image CutTile(const Image& picture, const TileKey& key);

// --- View -------------------------------------------------------------------------------------------------------------------------------
struct Box {
    float x0 = 0, y0 = 0, x1 = 1, y1 = 1;
    bool operator==(const Box&) const = default;
};
/// The part of the picture that is drawn at all (most of it is empty around the area).
Box ContentOf(const Image& picture);

/// What the map shows before the player zooms: the uncovered ground, or everything drawn where nothing is hidden.
Box ViewOf(const Cells& cells, float reach, const Box& content);

} // namespace dqmww
