// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// What the game is showing, read through UE reflection: GEngine -> viewport -> world -> level -> the level's
// UserInterfaceManagerBP actor (its ActiveWidget) and GEngine -> GameInstance (its loading widgets).
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <initializer_list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "mlb_tables.h"
#include "mlb_ue.h"

namespace MlbGame {

// E_TITLE_SEQUENCETYPE
enum TitleScene { CheckSaveData = 0, NoticeAutoSave = 1, OpeningMovie = 2, TitleMenu = 3, PrepareOpeningMovie = 4 };
// E_TITLE_MENU
enum MenuItem { Continue = 0, Beginning = 1, Option = 2 };

// The overworld's guide map as the bottom screen shows it. Map positions are fractions of the area's map picture
// (0..1 across and down); a brother's yaw is clockwise from the map's up.
struct Brother {
    bool on{};
    float u{}, v{}, yaw{};
};
struct MapIcon {
    std::uint8_t type{}; // GuideMapIconType
    float u{}, v{};
};
struct FieldMap {
    std::string map;         // the area's map picture: its package path ("Vermillion/Content/...uasset"), empty: none
    std::string data;        // the area's GuideMapData package path
    Brother mario, luigi;
    std::vector<MapIcon> icons;
    std::string objective;   // the objective's gametext key (MES_SYS_PURPOSE_*), empty: none
    int sea{};               // the sea the header names (1..5, MES_COM_SEA_NAME_00<n>), 0: none
    int island_icon{-1};     // the island's picture (UiTX_Icon_Island_Large cell), -1: none
    bool plugs{}, pipe{}, chart{}, missions{}, hammers{};
};

// the game's tables the field needs (read from the player's dump by the module)
struct Tables {
    std::unordered_map<std::string, std::uint32_t> flags;
    std::vector<MlbTables::Remind> reminders;
    std::vector<MlbTables::Challenge> challenges;
    // a side quest step's expiry flags by its row label: FinishNoticeValue (soon), FinishValue (expired)
    std::unordered_map<std::string, std::pair<std::string, std::string>> expiry;
};

// The battle challenges' state, one entry per challenge in the table's order (Tables::challenges), from the game's
// parameters (GameParameter_C: ChallengeGet by Id - 1, ChallengeCounter) and the flags that open them
struct Challenges {
    bool read{};                     // the game's parameters were found
    std::vector<std::uint8_t> look;  // 0 locked, 1 open, 2 cleared
    std::vector<std::int32_t> count; // the challenge's counter
    std::vector<std::int16_t> after; // a locked one's first challenge to clear (its place in the table), else -1
    bool operator==(const Challenges&) const = default;
};

// The Items section's live state: the items owned (GameParameter_C.ItemStorage, counts above 0, by row label), the
// brothers' stats as the game's own menu shows them (GameParameterUtilityBP.GetAvailParameter through the load plan's hook:
// HP, max HP, BP, max BP, POW, DEF, SPEED, STACHE) and whether Luigi is in the party (PartyInfo)
struct OwnedItem {
    std::string label;
    std::int32_t count{};
    bool operator==(const OwnedItem&) const = default;
};
struct Items {
    bool read{};                                           // the inventory was read
    std::vector<OwnedItem> owned;
    bool stats{};                                          // the stats came back from the game
    std::array<std::array<std::int32_t, 8>, 2> brothers{}; // Mario, Luigi
    bool luigi{true};
    std::uint32_t used{};                                  // bumps with each item the game took
    bool operator==(const Items&) const = default;
};

// The Gear section's live state, read with the Items' inventory: each brother's gear in his five slots (boots, hammer,
// wear, two accessories: GameParameter_C.PlayersInfo's EquipBoots, EquipHammer and EquipOthers; "" empty), the slots the
// game has opened for him (IsEquipmentSlotEnable: the hammer's with the story, the second accessory's with a rank-up
// bonus), both brothers' place in the party, and the stat changes the page asked for (GameItemUtil.GetEquipmentComparison
// through the hook, spread as the game's menu shows them: max HP, max BP, JUMP, HAMMER, DEF, SPEED, STACHE), kept while the
// gear and the stats stay the same
using GearDiff = std::array<std::int32_t, 7>;
struct GearAsk {
    int brother{}, slot{};
    std::string label;
    int type{}; // the gear's EquipmentType
    std::string Key() const { return std::to_string(brother) + "/" + std::to_string(slot) + "/" + label; }
};
struct Gear {
    bool read{};
    std::array<std::array<std::string, 5>, 2> worn;
    std::array<std::array<bool, 5>, 2> open{{{true, true, true, true, false}, {true, true, true, true, false}}};
    std::array<bool, 2> party{true, true};
    std::uint32_t taken{}, refused{}; // bump with each change the game took or refused
    std::shared_ptr<const std::unordered_map<std::string, GearDiff>> diffs;
    bool operator==(const Gear&) const = default;
};
// a change of gear for the game: a gear put on a brother (0 Mario, 1 Luigi) in a slot (0..4) or, `remove`, taken off
struct GearOrder {
    int brother{}, slot{};
    std::string label;
    int type{}; // the gear's EquipmentType
    bool remove{};
};

// The Battle Plugs section's live state, read with the Items' inventory: the outlets the Snoutlet has open (the game's
// GetEnablePlugSlotNum: flags OPE_MENU_PLUG and BTL_TAPSLOT_01..04 set), the plug in each outlet of the tap in use and
// which copy of it (GameParameter_C.EquipedTap, TapSettings: SlotPlugIDs, RecastIndices; "" empty), each plug's charges
// left and recharge turns per copy (PlugRecasts: Remains, RecastTurns; none kept: the table's) and the plugs recharging
// (UnavailPlugList)
struct PlugCharges {
    std::vector<std::int32_t> remains, turns;
    bool operator==(const PlugCharges&) const = default;
};
struct Plugs {
    bool read{};
    int outlets{};
    std::array<std::string, 5> set;
    std::array<std::int32_t, 5> copy{};
    std::map<std::string, PlugCharges> charges;
    std::vector<std::string> recharging;
    std::uint32_t taken{}, refused{}; // bump with each plug the game set or took out, or refused
    bool operator==(const Plugs&) const = default;
};
// a plug for the game: a copy of `label` set in an outlet (0..4) or, `remove`, the outlet emptied
struct PlugOrder {
    int outlet{};
    std::string label;
    int copy{};
    bool remove{};
};

// The Missions section's live state: the side quests' save entries in the array's order (GameParameter_C.SubQuestData,
// one per step: its state (ESubQuestState: 2 accepted, 4 cleared, 9 closed, ...), step row, quest, step number, whether
// the list's new mark was seen (NewLineup)) and whether the step's expiry flags are set (soon, expired)
struct MissionEntry {
    std::string step, category;
    std::uint8_t state{};
    std::int32_t index{};
    bool seen{}, expiring{}, expired{};
    bool operator==(const MissionEntry&) const = default;
};
struct Missions {
    bool read{};
    std::vector<MissionEntry> entries;
    std::uint32_t marked{}; // bumps with each quest the game marked as seen
    bool operator==(const Missions&) const = default;
};

// The Settings section's live state: the game's rumble as its own Settings row shows it (GameParameter_C.VibrationEnable),
// and whether Luigi's battle button is B (the game's BattleDebugParam.LuigiButton; `luigi_read`: its object was found)
struct Settings {
    bool read{};
    bool rumble{};
    bool luigi_read{}, luigi{};
    std::uint32_t changed{}; // bumps with each change of it the game took
    bool operator==(const Settings&) const = default;
};

// The Ocean Map's live state (DriftVariable): the island ship's place every tick and, every few seconds, the explored
// sea (UDriftAutoMapping's bytes), the currents' and connections' restore data, the islands' and landmark reefs'
// statuses and places, and a copy of the game flags.
struct OceanLine {
    bool discovered{}, rideable{}, complete{};
    std::vector<std::array<float, 2>> reached; // the stretches sailed: distances along the current
    bool operator==(const OceanLine&) const = default;
};
struct OceanObject {
    int status{-1}; // EDriftIslandStatus
    float x{}, y{};
    bool hidden{};  // hidden by the story (a hide area not found yet): never drawn
    int icon{-1};   // an island known in detail: its picture (UiTX_Icon_Island_Large cell) and size (world units)
    float size{};
    bool operator==(const OceanObject&) const = default;
};
// a drift label as OceanChart keeps it (lower case)
std::string OceanLabel(std::string_view label);
struct OceanChart {
    std::vector<std::uint8_t> mask;                       // MlbChart's layout; empty: not read
    // by OceanLabel
    std::unordered_map<std::string, OceanLine> lines;
    std::unordered_map<std::string, bool> links;          // a connection: found
    std::unordered_map<std::string, OceanObject> objects; // islands and landmark reefs
    std::vector<std::uint32_t> flags;                     // the game flags' words
    std::shared_ptr<const Tables> tables;                 // their names
    bool Flag(std::string_view name) const;
    bool Same(const OceanChart& o) const {
        return mask == o.mask && lines == o.lines && links == o.links && objects == o.objects && flags == o.flags;
    }
};
struct Ocean {
    bool on{};               // the drift system is up and the ship's place known
    float x{}, y{};          // the ship (world units)
    int heading{1};          // the way it sails: 0 up, 1 right, 2 down, 3 left
    bool fast_unlocked{}, warp_unlocked{}, fast{};
    float speed{1};          // the ship's speed rate (1: normal)
    // the current the ship rides, the one it is heading for, the connection it is crossing and those the game plans to
    // take (OceanLabel)
    std::string riding, target, moving;
    std::vector<std::string> plan;
    std::shared_ptr<const OceanChart> chart;
    std::uint64_t version{}; // bumps with each new `chart`
};

// a brother in battle as the battle page shows him: level, max HP, his four stats (POW, DEF, SPEED, STACHE) without and with
// the battle's changes (base and gear and plugs; then the changes), the ailment he carries (E_BATTLE_AILMENT_ID, 0 none) with
// its turn starts and the hits taken with it; whether he fights in this battle
struct BattleBrother {
    bool present{};
    int level{}, max_hp{};
    std::array<int, 4> shown{}, changed{};
    int ailment{}, ticks{}, hits{};
    bool operator==(const BattleBrother&) const = default;
};
struct Battle {
    bool known{}; // the brothers' battle characters found (or one alone, when the other has not come for a while)
    std::array<BattleBrother, 2> brothers{};
    // the player's choice under way: 0 none (the enemies act, a scene), 1 a brother picks his command block, 2 a block's list
    // or the target is up; whose choice it is (0 Mario, 1 Luigi, -1 none); the Battle Plugs menu is up
    int step{};
    int turn{-1};
    bool plug_menu{};
    // the plugs' menu's guide as the game shows it, MlbBattle::Prompts' form (empty: not read)
    std::string plug_guide;
    // the brothers' rings have the Battle Plugs block (opened by the story, not hidden in this battle)
    bool plugs_open{};
};

struct State {
    bool attached{};
    bool title{};                    // the title widget is the active one
    int scene{-1};                   // TitleScene while `title`
    int cursor{-1};                  // the highlighted row of the title menu
    bool input{};                    // the title menu takes input
    std::vector<std::uint8_t> menu;  // MenuItem per row
    bool title_level{};              // in the title's level (scene_title: its save menu, the hand-overs)
    bool notice{};                   // the title's autosave notice (its save dialog) is up
    bool load_menu{};                // the title's load menu is up
    bool loading{};                  // the field loading screen is up
    bool battle_loading{};           // the battle loading screen is up
    bool battle{};                   // a battle's world is up (BattleField_*): the fight and its results
    bool event{};                    // a field event plays: an in-game scene, a talk, a slideshow
    bool dialog{};                   // a tutorial or system dialog is up
    bool movie{};                    // a pre-rendered movie is up
    bool pause_menu{};               // the pause menu (the main menu and its pages) is up
    bool chart_open{};               // the game's own nautical chart is on screen (opened with Minus or by a scene)
    bool menu_unlocked{};            // the story has opened the pause menu (game flag OPE_MENU_MAIN)
    bool autosave{};                 // the HUD's autosave icon is up (the game writes VM_GAME_DATA_00)
    int save_slot{-1};               // the save file being played (VMGameManager::GetPlayingSaveSlot: 0..5, VM_GAME_DATA_0n)
    std::string lang;                // the title logo's language suffix ("it", "euen", ...) once seen
    std::string level, active;       // research: the world's and the active widget's names
    std::string ui;                  // research: the widgets on screen and the field event flags set
    FieldMap field;                  // the overworld's guide map, objective and opened menu entries
    Ocean ocean;                     // the Ocean Map (read while wanted)
    Challenges challenges;           // the battle challenges (read while wanted)
    Items items;                     // the inventory and the brothers' stats (read while wanted)
    Gear gear;                       // the brothers' gear (read while wanted)
    Plugs plugs;                     // the Snoutlet's outlets and the plugs' charges (read while wanted)
    Missions missions;               // the side quests (read while wanted)
    Settings settings;               // the game's settings (read while wanted)
    Battle battle_info;              // the brothers in battle (while a battle's world is up)
};

class Game {
public:
    void Sample(const EdenDsmodHostApi& host, bool trace);
    const State& Now() const { return state; }
    // research: how many sequence frames the Bros Attack windows move (0: none, FarTest: the success window goes past
    // the usual moment, so a well-timed press must fail if the game uses the patched windows)
    static constexpr int FarTest = 99;
#if MLB_DEV
    void SetShift(int frames) { shift_mode = frames; }
    // research: battle sequences whose repeaters read buttons or move things frame locked (on) or left with sub-frames
    void SetFrameLock(bool on) { frame_lock_mode = on; }
#endif
    // research: microseconds spent reading the field since the last call
    double TakeFieldMicros() { return std::exchange(field_micros, 0.0); }
    // the dev trace's share of the samples since the last call (research probes, the state line)
    double TakeProbeMicros() { return std::exchange(probe_micros, 0.0); }
    const std::string& Level() const { return world_name; }
    // the Ocean Map's state is read only while the page shows it (any thread)
    void WantOcean(bool on) { ocean_wanted = on; }
    // the Challenges section is up: the challenges' state is read, at once and then every few ticks
    void WantChallenges(bool on) { challenges_wanted = on; }
    // the Items section is up: the inventory is read every few ticks and the stats asked of the game (any thread)
    void WantItems(bool on) { items_wanted = on; }
    // the Gear section is up: the brothers' gear and open slots are read with the inventory, and the comparisons asked for
    // computed a few a sample (any thread)
    void WantGear(bool on) { gear_wanted = on; }
    void AskComparisons(std::vector<GearAsk> asks) {
        std::scoped_lock lock{travel_mutex};
        gear_asks = std::move(asks);
    }
    // a gear put on or taken off through the game's own SetPlayerEquipmentID or RemoveEquipment, as its menu does; its
    // sounds play once the game answered (any thread)
    void ChangeGear(GearOrder order) {
        std::scoped_lock lock{travel_mutex};
        gear_order = std::move(order);
    }
    // the Battle Plugs section is up: the outlets, the plugs set and their charges are read with the inventory (any thread)
    void WantPlugs(bool on) { plugs_wanted = on; }
    // a plug set in an outlet or taken out through the game's own SetTapSlotInfo, as its menu does (any thread)
    void ChangePlug(PlugOrder order) {
        std::scoped_lock lock{travel_mutex};
        plug_order = std::move(order);
    }
    // the Missions section is up: the side quests' save entries are read with the inventory (any thread)
    void WantMissions(bool on) { missions_wanted = on; }
    // a new quest marked as seen in the game's list through its own SetSubQuestNewLineup, as its cursor does (any thread)
    void SeeMission(std::string category) {
        std::scoped_lock lock{travel_mutex};
        mission_order = std::move(category);
    }
    // the Settings section is up: the game's rumble is read with the inventory (any thread)
    void WantSettings(bool on) { settings_wanted = on; }
    // Luigi's battle button: B (on) or the game's own scheme (off), written into the game's BattleDebugParam (its instance
    // and its class default, LuigiButton) once found and whenever it differs; before any call the game's is left (any
    // thread)
    void SetLuigiB(bool on) { luigi_wanted = on ? 1 : 0; }
    // Hard Mode: the damage the brothers take times `damage` and the damage the enemies take divided by `defense` (the
    // load plan's guard hook, fed through the mailbox), `extra_bp` more BP for each Bros Attack (written into the
    // battle's action data, the game's own costs kept); before any call nothing is touched (any thread)
    void SetHard(float damage, float defense, int extra_bp) {
        hard_damage = damage, hard_defense = defense, hard_bp = extra_bp;
        hard_known = true;
    }
    // the rumble on or off through the game's own VibrationUtil.SetVibrationEnable, as its Settings row does (any thread)
    void SetRumble(bool on) {
        std::scoped_lock lock{travel_mutex};
        rumble_order = on;
    }
#if MLB_DEV
    // research: both brothers' HP and BP set to half their maximum (or to 1) through the game's own SetBaseParameter; one
    // more of every consumable through its AddItemCount (any thread)
    void Hurt(bool to_one = false) {
        std::scoped_lock lock{travel_mutex};
        hurt_asked = true, hurt_to_one = to_one;
    }
    void Give() {
        std::scoped_lock lock{travel_mutex};
        give_asked = true;
    }
    // research: a few boots, hammers, wear, gloves and accessories through the same AddItemCount, to try the Gear section
    void GiveGear() {
        std::scoped_lock lock{travel_mutex};
        give_gear_asked = true;
    }
#endif
    // the Battle Plugs command block picked for the brother whose choice it is, as the game's own block does (any thread)
    void PickPlugBlock() { plug_block_asked = true; }
    // research: an ailment (E_BATTLE_AILMENT_ID) attached in battle to Mario (0) or Luigi (1), `brother << 8 | id`, through
    // the character's own AttachAilment (any thread)
#if MLB_DEV
    void Ailment(int order) { ailment_order = order; }
#endif
    // an item used on a brother (0 Mario, 1 Luigi) through the game's own GameItemUtil.UseItemField, as its menu does; once
    // the game took it, its sound (a Wwise event) and the brother's voice play (any thread)
    void UseItem(std::string label, int brother, std::string sound) {
        std::scoped_lock lock{travel_mutex};
        use_order = {std::move(label), std::move(sound), brother};
    }
    // sends the ship to a current (OceanLabel; empty: no target, the ship keeps its current), on the next sample (any
    // thread)
    void Travel(std::string label) {
        std::scoped_lock lock{travel_mutex};
        travel = std::move(label), travel_asked = true;
    }
    // the warp to a current (OceanLabel), landing at a world point on it: through the load plan's hook, or else the game's
    // own Ocean Map opens, its cursor is put on that current, its warp button pressed, and the map closed again (any thread)
    void Warp(std::string label, float x, float y) {
        std::scoped_lock lock{travel_mutex};
        warp_label = std::move(label), warp_at[0] = x, warp_at[1] = y, warp_asked = true;
    }
    // plays one of the game's sound effects (a Wwise event name) through the load plan's hook, as the game's own chart
    // does, or a voice (on the sound manager's voice component); dropped without the hook (any thread)
    void Sound(std::string event, bool voice = false) {
        std::scoped_lock lock{travel_mutex};
        if (sounds.size() < MaxSounds)
            sounds.push_back({std::move(event), voice});
    }
    // the pad button a warp under way wants pressed on this tick ("minus", "y"; empty: none), and whether one is under way
    std::string_view Press() const { return press_now; }
    bool Warping() const { return warp_step != 0; }
#if MLB_DEV
    // research: game flags to set on the next sample (any thread)
    void SetFlags(std::vector<std::string> names) {
        std::scoped_lock lock{travel_mutex};
        flags_to_set = std::move(names);
    }
#endif
    // the faster sailing on or off, on the next sample (any thread)
    void SetFast(bool on) {
        std::scoped_lock lock{travel_mutex};
        fast_wanted = on, fast_asked = true;
    }
    // the load plan's mailbox (native/mlb_hook.s; null or none: travel orders become writes and warps drive the game's
    // map)
    void SetHook(const EdenDsmodHostExtensions* ext) { hook = ext; }
    // the hook's runs (the drift system's updates and the UI manager's ticks it has served; -1: no hook)
    std::int64_t HookUpdateCount() const;
    // the game's flag numbers and objective lines, once read (any thread)
    void SetTables(std::shared_ptr<const Tables> t) {
        std::scoped_lock lock{tables_mutex};
        tables = std::move(t);
    }

private:
    // ULevel::Actors and USceneComponent's world transform translation (ComponentToWorld): not reflected in 4.27
    static constexpr std::uint64_t LevelActors = 0x98, WorldTranslation = 0x1D0;
    // VMGameManager's playing save slot (a byte: GetPlayingSaveSlot reads +0x350, not reflected)
    static constexpr std::uint64_t PlayingSaveSlot = 0x350;
    // UVMGameManager::m_GameVariables elements: {FName key, UObject* value, hash links}; the "Flag" variable keeps its
    // bits in a TArray<uint32> at +0x28
    static constexpr std::uint64_t VariableSize = 24, FlagBits = 0x28;
    static constexpr std::int32_t MaxActors = 1 << 16, MaxVariables = 64;

