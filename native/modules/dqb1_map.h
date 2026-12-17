// SPDX-License-Identifier: GPL-3.0-or-later
// The island map. This game keeps no picture of the world, so one is drawn from the world itself:
// the top block of every square, its height, the water and the trees and things standing on it.
//
// World data: a grid of 48 x 48 chunks, three counts, then 32 x 32 x 32 one-byte blocks for each chunk
// (layout from turtle-insect's save editor and Sapphire645's chunk editor); the water layer and the
// packing of placed things were worked out from live memory. Every picture is drawn from scratch; no
// game art is used.
#pragma once
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include <array>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace dqb1 {
using namespace dsmod_sdk::int_types;

inline constexpr int ChunkSide = 32, Columns = ChunkSide * ChunkSide, MaxChunks = 700, GridCells = 48 * 48;
inline constexpr u64 HeadBytes = 0x120C, BlockBytes = 0x8000, WetBytes = 0x400, PlacedBytes = 0x1004;
inline constexpr u64 BlocksAt = HeadBytes, WetAt = BlocksAt + MaxChunks * BlockBytes, PlacedAt = WetAt + MaxChunks * WetBytes;

struct Grid {
    int wide{}, deep{}, count{}; // in chunks
    std::array<u16, GridCells> chunk{}; // 0xFFFF: open sea
    int At(int cx, int cz) const { return cx < 0 || cz < 0 || cx >= wide || cz >= deep || chunk[cz * wide + cx] == 0xFFFF ? -1 : chunk[cz * wide + cx]; }
    bool operator==(const Grid&) const = default;
};
bool ParseGrid(const u8* head, Grid& out); // false for anything that is not a loaded world

enum class Thing : u8 { None, Tree, BigTree, Palm, Cedar, Dead, Cactus, Bush, Flower, Rock, Roof, Door, Light, Banner, Made };
Thing Kind(u32 id);
// One chunk seen from above. A block of 0 means there is no ground there at all.
struct Top {
    std::array<u8, Columns> block{}, height{}, wet{};
    std::array<Thing, Columns> thing{};
    bool operator==(const Top&) const = default;
};
Top LookDown(const u8* blocks, const u8* wet, const u8* placed);

struct World {
    Grid grid;
    std::vector<Top> tops;
};
// Which 8 x 8 patches of the world belong to the stretch of land around one spot. Other islands
// stay off the map until the builder sets foot on them.
struct Land {
    int wide{}, deep{};
    std::vector<u8> patch; // 1 land, 2 the sea around it
    u8 At(int bx, int bz) const { const int x = bx >> 3, z = bz >> 3; return bx < 0 || bz < 0 || x >= wide || z >= deep ? u8{0} : patch[z * wide + x]; }
};
Land FindLand(const World& world, int bx, int bz);

struct MapView {
    int x{}, z{}, side{};
    bool operator==(const MapView&) const = default;
};
MapView FitView(const Land& land);
struct Picture {
    int side{};
    std::vector<u8> rgba;
};
Picture PaintMap(const World& world, const Land& land, const MapView& view);

// Keeps the picture up to date while the map page is open, a few chunks at a time.
class IslandMap {
public:
    void Forget(); // back at the title
    void Update(const EdenDsmodHostApi& h, u64 owner, float x, float z, bool open);
    void Publish(const EdenDsmodHostApi& h, float x, float z);
    bool Load(const std::string& key, Picture& out); // called from the host's picture worker

private:
    struct Sheet {
        int number{};
        MapView view;
    };
    struct Scene {
        World world;
        Land land;
        MapView view;
        int number{};
    };
    bool ReadChunk(const EdenDsmodHostApi& h, int index);
    u64 data{};
    World world;
    Land land;
    MapView view;
    int cursor{}, look_timer{}, since{}, wait{}, settle{}, count{}, near{};
    bool whole{}, dirty{}, ok{};
    std::vector<u8> blocks, wet, placed;
    Sheet next, shown;
    std::mutex lock; // for what the picture worker touches
    std::shared_ptr<const Scene> scene;
    int drawn{};
};
} // namespace dqb1
