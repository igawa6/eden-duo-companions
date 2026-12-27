// DRAGON QUEST XI S: the monsters beaten so far, as in the game's own book (dq11_bestiary.inc: numbers and ids only). Their names, what
// the game says about them and their values are read at run time from the player's own game files; how many were beaten comes from the
// running game (read-only).
//
// A row of the monster table: its family +92 (a byte), then level +93, HP +105, MP +109, agility +113, attack +125, defence +129, 42
// (how many follow) +153, and what it takes from each element in percent +161 (seven floats, fire to light).
// A row of the drop table: EXP +12, gold +20, how rare the two things it may leave are (1 in ...) +32 and +44.
#pragma once

#include <array>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "dq11_battle.h"
#include "dq11_items.h"
#include "dq11_pak.h"

namespace dq11 {

struct BookEntry {
    const char* id;
    u32 name_at, about_at;       ///< its texts in the decoded kBookText
    u32 row_at, drop_at;         ///< its rows in the decoded kMonsterTable and kDropTable
    std::int16_t by_name;        ///< its place by name
    std::int16_t common, rare;   ///< what it may leave: indexes into kItems, kNoItem
    std::uint16_t first;         ///< where it lives: into kLivesIn,
    u8 lives[3];                 ///< so many for each act
};
#include "dq11_bestiary.inc"

inline constexpr const char* kFamilies[]{"Slime", "Dragon", "Demon", "Material", "Undead", "Elemental", "Humanoid", "Machine", "Bird", "Nature", "Beast", "Mysterious"};

struct MonsterStats {
    int family = 0; ///< into kFamilies
    int level = 0, hp = 0, mp = 0, agility = 0, attack = 0, defence = 0, exp = 0, gold = 0;
    int common_odds = 0, rare_odds = 0; ///< 1 in so many; 0: none
    std::array<int, kElements> takes{};
};
/// Its place in kMonsters, -1 if it is not in the book.
int FindMonster(std::string_view id);

/// The values of kMonsters[monster], or nothing if the tables are not as expected.
std::optional<MonsterStats> StatsOf(std::span<const u8> table, std::span<const u8> drops, int monster);

/// How many of each of kMonsters were beaten; nothing if it cannot be read.
std::optional<std::vector<int>> ReadBeaten(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names);

enum BookOrder { kInOrder, kByFamily, kByName, kMostBeaten, kBookOrders }; ///< the page's headings
/// Those beaten at least once, into kMonsters. `families`: per kMonsters, for kByFamily; without it that order is the book's.
std::vector<int> ListBook(const std::vector<int>& beaten, BookOrder order, std::span<const u8> families);

/// Where it lives, into kPlaceTitleAt, each once, as far as act 1, 2 or 3 (`acts`).
std::vector<int> PlacesOf(int monster, int acts);

/// How much more or less than usual an element hurts, of `percent`: "+25%", "-50%", "Immune", or a dash for as usual.
std::string ElementValue(int percent);

} // namespace dq11
