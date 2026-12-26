// SPDX-License-Identifier: GPL-3.0-or-later
// OCTOPATH TRAVELER companion: the live game, read through Unreal Engine 4.18's own reflection.
// Only two addresses belong to a build (the name table and the object array). Every field is found by name in the running
// game's classes, so the layouts of its blueprints are never assumed. It only reads.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/mods/dsmod_module_abi.h"

namespace ot1 {

class Guest {
public:
    void Set(const EdenDsmodHostApi* h) { h_ = h; }
    bool Read(uint64_t a, void* out, size_t n) const { return h_ && a && n && h_->read_memory(h_->userdata, a, out, n) == EDEN_DSMOD_TRUE; }
    template <class T> T Get(uint64_t a, T def = T{}) const {
        T v;
        return Read(a, &v, sizeof v) ? v : def;
    }

private:
    const EdenDsmodHostApi* h_ = nullptr;
};

struct Field {
    uint32_t offset = 0, size = 0;
    std::string type;    // "IntProperty", "StructProperty", ...
    uint64_t inner = 0;  // the struct of a StructProperty (also as an array's item), else 0
    uint32_t item = 0;   // an array's item size
    uint8_t mask = 0;    // a BoolProperty's bit (offset is then its byte)
};
// The engine's names ignore case, and a running game may spell one the way it first met it ("Breakpoint" for "BreakPoint").
struct NoCase {
    bool operator()(const std::string& a, const std::string& b) const;
};
using Layout = std::map<std::string, Field, NoCase>;  // plain member name -> field, with the parents' members

struct Object {
    uint64_t addr = 0, cls = 0;
    uint32_t index = 0;
    explicit operator bool() const { return addr != 0; }
};

// The game's names, objects and class layouts.
class Engine {
public:
    bool Init(const EdenDsmodHostApi* host, const char* build_hex, std::string& why);
    void Set(const EdenDsmodHostApi* host) { g.Set(host); }
    std::string Name(uint64_t name_at);  // the FName stored at an address, "" when unreadable
    const std::string& ClassName(uint64_t cls);
    const Layout& Of(uint64_t strct);
    bool Alive(const Object& o) const;
    Object At(uint64_t addr) const;  // the object that is there, empty when there is none
    // A function of a class or of its parents, and what calling it takes.
    Object Function(uint64_t cls, const std::string& name);
    uint32_t ParamsSize(const Object& function) const;
    uint32_t StructSize(uint64_t strct) const;
    int32_t Count() const;
    // Looks at the next `budget` slots of the object array for the wanted classes; found[i] keeps the newest live instance.
    // "Class:Name" wants the one object of that name, which may be a class's default object.
    // True when the pass over the whole array has just ended.
    bool Scan(const std::vector<std::string>& classes, std::vector<Object>& found, int budget);
    std::string NameOf(uint32_t index, uint32_t number);
    Guest g;

private:
    uint64_t names_ = 0, objects_ = 0;
    int32_t next_ = 0;
    std::unordered_map<uint64_t, std::string> name_cache_, class_names_;
    std::unordered_map<uint64_t, Layout> layouts_;
    std::string Entry(uint32_t index);
};

// A struct or object in the guest with its layout: reads members by name, empty when there is no such member.
class View {
public:
    View() = default;
    View(Engine& e, uint64_t addr, uint64_t strct) : e_(&e), addr_(addr), l_(strct ? &e.Of(strct) : nullptr) {}
    explicit operator bool() const { return addr_ && l_ && !l_->empty(); }
    uint64_t addr() const { return addr_; }
    bool Has(const char* name) const { return Find(name) != nullptr; }
    uint64_t At(const char* name) const;  // where a member is, 0 without one
    int Int(const char* name, int def = 0) const;
    bool Bool(const char* name) const;
    std::string Name(const char* name) const;
    uint64_t Pointer(const char* name) const;
    View Struct(const char* name) const;
    View Object(const char* name) const;  // the object an ObjectProperty points to
    int Count(const char* name) const;    // an array's length (0 when it does not check out)
    View Item(const char* name, int i) const;
    uint64_t ObjectAt(const char* name, int i) const;
    std::vector<int> Ints(const char* name, int max) const;
    std::vector<uint8_t> Bytes(const char* name, int max) const;
    std::vector<View> Objects(const char* name, int max) const;
    std::vector<uint64_t> Pointers(const char* name, int max) const;  // as they stand, empty places too
    // One whole number of every item of an array of structs, read in one go.
    std::vector<int> Column(const char* name, const char* member, int max) const;
    // Two whole numbers of every item of an array of structs, read in one go.
    std::vector<std::pair<int, int>> Pairs(const char* name, const char* first, const char* second, int max) const;
    std::vector<View> MapValues(const char* name) const;  // byte key, aligned struct value
    std::vector<std::pair<int, int>> IntMap(const char* name, int max) const;  // whole number to whole number

private:
    const Field* Find(const char* name) const;
    Engine* e_ = nullptr;
    uint64_t addr_ = 0;
    const Layout* l_ = nullptr;
};

constexpr int kSlots = 11;  // the save's equipment, in the order of kSlotNames
extern const char* const kSlotNames[kSlots];
constexpr int kJobs = 12;
constexpr int kStats = 12;  // a CharacterParam, in the order of kStatNames
extern const char* const kStatNames[kStats];

struct Member {
    int index = -1;      // its place in the save's list of characters (what the party's slots hold)
    int character = 0;   // 1 to 8, as in the game's own tables
    int level = 0, exp = 0, hp = 0, sp = 0, jp = 0;
    int story = 0;       // how far their own story is: 1000 for every chapter that is done
    int first_job = -1, second_job = -1;
    std::array<int, kSlots> gear{};     // item ids
    uint16_t learned = 0, second_learned = 0;  // the skills of the first and the second job, a bit each in the job's order
    std::array<int, kStats> raised{};   // what nuts added for good
    std::vector<int> supports;          // equipped support skills, ability ids
};

struct Ailment {
    std::string label;
    int turns = 0;
};

struct BattleUnit {
    uint64_t actor = 0;
    int id = 0, hp = -1, max_hp = 0, sp = -1, max_sp = 0, bp = 0, max_bp = 5;
    int shield = 0, max_shield = 0, level = 0;
    bool enemy = false, dead = false, broken = false, analysed = false;
    std::string name_label;
    uint16_t weaknesses = 0, discovered = 0, locked = 0;
    std::vector<Ailment> ailments;
};

constexpr int kCommandRows = 9;  // entries of the game's menu on a page
constexpr int kWeapons = 6;
struct Command {
    std::string label, ability, detail, option;  // option: an item's row in ItemDB
    int type = 0;                                // ECOMMAND_MENU_TYPE
    bool attack = false, enabled = false;
    // Flee, Defend and calling someone in happen as they are chosen: there is no target to pick and no way back.
    bool AtOnce() const { return type >= 3 && type <= 6; }
    bool operator==(const Command&) const = default;
};

struct BattleState {
    uint64_t manager = 0, active_actor = 0;
    int flow = -1, turn = 0;
    int menu_step = -1, boost = 0;
    uint64_t menu_list = 0;
    std::string menu_name;
    int menu_count = 0, cursor = -1;
    int first = 0;                 // the menu's entry that is the first of `choices`, one page of it
    std::vector<Command> choices;
    int attack = -1;               // the main menu's entry for a normal attack
    int most_boost = 0;            // what the traveler has points for
    std::vector<int> weapons;      // that the traveler carries, in the game's order: 0 sword to 5 staff
    int weapon = -1;               // the one in hand, in that list
    // Step 3: who the chosen action can be aimed at. Not `single`: it is for all of them.
    bool single = false;
    std::vector<uint64_t> targets;
    int aim = -1;
    uint64_t target = 0;
    Command chosen;
    int answer = -1;               // step 4, a question: the answer under the cursor, 0 yes and 1 no
    bool CanCommand() const { return menu_step >= 0; }
    bool Choosing() const { return menu_step >= 0 && menu_step <= 2; }
    bool Aiming() const { return menu_step == 3; }
    bool Large() const { return Pages() == 1 && choices.size() <= 6; }  // few entries: large buttons
    int Pages() const { return std::max(1, (menu_count + kCommandRows - 1) / kCommandRows); }
    std::vector<BattleUnit> enemies, players;
    std::vector<uint64_t> order, next_order;
    bool Active() const { return manager != 0; }
    const BattleUnit* Find(uint64_t actor) const;
};

extern const char* const kBattleMenus[3];  // the command actor's menus, by its step

struct GameState {
    bool loaded = false;  // the game's save data object is there; the title screen has one too, an empty new game
    bool on_map = false;  // the player has started or loaded a game and is somewhere
    int money = 0, play_seconds = 0;
    int level = 0;        // the map's row in the game's LevelTable (0: the title)
    std::string level_name;
    std::array<int, 4> party{-1, -1, -1, -1};
    std::vector<int> reserve;
    std::vector<Member> members;  // by index, only the ones in the party or the tavern
    std::vector<std::pair<int, int>> bag;  // item id, how many
    BattleState battle;
    const Member* Find(int index) const;
    std::vector<const Member*> Roster() const;  // the party, then the tavern
    uint64_t Hash() const;  // changes when something a page draws changes (the play time by the minute), but for the bag
    uint64_t BagHash() const;
};

// Where the player's character stands on the map, at their feet.
struct Standing {
    bool known = false;
    float x = 0, y = 0, z = 0;
};

// What the save remembers about one of the townsfolk.
struct PersonState {
    bool down = false;   // knocked out
    bool heard = false;  // has told everything
    std::vector<uint8_t> taken;  // of what they carry, by its place in their list
    bool operator==(const PersonState&) const = default;
};
// What the save remembers about the story and the map the party is on.
struct World {
    int level = -1;
    std::vector<int> flags;      // 32 story flags each
    std::vector<uint8_t> boxes;  // the chests and hidden items of this map; not 0 once taken
    std::vector<int> standing;   // the party's reputation, by town
    int progress = 0;
    int following[2] = {0, 0};   // who was allured or guided
    std::map<int, PersonState> people;  // by their number in the save, the ones asked for
    bool Flag(int n) const { return n >= 0 && size_t(n) / 32 < flags.size() && (uint32_t(flags[size_t(n) / 32]) >> (n % 32) & 1); }
    // The game's IsEventFlagCheck: after `start` and before `end`, 0 is no limit.
    bool Between(int start, int end) const { return (!start || Flag(start)) && (!end || !Flag(end)); }
    bool operator==(const World&) const = default;
};

// What the save remembers about the travelers' stories and the side stories.
struct Journal {
    std::vector<int> events;  // 32 story events each; not the flags of World
    std::vector<int> flags;   // World's
    std::vector<std::vector<std::pair<int, int>>> sides;  // by region: a side story's state (0 unknown, 1 under way, 2 done) and ending
    std::vector<int> order;   // the side stories' numbers, the latest first
    std::vector<int> visited;  // 32 maps each, by their row in the LevelTable
    int progress = 0;
    static bool Bit(const std::vector<int>& v, int n) { return n >= 0 && size_t(n) / 32 < v.size() && (uint32_t(v[size_t(n) / 32]) >> (n % 32) & 1); }
    bool Flag(int n) const { return Bit(flags, n); }
    bool Visited(int level) const { return Bit(visited, level); }
    bool Event(int n) const { return n >= 0 && size_t(n) / 32 < events.size() && (uint32_t(events[size_t(n) / 32]) >> (n % 32) & 1); }
    bool operator==(const Journal&) const = default;
};

// What is looked for in the running game: the managers, then what the touch actions need: the game's libraries of functions (their
// default objects) and two of its tables.
enum Known {
    kSaveManager, kLevelManager, kTimeManager, kBattleManager, kGameInstance,
    kStatics, kEvents, kCharacters, kMenus, kHealing, kBag, kItemTable, kEffectTable, kGearing, kGearingToo, kKnown
};
// A row of a loaded DataTable.
struct Row {
    uint64_t addr = 0, type = 0;  // its data, the struct that describes it
    std::array<uint32_t, 2> name{};  // its FName, as the game's functions take it
    explicit operator bool() const { return addr && type; }
    View view(Engine& e) const { return *this ? View(e, addr, type) : View(); }
};

// Another page of the battle menu than the cursor's, for as long as the menu stays as it is.
struct MenuPage {
    uint64_t list = 0;
    int cursor = -1, boost = 0, page = 0;
};

class Reader {
public:
    MenuPage menu_page;  // set before Update
    bool Init(const EdenDsmodHostApi* host, const char* build_hex, std::string& why) { return e_.Init(host, build_hex, why); }
    void Update(const EdenDsmodHostApi* host, GameState& out);
    // After Update: the part of the save that only the area's page needs.
    World ReadWorld(int level, const std::vector<int>& people);
    // After Update: the part of the save that only the Tales page and the map need.
    Journal ReadJournal();
    // After Update: where the player is; not known while there is no character to walk with.
    Standing Where();
    std::string Status() const;  // what was found, for the log
    Engine& engine() { return e_; }
    Object Of(Known what) const;  // empty when it is not there now
    Row RowOf(Known table, const std::string& name);

private:
    Engine e_;
    std::vector<Object> found_;
    bool passed_ = false;  // the whole object array has been looked at once
    Object playing_;       // the level manager of the game that is being played
    int idle_ = 0;
};

} // namespace ot1
