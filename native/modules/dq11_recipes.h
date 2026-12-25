// DRAGON QUEST XI S: the forging recipes the party knows and the mini medals, from the running game (read-only). No recipe is kept here:
// what each makes and takes is read from the game's own table while it runs.
//
// UE 4.18, offsets found live (December 2026):
//   GameInstance → RecipeBookManager +0x140: the recipes' table (a DataTable) +0x40; the recipes known +0x58: {pointer, count}, 0x20 bytes
//   each, the recipe's FName first
//   GameInstance → MedalManager +0x148: the rewards' table +0x38; the medals handed in +0x48
//   GameInstance → ItemManager +0x130: the bag the medals are in is its bag 12
//   This game's DataTable keeps its rows packed, as they are in the file, and unpacks each when it is first asked for:
//     unpacked +0x40 {pointer, count}: 24 bytes each, {FName, pointer to the row, ...}
//     packed   +0xA0 {pointer, count}: 32 bytes each, {FName, pointer to the bytes, how many, ...}; their names are indices into the
//     table's list of names +0xF0 {pointer, count}
//   A recipe: what it makes, then five times {what it takes, how many}. Unpacked +0x08 and +0x38, 0x10 apart; packed +0 and +0x2C, 12 apart
//   A place with nothing in it is named "None" or "-". Of the table's 590 recipes the game's 139 books teach 300; the rest are unfinished
//   A reward: the item and at how many medals. Unpacked +0x08, +0x10; packed +0, +8
#pragma once

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "dq11_items.h"

namespace dq11 {

struct Need {
    int item = kUnknownItem; ///< index into kItems
    int count = 0;
};
struct Recipe {
    int item = kUnknownItem; ///< what it makes
    GameName name;           ///< its name in the game
    std::vector<Need> needs; ///< at most five
};
struct Reward {
    int item = kUnknownItem;
    GameName name;
    int medals = 0; ///< at how many medals handed in
};
struct Crafts {
    std::vector<Recipe> recipes; ///< those known, by what they make (in kItems' order)
    std::vector<Reward> rewards; ///< every one, fewest medals first
    int medals = 0;              ///< mini medals in the bag
    int handed_in = 0;
};
/// What was read from the two tables: it does not change while the game runs.
struct CraftTables {
    std::map<std::pair<std::uint32_t, std::uint32_t>, Recipe> recipes; ///< by the recipe's FName
    std::vector<Reward> rewards;
};

/// Nothing while it cannot be read. A recipe that cannot be read is left out.
std::optional<Crafts> ReadCrafts(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, CraftTables& tables);

} // namespace dq11
