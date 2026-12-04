// SPDX-FileCopyrightText: Copyright 2026 Daniel Vergara
// SPDX-License-Identifier: GPL-3.0-or-later
// FINAL FANTASY RESONANCE companion: read-only game state (UE 5.6 object array + reflection-derived offsets).
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/mods/dsmod_module_abi.h"

namespace ffr {

struct UnitState {
    int id = 0, xp = 0, hp = 0, mp = 0, vision = -1, weapon = -1, armor = -1, join = 0;
    int sync_points = -1, sync_floor = 0, sync_next = -1;  // equipped duo, bounding mastery milestones
    bool usable = false;
    std::vector<int> accessories;
    std::vector<int> skills;  // equipped skills (SaveData_UnitParameter.equipSkillList), -1 = empty slot
    // From the live unit parameter object when one is found (-1 = unknown).
    int level = -1, max_hp = -1, max_mp = -1;
    int stats[8] = {-1, -1, -1, -1, -1, -1, -1, -1};  // atk def int mnd div agi (+2 spare)
};

struct EquipInfo {
    int type = 0, detail = 0;  // eEquipmentType, eEquipmentDetailType
    int params[21] = {};       // eUnitParameterType -> bonus
    std::vector<int> passives; // passive skills the piece grants (EQUIPMENT_ITEM_DATA.passiveList)
};

struct ItemStack {
    int id = 0, num = 0;
};

// A consumable as the game's item menus treat it: CONSUMABLES_ITEM_DATA and its skill's SKILL_DATA
struct ConsumableInfo {
    enum Kind { kOther, kHp, kMp, kRevive };
    bool field = false;  // usableScene MapOnly or Any: the menu can use it outside a battle
    int skill = -1;
    int kind = kOther;   // the skill's parameterType (HitPoint, MagicPoint), or a revive (its defaultTargetState Dead)
    bool party = false;  // TargetType Group: the whole party at once
};

// A quest as the game's journal shows it (CPP_QuestSubsystem.QuestDataMap: QuestData)
struct Quest {
    int id = 0, cat = 0, prog = 0, priority = 0;  // EQuestCategory (1 main, 2 sub, 3 mini), EQuestProgression (1 start, 2 progress, 3 complete)
    bool can_track = false, tracked = false;      // QuestProperty.bCanPreferred; the game's tracked quest (PreferredQuestId)
    std::string name, subtitle, place, desc;      // Name, Subtitle, DestinationTitle, Description
    std::vector<std::string> log;                 // SummaryList: what has happened so far, oldest first
    // A Name the game has not looked up yet (a string table entry without its display string): the table's namespace and the
    // entry's source text (Japanese), for the module to look up in the game's own localization files
    std::string name_ns, name_src;
};

// A point of interest the game's minimap shows (a shop, the inn, a save point), in land coordinates.
struct MapIcon {
    double x = 0, y = 0, z = 0;
    std::string icon;  // UI texture under Icon/MAP/, e.g. "ICON_MAP_L_Shop"; kDotIcon: a person to talk to (the game's dot)
};
// The game binds Talk to UI.Map.Icon.Point: DT_MapEntryIcon draws it with no texture, a 12 x 12 white rounded box at 0.8 (its icons
// are 64 x 64)
inline constexpr const char* kDotIcon = "@dot";

// One island of the world map: its capture (MapCapture/Wld/Wld_<n>) and the square of land it covers.
struct Island {
    int area = 0;
    std::string texture;
    double wx = 0, wy = 0, bw = 0, bh = 0;
};

// A place the world map shows (CPP_UI_WldMapSubsystem.FldObjDataMap: the known ones), in land coordinates.
struct Landmark {
    int key = 0, map_id = 0;  // the field object's id, the map it leads to (RelatedMapId)
    double x = 0, y = 0;
    bool visited = false;     // SaveData_PerMap.bIsVisited
    int type = -1;            // MAP_DATA.MapType (eMapType: 0 town, 1 dungeon, 2 field, 3 underworld, 4 shrine)
    int landing = -1;         // StaticFieldObjectData.LandingPointId (known once the world map's own table is filled)
    std::string name;
    std::string name_ns, name_src;  // a name the game has not looked up yet: its string table and Japanese source text
    std::vector<int> ids;     // every map id that is this place (its landmark row's variants and their group): the game's list may
                              // name it by another (Kol's neighbour: 2010 here, 2011 in the list)
    // The game's own rules (DA_WldMapParameter): no fast travel to a place not yet visited. Its map-type rule is about where the
    // player is (no fast travel out of a dungeon), and it may refuse for a story event or a locked map: its own dialog says so.
    bool CanTravel() const { return visited; }
};

// The game's world map menu (VM_WldMap, its destination list, the dialog layer), for driving a fast travel.
struct WorldMenu {
    bool found = false;        // the menu's objects exist (they are made the first time the map opens)
    bool list_open = false;    // the destination list is up (SceneTag UI.WldMap.Scene.Location)
    bool category = false;     // a list category is set: the map is open at some point since the last close (None when closed)
    bool dialog = false;       // a dialog is up (CPP_DialogManager.DialogWidget)
    int focus = -1;            // the focused place's map id (FocusObjectData.RelatedMapId)
    std::vector<int> list;     // the list's places in this category, in order (DisplayLandmarkIdList: map ids)
    bool can_travel = false;   // the focused place: the game would travel (FastTravelBehavior.bCanTravel)
    std::string travel_dialog; // the dialog it shows for it (FastTravelBehavior.DialogTag: ...Map.FastTravel, or ...CanNot.<why>)
    int main_menu = 0;         // the game's main menu scenes open (CPP_VM_MainMenu.SceneDataStack: Root, Party, ...), 0 closed
};

// Who has the game's controls (WBP_OverAllLayout, a CPP_EU_WBP_GameLayout: CurrentInputTargetLayer and its layer stacks). In the
// field no layer takes input and the Event layer is empty; a menu, the world map, a shop or the save screen takes input on
// UI.Layer.System (.Front1 ...), a conversation or a story scene on UI.Layer.Event.
struct UiState {
    bool valid = false;
    std::string input;      // the layer with input ("" none: the field), e.g. "UI.Layer.System"
    bool load_menu = false;  // the observed load layout is on the active input layer
    bool event = false;     // the Event layer holds something (a conversation, a story scene)
    bool save = false;      // the Save layer holds something
    bool Free() const { return valid && input.empty() && !event && !save; }
    bool Quiet() const { return valid && !event && !save; }  // a menu may be open, but no event or save runs
};

// The field HUD's minimap (WBP_FieldLayout_C.WBP_MiniMapLayout, a WBP_MiniMapLayout_C) and its state (read only). vis: the widget's Visibility (ESlateVisibility: 1 Collapsed, 4 its own).
// inner: the map itself in it (WBP_MiniMapLayout_C.WBP_MiniMap +0x368, a WBP_MiniMap_C), the one the game's own switch (RS in the
// field) collapses and shows again; inner_vis its Visibility (0 unknown).
struct Minimap {
    uint64_t widget = 0, cls = 0;
    uint8_t vis = 0;
    uint64_t inner = 0;
    uint8_t inner_vis = 0;
};

// The minimap's encounter sensor (WBP_EncountSensor): the pulse around the player that turns from green to yellow to red as a
// random battle comes closer. level -1: not shown (a town, an option turned off, no encounters on this map or way of moving).
// The look of the level, from DA_EncountSensor.EncountLevelDataList: its colour (RGBA, 0..1), blink speed and size.
struct EncounterSensor {
    int level = -1;
    float progress = 0;  // 0 just after a battle .. 1 a battle any moment
    float r = 0, g = 0, b = 0, a = 0, speed = 0, size = 0;
};

struct MapState {
    bool valid = false;
    int map_id = -1, area_id = -1;
    double px = 0, py = 0, pz = 0, yaw = 0;
    std::string name;     // the map's English name, from the game's map table
    std::string texture;  // container path of the area's capture, "" when unknown
    double wx = 0, wy = 0, bw = 0, bh = 0;  // capture world location and box size
    bool world = false;           // the world map (its islands), not one area's capture
    // A town's or dungeon's areas as its minimap draws them: each capture in the game's live clarity for it
    // (CPP_MiniMapAreaManager.AreaDataMap: the current area Clear, 1 at full opacity; the others Fainty, 0.6 at 0.75, or Hidden, 0:
    // never drawn, nor any area the game does not list), in the game's order: by the capture's BasePriolity, the higher on top (a
    // faint floor above can cross the current one, as on the game's minimap).
    struct Layer {
        std::string texture;
        double wx = 0, wy = 0, bw = 0, bh = 0;
        float shade = 1, alpha = 1;
        bool here = false;
        int prio = 0;
    };
    std::vector<Layer> layers;
    std::vector<Island> islands;  // world: every island with a capture
    std::vector<Island> world_islands;  // the world map's islands, read in any map (the world view from a town)
    std::vector<Landmark> landmarks;    // the places the world map shows
    int map_type = -1;                  // this map's MAP_DATA.MapType (1 dungeon: the game allows no fast travel from it)
    int here = -1;                      // the landmark of the town or dungeon the player is in (index), -1 none or on the world map
    std::vector<MapIcon> icons;
    // The objectives in this map: minimap entries whose quests (RelatedQuestIdList) are in progress, and the one the game marks as
    // the quest target. main: a main-story quest's (or the marked one when its quests are unknown); side: a side quest's. One
    // place can be both (a town the story and a side quest both lead to).
    struct Goal {
        double x = 0, y = 0, z = 0;
        bool main = true, side = false;
        bool tracked = false;  // the quest the player tracks (PreferredQuestId) leads here
        bool avail = false;    // a side quest the player can take here and has not yet (the game's NoOrderStory icon)
    };
    std::vector<Goal> goals;
    std::vector<Goal> world_goals;  // the world map's objectives (land coordinates), read in any map (the world view from a town)
    // The espers' dwellings the game marks on its world map (land coordinates), read in any map: a rumour heard puts one there
    // The world map's own spots besides its places: the espers' dwellings, the story's marked points and doors (rows of the game's
    // field object list whose condition holds, in the icon the game binds to their interact type), and the airship once it is out
    struct Dwelling {
        double x = 0, y = 0;
        std::string icon = "ICON_MAP_L_Beast";  // UI texture under Icon/MAP/
    };
    std::vector<Dwelling> dwellings;
    // The areas the world map circles around some of its spots (where an esper's dwelling may be, a story search spot): the
    // field object list's AreaDataMap (row -> AreaObjectData.Size), shown while the row's condition holds. d: across, land units.
    struct Area {
        double x = 0, y = 0, d = 0;
    };
    std::vector<Area> areas;
};

// An objective into the list (kind bits: 1 main, 2 side), merged with one already within near land units of it
void AddGoal(std::vector<MapState::Goal>& goals, double x, double y, int kind, bool tracked, double near = 50, double z = 0);
// At most max of them: the tracked quest's kept first, then the story's, the others after; the story's first in the result
void RankGoals(std::vector<MapState::Goal>& goals, size_t max);

// The battle command menu as the game shows it (CPP_VM_BtlCmd): the open list and its cursor, or the target choice.
struct ActionRef {
    int cat = 0, id = 0;  // eActionCategory (0 none: a command list, 1 skill, 2 item) and its id
    bool operator==(const ActionRef& o) const { return cat == o.cat && id == o.id; }
};
struct BattleMenu {
    bool valid = false;  // the reads check out: the page shows it and taps may drive it
    bool open = false;   // the game is showing the command window
    int state = 0;       // 0 a list, 1 choosing a target (the path ends in an action: a skill, Attack, an item), 2 the resonance wheel
    std::vector<ActionRef> entries;
    int cursor = -1;
    std::vector<ActionRef> path;  // the choices that led to this list (Skills > Fire)
    std::vector<uint64_t> targets;  // the CPP_BtlUnits under the game's target pointer (CPP_VM_BtlUnitParam.TargetSelectState Main)
    std::vector<uint64_t> sub;      // the others the action reaches (TargetSelectState Sub: an area attack)
    int actor = 0;                  // the unit whose command it is (CPP_BtlUnitManager.m_pCmdSelectUnit; unit id, 0 unknown)
    ActionRef focus;                // the game's focused entry (FocusCmdData): the open list holds it at the cursor
    // state 2: the resonance wheel (the game's Finish command, CPP_VM_FinishCmd.EntryDataList): one choice per d-pad direction
    struct Finish {
        bool enable = false;
        int skill = 0, vision = 0, uid = 0;
        int dir = -1;       // EUINavigation: 0 left, 1 right, 2 up, 3 down
        uint64_t unit = 0;  // the CPP_BtlUnit of UnitUniqueId (0 unknown)
        bool operator==(const Finish& o) const { return enable == o.enable && skill == o.skill && vision == o.vision && uid == o.uid && dir == o.dir && unit == o.unit; }
    };
    std::vector<Finish> finish;
    uint64_t vm = 0, list = 0, units = 0;  // CPP_VM_BtlCmd, the open CPP_BtlCmdList*, CPP_BtlUnitManager (RefreshMenu)
};

struct BattleUnit {
    int id = 0;
    bool enemy = false;
    int hp = -1, max_hp = -1, mp = -1, max_mp = -1;
    std::string name;
    uint64_t param = 0;  // the live CPP_BtlUnitParameter (Reader::RefreshBattle re-reads HP/MP from it)
    uint64_t unit = 0;   // the CPP_BtlUnit (the command menu's targets point at it)
    int bp = -1, max_bp = -1;  // the break gauge; an enemy whose gauge is empty is staggered
    bool staggered = false;
    uint64_t owner = 0;  // a vision: the CPP_BtlUnit it is equipped to (it fights beside that character)
    int uid = -1;        // the battle's unique id for it (CPP_VM_BtlUnitParam.UniqueID: the timeline names units by it; 0 is a
                         // real id), -1 unknown
    int face = 0;        // UNIT_PARAMETER.FaceIconId: its timeline face (Icon/Unit_Face_Timeline), 0 none
    bool boss = false;   // UNIT_PARAMETER.IsBoss
    int level = -1;      // the unit's level (CPP_UnitParameter, with the id), -1 not read
};

// The enemies the party has met in this game (this launch): what the battle shows of each, from the unit's own parameters. The page
// names an enemy from its id (ST_UnitName). Not readable on this version yet: weaknesses, resistances, Libra (see tools/ffr/NOTES.md).
struct BestiaryEntry {
    int id = 0;       // the unit id: the entry's key
    int seen = 0;     // battles it was in
    int level = -1, max_hp = -1, max_mp = -1, max_bp = -1;  // the last values read (-1 none)
    int face = 0;     // FaceIconId (the timeline face), 0 none
    bool boss = false;
};
struct BestiaryLog {
    std::vector<BestiaryEntry> entries;  // in the order they were met
    std::vector<int> counted;            // the ids already counted in the battle running now
};
// One read of the battle: every enemy in it (not an ally, a guest, or a vision) is entered, once per battle in its count, also when it
// joins the fight later (a summon, a new phase). Out of a battle it only readies the next count.
void NoteEnemies(BestiaryLog& b, const std::vector<BattleUnit>& battle, bool in_battle);

// The battle's results while the game shows them (CPP_VM_BattleResult.BtlResultData, BTL_RESULT_DATA)
struct BattleResult {
    bool showing = false;  // the results layout is up (CPP_WBP_Btl_ResultLayout, an activatable widget: bIsActive)
    int exp = 0, bonus_exp = 0, gil = 0, bonus_gil = 0, gil_before = 0, ap = 0, bonus_ap = 0;
    struct Unit { int id = 0, exp_before = 0, exp_after = 0, level_before = 0, level_after = 0, ap = 0; bool dead = false; };
    struct Vision { int id = 0, unit = 0, ap = 0, rank_before = 0, rank_after = 0; };
    struct Item { int id = 0, num = 0; };
    std::vector<Unit> units;
    std::vector<Vision> visions;
    std::vector<Item> items;
};

// The battle's turn order as the game's timeline shows it (CPP_VM_BtlTimeLine.TurnVMMap: CPP_VM_BtlTurn.EntryDataList)
struct TurnEntry {
    int uid = 0;    // BtlTimelineEntryData.UnitUniqueId (-1 for the finish phase: the visions' resonance, not one unit)
    int unit = -1;  // index in GameState::battle, -1 not found
    int line = 0;   // EUIBtlTurnTimeLine: 0 this turn, 1 the next, 2 an additional turn
    int phase = 0;  // eBtlPhaseType: 0 normal, 1 additional, 2 finish
};

// A conversation or story scene (the Event layer's talk layout and the game's backlog, CPP_BacklogSubsystem)
struct TalkLine {
    std::string speaker, text;
    bool operator==(const TalkLine& o) const { return speaker == o.speaker && text == o.text; }
};
struct TalkState {
    bool valid = false;          // the backlog was read
    bool active = false;         // a talk window is up on the Event layer
    std::vector<TalkLine> backlog;  // the game's backlog (its newest lines, oldest first; the newest is the one on screen)
    bool load_menu = false;
};

// The companion's log of the whole game's talk (it keeps every line, the game's backlog only its newest 30): every backlog line
// seen in order, and the last backlog merged (`window`), which tells a window read again or slid on from a line
// said twice. It lasts as long as the game that is running (NewGame clears it); nothing is stored between two launches.
constexpr size_t kTalkTail = 40;  // the lines the Dialog page gets (GameState::dialog): the newest it can draw, ending at the view's line
struct TalkLog {
    std::vector<TalkLine> seen;
    std::vector<TalkLine> window;        // the last valid backlog (the game's window: it only grows to 30, then slides)
    float play_time = 0;                 // the last play time seen: it going back means another save was loaded
};
// How many of the backlog's first lines are the log's last ones (the longest such overlap)
size_t TalkOverlap(const std::vector<TalkLine>& seen, const std::vector<TalkLine>& backlog);
// A read of the game's backlog (every line text read): its lines after the overlap with the last window read are added. A window
// read again adds nothing; one that grew or slid adds its new lines, even if they repeat the last ones. No overlap with the last
// window (more than 30 lines went by between reads): the log's recent lines are tried, else every line is new, after a marker
// line (speaker "", text kTalkGap) when a window that did not shrink shows lines were missed. Returns how many lines were added.
size_t MergeTalk(TalkLog& log, const std::vector<TalkLine>& backlog);
extern const char* const kTalkGap;
// The first read after another game was loaded: the backlog still holds the last game's lines, so it only becomes the window
void SeedTalk(TalkLog& log, const std::vector<TalkLine>& backlog);
// A game was loaded (loaded: in game again after the title) or the play time went back: another game, the log is cleared. True when it was.
bool NewGame(TalkLog& log, bool loaded, float play_time);
// A quest's journal (its SummaryList): each entry is the story so far, so a later one repeats the earlier ones and goes on (and the
// same entry is often there several times). Drops every entry that a later entry equals or continues; the rest keep their order.
std::vector<std::string> StoryEntries(const std::vector<std::string>& log);

// A field object's visibility condition as the game writes it (CollectedFieldObjectData.VisibleCondition), e.g.
// "!{flag:326}&{progress:45}>=10": {progress:N} is the save's progress counter N, {flag:N} its event flag N, then numbers,
// == != < > <= >=, ! & | (& before |) and parentheses. Empty: always. ok is false (and the answer false) when it does not parse.
bool EvalCondition(const std::string& expr, const std::function<int(int)>& progress, const std::function<bool(int)>& flag, bool& ok);
// A scroll position moved by delta, kept in [0, max] (a negative max is 0)
inline int ClampScroll(int pos, int delta, int max) { return std::max(0, std::min(pos + delta, max)); }

// A line of the companion's own log of the conversation (it keeps more than the game's backlog)
struct DialogLine {
    std::string speaker, text;
};
// The page's lines from the log: up to kTalkTail ending `scroll` lines before the newest (the newest shown last)
void TalkTail(const TalkLog& log, int scroll, std::vector<DialogLine>& out);

struct GameState {
    bool in_game = false;  // a field (or card game) game mode is running: not the title or boot screens
    bool save_ok = false;
    uint64_t save_object = 0;
    int clock_minute = -1, battery_pct = -1;
    bool charging = false;
    int money = 0, difficulty = 0;
    float play_time = 0;
    std::vector<int> party;
    int guest = 0;  // a temporary ally who fights beside the party (SaveData_Party.guestUnitId), 0 none
    std::vector<UnitState> units;
    std::vector<ItemStack> inventory;
    MapState map;
    bool in_battle = false;
    std::vector<BattleUnit> battle;
    BattleMenu menu;
    std::vector<TurnEntry> turns;  // the timeline: who is still to act this turn (in order), then the next turn's order
    bool turns_valid = false;
    BattleResult result;
    int acting = -1;               // the unit acting now (index in battle): the game's list drops a unit when its turn begins
    int acting_phase = 0;          // its entry's phase (1 an extra action); 2 with acting -1: the resonance finish (the visions)
    // A conversation (filled by the module from TalkState: its own log of this conversation, oldest first)
    bool in_dialog = false;
    std::vector<BestiaryEntry> bestiary;  // the enemies met (the module's Bestiary, copied here for the page)
    std::vector<DialogLine> dialog;  // the page's lines (TalkTail), the one shown last
    int dialog_total = 0;            // every line the log holds (the page's scroll runs over them)
    std::string status;  // diagnostic
    std::unordered_map<int, EquipInfo> equipment;  // from the game's equipment table (static)
    std::unordered_map<int, ConsumableInfo> consumables;  // from the game's consumables and skill tables (static)
    std::vector<Quest> quests;  // the journal: the game's quests (read about once a second)
    int tracked_quest = -1;     // CPP_QuestSubsystem.PreferredQuestId
    uint64_t Hash() const;
};

class Guest {
public:
    explicit Guest(const EdenDsmodHostApi* h = nullptr) : h_(h) {}
    void Set(const EdenDsmodHostApi* h) { h_ = h; }
    bool Read(uint64_t a, void* out, size_t n) const {
        return h_ && a && h_->read_memory(h_->userdata, a, out, n) == EDEN_DSMOD_TRUE;
    }
    template <class T> T Get(uint64_t a, T def = T{}) const {
        T v;
        return Read(a, &v, sizeof v) ? v : def;
    }
    const EdenDsmodHostApi* host() const { return h_; }

private:
    const EdenDsmodHostApi* h_;
};

class Reader {
public:
    // Per-build roots; false when this build is unknown or the roots do not validate.
    bool Init(const EdenDsmodHostApi* host, const char* build_hex, std::string& why);
    void Update(const EdenDsmodHostApi* host, GameState& out);
    // Between full updates in a battle: re-read only HP/MP of the units Update found (a few small reads).
    // False when a unit no longer checks out (the next full update rebuilds the list).
    bool RefreshBattle(const EdenDsmodHostApi* host, GameState& s);
    // The command menu's cursor and state between full updates (a few reads); false when it no longer checks out.
    bool RefreshMenu(const EdenDsmodHostApi* host, GameState& s);
    // Every tick: only the player's position and heading (a handful of reads), for the live map marker.
    bool ReadPlayer(const EdenDsmodHostApi* host, MapState& m);
    // The world map menu (a few reads). scan: when its objects are not known yet, look for them (at most every 700 ms; they are
    // made the first time the map opens). False when they are not found.
    bool ReadWorldMenu(const EdenDsmodHostApi* host, WorldMenu& w, bool scan);
    int PlayerMapId(const EdenDsmodHostApi* host);  // the map the player is in (-1 unknown)
    // DA_WldMapParameter and its class, for the guest helper's fast travel (the game's rules read it); false while not found
    bool TravelAsset(const EdenDsmodHostApi* host, uint64_t& da, uint64_t& cls);
    // DA_UI_SkillAction (required) and DA_UI_SkillTargeting (0 when not found), for the guest helper's item use
    bool ItemAssets(const EdenDsmodHostApi* host, uint64_t& action, uint64_t& action_cls, uint64_t& target, uint64_t& target_cls);
    // CPP_QuestSubsystem and its class, for the guest helper's quest tracking
    bool QuestSystem(const EdenDsmodHostApi* host, uint64_t& sub, uint64_t& cls);
    bool ReadUi(const EdenDsmodHostApi* host, UiState& u);  // a dozen reads; false when the layout is not found
    // The field's minimap widget, from the Game layer (calls ReadUi; a few reads). False when there is no field layout.
    bool ReadMinimap(const EdenDsmodHostApi* host, Minimap& m, UiState* ui = nullptr);
    bool ReadSensor(const EdenDsmodHostApi* host, EncounterSensor& e);
    // The conversation: the backlog and the talk window (calls ReadUi). False when the backlog is not found.
    bool ReadTalk(const EdenDsmodHostApi* host, TalkState& t, bool scan);
    std::string Name(uint32_t id);
    // The FNames of these strings (0: not in the pool), looked up a block of the name pool per call (128 KiB); true when done
    // (all found, or the pool searched). want must stay the same between calls.
    bool FindNames(const EdenDsmodHostApi* host, const std::vector<std::string>& want, std::vector<uint32_t>& ids);
    std::string Debug();  // the battle command objects found (development logging)

private:
    struct Obj {
        uint64_t addr = 0, cls = 0;
        uint32_t index = 0;
    };
    void Scan();
    bool Alive(const Obj& o) const;
    std::string ClassName(uint64_t cls);
    void ReadSave(GameState& s);
    void ReadMap(GameState& s);
    void ReadBattle(GameState& s);
    void ReadMenu(GameState& s);
    void ReadMenuHead(GameState& s);  // open, focus, cursor, path, actor, targets (a few reads)
    void FindList(BattleMenu& mn);    // the open list: a pass over the object array for this menu's lists
    bool ListMatches(const BattleMenu& mn);
    uint64_t last_find_ms_ = 0, menu_list_ = 0;
    std::unordered_map<uint64_t, bool> list_class_;
    std::unordered_map<uint64_t, uint64_t> unit_vms_;  // CPP_BtlUnitParameter -> its CPP_VM_BtlUnitParam
    std::unordered_map<uint64_t, bool> unit_vm_class_, timeline_class_;
    uint64_t last_result_find_ms_ = 0;
    uint64_t last_vm_find_ms_ = 0;
    void FindUnitVms(const GameState& s);
    Obj timeline_vm_;  // CPP_VM_BtlTimeLine (made with the battle's UI)
    void ReadTimeline(GameState& s);
    void PhaseActor(GameState& s);  // the command's unit in an extra action or the finish (from the last timeline read)
    void ReadResult(GameState& s);  // the results, while the game shows them
    // the last read's lists (unique id, phase): who left this turn's list is the one acting
    std::vector<std::pair<int, int>> turn_now_, turn_next_;
    std::pair<int, int> acting_{-1, -1};
    Obj backlog_;      // CPP_BacklogSubsystem
    Obj finish_vm_;  // CPP_VM_FinishCmd (made when the resonance wheel first opens)
    std::unordered_map<uint64_t, bool> finish_class_;
    uint64_t last_finish_find_ms_ = 0;
    void ReadFinish(GameState& s);
    void ReadIcons(MapState& m);
    void ReadLandmarks(MapState& m);
    void ReadWorldGoals(MapState& m);
    void ReadDwellings(MapState& m);
    // The minimap entries and the world map's quest places, walked each time the quest list is read again (about once a second:
    // both are long lists, and the quests they are checked against change only that often); between walks the last results are
    // given again. A new map, area or tracked quest walks at once.
    struct MapWalk {
        int map_id = -1, area_id = -1, preferred = -1;
        bool world = false;
        std::vector<MapIcon> icons;
        std::vector<MapState::Goal> goals, world_goals;
        std::vector<MapState::Dwelling> dwellings;
        std::vector<MapState::Area> areas;
    } walk_;
    // The field object list's dwelling rows (static data, read once): where each is and the condition that shows it
    struct DwellingRow {
        double x = 0, y = 0;
        std::string cond, icon;  // (icon "": a row with only an area)
        double area = 0;         // the circle around it, across (AreaDataMap's Size.X), 0 none
    };
    uint64_t dwelling_list_ = 0;  // the list they were read from (CPP_UI_WldMapSubsystem.FieldObjectListDA)
    std::vector<DwellingRow> dwelling_rows_;
    struct MapRow {
        std::string name;
        std::string name_ns, name_src;  // the name's string table and source text, while the game has not looked it up
        int type = -1, group = -1, same = -1;
        bool found = false;
        uint64_t name_ms = 0;  // when the name was last looked up (the game resolves some texts late)
        uint64_t row = 0;
    };
    void LoadMapRows();  // every map's group, same-map and type, once the tables are loaded
    bool rows_loaded_ = false;
    std::vector<int> Mates(int id);  // the maps that are the same place: its group or same-map id
    int last_here_ = -1;  // the last place found for the player (map id): kept inside a building or a dungeon floor without one
    Obj lm_list_;          // DA_LandmarkList (always loaded): the places when the world map's own table is empty
    const MapRow& MapInfo(int id);  // the game's map table row (MAP_DATA), cached once found
    std::unordered_map<int, MapRow> map_rows_;
    Obj wld_sub_, wld_vm_, wld_list_, dialogs_, main_vm_;  // (main_vm_: CPP_VM_MainMenu)
    Obj widgets_;                                          // CPP_GameWidgetManagerSubsystem (its PrimaryGameLayout +0x30)
    Obj map_mgr_, sensor_vm_;                              // CPP_MapManager (the map's), VM_EncountSensor_C (the minimap's)
    uint64_t last_sensor_scan_ms_ = 0;
    Obj wld_param_;                                        // DA_WldMapParameter (always loaded)
    Obj skill_action_, skill_targeting_;                   // DA_UI_SkillAction, DA_UI_SkillTargeting (always loaded)
    void LoadConsumables();
    bool consumables_loaded_ = false;
    std::unordered_map<int, ConsumableInfo> consumables_;
    uint64_t layout_ = 0;                                  // the layout the layer table was read from
    std::vector<std::pair<std::string, uint64_t>> layers_; // its Layers: tag, widget stack  // CPP_UI_WldMapSubsystem, VM_WldMap, VM_WldMapLandmarkList, CPP_DialogManager
    uint64_t last_wm_scan_ms_ = 0;
    // The quests the game holds (CPP_QuestSubsystem.QuestDataMap): id -> category (EQuestCategory) and progression, ~once a second
    struct QuestInfo {
        uint8_t cat = 0, prog = 0;
    };
    bool ReadQuests();  // true when the list was read again on its clock (about once a second)
    std::unordered_map<int, QuestInfo> quests_;
    int preferred_quest_ = -1;  // CPP_QuestSubsystem.PreferredQuestId (read with the quests)
    // An entry's quests and the game's mark -> what kind of objective it is (0 none); tracked: the tracked quest is one of them
    int GoalKind(const int32_t* ids, int n, bool marked, bool& tracked) const;
    // The world map's quest places, kept from the last time the player was out on it (its entries are not loaded in a town)
    struct WorldSpot {
        double x = 0, y = 0;
        std::vector<int32_t> ids;
        bool marked = false;
    };
    std::vector<WorldSpot> world_spots_;
    uint64_t last_quest_ms_ = 0;
    void Heading(MapState& m, double yaw_fallback);
    uint64_t Resolve(int32_t index, int32_t serial);  // FWeakObjectPtr -> UObject*
    std::string SoftPath(uint64_t soft);