    bool Attach(const EdenDsmodHostApi& host);
    std::uint32_t Offset(std::uint64_t cls, std::string_view property);
    std::string ClassName(std::uint64_t object);
    std::uint64_t Ptr(std::uint64_t at) const;
    // a field's address by its property name in the object's own class (0 when either is missing)
    std::uint64_t Field(std::uint64_t object, std::string_view property);
    // the same for struct data at `data` whose struct (UScriptStruct) is `strct`
    std::uint64_t StructField(std::uint64_t data, std::uint64_t strct, std::string_view property);
    // the FName at `at` as text, with its number ("Island_101"); empty for None or unreadable
    std::string NameAt(std::uint64_t at);
    // the widget's Slate widget lives and it is not collapsed or hidden
    bool OnScreen(std::uint64_t widget);
    // the persistent level and the streamed ones
    bool ReadLevels(std::uint64_t world, std::vector<std::uint64_t>& out);
    // the world's UI manager, field event manager, balloon manager and movie manager actors
    void FindManagers(std::uint64_t world);
    bool ManagersGone();
    std::string TraceUi(std::uint64_t instance);
    // a game flag (its index in Flags/BitFlagDb), from the game instance's "Flag" variable
    bool GameFlag(std::uint64_t instance, std::uint32_t index);
    // a game flag by name (false until the tables are in)
    bool GameFlag(std::uint64_t instance, std::string_view name);
    // a game variable of the game instance (m_GameVariables) by its key
    std::uint64_t Variable(std::uint64_t instance, std::string_view key);
    // the guide map, the brothers, the icons, the objective and the menu entries (mlb_game_field.cpp)
    void SampleField(std::uint64_t instance, FieldMap& out);
    // the Ocean Map (mlb_game_ocean.cpp)
    void SampleOcean(const EdenDsmodHostApi& host, std::uint64_t instance, Ocean& out, bool trace);
    // the battle challenges (mlb_game_challenges.cpp)
    void SampleChallenges(const EdenDsmodHostApi& host, std::uint64_t instance, Challenges& out, bool trace);
    // the game's parameters (the game instance's variable of class GameParameter_C)
    std::uint64_t Parameters(const EdenDsmodHostApi& host, std::uint64_t instance, bool trace);
    // the inventory, the stats and the uses (mlb_game_items.cpp)
    void SampleItems(const EdenDsmodHostApi& host, std::uint64_t instance, Items& out, Gear& gear_out, Plugs& plugs_out, Missions& missions_out,
                     Settings& settings_out, bool trace);
    bool ItemFunctions(const EdenDsmodHostApi& host, bool trace);
    // a class's function by name (0: none)
    std::uint64_t Function(std::uint64_t cls, std::string_view name);
    // a drift object's restore data (its RestoreData property) and that struct, cached per class
    std::pair<std::uint64_t, std::uint64_t> Restore(std::uint64_t object);
    bool Bool(std::uint64_t data, std::uint64_t strct, std::string_view property);
    // a TMap<FName, UObject*>'s elements as label and object
    std::vector<std::pair<std::string, std::uint64_t>> Objects(std::uint64_t map);
    // an island's picture and size on the chart (IslandData: IconIndex, or ChangedIconIndex once IconChangeFlagLabel is
    // on; IconSizeX), from the island table's row of that label
    bool IslandIcon(std::uint64_t instance, const std::string& label, int& cell, float& size);
    // the picture type an icon component shows on the game's map now (0: none)
    std::uint8_t IconShown(std::uint64_t component, std::uint64_t instance);
    // the sea the ship sails now (1..5, 0: unknown)
    int ShipSea();
    // the current island's row in the game's island table (IslandData): the one whose level name starts the world's
    // name, as IslandFunction.GetIslandLabelFromLevelName finds it (0: none)
    std::uint64_t IslandRow();
    // a TMap<FName, ...> element by its key (elements `stride` bytes, key first; 0: missing)
    std::uint64_t MapEntry(std::uint64_t map, std::uint64_t key, std::uint64_t stride);
    // a slice of the object array; the language once a whole pass is done
    std::string ScanLanguage();
    // research (dev builds): logs the red shell Bros Attack's kicks with the shell's distance from the kicker
    void ProbeKicks(const EdenDsmodHostApi& host);
    // research (dev builds): each battle sequence (BS_*) once loaded, with its event sections' windows and the
    // director events they call
    void ProbeSequences(const EdenDsmodHostApi& host);
    void LogSequence(const EdenDsmodHostApi& host, std::uint64_t sequence, const std::string& name);
    // research (dev builds): the red shell sequences' Wwise sections, each post, stop and seek their event trackers
    // record
    void ProbeAudio(const EdenDsmodHostApi& host);
    std::string Callee(std::uint64_t function);
    // battle sequences: frame locked where they read buttons or move things with events, and Bros Attack finale
    // windows moved earlier (see ShiftWindows in the .cpp)
    void ShiftWindows(const EdenDsmodHostApi& host);
    void ShiftSequence(const EdenDsmodHostApi& host, std::uint64_t sequence, const std::string& name);
    // the frame-locked sequences' Wwise tracks: a frame evaluated again must not restart their sounds (see the .cpp)
    void SteadyAudio(const EdenDsmodHostApi& host);
    // the movie scene's master and binding tracks of one class
    template <typename F>
    void Tracks(std::uint64_t scene, std::string_view cls, F&& visit);
    bool Location(std::uint64_t actor, float (&xyz)[3]);

