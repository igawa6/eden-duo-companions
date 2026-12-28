// SPDX-License-Identifier: GPL-3.0-or-later
// OCTOPATH TRAVELER companion: what there is on the map the party is on. The tables come from the player's own game files and are
// only joined here; the rules are the game's own (when somebody is there, how a path action's chance is worked out).
#pragma once

#include <map>
#include <string>
#include <vector>

#include "ot1_data.h"

namespace ot1 {

enum class Act { Purchase, Steal, Challenge, Provoke, Guide, Allure, Inquire, Scrutinize, Count };
extern const char* const kActLabels[int(Act::Count)];  // the game's names for them
extern const char* const kActIcons[int(Act::Count)];

struct PathAction {
    int character = 0;
    Act act = Act::Count;
    enum Result { Sure, Chance, Level, Nothing, Known, Refused, Down } result = Sure;
    int need = 0;              // the level it takes
    int low = 0, high = 0;     // percent; different when it depends on the item
    bool Possible() const { return result == Sure || result == Chance; }
    bool operator==(const PathAction&) const = default;
};
struct Carried {
    int item = -1, price = 0, chance = -1;  // the thief's chance, -1 without one
    bool buy = false, steal = false;
    bool operator==(const Carried&) const = default;
};
struct Person {
    std::string name;
    bool indoors = false, down = false;
    std::vector<PathAction> actions;  // of the travelers in the party
    std::vector<Carried> carries;     // what is left
    bool Possible() const;
    bool operator==(const Person&) const = default;
};
struct Box {
    enum Kind { Chest, Locked, Hidden } kind = Chest;
    int item = -1, count = 0;  // no item: money
    bool opened = false, indoors = false;
    int number = 0;            // among this map's
    float x = 0, y = 0, z = 0;
    bool operator==(const Box&) const = default;
};
// How to get from where the player stands to a chest, in a straight line and as the game's screen shows it.
constexpr int kTurns = 16;  // directions: 0 is up, then clockwise
struct Way {
    int turn = -1;   // -1: nobody knows where the player is
    int steps = 0;   // tiles of the map
    int height = 0;  // 1: higher up, -1: lower down
    float right = 0, down = 0;  // the same in steps, for the radar
    bool Here() const { return turn >= 0 && steps <= 1 && !height; }
};
Way WayTo(const Standing& me, const Box& to);
enum class Trade { Armorer, Provisioner, General, Inn, Tavern, Count };
struct Store {
    std::string name;
    Trade trade = Trade::General;
    std::vector<std::pair<int, int>> goods;  // item id, price
    bool operator==(const Store&) const = default;
};
struct Area {
    bool known = false;  // the save has been read
    std::string objective;
    int danger = 0;      // the level of the enemies here; 0: none
    int standing = -1;   // the party's reputation in this town; -1: not a town
    std::vector<Box> boxes;
    bool all = true;     // every chest; else only what the party has opened or was told about
    std::vector<Store> stores;
    std::vector<Person> people;
    void HideUnopened();
    int Chests(bool opened) const;  // how many, but for hidden items
    const Box* BoxOf(int number) const;
    uint64_t Hash() const;
    bool operator==(const Area&) const = default;
};
struct AreaRow {
    enum Kind { Boxes, Store, Person } kind = Boxes;
    int index = 0;
};
std::vector<AreaRow> RowsOf(const Area& a);

class Areas {
public:
    bool Load(const GameFiles& files, const Data& data, std::string& err);
    // The townsfolk of a map, by their number in the save.
    std::vector<int> PeopleOf(const std::string& level_name) const;
    Area At(const Data& data, const GameState& s, const World& w) const;
    // Whose story is being played (0: nobody's) and what to do now, from the save's story flags.
    std::pair<int, std::string> Purpose(const World& w) const;
    size_t count() const { return maps_.size(); }

private:
    struct Goods { int item, price, need_flag, need_item, steal_level; bool buy, steal; };
    struct Offer { bool sure = false, chance = false; int level = 0, lock = 0; double base = 0; bool there = false; };
    struct Folk {
        std::string name;
        int id = 0, scenario = 0, start = 0, end = 0;
        bool indoors = false, trusting = false;  // trusting: whatever the town thinks of the party
        Offer trade, lead, fight, hear;
        std::vector<Goods> carries;
    };
    struct Thing {
        int number = 0, scenario = 0, start = 0, end = 0;
        Box box;
    };
    struct Shop {
        std::string name;
        Trade trade = Trade::General;
        std::vector<Goods> goods;
        int scenario = 0, start = 0, end = 0;  // a peddler's
    };
    struct Zone {
        int start = 0, end = 0;
        std::vector<std::pair<int, int>> danger;  // from this progress on, this level
    };
    struct Map {
        std::vector<Folk> people;
        std::vector<Thing> things;
        std::vector<Shop> shops;
        std::vector<Zone> zones;
        int town = 0;
    };
    struct Hint { int start, end; std::string text; };
    struct Town { int item[6]{}, bonus[6]{}; };
    bool Here(const World& w, int id, int scenario, int start, int end) const;
    int StealChance(int difference) const;
    std::map<std::string, Map> maps_;
    std::map<int, std::vector<Hint>> hints_;  // by character
    std::map<int, int> playing_;              // character -> the flag that is set while their story is played
    std::map<int, Town> towns_;
    struct { double over[3]{}, under[3]{}, even = 0; int over_by[3]{}, under_by[3]{}; } steal_;
};

} // namespace ot1
