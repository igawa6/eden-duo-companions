// DRAGON QUEST XI S: what the party has, from the running game (read-only). dq11_items.inc holds numbers and ids only: an item's name,
// what the game says about it and its picture are read at run time from the player's own game files.
//
// UE 4.18, offsets found live (December 2026):
//   GameInstance → ItemManager +0x130: the item table (a DataTable) +0x38; its bags +0x128, 0x30 apart: 0 to 7 what each companion
//   carries, 8 the common bag, 9 the equipment bag, 10 key items, 11 recipe books: {pointer, count} to 16-byte shared pointers
//   A shared pointer's object: the item +0x10 (FName), how many +0x18, worn in slot +0x20 (0: not), its category +0x24
//   DataTable: rows +0x40 {pointer, count}: 24 bytes each, {FName, pointer to the row, ...}
//   A row: attack +0x98, defence +0x9C, then what it adds +0xB8: strength, resilience, deftness, agility, might, mending, max HP, max MP, charm
#pragma once

#include <array>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "dq11_world.h"

namespace dq11 {

struct ItemEntry {
    const char* id;
    u32 name_at, text_at; ///< its name and its description, in the decoded kItemText
    std::uint16_t ui;     ///< its picture: index into kUi
};
#include "dq11_items.inc"

/// A companion's nine values in the game's order, then the two it makes of them.
enum Value { kStrength, kResilience, kAgility, kDeftness, kCharm, kMight, kMending, kMaxHp, kMaxMp, kAttack, kDefence, kValues };
inline constexpr int kNoItem = -1, kUnknownItem = -2; ///< none; one that is not in kItems

/// An FName as the game keeps it: "W_SWD_1045" is the name W_SWD and the number 1045 + 1, "W_SWD_0045" a name of its own.
struct GameName {
    std::uint32_t name = 0, number = 0;
    bool operator==(const GameName&) const = default;
};
/// Index into kItems, kNoItem for "None" or kUnknownItem.
int FindItem(std::string_view id);
int ItemOf(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, GameName name);

enum ItemKind { kUsable, kEquipment, kMaterial, kKeyItem, kRecipeBook, kItemKinds };
struct Held {
    int item = kUnknownItem; ///< index into kItems
    int count = 0;
    int owner = -1;          ///< which companion carries it, -1: the bag
    bool worn = false;
    GameName name;
    int bag = -1, index = 0; ///< the game's own bag, and the place there
};
using Bags = std::array<std::vector<Held>, kItemKinds>;
/// Everything there is, by kind: what is in the bags in the game's order, then what each of `members` (0..7) carries. Nothing while
/// it cannot be read.
std::optional<Bags> ReadBags(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, std::span<const int> members);

/// Where the rows of the game's item table are, looked up once.
struct ItemRows {
    u64 data = 0;
    int count = 0;
    std::map<std::pair<std::uint32_t, std::uint32_t>, u64> at;
};
/// What an item adds to each value when worn; nothing if it cannot be read.
std::optional<std::array<int, kValues>> ReadItemValues(const MemRead& read, u64 main_base, ItemRows& rows, GameName name);

} // namespace dq11
