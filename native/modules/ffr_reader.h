// SPDX-FileCopyrightText: Copyright 2026 Daniel Vergara
// SPDX-License-Identifier: GPL-3.0-or-later
// FINAL FANTASY RESONANCE companion: read-only game state (UE 5.6 object array + reflection-derived offsets).
#pragma once

#include <algorithm>
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/mods/dsmod_module_abi.h"

namespace ffr {

constexpr int kParamTypes = 21;  // eUnitParameterType's entries

struct UnitState {
    int id = 0, xp = 0, hp = 0, mp = 0, vision = -1, weapon = -1, armor = -1, join = 0;
    int sync_points = -1, sync_floor = 0, sync_next = -1;  // equipped duo, bounding mastery milestones
    int sync_rank = -1;  // its Mastery Rank (MR, 0 to 9 as the game counts it), -1 while the Vision's mastery table is unknown
    bool usable = false;
    std::vector<int> accessories;
    std::vector<int> skills;  // equipped skills (SaveData_UnitParameter.equipSkillList), -1 = empty slot
    // From the live unit parameter object when one is found (-1 = unknown).
    int level = -1, max_hp = -1, max_mp = -1;
    int stats[8] = {-1, -1, -1, -1, -1, -1, -1, -1};  // atk def int mnd div agi (+2 spare)
    // What the stats are made of, for the what-ifs (StatsWith): the live object's base parameters and the save's permanent additions
    // (SaveData_UnitParameter.baseParameterList), both by eUnitParameterType, and the passives it always has (passiveSkillIdList)
    int base[kParamTypes] = {}, seeds[kParamTypes] = {};
    std::vector<int> innate;
    std::vector<int> exp_curve;  // its own EXP curve (ExpCurve), kept only when it brackets its level and EXP; empty: unknown
};

struct EquipInfo {
    int type = 0, detail = 0;  // eEquipmentType, eEquipmentDetailType
    int params[21] = {};       // eUnitParameterType -> bonus
    std::vector<int> passives; // passive skills the piece grants (EQUIPMENT_ITEM_DATA.passiveList)
};

// A level of a vision (VISION_MASTERY_DATA): the points it takes and what it unlocks, by id. A vision has two ladders: its Awakening
// Level (0 to 3, the same for everyone) and its Mastery Rank (MR 0 to 9, each character's own)
struct VisionLevel {
    int level = 0, pts = 0;
    std::vector<int> skills, passives, commands, masters;
    std::vector<std::pair<int, int>> flats;  // eUnitParameterType, value
};
// A vision as the game's tables have it: its ladders (lowest level first), its resonance and its roles (eUnitRole)
struct VisionInfo {
    std::vector<VisionLevel> awakening, mastery;
    int resonance = -1;
    std::vector<int> roles;
};
// What the passives are to the stats: the lasting percentages they add (eUnitParameterType, percent), what each ability costs in AP
// (SKILL_BASE_DATA.equipCost), and the vision whose mastery passives a Mastery Ability stands for
struct AbilityInfo {
    std::unordered_map<int, std::vector<std::pair<int, int>>> passive_pct;
    std::unordered_map<int, int> cost, master_vision;
};
using VisionTable = std::unordered_map<int, VisionInfo>;
// A vision the player has (SaveData_Vision): its awakening points, and each character's mastery points (MRP) by unit id
struct OwnedVision {
    int id = 0, awakening = 0;
    std::map<int, int> points;
    bool operator==(const OwnedVision& o) const { return id == o.id && awakening == o.awakening && points == o.points; }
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

// What the descriptions' tokens name: a skill's effects (SKILL_EFFECT_DATA, table 29), in order, each its ParamList
// ({{EffectNParamM}}) and its duration in turns ({EffectNTurn}; -1 not read)
struct Effect {
    std::vector<int> params;
    int turn = -1;
};
using EffectParams = std::vector<Effect>;
struct SkillEffects {
    std::unordered_map<int, EffectParams> skills;    // SKILL_DATA (table 25) id
    std::unordered_map<int, EffectParams> passives;  // PASSIVE_SKILL_DATA (table 26) id
};

struct SkillDetail {
    int cost = -1, power = -1, hits = -1, accuracy = -1, critical = -1;
    int element = 0;
    std::string status;
};
using SkillDetails = std::unordered_map<int, SkillDetail>;

// An enemy's reaction to each element (UNIT_PARAMETER.ElementResistanceList), indexed by kElements (1 Fire .. 8 Dark): 0 normal,
// then kReactions' order (1 Weakness, 2 Halved, 3 Invalid, 4 Absorb, 5 Reflect). ok: read and vouched (else nothing is shown).
constexpr const char* kElements[9] = {"", "Fire", "Ice", "Wind", "Earth", "Thunder", "Water", "Light", "Dark"};
constexpr const char* kReactions[6] = {"", "Weakness", "Halved", "Invalid", "Absorb", "Reflect"};
struct Affinities {
    bool ok = false;
    uint8_t of[9] = {};
};
// A monster's race (UNIT_PARAMETER.Race, an eRace): its raw value and its enum entry name; {0, ""} for None or when not read
struct Race {
    int value = 0;
    std::string name;
};
// A monster's obtainable items (its UNIT_PARAMETER row): [0] normal, [1] rare; -1 not read, item 0 none. The rate is
// the table's raw number (its unit is not known).
struct Drops {
    int item[2] = {-1, -1}, rate[2] = {-1, -1};
};
// The save's record of a unit (CPP_MuchaGameSaveData.unitList, keyed by SaveId = the unit id for an enemy): scanned (Libra, the
// analysis), battles won against it, and the elements whose reaction the player has seen (bit e for kElements[e])
struct EnemyRecord {
    bool analyzed = false;
    int defeats = 0;
    uint16_t revealed = 0;
    // The save keys its records by SaveId (UNIT_PARAMETER +0x34), which several units can share (a monster's variants) and which
    // need not be a unit's id: GameState::records holds each record under every unit that shares its SaveId once the unit table is
    // read (save_id: that SaveId), primary marking the one that stands for it in the Bestiary's saved monsters
    int save_id = 0;
    bool primary = true;
};

// A unit's status (an ailment, a buff or a debuff: an eUnitStatusCondition), by the game's own enum entry name, and its kind: what
// UNIT_STATUSCONDITION_DETAIL_DATA says of it (isDebuff a lowered stat, else isBadStatus an ailment, else a bonus), -1 unknown
enum StatusKind { kStatusUnknown = -1, kStatusBonus = 0, kStatusBad = 1, kStatusDebuff = 2 };
struct UnitStatus {
    std::string name;
    int kind = kStatusUnknown;
    bool operator==(const UnitStatus& o) const { return name == o.name && kind == o.kind; }
};

// The game's reflection, read through callbacks (the reader's guest memory; a synthetic image in the tests): the offset of a
// reflected struct's first TArray of `inner` structs, among its properties and then its parents', -1 when there is none.
// UStruct: name +0x18, SuperStruct +0x40, ChildProperties +0x50; FField: class +0x8 (its name at +0), Next +0x18; FProperty:
// Offset +0x44; ArrayProperty inner +0x78; StructProperty struct +0x70 (tools/ffr/NOTES.md, UE 5.6 layout).
using MemRead = std::function<bool(uint64_t at, void* out, size_t n)>;
using NameOf = std::function<std::string(uint32_t)>;
int StructArrayOffset(uint64_t ustruct, const std::string& inner, const MemRead& read, const NameOf& name);
// The same walk by the property's name (FField Name +0x20): the property, its class name, Offset and ElementSize (+0x30); field 0
// and offset -1 when there is none.
struct Property {
    uint64_t field = 0;
    std::string cls;
    int offset = -1, size = 0;
};
SkillDetails ReadSkillDetails(uint64_t table, const MemRead& read, const NameOf& name);
Property MapDangerProperty(uint64_t row_struct, const MemRead& read, const NameOf& name);
Property FindProperty(uint64_t ustruct, const std::string& prop, const MemRead& read, const NameOf& name);
// SKILL_EFFECT_DATA's duration ({EffectNTurn}): effectEndActionNum, an Int at +0x10 (diagnostic 6: the effect that sets a status
// holds 2 or 3 on the spells whose description names turns), found by name and vouched by the same walk giving ParamList +0x38; -1
// when it is not there, not an Int, or the caution fails
int EffectDurationOffset(uint64_t effect_row, const MemRead& read, const NameOf& name);
// A TMap's element stride for primitive keys and values of these sizes (TPair, then the set's HashNextId and HashIndex)
int MapStride(int key_size, int value_size);
// Where the save's records are (unitList, found by name), vouched by the same walk giving the checked offsets: the manager's
// m_pGameSaveData +0x60, the save's Player +0x28 (its GameDifficulty +0x20) and its SaveData_UnitParameter array +0x60
struct RecordLayout {
    bool ok = false;
    int list = -1, stride = 0, id = -1, defeats = -1, analyzed = -1, elements = -1, map_stride = 0, key_size = 0;
    uint8_t analyzed_mask = 0;
    std::map<int64_t, int> element_of;  // eElement raw value -> kElements index
};
RecordLayout RecordLayoutOf(uint64_t manager_cls, uint64_t save_cls, const MemRead& read, const NameOf& name);
std::map<int, EnemyRecord> ReadRecords(uint64_t save, const RecordLayout& l, const MemRead& read);
// Where UNIT_PARAMETER's ElementResistanceList is (by name), vouched by the walk giving FaceIconId +0x188 and IsBoss +0x150. The
// same walk finds Race where diagnostic 6 read it (+0x41, one byte, eRace); its names stand apart from ok (no race: affinities still).
struct AffinityLayout {
    bool ok = false;
    int offset = -1, stride = 0, value_offset = 0, key_size = 0, value_size = 0;
    uint8_t boss_mask = 0;  // IsBoss's mask in its byte (+0x150)
    std::map<int64_t, int> element_of, reaction_of;  // raw values -> kElements / kReactions index (-1: a name not known)
    std::map<int64_t, std::string> race_names;       // eRace raw value -> entry name ("" None); empty: Race not read
    bool rewards = false;                            // Experience +0x154 and Money +0x158 found (Int), apart from ok too
    bool drops[4] = {};  // DropNormalItem +0x15c, DropNormalItemRate +0x160, DropRareItem +0x164, DropRareItemRate +0x168 (Int), each
    bool steal[3] = {};  // StealNormalItem +0x16c, StealRareItem +0x170, StealItemRate +0x174 (Int), each
    bool points[2] = {};  // MaxMagicPoint +0x5c, MaxBreakPoint +0x60 (Int), each
    bool description = false;  // Description +0x20 (Text)
};
AffinityLayout AffinityLayoutOf(uint64_t unit_param, const MemRead& read, const NameOf& name);
Affinities ReadAffinities(uint64_t row, const AffinityLayout& l, const MemRead& read);
// A UNIT_PARAMETER row's race (a live unit's row copy too): {0, ""} when Race was not found, or for a value its enum does not name
Race ReadRace(uint64_t row, const AffinityLayout& l, const MemRead& read);
// The status conditions as the game's UNIT_STATUSCONDITION_DETAIL_DATA table holds them: the enum its statusCondition names
// (eUnitStatusCondition: every entry's name, None "", _MAX left out) and each listed value's kind. Columns found by name where
// the diagnostics read them: statusCondition +8, isBadStatus +9, isDebuff +0xa (bools under their masks). Empty when off.
struct StatusInfo {
    std::map<int64_t, std::string> names;
    std::map<int64_t, int> kind;  // StatusKind
};
StatusInfo StatusInfoOf(uint64_t detail_table, const MemRead& read, const NameOf& name);
// A unit's statuses (ailments, buffs and debuffs alike): CPP_BtlUnitParameter's TArray at +0x2b0 (diagnostic 4), each element's
// first int32 an eUnitStatusCondition. The element's size is not known: one element needs none; with more, a size (0xc, 0x10, 0x18,
// 0x20) fits when every element it reads has a name, neither -1 nor 0, and the read stands only when every size that fits reads the
// same list. `stride` keeps the size for the launch once one alone fits (0: not yet). False, and none, when a value has no name,
// past 16 elements, or when the sizes leave a doubt.
bool ReadStatusList(uint64_t param, const StatusInfo& info, int& stride, const MemRead& read, std::vector<UnitStatus>& out);
// A unit view model's gauges: CPP_VM_BtlUnitParam.ParamPointVMMap (+0xb0, Map<eUnitParameterType, VM_UnitParamPoint_C*>),
// each gauge's CurrentPoint +0xb8, MaxPoint +0xbc, ParamType +0xd8 and its CurrentLevel and MaxLevel (diagnostics 2 and 5). Found by
// name, vouched by the walks giving UniqueID +0x198 and TargetSelectState +0x1ba (the view model) and the gauge's three offsets;
// the gauge types by their entry names (HitPoint, LimitBurstPoint), -1 when the enum has no such entry.
struct PointLayout {
    bool ok = false;
    int key_size = 0, stride = 0;   // the map's key and element size
    int64_t hp = -1, lb = -1;       // HitPoint's and LimitBurstPoint's raw values
    int type_size = 0, level = -1, max_level = -1;
    int predict_enabled = -1;
    uint8_t predict_mask = 0;
};
PointLayout PointLayoutOf(uint64_t vm_cls, uint64_t point_cls, const MemRead& read, const NameOf& name);
// One gauge of a unit view model, its type checked against the gauge's own ParamType; false when there is none or a read fails
struct Gauge {
    int cur = -1, max = -1, level = -1, max_level = -1;
    bool Full() const { return (max > 0 && cur >= max) || (max_level > 0 && level >= max_level); }
};
bool ReadGauge(uint64_t vm, int64_t type, const PointLayout& l, const MemRead& read, Gauge& out);
int PredictedHp(uint64_t vm, const PointLayout& layout, const MemRead& read, const NameOf& name);
// What a battle shows of an enemy's affinities: CPP_VM_BtlUnitParam.ElemResistDataList (+0x100, diagnostic 1), an array of
// UIUnitElemResistData {element, resistance, bIsAnalyzed}, found by name and vouched by UniqueID +0x198 and TargetSelectState
// +0x1ba. The elements are named by their enum's entries (kElements).
struct ResistLayout {
    bool ok = false;
    int stride = 0, element = -1, element_size = 0, analyzed = -1;
    uint8_t analyzed_mask = 0;
    std::map<int64_t, int> element_of;  // eElement raw value -> kElements index
};
ResistLayout ResistLayoutOf(uint64_t vm_cls, const MemRead& read, const NameOf& name);
// The elements the game marks analyzed on this enemy (bit e for kElements[e]), 0 when none or not read
uint16_t ReadRevealed(uint64_t vm, const ResistLayout& l, const MemRead& read);
// A character's own EXP curve ([L-1] = the total EXP level L needs; empty when anything is off). Its row of the UNIT_PARAMETER table
// (by its ID) holds LevelParamId; the UNIT_LEVEL_PARAMETER_LIST row of that ID holds a DataTable (one per character, outside the
// game's table map) whose UNIT_LEVEL_PARAMETER rows give each Level's RequiredExperience, the step from the level before. Columns
// are found by name, each table's walk vouched by the offsets the diagnostics read: UNIT_PARAMETER ID +8 and Level +0x38
// (LevelParamId +0x3c), the list's ID +8 and DataTable +0x10, the level table's Level +8 and RequiredExperience +0xc. Levels 1..N.
std::vector<int> ExpCurve(uint64_t unit_table, int unit_id, uint64_t list_table, const MemRead& read, const NameOf& name);
// What each level adds to a character: its level table's (the curve's) Add* columns, [L-1] for level L. Each column is read only where
// diagnostics 2-3 read it, by name: AddMaxHitPoint +0x10, AddMaxMagicPoint +0x14, AddAttack +0x18, AddDefence +0x1c, AddIntelligence
// +0x20, AddMind +0x24, AddAgility +0x28, AddSkillEquipCost +0x2c (Int) and AddSkills +0x30 (Array<int>); a column that is not there
// is -1 in every level (the skills: skills_ok false). Empty when the level table is off (as for the curve).
constexpr int kGainStats = 8;
struct LevelGains {
    std::vector<std::array<int, kGainStats>> stats;
    std::vector<std::vector<int>> skills;
    bool skills_ok = false;
};
LevelGains ReadLevelGains(uint64_t unit_table, int unit_id, uint64_t list_table, const MemRead& read, const NameOf& name);
// Whether a member's (level, EXP) sits in its curve: from its level's threshold to the next one's (the last level: from its own)
bool Brackets(const std::vector<int>& curve, int level, int xp);
int SavedExpLevel(int xp, const std::vector<int>& curve);
struct BestiaryEntry;
constexpr int kWorldMapId = 1000;  // the world map's id (DA_WldMapParameter.WldMapId): its battles' place
// Whether a live unit's row (its CPP_UnitParameter +0xc8) copies this unit table row: id (+0x30: the live id +0xf8), Level (+0x38),
// FaceIconId (+0x188) and IsBoss (under its mask)
bool RowMatches(uint64_t live_row, uint64_t table_row, const AffinityLayout& l, const MemRead& read);
// What a unit table row gives the Bestiary: level, face, boss, affinities, and its HP (MaxHitPoint +0x58) only when hp_ok (the
// reflection puts it there) on Normal difficulty (1: the battle scales the table's HP by the difficulty); its MP and break gauge
// likewise, each where AffinityLayout::points found it. The three as base values (base_*) on any difficulty, each column read on
// its own; an MP or a break gauge of 0 is a value
BestiaryEntry TableEnemy(int id, uint64_t row, const AffinityLayout& l, bool hp_ok, int difficulty, const MemRead& read);
// A member's synchro milestones from its Vision's mastery table (each row's masteryPoint): the last reached and the next
void SynchroMilestones(const std::vector<int>& milestones, UnitState& u);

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
    bool shown = true;  // the game's own world map shows it now (its capture's VisibleCondition holds)
};

// A place the world map shows (CPP_UI_WldMapSubsystem.FldObjDataMap: the known ones), in land coordinates. Besides those, every
// other entrance of the game's own landmark catalog (known false): the module shows them only when the player asks for spoilers.
struct Landmark {
    int key = 0, map_id = 0;  // the field object's id, the map it leads to (RelatedMapId)
    double x = 0, y = 0;
    bool known = true;        // the game itself shows this place now (its world map's table, or a known map of its catalog row)
    bool visited = false;     // SaveData_PerMap.bIsVisited
    int danger = -1;          // MAP_DATA's danger level (the level the game suggests for it), -1 not known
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
    bool main_menu = false;  // the active System widget is the verified main menu layout
    bool load_menu = false;  // the observed load layout is on the active input layer
    bool event = false;     // the Event layer holds something (a conversation, a story scene)
    bool save = false;      // the Save layer holds something
    bool Free() const { return valid && input.empty() && !event && !save; }
    bool Quiet() const { return valid && !event && !save && (input.empty() || main_menu); }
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
    int map_id = -1, area_id = -1, danger = -1;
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
    Affinities aff;      // an enemy's reactions to the elements (its UNIT_PARAMETER row, held at +0xc8)
    Race race;           // an enemy's race (the same row)
    int exp = -1, gil = -1;  // an enemy's base EXP and gil (its unit table row: s.table_enemies), -1 not read
    Drops drops;             // and what it drops (the same row)
    std::vector<UnitStatus> status;  // its ailments and stat changes (its view model), empty when none or not read
    bool status_ok = false;          // read and vouched (else the card shows none rather than a guess)
    int predicted_hp = -1;
    Gauge lb;                        // an ally's Limit Burst gauge (its view model's LimitBurstPoint), -1s when not read
};

// The enemies the party has met in this game (this launch): what the battle shows of each, from the unit's own parameters. The page
// names an enemy from its id (ST_UnitName). Not readable on this version yet: weaknesses, resistances, Libra (see tools/ffr/NOTES.md).
struct BestiaryEntry {
    int id = 0;       // the unit id: the entry's key
    int recent = 0;   // the launch's battle it was last in (BestiaryLog::battles then; 0 none: known from the save only)
    int level = -1, max_hp = -1, max_mp = -1, max_bp = -1;  // the last values read (-1 none)
    int base_hp = -1, base_mp = -1, base_bp = -1;           // its unit table row's, whatever the difficulty (-1 not read)
    int face = 0;     // FaceIconId (the timeline face), 0 none
    bool boss = false;
    int defeats = -1;  // won against it (the save's record), -1 no record
    Affinities aff;    // its reactions to the elements (shown as far as the save's record reveals them)
    std::map<int, std::string> locations;  // map ids observed in this launch, with the name when available
    Race race;         // its race (its unit table row, or the battle's copy of it)
    int exp = -1, gil = -1;  // its unit table row's Experience and Money (the base values), -1 not read
    Drops drops;             // its unit table row's drops
    Drops steal;             // the normal and rare steals, with one shared raw rate
    std::string description, description_ns, description_src;
};
struct BestiaryLog {
    std::vector<BestiaryEntry> entries;  // in the order they were met
    int battles = 0;                     // battles seen in this launch (each entry's recent: the Recent sort)
    int field_map = -1, battle_map = -1;
    std::string field_name, battle_name;
    bool in_battle = false;
};
// One read of the battle: every enemy in it (not an ally, a guest, or a vision) is entered, once per battle in its count, also when it
// joins the fight later (a summon, a new phase). Out of a battle it only readies the next count.
void NoteEnemies(BestiaryLog& b, const std::vector<BattleUnit>& battle, bool in_battle, const MapState& map = {});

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
    std::vector<int> enemies;  // the enemies defeated (enemyDataList: their unit ids), when enemies_ok
    bool enemies_ok = false;
};
// Where BtlResultData.enemyDataList sits in CPP_VM_BattleResult (BtlResultData +0x68, the list +0x20, diagnostic 6): found by name, an
// array of Int, vouched by the same walk giving BtlResultData +0x68, its unitDataList +0x10 and baseExperience +0x40; -1 when not
int EnemyListOffset(uint64_t vm_cls, const MemRead& read, const NameOf& name);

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
// The Logs page's window over the log (GameState::dialog): kTalkWindow lines at most, the newest ones while it follows the log; Earlier
// moves it back by a window, less kTalkOverlap lines the reader saw last
constexpr int kTalkWindow = 200, kTalkOverlap = 4;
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

