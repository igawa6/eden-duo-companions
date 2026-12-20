// SPDX-License-Identifier: GPL-3.0-or-later
// FINAL FANTASY RESONANCE: where the game's pickups lie (Switch update 1.0.1), for the map's spoilers. The game shows none of them
// on its own maps; the companion shows them only when the player turns on the matching spoiler (and those already collected).
#pragma once

#include <cstddef>
#include <cstdint>

namespace ffr {

// The picture a pickup's pin shows (the game's menu icon for it where there is one)
enum class LootIcon : uint8_t {
    Item, Potion, Sword, Bow, Hammer, Book, Whip, Gun, Rod,
    LightArmor, HeavyArmor, Robe, Accessory, Scroll, Throwing, Bomb,
    Feather, Key, Material, Tablet, Vision, Gil, Pot, Count,
};

// What kind of pickup it is (each belongs to one of the map's spoiler switches: LootSpoiler)
enum LootKind : unsigned {
    kGroundItems = 1u << 0,       // an item on a floor
    kEquipmentPickups = 1u << 1,  // a piece of equipment on the world map
    kTreasureChests = 1u << 2,
    kTabletShards = 1u << 3,
    kRadarTreasure = 1u << 4,     // buried, found with the Mysidia Radar
    kVisionCrystals = 1u << 5,
    kMagicPots = 1u << 6,
    kWorldGroundItems = 1u << 7,  // an item on the world map
    kRewards = 1u << 8,           // an event's or a boss's reward (no spot on a map: its place's, with how it is won)
};

// World coordinates are the companion's land axes. Floor coordinates are 0..1 of the capture's square, left to right and top to
// bottom.
struct Collectible {
    float x, y;
    LootKind kind;
    int item;                 // its name in the game's text (LootName): an item, equipment or Vision id, -(a unit's id), 0 gil alone
    LootIcon icon;
    uint16_t amount = 1;
    uint8_t radar_level = 0;  // the Mysidia Radar's upgrade it needs (radar treasures)
    bool katana = false;      // (the greatsword's icon, a katana for whom can equip it)
    uint16_t save_id = 0;     // the world pickup's actor id, or the radar treasure's completion flag: its collected state
    uint16_t gil = 0;         // a chest of gil: how much (with an item: one or the other)
};

// A chest of the game's treasure table (MAP_GIMMICK_TREASURE_BOX_DATA): the save map that keeps its box (not always the map it lies
// on) and its ID there, the box's id in the save; id -1: none (a chest the table does not hold)
struct ChestRef {
    int map = 0, id = -1;
};

// A pickup in a town or dungeon: the map and the capture (one floor's picture) it lies on. Capture "": no spot on the maps (a
// chest of the treasure table not pinned, a reward): its place's alone, its x and y unused.
struct FloorCollectible {
    int map_id;
    const char* capture;
    Collectible item;
    int shard_index = -1;  // a Tablet Shard: its index among the 99 (the same shard can lie on several story variants of a map)
    ChestRef chest{};
    const char* how = nullptr;  // a reward: how it is won
};

// Each Tablet Shard on the world map, by its area's entrance: the shard's own floor, and its pickup's id on that floor's save map
struct WorldShardPin {
    float x, y;
    uint16_t pickup_id;
    const FloorCollectible* floor;
};

#include "ffr_collectible_data.inc"

inline constexpr size_t kTabletShardCount = sizeof kWorldShardPins / sizeof kWorldShardPins[0];
inline constexpr unsigned kFirstRadarTreasureFlag = 704;  // the event flags marking the radar treasures dug up, in order
inline constexpr unsigned kRadarTreasureCount = 13;

}  // namespace ffr
