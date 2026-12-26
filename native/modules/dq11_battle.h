// DRAGON QUEST XI S: the fight that is going on, from the running game (read-only). dq11_battle.inc holds numbers and ids only: names
// come from the game's memory, in the player's language, and pictures from the player's own game files.
//
// UE 4.18, offsets found live (December 2026):
//   Pawn (dq11_world.h) → Outer +0x20 (its level) → Actors +0xB0: one of them is the BP_BattleManager_C, there all the time
//   BattleManager: BattleStatus +0x4C0, BattleResultInfo +0x4C8, BattleCharacterManager +0x4D0, BattleTurnManager +0x4F0
//   BattleStatus: made ready +0x35, monsters have appeared +0x37, begun +0x38, over +0x39 (a byte each, all back to 0 once the
//   game's own result is closed), round +0x64
//   BattleResultInfo: how it ended +0x34 (1: won), EXP +0x40, gold +0x5C, items +0x60 {pointer, count}: 0x38 bytes each, {FName, ...}
//   BattleCharacterManager: the fighters +0x38 {pointer, count}; each: its character +0x38 (weak), has fled +0x45
//   BattleTurnManager: whose turn +0x34 (weak), who is still to come this round +0x50 {pointer, count}: 12 bytes each, {weak, ...}
//   A weak pointer: {index, serial} into the game's object list, *(main+0x7DF5720): 24 bytes each, {object, ..., serial +0x10}
//   A character: names +0x40, +0x50, +0x60 (the last with its capital), +0x72 which side, which of the eight +0x75, level +0x78,
//   HP +0x7C, MP +0x80, a monster's most HP and MP +0xA0 (a companion's: dq11_party.h), its letter +0xC0, EXP and gold it is worth +0xCC,
//   what it takes from each element in percent +0x1C8 {pointer, count} (floats; 1 to 7: kFire..kLight), its statuses +0x360 → +0x38
//   {pointer, count}; a monster's id +0x650 (FName, "M057_E001"), a guest's +0x660 ("GN00003"; +0x75 is then none of the eight)
//   A status: its id +0x38 (FName), turns left +0xEC (-1: always there, as from what is worn)
//   GameInstance → SaveData +0x100: how many of each monster were beaten +0x390 {pointer, count}: 24 bytes each, {FName, count, ...}
#pragma once

#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "dq11_items.h"

namespace dq11 {

struct StatusSign {
    const char* id;
    std::uint16_t ui; ///< its sign: index into kUi
};
struct MonsterDrop {
    const char* id;
    std::int16_t common, rare; ///< indexes into kItems, kNoItem
};
#include "dq11_battle.inc"

inline constexpr u64 kObjects = 0x7DF5720; ///< from main's base
inline constexpr int kMaxFoes = 8, kMaxFriends = 4; ///< the most the game has at a time
inline constexpr int kElements = 7;
inline constexpr const char* kElementName[kElements]{"Fire", "Ice", "Wind", "Lightning", "Earth", "Dark", "Light"};

struct Fighter {
    std::string name;
    int level = 0, hp = 0, mp = 0, max_hp = 0, max_mp = 0;
    std::vector<int> signs;      ///< of its statuses: indexes into kUi, each once
    int who = -1;                ///< a companion: which of the eight, -1: a guest
    int pep = -1;                ///< a companion's hidden points towards pepping up, 0 to 100 (carried from fight to fight); -1: not known
    bool pepped = false;         ///< pepped up now
    std::string id;              ///< a monster: "M057_E001"; a guest: "GN00003"
    // A monster:
    bool fled = false;
    std::array<int, kElements> takes{}; ///< percent of the damage of each element
    int exp = 0, gold = 0;
    int beaten = 0;              ///< how many of its kind were beaten before
};
struct Turn {
    bool foe;
    int index; ///< into Battle::foes or Battle::friends
};
struct Battle {
    std::vector<Fighter> foes, friends;
    std::vector<Turn> turns; ///< who acts now, if anyone, then who is still to come this round
    bool acting = false;     ///< whether the first of `turns` acts now
    int round = 0;
    bool over = false, won = false;
    int exp = 0, gold = 0;   ///< once it is won
    std::vector<int> items;  ///< what was left behind: indexes into kItems or kUnknownItem
};

/// Where the battle's objects are; kept by the caller from one read to the next.
struct BattlePlace {
    u64 manager = 0, cls = 0;
    u64 level = 0; ///< the level it is in
};
/// Looks for the battle manager in the hero's level; true once it is known. Reads some hundred objects when the level is a new one:
/// each area the game loads has its own manager.
bool FindBattle(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, BattlePlace& place);
/// For the log: the six flags of ReadBattle and how many fighters there are.
std::string BattleState(const MemRead& read, const BattlePlace& place);
/// The fight, from when its monsters are there until the game's own result is closed; nothing while there is none.
std::optional<Battle> ReadBattle(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, const BattlePlace& place);

/// "Slime A" and "Slime B" for monsters that share a name, by the game's letter or else in their order.
void AddLetters(std::vector<Fighter>& foes, const std::vector<int>& letters);
/// What a monster may leave behind, or nothing if it is not known; one that is a variant ("M005_E001_S01") as its own kind.
const MonsterDrop* DropsOf(std::string_view id);
/// Index into kUi, -1: the status has no sign.
int SignOf(std::string_view status);

} // namespace dq11