// A line of the companion's own log of the conversation (it keeps more than the game's backlog)
struct DialogLine {
    std::string speaker, text;
};
// The page's lines from the log: up to kTalkWindow from `first`, or the newest ones when first < 0 (the window follows the log).
// Returns the log's index of the first.
int TalkWindow(const TalkLog& log, int first, std::vector<DialogLine>& out);

constexpr size_t kBattleChangeRows = 5;
struct BattleChange {
    uint64_t target = 0;
    int actor_id = 0, target_id = 0;
    int hp = 0, mp = 0;
    bool ko = false;
};
struct BattleChanges {
    struct Points { int id, hp, mp; };
    std::unordered_map<uint64_t, Points> previous;
    std::vector<BattleChange> rows;
    uint64_t actor = 0;
    int phase = 0;
    bool choosing = false;
    size_t turn_start = 0;
};

// The battle's own record, from its start to the results' close (apart from the damage log's last rows): each party member's damage
// taken and healing received (exact: its HP's changes), damage dealt and KOs (approximate: given to the unit acting when an enemy's HP
// is seen to drop; a Vision's to its member), the time from the start to the results, the save's wins against each enemy as it started
// (absent: no record). partial: the companion did not see the battle start.
struct BattleStats {
    struct Member { int id = 0, dealt = 0, taken = 0, healed = 0, kos = 0; };
    bool on = false, partial = false, records_ok = false;
    uint64_t start_ms = 0, end_ms = 0;
    std::vector<Member> members;
    std::map<int, int> wins_before;
    std::unordered_map<uint64_t, std::pair<int, int>> hp;  // the last HP seen of each CPP_BtlUnit, with its unit id
};