    MlbUe::Reflection ue;
    bool failed{};
    int attempts{};
    std::uint64_t engine_global{};
    std::uint64_t level{}, levels_sign{}, ui_manager{}, ui_class{}, event_manager{}, event_class{}, balloon_manager{},
        balloon_class{}, movie_manager{}, movie_class{}, battle_main{}, battle_class{}, chart_class{}, sound_manager{},
        sound_class{};
    std::vector<std::uint64_t> levels;
    int rescans{};
    std::uint64_t flags{}, flags_class{};
    int flag_searches{};
    std::uint64_t world{};
    std::string world_name;
    std::map<std::pair<std::uint64_t, std::string>, std::uint32_t, std::less<>> offsets;
    std::unordered_map<std::uint64_t, std::string> class_names;
    // the language scan: the next object to look at, the texture class, the logo suffixes seen
    std::int32_t scan_at{};
    int ja_walks{};
    std::vector<std::string> logos;
    State state;
    std::string traced;
    std::mutex tables_mutex;
    std::shared_ptr<const Tables> tables;
    // the field: the brothers' actors, the guide map area and its icons (re-read every half second), the drift
    // variable (the island connections), the sample count
    std::uint64_t mario{}, luigi{}, area{}, drift{}, drift_class{};
    // the Ocean Map: wanted by the page, the chart being read across ticks and the last one whole, the ship's last
    // place and heading
    std::atomic<bool> ocean_wanted{};
    // the challenges: wanted by the page, the game's parameters object and its class, the samples since the last read
    // and that read
    std::atomic<bool> challenges_wanted{};
    std::uint64_t params{}, params_class{};
    std::uint32_t challenge_ticks{};
    Challenges challenges_last;
    // the items: wanted by the page, the samples since the inventory was read, the state kept between reads, the items'
    // names (FName index and number) by label
    std::atomic<bool> items_wanted{};
    std::uint32_t item_ticks{}, stat_ticks{};
    Items items_last;
    std::unordered_map<std::string, std::uint64_t> item_names;
    // the game's function libraries' default objects and the functions called on them, with their parameters' offsets
    // and sizes; the object array searched a slice a sample from util_at (-1: not searching) and when to look again
    struct Callable {
        std::uint64_t object{}, function{};
        std::uint32_t size{};
        std::vector<std::uint32_t> offsets;
    };
    Callable avail_call, use_call, equip_call, remove_call, open_call, compare_call;
    // the HUD's bars (the home widget's NotifyHealStatus, its heal animation, and SetCharacterStatus) brought up to a change
    // of HP or BP made from the page, as the game's own field heals do: bound per widget class; the changes waiting, the
    // stats they start from being this opening's
    Callable heal_call, status_call;
    std::uint64_t bars_class{};
    struct HudFix {
        int brother{};
        bool heal{};
        std::array<std::int32_t, 4> before{}, after{}; // HP, max HP, BP, max BP
    };
    std::vector<HudFix> hud_fixes;
    bool hud_base{};
    // the gear: wanted by the page, PlayersInfo's element size and its fields' offsets (player id, boots, hammer, others),
    // the comparisons asked for and those known with the gear and stats they were made for, the order waiting and the one in
    // the batch in flight
    std::atomic<bool> gear_wanted{};
    std::uint64_t players_class{};
    std::uint32_t player_size{}, player_fields[4]{};
    std::vector<GearAsk> gear_asks;
    std::shared_ptr<const std::unordered_map<std::string, GearDiff>> diffs;
    std::unordered_map<std::string, std::uint32_t> diff_versions;
    std::string diffs_for;
    std::uint32_t gear_version{}, gear_waited{}, gear_bind_wait{};
    // a comparison's TMap<E_AVAIL_TYPE, int32> at `at` (guest) spread over the menu's rows for a gear of `type`
    bool ReadComparison(std::uint64_t at, int type, GearDiff& out);
    std::optional<GearOrder> gear_order, gear_sent;
    Gear gear_last;
    void SampleGear(const EdenDsmodHostApi& host, std::uint64_t instance, bool trace);
    bool GearFunctions(const EdenDsmodHostApi& host, bool trace);
    // the plugs: wanted by the page, GameParameter_C's class the tap settings' layout was read for (MiracleTapSetting's
    // size, MiracleTapID, SlotPlugIDs, RecastIndices), the tap in use (FName), the order waiting and the one in flight
    std::atomic<bool> plugs_wanted{};
    std::uint64_t taps_class{}, tap_in_use{};
    std::uint32_t tap_size{}, tap_fields[3]{};
    Callable plug_call;
    std::uint32_t plug_waited{}, plug_bind_wait{};
    std::optional<PlugOrder> plug_order, plug_sent;
    Plugs plugs_last;
    void SamplePlugs(const EdenDsmodHostApi& host, std::uint64_t instance, bool trace);
    bool PlugFunctions(const EdenDsmodHostApi& host, bool trace);
    // the side quests: wanted by the page, the quests' names (FName index | number << 32) for the calls, the mark waiting
    // and the one in flight
    std::atomic<bool> missions_wanted{};
    std::unordered_map<std::string, std::uint64_t> mission_names;
    Callable mission_call;
    std::uint32_t mission_waited{}, mission_bind_wait{};
    std::optional<std::string> mission_order, mission_sent;
    Missions missions_last;
    void SampleMissions(const EdenDsmodHostApi& host, std::uint64_t instance, bool trace);
    bool MissionFunctions(const EdenDsmodHostApi& host, bool trace);
    // the settings: wanted by the page, VibrationUtil's default object found a slice of the object array a sample (from
    // vibration_at, -1: not searching) and its SetVibrationEnable, the change waiting and the one in flight
    std::atomic<bool> settings_wanted{};
    Callable vibration_call;
    std::int32_t vibration_at{-1};
    std::uint32_t vibration_wait{}, rumble_waited{}, rumble_tries{};
    std::optional<bool> rumble_order, rumble_sent;
    Settings settings_last;
    bool VibrationFunctions(const EdenDsmodHostApi& host, bool trace);
    // Luigi's battle button: the value wanted (-1: none yet), BattleDebugParam_C's objects (address, its class default)
    // found a slice of the object array a sample (from luigi_at, -1: not searching) and checked again every few seconds,
    // LuigiButton's offset
    std::atomic<int> luigi_wanted{-1};
    std::vector<std::pair<std::uint64_t, bool>> luigi_objects, luigi_found;
    std::uint32_t luigi_offset{}, luigi_check{}, luigi_wait{};
    std::int32_t luigi_at{-1};
    void SampleLuigi(const EdenDsmodHostApi& host, bool trace);
    // Hard Mode: the values asked for; BattleCharaBase_C (the guard hook's class) and the battle's BattleActionDataAsset,
    // found a slice of the object array a sample (from hard_at, -1: not searching) and checked again every few seconds;
    // CharaParam.BPMax's offset in a character; the mailbox's class and factors as written; each Bros Attack's
    // RequireCost field with the game's own cost; the hits last logged
    std::atomic<bool> hard_known{};
    std::atomic<float> hard_damage{1}, hard_defense{1};
    std::atomic<int> hard_bp{};
    std::uint64_t hard_class{}, action_asset{}, hard_class_found{}, action_asset_found{};
    std::uint32_t hard_side{}, hard_check{}, hard_wait{}, hard_hits[2]{};
    std::int32_t hard_at{-1};
    std::uint64_t hard_mail_class{};
    float hard_mail[2]{};
    std::vector<std::pair<std::uint64_t, std::int32_t>> bros_costs;
    std::uint64_t action_list{}, action_data{};
    std::int32_t action_rows{};
    int bros_extra{};
    // in a battle (or its loading) since the last sample, and the hook's hit counts when it began
    bool hard_battle{}, battle_counted{};
    std::uint32_t battle_hits[2]{};
    void SampleHard(const EdenDsmodHostApi& host, bool battle, bool trace);
    void HardBattle(const EdenDsmodHostApi& host, bool battle);
    void FindGuardClass(const EdenDsmodHostApi& host, std::uint64_t cls, bool trace);
    void FindCosts(const EdenDsmodHostApi& host, std::uint64_t asset, bool trace);
    void FeedGuard(const EdenDsmodHostApi& host, bool trace);
    void WriteCosts(const EdenDsmodHostApi& host, bool trace);
    // the battle (mlb_game_battle.cpp): the brothers' battle characters (their actors' BattleCharaBase components) and
    // their classes, the other characters (research), looked for among the levels' actors while one is missing (every
    // battle_wait samples); research: the state last logged and an ailment to attach (-1: none)
    std::atomic<int> ailment_order{-1};
    std::atomic<bool> plug_block_asked{};
    // the battle's process (BattleMainBP's BattleProcess component) and each brother's battle UI (BattleCharaUI_C, his
    // character's m_UI), looked for again when their classes change; whether the block ring has been up in this choice (the
    // idle camera hides it after 30 s without input, the choice still his)
    Battle battle_last;
    bool ring_seen{};
    std::uint64_t battle_process{}, battle_process_class{};
    std::uint64_t battle_ui[2]{}, battle_ui_class[2]{};
    void SampleBattleStep(const EdenDsmodHostApi& host, Battle& out, bool trace);
    // the damage the brothers take in their colours (mlb_game_damage.cpp): the pooled numbers left red (Mario's), the
    // material calls and names they use, the digits' material instance class and where an image keeps its material, the
    // layout of a material instance's parameter overrides (each entry's stride and value)
    std::vector<std::uint64_t> damage_red;
    Callable tint_vector_call, tint_scalar_call;
    std::uint32_t color_name{}, tex_v_name{}, brush_object{};
    std::uint64_t mid_class{};
    bool color_looked{};
    struct ParamLayout {
        std::uint32_t stride{}, value{};
    };
    ParamLayout scalar_layout, vector_layout;
    bool MaterialParam(std::uint64_t mid, bool vector, std::uint32_t name, void* out);
    void SampleDamageTint(const EdenDsmodHostApi& host, bool battle, bool trace);
    // the plugs' menu's guide: its step (the explanation shows only Close) and the entries its layout lists, each a copy of
    // one of the menu's own (matched by their text); cached for the layout's class: the list's place in its event graph's
    // frame, the entries' stride and text member
    std::string PlugGuide(std::uint64_t menu);
    std::uint64_t guide_class{};
    std::uint32_t guide_list{}, guide_stride{}, guide_text{};
    std::uint64_t FindCharaUi(std::uint64_t chara);
    // the brother's battle UI, found again when gone; whether a brother's command ring has the Battle Plugs block
    std::uint64_t CharaUi(int b);
    bool PlugBlockOpen();
    void SendPlugBlock(const EdenDsmodHostApi& host, const Battle& battle, bool trace);
    std::uint64_t battle_chara[2]{}, battle_chara_class[2]{};
    std::vector<std::pair<std::string, std::uint64_t>> battle_others;
    std::uint32_t battle_wait{}, battle_ticks{}, battle_searches{};
    std::string battle_logged;
    Callable ailment_call;
    void SampleBattle(const EdenDsmodHostApi& host, bool battle, Battle& out, bool trace);
    std::string BattleState(std::uint64_t chara);
    bool ReadBrother(std::uint64_t chara, BattleBrother& out);
    // CharaParam's members (Level, LifeMax, Life, Attack, Defense, Speed, Hige) in a battle character, by reflection
    std::array<std::uint32_t, 7> chara_param{};
    std::uint64_t chara_param_class{};
    // a TSet's allocated elements (their addresses)
    std::vector<std::uint64_t> SetElements(std::uint64_t set, std::uint64_t stride);
    // names the UI manager's and the brothers' ReceiveTick (their classes') to the load plan's ProcessEvent entry
    void HookEvent(const EdenDsmodHostApi& host, bool battle, bool trace);
    std::uint64_t tick_classes[3]{}, tick_functions[3]{};
    // a function's parameters, in order, by their property types ("Byte" takes enums too); false when they differ
    bool Bind(Callable& c, std::uint64_t object, std::string_view function, std::initializer_list<std::string_view> types);
    std::int32_t util_at{-1};
    std::uint32_t util_wait{}, util_passes{};
    // a use asked for (under travel_mutex), and the one in the batch of calls in flight
    struct Use {
        std::string label, sound;
        int brother{};
    };
    std::optional<Use> use_order, use_sent;
    std::uint32_t use_waited{};
    bool hurt_asked{}, hurt_to_one{}, give_asked{}, give_gear_asked{};
    // research: the consumables' table and the items still to give (FName index | number << 32)
    std::uint64_t item_table{}, gear_table{};
    std::vector<std::uint64_t> to_give;
    // the calls in flight: each one's parameters' offset in the mailbox and size, the request sent (0: none) and the samples
    // it has waited
    struct Sent {
        std::uint32_t at{}, size{};
        // 0 a stat (brother * 8 + type - 1 in `stat`), 1 the use, 2 research: a stat set, 3 an item given, 4 the gear
        // order, 5 a slot open (brother * 5 + slot in `stat`), 6 a comparison (its ask's key in `ask`, the gear's type in
        // `stat`), 7 a HUD bar brought up to date, 8 the plug order, 9 a quest marked as seen, 10 the rumble set
        int kind{};
        int stat{};
        std::uint64_t object{}, function{};
        std::string ask;
    };
    std::vector<Sent> calls;
    std::uint32_t call_pending{}, call_waited{};
    std::string traced_stats;
    std::uint32_t ocean_ticks{};
    OceanChart ocean_next;
    std::shared_ptr<const OceanChart> ocean_chart;
    std::uint64_t ocean_version{};
    float ship_last[2]{};
    int ship_heading{1};
    bool fast_open{}, warp_open{};
    std::unordered_map<std::uint64_t, std::uint64_t> restore_structs;
    std::map<std::pair<std::uint64_t, std::string>, std::pair<std::uint32_t, std::uint8_t>, std::less<>> bools;
    // the drift objects' labels (OceanLabel) by object, as last read, and a travel order waiting for the next sample
    std::unordered_map<std::uint64_t, std::string> line_labels, link_labels;
    std::unordered_map<std::string, std::uint64_t> line_objects;
    std::mutex travel_mutex;
    std::string travel;
    bool travel_asked{}, fast_wanted{}, fast_asked{};
    std::vector<std::string> flags_to_set;
    // sounds waiting for the hook, and the one sent and not played yet (0: none)
    static constexpr std::size_t MaxSounds = 3;
    std::deque<std::pair<std::string, bool>> sounds;
    std::uint32_t sound_pending{};
    // the warp: its order, its step (0 none, 1 opening the map, 2 aiming, 3 warping, 4 closing) and since when, the map's
    // actor, the button for this tick
    std::string warp_label;
    float warp_at[2]{};
    bool warp_asked{};
    int warp_step{};
    std::uint32_t warp_since{}, warp_pressed{};
    std::uint64_t chart_actor{};
    std::string press_now;
    void SampleWarp(const EdenDsmodHostApi& host, bool trace);
    // the hook's mailbox, the request sent and not run yet (0: none), its command, the samples it has waited, the
    // ship's height for a warp's landing
    const EdenDsmodHostExtensions* hook{};
    std::uint32_t hook_pending{}, hook_command{}, hook_waited{};
    float ship_z{};
    bool Hooked() const;
    bool HookSend(std::uint32_t command, std::uint64_t label, const float* point);
    // the HUD's mini chart (the Home widget's WipeNautical) kept off the top screen; the hook's last request checked every
    // sample
    void HideMiniChart(const EdenDsmodHostApi& host, std::uint64_t home, bool trace);
    // the HUD's class and its IsHiddenDriftSystemUI switch (byte, mask), looked up once per class
    std::uint64_t hud_class{};
    std::optional<std::pair<std::uint32_t, std::uint8_t>> hud_hidden;
    void HookPoll(const EdenDsmodHostApi& host, bool trace);
    void HookSound(const EdenDsmodHostApi& host, bool trace);
    // the island table's rows by label (lower case), for the table they were read from
    std::uint64_t island_rows_table{};
    std::unordered_map<std::string, std::uint64_t> island_rows;
    // the island table (from the side quest manager) and the world its row was found for
    std::uint64_t island_table{}, island_row{};
    std::string island_world, island_level;
    float map_pivot[2]{}, map_range[2]{1, 1};
    FieldMap field_cache;
    std::uint32_t field_ticks{};
    double field_micros{}, probe_micros{};
    struct Kick {
        std::uint8_t phase{}, success{}, end{}, last{};
        std::int32_t hits{};
        float remain{}, dist{-1};
    };
    std::uint64_t probe{}, probe_class{};
    int probe_scans{};
    Kick kick;
    float kick_prev_dist{-1};
    double kick_last_time{};
    // the camera after the finale: its view target and cached point of view, logged when they change
    std::uint64_t cam_target{};
    float cam_pov[7]{};
    std::int32_t seq_scan_at{}, shift_scan_at{};
    std::uint64_t sequence_class{};
    std::unordered_map<std::uint64_t, std::uint32_t> shifted;
    // each patched window's original bounds (section address -> lower, upper), to patch again from them
    std::unordered_map<std::uint64_t, std::pair<std::int32_t, std::int32_t>> window_origin;
    std::atomic<int> shift_mode{2};
    int shift_applied{2};
    std::atomic<bool> frame_lock_mode{true};
    bool frame_lock_applied{true};
    // each frame-locked sequence's Wwise event trackers (with their section and its class, checked before each write),
    // the last time written into a loop's, the playing ids taken out of one (from its id buffer) and the latest time
    // seen while they are out
    struct Tracker {
        std::uint64_t sequence{}, section{}, cls{}, at{};
        float written{-1};
        std::uint64_t buffer{};
        std::uint32_t ids[4]{};
        int taken{};
        bool given_back{};
        float latest{};
    };
    std::vector<Tracker> trackers;
    std::unordered_map<std::uint64_t, std::string> seq_seen;
    struct AudioSection {
        std::uint64_t sequence{}, tracker{};
        std::string name;
        std::uint8_t last[0x1C]{};
    };
    std::vector<AudioSection> audio;
};

} // namespace MlbGame
