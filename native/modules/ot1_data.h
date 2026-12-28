// SPDX-License-Identifier: GPL-3.0-or-later
// OCTOPATH TRAVELER companion: what the pages need from the game's own tables, and the game's own arithmetic on it.
#pragma once

#include <array>
#include <map>
#include <string>
#include <unordered_map>

#include "ot1_files.h"
#include "ot1_reader.h"

namespace ot1 {

using Stats = std::array<int, kStats>;  // in the order of kStatNames

enum class PlaceKind { Town, Field, Dungeon, Other };
struct Place {
    std::string name, region;
    int area = -1;  // 0 to 7, the order of LevelTable's AreaID
    PlaceKind kind = PlaceKind::Other;
    std::string level_name;  // LevelTable's LevelName, to check the level id read from memory
};
struct Character {
    std::string name;
    Stats rate{};  // percent
    int job = -1;
    std::string symbol;  // the label of the traveler's emblem
};
struct Skill {
    std::string name, detail;
    int icon = 0;       // 0 none, 1 attack, 2 magic, 3 healing, 4 help, 5 hindrance
    int cost = 0;       // SP
    bool last = false;  // the job's divine skill, a secret until all the others are learned
};
struct Job {
    std::string name;
    Stats rate{};
    int icon = 0;  // the number in the game's job icons
    std::vector<Skill> skills;
    std::vector<int> price;            // JP for the next skill, by how many are learned
    std::array<bool, 6> weapons{};     // which of the first six slots it can fill
    // JP for the next skill, 0 when all are learned
    int NextPrice(uint16_t learned) const;
};
enum class Pocket { Items, Materials, Valuables, Gear, Information, None };
constexpr int kPockets = 5;
struct Item {
    std::string name, detail;  // the detail has its lines split by '\n'
    Stats bonus{};
    std::string icon;  // a label of `icons`
    Pocket pocket = Pocket::None;
    int sort = 0, sells = 0, costs = 0;
    std::string row;       // its row in ItemDB
    uint8_t heals = 0;     // of Heals: only for what the game's menu uses up on the spot
    bool everyone = false;  // the whole party at once
    int slot = -1;          // where equipment is worn, by kSlotNames; the first of the two for accessories
    bool nothing = false;   // the game's stand-in for an empty hand
};
// Something in the bag that a traveler could wear in one place.
struct Piece {
    int id = 0, free = 0;  // free: how many nobody wears
    bool worn = false;     // it is what is worn there now
    int by = 0;            // else the character who wears one, 0 for nobody
};
enum Heals : uint8_t { kHealsHp = 1, kHealsSp = 2, kRevives = 4 };
struct Enemy {
    std::string name, texture;
};
struct Grow {
    int next = 0, total = 0;
    Stats base{};
    double lure = 0, search = 0;  // how good a level is at two of the path actions
};

class Data {
public:
    bool Load(const GameFiles& files, const std::string& language, std::string& err);
    const std::string& Text(const std::string& label) const;

    const Place* PlaceOf(int level) const;
    // The place of a level id and the level name read next to it: the id only counts when both agree, else the name decides.
    const Place* PlaceAt(int level, const std::string& level_name) const;
    const Character* CharacterOf(int id) const;
    const Job* JobOf(int id) const;
    const Item* ItemOf(int id) const;
    const Enemy* EnemyOf(int id) const;

    // LibCharacter.GetPlayerParameterByID plus the armour's bonus (ItemFunction.GetAllArmorEffectParamsByStructure): the same
    // whole-number steps in the same order.
    int Maximum(const Member& m, int stat) const;
    // Experience still needed for the next level, and how far along this level is (0..1). 0 and 1 at the last level.
    int ToNextLevel(const Member& m, float& part) const;
    // The slots a traveler has: the weapons of both jobs (and any other that is held), then the armour.
    std::vector<int> SlotsOf(const Member& m) const;
    const Item* Worn(const Member& m, int slot) const;    // null for nothing
    bool CanWear(const Member& m, int slot) const;        // LibCharacter.CanCharacterEquipToPart
    std::vector<Piece> PiecesFor(const GameState& s, const Member& m, int slot) const;  // in the bag's order
    // One pocket of the bag in the game's order: item id, how many.
    std::vector<std::pair<int, int>> PocketOf(const GameState& s, Pocket pocket) const;
    // Whether an item would do anything for a traveler now (LibAilment.Menu_CheckUseAilmentType); the game itself decides.
    bool Helps(const Item& item, const Member& m) const;
    const std::string& Icon(const std::string& label) const;  // a texture's path under UI/

    std::map<int, Place> places;
    std::map<int, Character> characters;
    std::map<int, Job> jobs;
    std::unordered_map<int, Item> items;
    ByName<int> item_rows;  // ItemDB's row -> item id
    std::unordered_map<int, Enemy> enemies;
    ByName<std::string> ability_names, ability_details;
    ByName<int> ability_costs;  // SP, before anything the traveler wears or knows makes it less
    std::map<int, Grow> grow;
    std::unordered_map<int, std::pair<int, int>> support_bonus;  // ability id -> stat, amount
    std::unordered_map<int, std::string> ability_rows;           // ability id -> its row
    int swap_skill = -1;  // the support skill that swaps the physical and the elemental attack
    std::unordered_map<std::string, std::string> icons;

private:
    ByName<std::string> texts_;
};

extern const char* const kRegionFiles[8];  // the area emblems' names

} // namespace ot1