// A text of the game's: as it displays it, or, when the game has not looked it up yet, its string table and source text (the
// module maps those through the game's own localization files)
struct TextRef {
    std::string text, ns, src;
};

// What the game's Libra shows about one kind of enemy in the battle, and what the player has found out about it so far. The
// values are its table row (UNIT_PARAMETER, held by the live unit parameter at +0xc8); what is known comes from the save
// (CPP_MuchaGameSaveData.unitList: SaveData_Unit {SaveId, IsAnalyzed, defeatNum, analyzedElments Map<eElement, bool>}, the
// same data the game's CPP_BFL_SaveDataUnit IsAnalyzed / IsAnayzedElement answer from). An entry the game's DA_BtlLibra marks
// bIsDisplayRequiresAnalysis shows only once Libra was used on it (analyzed); an element shows once it is analyzed, or once the
// party has hit it with that element (its analyzedElments flag), as the game's UIUnitElemResistData.bIsAnalyzed.
struct EnemyInfo {
    int id = 0, save_id = 0, level = 0, race = 0, max_hp = 0, face = 0;
    bool boss = false;
    int count = 0, alive = 0;   // how many of this kind are in the battle, and still standing
    int hp = 0;                 // the first standing one's HP (the game's Libra shows the focused unit's)
    TextRef name;
    uint8_t resist[9] = {};     // eResistance (1 weak, 2 halved, 3 null, 4 absorb, 5 reflect) by eElement (1 fire .. 8 dark)
    std::vector<int> immune;    // eUnitStatusCondition at 100 % resistance (the Libra's "Resistances")
    int drop = -1, rare_drop = -1, steal = -1, rare_steal = -1;  // item ids, -1 none
    std::vector<TextRef> traits;
    bool known_save = false;    // the save has an entry for it
    bool analyzed = false;      // Libra used on it
    int defeated = 0;
    uint16_t known = 0;         // bit e: element e found out
    // The affinities as the game's Libra lists them (its battle view model's ElemResistDataList: the elements the kind does not
    // take normally, each with whether the player has found it out); from the table row and the save when no view model is found
    struct Affinity { uint8_t element = 0, resistance = 0; bool known = false; };
    std::vector<Affinity> affinities;
    // Each of that kind in the battle, in the order they stand (the game letters them A, B, ..): live HP and max HP (the table's
    // MaxHitPoint is before the battle's level scaling)
    struct Unit { int hp = 0, max_hp = 0; bool staggered = false; };
    std::vector<Unit> units;
};