    Guest g_;
    uint64_t main_ = 0, blocks_ = 0, objarr_ = 0;
    std::unordered_map<uint32_t, std::string> names_;
    uint32_t find_block_ = 0;
    std::vector<uint8_t> find_buf_;
    std::unordered_map<uint64_t, std::string> class_names_;
    void ReadUnitParams(GameState& s);
    void LoadEquipment();
    // Visions add to the stats through their mastery tables: passive skills and flat parameters unlocked by the vision's
    // awakening points, and by the synchro points of the character wearing it. Passives raise a parameter by a percentage.
    struct MasteryRow {
        int pts = 0;
        std::vector<int> passives;
        std::vector<std::pair<int, int>> flats;  // eUnitParameterType, value
    };
    struct VisionPoints {
        int awakening = 0;
        std::unordered_map<int, int> synchro;  // unit id -> points
    };
    void LoadSkillTables();
    bool skills_loaded_ = false;
    std::unordered_map<int, std::vector<MasteryRow>> awakening_, synchro_;    // vision id -> rows
    std::unordered_map<int, std::vector<std::pair<int, int>>> passive_pct_;  // passive id -> (eUnitParameterType, percent)
    std::unordered_map<int, VisionPoints> vision_points_;                     // from the save, every update
    bool IsGameplayMode(uint64_t cls);
    bool IsA(uint64_t cls, const char* base);  // the class or one of its ancestors is named base
    std::map<std::pair<uint64_t, std::string>, bool> isa_;
    std::unordered_map<uint64_t, bool> mode_classes_;
    Obj result_layout_, result_vm_;
    Obj save_mgr_, quest_sub_, minimap_, battle_, controller_, assets_, game_mode_, cmd_vm_, cmd_mgr_;
    std::vector<Obj> unit_params_, map_tables_, cmd_lists_;
    std::unordered_map<int, std::string> map_names_;
    std::string MapName(int id);
    std::string FTextString(uint64_t ftext, int max_chars = 256);
    bool StringTableSource(uint64_t ftext, std::string& ns, std::string& src);
    std::string FStringAt(uint64_t fstring, int max_chars);
    void ReadQuestList(GameState& s);
    std::vector<Quest> quest_list_;
    uint64_t last_quest_list_ms_ = 0;
    struct QuestTexts { int prog = -1, summaries = -1; uint64_t read_ms = 0; Quest q; };
    std::unordered_map<int, QuestTexts> quest_texts_;
    std::unordered_map<std::string, Obj> string_tables_;  // the loaded UStringTable objects by name (ST_EventQuestTitle)
    std::unordered_map<int, EquipInfo> equipment_;
    bool equipment_loaded_ = false;
    uint64_t last_scan_ms_ = 0;
    double last_px_ = 0, last_py_ = 0, heading_ = 0;  // the movement heading (ReadMap)
    bool have_pos_ = false, have_heading_ = false, was_battle_ = false;
    int last_map_ = -1;
    uint32_t scans_ = 0;
};

} // namespace ffr