// The pickups the loaded save has collected (only those whose state it records: the world map's pickups by their actors' unique
// ids, the radar treasures by their completion flags, the Tablet Shards by their floors' pickups)
struct WorldCollection {
    std::bitset<256> pickups;         // the world map's opened pickups, by actor id
    std::bitset<16> radar_treasures;  // in the order of their flags (ffr_collectibles.h kFirstRadarTreasureFlag)
    std::bitset<128> tablet_shards;   // by shard index
    std::vector<int> visions;         // the Visions the player has (their item ids: ST_VisionName), in the save's order
    std::vector<int> chests;          // the town's and dungeon's chests opened: ChestKey(save map, box id), sorted
    static int ChestKey(int map, int id) { return map * 256 + id; }
    bool ChestOpen(int map, int id) const { return id >= 0 && id < 256 && std::binary_search(chests.begin(), chests.end(), ChestKey(map, id)); }
    bool operator==(const WorldCollection&) const = default;
};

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
    WorldCollection collected;  // (ReadSave)
    bool in_battle = false;
    std::vector<BattleUnit> battle;
    std::vector<EnemyInfo> enemies;  // one per kind of enemy in the battle, in the order they stand
    // The game's own Libra labels (DA_BtlLibra.EntryStyleMap names by the style tag's last part: "Race", "HP", "Resistance", ..;
    // DA_UI_Resistance names as "res<eResistance>"; DA_UI_Race names as "race<eRace>")
    std::map<std::string, TextRef> libra_text;
    BattleMenu menu;
    std::vector<BattleChange> changes;  // the latest observed HP and MP changes in this battle
    std::vector<TurnEntry> turns;  // the timeline: who is still to act this turn (in order), then the next turn's order
    bool turns_valid = false;
    BattleResult result;
    BattleStats stats;             // the battle's own record (the module's, for the victory's Report)
    int acting = -1;               // the unit acting now (index in battle): the game's list drops a unit when its turn begins
    int acting_phase = 0;          // its entry's phase (1 an extra action); 2 with acting -1: the resonance finish (the visions)
    // A conversation (filled by the module from TalkState: its own log of this conversation, oldest first)
    bool in_dialog = false;
    std::vector<BestiaryEntry> bestiary;  // the enemies met (the module's Bestiary, copied here for the page)
    std::map<int, EnemyRecord> records;   // the save's per-unit records by SaveId (what the player has scanned or seen)
    bool records_ok = false;              // their layout was found and vouched (else nothing is revealed: a mark shows)
    std::map<int, BestiaryEntry> table_enemies;  // the unit table's stats of the save's monsters, by id (when vouched)
    std::map<int, std::vector<int>> exp_curves;  // each member's own EXP curve (ExpCurve), by unit id, whatever its level and EXP
    std::map<int, LevelGains> level_gains;       // what each level adds to each member (ReadLevelGains), by unit id
    std::vector<DialogLine> dialog;  // the page's window over the log (TalkWindow), oldest first
    int dialog_first = 0;            // the log's index of its first line
    int dialog_total = 0;            // every line the log holds
    std::string status;  // diagnostic
    std::unordered_map<int, EquipInfo> equipment;  // from the game's equipment table (static)
    std::unordered_map<int, ConsumableInfo> consumables;  // from the game's consumables and skill tables (static)
    // Visions: those the player has (by id), the tables behind them (static, null until read), and whether the game's own Vision
    // Details lists what a higher Awakening Level will unlock (the story's event flag 29: until then only what is unlocked)
    std::vector<OwnedVision> visions;
    std::shared_ptr<const VisionTable> vision_table;
    std::shared_ptr<const AbilityInfo> abilities;
    bool awakening_preview = false;
    std::shared_ptr<const SkillDetails> skill_details;
    std::shared_ptr<const SkillEffects> effects;  // from the game's skill and effect tables (static), null until read
    std::vector<Quest> quests;  // the journal: the game's quests (read about once a second)
    int tracked_quest = -1;     // CPP_QuestSubsystem.PreferredQuestId
    uint64_t Hash() const;
};
// A ladder's level at these points: its last row reached (0 at least), the next row's points (-1: the top) and this one's
struct LadderSpot { int level = 0, floor = 0, next = -1; };
LadderSpot LadderAt(const std::vector<VisionLevel>& ladder, int pts);
const OwnedVision* VisionOwned(const GameState& s, int vision);  // nullptr: the player does not have it
// A character's stats with this vision on (-1 none) and everything else as it is, the way the game adds them up: ok false while
// something it needs is not read
struct StatLine {
    bool ok = false;
    int max_hp = -1, max_mp = -1;
    int stats[6] = {-1, -1, -1, -1, -1, -1};  // (UnitState::stats' order)
};
StatLine StatsWith(const GameState& s, const UnitState& u, int vision);
void NoteBattleChanges(BattleChanges& log, GameState& s);
// One read of the battle (start_seen: the read before it was out of a battle); out of a battle it clears the record
void NoteBattleStats(BattleStats& st, const GameState& s, uint64_t now_ms, bool start_seen);
// The Bestiary's list: the enemies met in this launch (in that order), then every other monster the save knows (scanned, or won
// against: its records, by id), each with its record's wins and the unit table's stats when they were read (s.table_enemies).
// Allies, the guest and visions are left out. Without readable records, the enemies met alone.
std::vector<BestiaryEntry> MergeBestiary(const std::vector<BestiaryEntry>& met, const GameState& s);
// Whether the player has scanned a monster (Libra): the save's record, or this battle's (the save takes it when the battle ends).
// What the game's Libra window shows (HP, MP, its race, its items) waits for it; MergeBestiary leaves the race out until then.
bool Scanned(const GameState& s, int id);
// An enemy's affinities, the same for its battle card and its Bestiary card: its live row's, else the unit table's (s.table_enemies)
Affinities EnemyAffinities(const Affinities& live, const GameState& s, int id);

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
    // Per-build roots; false when this build is unknown or the roots do not validate. They are empty until the game has started
    // its engine, and a host may create the module before that (Eden Duo does): call it again until it is true.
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
    uint64_t result_cls_ = 0;
    int enemy_list_ = -1;  // EnemyListOffset of the results' view model class
    uint64_t last_vm_find_ms_ = 0;
    void FindUnitVms(const GameState& s);
    Obj timeline_vm_;  // CPP_VM_BtlTimeLine (made with the battle's UI)
    void ReadTimeline(GameState& s);
    const PointLayout& Points(uint64_t vm);
    std::unordered_map<uint64_t, PointLayout> point_layout_;  // per view model class (its gauges)
    std::unordered_map<uint64_t, ResistLayout> resist_layout_;  // per view model class (the affinities it shows)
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
    // The save's story progress and flags, which the game's conditions are judged by (EvalCondition). False: not readable now
    struct Story {
        std::vector<int32_t> progress;
        std::vector<uint8_t> flags;
        bool Holds(const std::string& cond) const;  // an empty condition holds; one that cannot be read as such does not
    };
    bool ReadStory(Story& st);
    // The world map's landmasses by area: whether the game shows each, as last judged (kept while the save cannot be read, so that
    // none blinks); shown_save_: the save object it was judged on
    std::map<int, bool> land_shown_;
    uint64_t shown_save_ = 0;
    void ReadShown(uint64_t capture, const Story* story, Island& is);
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
        int type = -1, group = -1, same = -1, danger = -1;
        bool found = false;
        uint64_t name_ms = 0;  // when the name was last looked up (the game resolves some texts late)
        uint64_t row = 0;
    };
    void LoadMapRows();  // every map's group, same-map and type, once the tables are loaded
    bool rows_loaded_ = false;
    std::vector<int> Mates(int id);  // the maps that are the same place: its group or same-map id
    int last_here_ = -1;  // the last place found for the player (map id): kept inside a building or a dungeon floor without one
    Obj lm_list_;          // DA_LandmarkList (always loaded): the places when the world map's own table is empty
    // Every entrance in the game's landmark data (static, read once per list or asset): DA_LandmarkList's rows and each loaded
    // DA_MapLandmark (one row each). The places the game does not show yet come from these.
    struct CatalogRow {
        int key = 0;
        std::vector<int> ids;  // its map ids (story variants)
        double x = 0, y = 0;   // world axes
    };
    bool ReadCatalogRow(uint64_t entry, CatalogRow& row);
    void CacheLandmarkAsset(uint64_t asset);
    uint64_t catalog_src_ = 0;
    std::vector<CatalogRow> catalog_, landmark_assets_;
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
    void LoadSkillTables();
    void LoadEffects(uint64_t effects, uint64_t passives, uint64_t skills);
    // the save's records (RecordLayoutOf) and the unit table's affinities (AffinityLayoutOf), found by name in the reflection
    void ReadEnemyRecords(GameState& s, uint64_t save);
    void ReadCollected(GameState& s, uint64_t save);
    void LoadUnitTable();
    uint64_t TableNamed(const std::string& row_struct);
    void LoadStatusInfo();
    StatusInfo status_info_;   // eUnitStatusCondition's names and kinds
    int status_stride_ = 0;    // the status list's element size, once a read tells it (kept for the launch)
    uint64_t status_info_ms_ = 0;
    void LoadExpCurves(GameState& s);
    uint64_t level_lists_ = 0, exp_curves_ms_ = 0;          // the UNIT_LEVEL_PARAMETER_LIST DataTable
    std::unordered_map<int, std::vector<int>> exp_curves_;  // each character's curve (ExpCurve), by unit id
    std::unordered_map<int, LevelGains> level_gains_;       // and what its levels add (ReadLevelGains)
    void ReadTableEnemies(GameState& s);
    bool LoadUnitRows();                // unit_rows_ and save_units_, once (false: no unit table)
    void RecordsByUnit(GameState& s);   // GameState::records from SaveIds to unit ids (EnemyRecord::save_id)
    std::unordered_map<int, uint64_t> unit_rows_;           // the unit table's rows by id
    std::unordered_map<int, std::vector<int>> save_units_;  // the unit ids of each SaveId (row +0x34), lowest first
    std::unordered_map<int, BestiaryEntry> table_cache_;    // what a row holds for the Bestiary, read once
    uint64_t table_description_scan_ms_ = 0;
    bool table_refused_ = false, table_hp_ok_ = false;
    std::unordered_set<int> table_checked_;  // the enemies whose live row was compared with their table row
    int table_difficulty_ = -1;
    uint64_t record_cls_ = 0, records_save_ = 0, records_ms_ = 0, unit_table_ms_ = 0;
    RecordLayout record_layout_;
    std::map<int, EnemyRecord> records_;
    uint64_t unit_table_ = 0, unit_row_ = 0;  // the UNIT_PARAMETER DataTable and its row struct
    AffinityLayout affinity_layout_;
    std::shared_ptr<const SkillDetails> skill_details_;
    std::shared_ptr<const SkillEffects> effects_;
    bool skills_loaded_ = false;
    std::shared_ptr<const VisionTable> vision_table_;
    std::shared_ptr<const AbilityInfo> abilities_;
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
    // The Libra (ReadLibra): the game's Libra, race and resistance data assets, their labels, and the save's knowledge of the
    // enemies in the battle, re-read about once a second
    void ReadLibra(GameState& s);
    TextRef ReadTextRef(uint64_t ftext);
    Obj libra_da_, race_da_, resist_da_;
    std::map<std::string, TextRef> libra_text_;
    uint64_t libra_text_ms_ = 0, libra_save_ms_ = 0;
    struct Known { bool analyzed = false; int defeated = 0; uint16_t known = 0; };
    std::unordered_map<int, Known> libra_known_;   // SaveId -> what the save says
    std::unordered_map<int, EnemyInfo> libra_rows_;  // unit id -> its row's values (texts re-read while empty)
    std::unordered_map<int, uint64_t> libra_rows_ms_;
    std::unordered_map<int, EquipInfo> equipment_;
    bool equipment_loaded_ = false;
    uint64_t last_scan_ms_ = 0;
    double last_px_ = 0, last_py_ = 0, heading_ = 0;  // the movement heading (ReadMap)
    bool have_pos_ = false, have_heading_ = false, was_battle_ = false;
    int last_map_ = -1;
    uint32_t scans_ = 0;
};

} // namespace ffr
