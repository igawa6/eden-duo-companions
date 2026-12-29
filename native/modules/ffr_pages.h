// SPDX-FileCopyrightText: Copyright 2026 Daniel Vergara
// SPDX-License-Identifier: GPL-3.0-or-later
// FINAL FANTASY RESONANCE companion: page composition in the game's own look (its fonts, colours and art).
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "ffr_draw.h"
#include "ffr_reader.h"
#include "ffr_rich.h"

namespace ffr {

// The tab bar's tabs, and the battle page: it takes the whole screen while a battle runs (no tab bar)
// (the first kTabCount are the tab bar's, in its order)
enum Tab { kTabMap = 0, kTabParty = 1, kTabItems = 2, kTabQuests = 3, kTabBestiary = 4, kTabDialog = 5, kTabCount = 6, kTabBattle = 6 };

struct View {
    int tab = kTabMap;
    int party_page = 0;
    int member = -1;    // party detail (index into the shown roster), -1 = list
    int item_cat = 0;   // 0 consumables, 1 equipment, 2 valuables, 3 artifacts, 4 visions (kItemTabs: their order on the bar)
    int item_sel = -1;
    bool map_ok = true;  // the area has a map picture: otherwise the Map tab is dimmed and cannot be opened
    // Equipment: the member (index into Roster) and the slot (0 weapon, 1 armor, 2 and 3 the accessories)
    int eq_member = 0, eq_slot = 0;
    // Visions: the vision shown (its id; -1: the member's own, else the first), and everyone's at once instead (the overview)
    int vis_sel = -1;
    bool vis_all = false;
    int vis_tab = 0;  // its details: 0 Awakening Level, 1 Mastery Bonuses (kept as the vision or the member changes)
    // Quests: 0 main story, 1 side quests; the list's scroll and the quest shown (index in the list, -1 none)
    int quest_cat = 0, quest_scroll = 0, quest_sel = -1;
    // Bestiary: the enemy shown (its unit id, -1 none: the choice stays with the enemy as the list grows; the host scrolls the list)
    int dex_sel = -1;
    int dex_sort = 0;  // DexSort, kept for the launch (another game keeps it)
    bool dex_reverse = false;  // the sort the other way round from its first (its tab tapped again; another tab: first way again)
    int dex_filters = 0;  // DexFilter bits, kept for the launch too
    bool dex_races = true;  // Races: the list in groups by race, with their rail (off: one list in the sort's order); kept likewise
    int dex_rail = -1;    // the group the rail jumped to last (its race value; -1 none): its cell lit
    std::vector<int> dex_folded;  // the groups folded to their header (race values), kept for the launch
    bool drawer_monsters = false, drawer_loot = false;  // the Map tab's drawers, open (closed at each launch and game)
    bool hide_quests = false, hide_interactive = false;  // the Map tab's two switches (persisted flags the module reads): on, hidden
    int battle_view = 0;             // the battle page: 0 the commands, 1 the turn order, 2 the enemies (what Libra shows)
    int victory_view = 0;            // the victory: 0 its Rewards, 1 its Report (each victory opens on the Rewards)
    int dialog_first = -1;           // the Logs window's first line in the log (ffr::TalkWindow); -1 follows the newest
    // Set by the module from the game, not chosen by the player:
    enum Act { kActNow = 0, kActBattle, kActBusy, kActNoHelper };
    int act = kActNoHelper;        // whether the game takes an item or an equipment change now, and why not (open menus allowed)
    int quest_act = kActNoHelper;  // the same for a tracking change, which still waits for the game's menus to close
    std::vector<int> wearable;     // the Equipment choices the member can wear (the game's own check), shown in this order
    bool wearable_known = false;   // the game has answered for this member and slot
    struct Fx {                    // what just happened, shown on the card or slot it happened to for a moment
        int unit = -1, slot = -1;
        std::string text;
        bool good = true;
    };
    std::vector<Fx> fx;
    int busy_unit = -1, busy_slot = -1;  // a request in flight: its card or slot shows it
};

struct Art {
    std::function<const Image*(const std::string& container_path)> image;  // cached, nullptr while unavailable
    std::function<std::string(const std::string& ns, const std::string& key)> text;
    const Font* regular = nullptr;
    const Font* bold = nullptr;
    const Font* title = nullptr;
    std::function<std::string(const std::string& ns, const std::string& source)> source_text;
};

// An item's, a piece of equipment's or a Vision's name in the game's text: "" while the text is not read, or lacks it
std::string GameItemName(const Art& a, int id);

// Layout shared with the manifest's tap areas (tools/ffr/gen_manifest.py).
constexpr int kW = 1240, kH = 1080, kHeaderH = 112, kTabBarY = 968, kItemRowH = 84, kItemRows = 7, kItemListY = 222;
constexpr int kPartyCardY = 120, kPartyCardH = 188, kPartyCardGap = 6, kPartyCards = 4;
constexpr int kPartyPagerY = kPartyCardY + kPartyCards * (kPartyCardH + kPartyCardGap) - kPartyCardGap, kPartyPagerW = 300;  // Previous and Next, down to the tabs
// The Map tab's live map (the manifest's map widgets draw inside this frame; the page draws the frame around it)
constexpr int kMapX = 30, kMapY = kHeaderH + 16, kMapW = kW - 60, kMapH = kTabBarY - kMapY - 16;
// The Map tab's drawers over the live map: the monsters met on the map shown (left) and what they drop (right), each behind a handle at
// the middle of the map's edge, its panel beside it, clear of the breadcrumb, Back, the place card and the buttons on the right
constexpr int kHandleW = 72, kHandleH = 128, kHandleY = kMapY + kMapH / 2 - kHandleH / 2;
constexpr int kDrawerW = 440, kDrawerY = kMapY + 108, kDrawerH = 564, kDrawerRowH = 92, kDrawerHeadH = 56;
constexpr int kDrawerLeftX = kMapX + kHandleW + 6, kDrawerRightX = kMapX + kMapW - 118 - kDrawerW;
// Their rows, a picture each in the host's scroll region under the header (inside the panel's frame), every one in reach
constexpr int kDrawerRowW = kDrawerW - 4, kDrawerListY = kDrawerY + kDrawerHeadH, kDrawerListH = kDrawerH - kDrawerHeadH - 2, kDrawerMaxRows = 64;
// The Markers box: above Home, on the map's right (ticked: every marker shows; unticked: the player alone, and the world's islands)
// The map's two switches above Home, Quests over Interactive (the manifest's hide_quests, hide_interactive): the game's icon and the
// name, lit with a gold frame when on (that group shown), dim when off (hidden)
constexpr int kToggleSide = 88, kToggleX = kMapX + kMapW - 16 - kToggleSide, kToggleY = kMapY + kMapH - 104 - 98 - 98;
Canvas MapToggle(const Image* icon, const char* name, bool on, const Font& f);
// The Spoilers switch, left of the zoom-in button, and its panel under it: what the map shows beyond what the game has shown the
// player, a row per kind, each a persisted flag (the manifest's reveal actions), all off unless the player turns one on. The panel
// and the drawers take turns (one closes the other).
constexpr int kSpoilBtnX = kToggleX - 98, kSpoilBtnY = kMapY + 16;
constexpr int kSpoilW = 500, kSpoilHeadH = 88, kSpoilRowH = 96;
constexpr int kSpoilX = kToggleX - 10 - kSpoilW, kSpoilY = kSpoilBtnY + kToggleSide + 10;
struct SpoilerRow {
    unsigned bit;
    const char* flag;  // the persisted flag (its tap toggles it)
    const char* name;
    const char* what;
};
inline constexpr SpoilerRow kSpoilerRows[] = {
    {1u << 0, "ffr.reveal_places", "Places", "Towns, dungeons and shrines not found yet"},
    {1u << 1, "ffr.reveal_treasure", "Treasure", "Chests, items, gear, Magic Pots and rewards"},
    {1u << 2, "ffr.reveal_shards", "Tablet Shards", "Shards in dungeons and at their doors"},
    {1u << 3, "ffr.reveal_crystals", "Vision Crystals", "Where each crystal lies"},
    {1u << 4, "ffr.reveal_collected", "Collected items", "Show collected pickups in grey"},
};
constexpr int kSpoilRows = int(sizeof kSpoilerRows / sizeof kSpoilerRows[0]);
constexpr int kSpoilH = kSpoilHeadH + kSpoilRows * kSpoilRowH + 12;
Canvas SpoilerPanel(unsigned on, const Art& a);  // kSpoilW x kSpoilH, each row's switch as the bits in on say
Canvas LatestButton(int newer, const Font& f);  // the Logs' Latest, kDialogLatestW x (kDialogLatestH - 12)
// The battle page's content, down to the foot of the screen (one tap area, the module hit-tests the tap point: BattleHit)
constexpr int kBattleY = kHeaderH, kBattleH = kH - kHeaderH;
// The victory header's switch between its Rewards and its Report (two taps in the manifest), ending before the separator, ending before the separator
constexpr int kViewSwitchX = 420, kViewSwitchY = 20, kViewSwitchW = 280, kViewSwitchH = 72;
// The battle's three-way switch (Commands, Turn Order, Enemies): wider, so it starts nearer the title, in the same room
constexpr int kViewSwitch3X = 316, kViewSwitch3W = 221;
// The header's right side: the separator, the device block right of it
constexpr int kHeaderSepX = 1004, kDeviceRight = 1210, kDeviceW = 192;
// The device block: the time and the battery, then the Playtime (an absent time or battery is left out)
std::vector<std::string> DeviceLines(const GameState& s);
// What a page's header shows: its title and the title's room, the gil (the tab bar's pages), the device block
struct HeaderSpec {
    std::string title;
    int title_w = 640;
    bool gil = false;
    std::vector<std::string> device;
};
HeaderSpec HeaderOf(const GameState& s, const View& v);
// The Logs page: its window over the log (GameState::dialog) as one picture the whole width, in strips of kDialogStripH that the host
// scrolls itself inside the manifest's region (kDialogDoc*); Earlier heads it while lines come before the window. Latest sits below
// the region, so that its tap is not a touch on the list (the host follows the picture's foot only without one).
constexpr int kDialogDocY = kHeaderH + 6, kDialogLatestY = kTabBarY - 106, kDialogLatestH = 100, kDialogLatestW = 360, kDialogDocH = kTabBarY - 6 - kDialogDocY;  // (down to the tabs: Latest floats over its foot, only while scrolled up)
constexpr int kDialogStripH = 128, kDialogStripMax = 512, kDialogEarlierH = kDialogStripH;

// The Bestiary tab: the enemy list on the left, the card on the right. The list is the host's own scroll region (kDexList*): one
// module picture per row, kDexRowH tall, a tap naming its row; the region's rows are 1 px, so that a jump sets its exact offset.
constexpr int kDexX = 30, kDexY = 132, kDexW = 500, kDexRowH = 84;
// Above the list: a tab per sort (kDexTab*), then the row of toggles (kDexInfo*)
constexpr int kDexTabY = kDexY, kDexTabH = 76, kDexTabW = kDexW / 4, kDexInfoY = kDexTabY + kDexTabH + 8, kDexInfoH = 76;
constexpr int kDexListY = kDexInfoY + kDexInfoH + 8, kDexListH = kTabBarY - 16 - kDexListY;
// Beside the list, on its left, the rail of the groups shown (its own scroll region: a cell each, kDexRailH tall), the list right of it
constexpr int kDexRailW = 88, kDexRailH = 80, kDexListX = kDexX + kDexRailW + 8, kDexListW = kDexW - kDexRailW - 8;
constexpr int kDexMaxRows = 640;  // the manifest's repeat (rows past it are not shown): 300 monsters in 16 groups fit
struct DexRow;
// The entry (index in GameState::bestiary) of the list's row `row`, -1 for a header or a row the list does not have
int DexEntryAt(const GameState& s, const View& v, int row);
// The Bestiary's filters (View::dex_filters, bits), combined in the list: the bosses; the monsters met on the player's map (this
// launch's battles; no effect while the map is not known). Under the tabs, after "Toggles :", a tap each: Races (View::dex_races),
// then Boss and Here (kDexToggle*, kDexInfoY).
enum DexFilter { kDexBoss = 1, kDexHere = 2 };
constexpr const char* kDexToggleNames[3] = {"Races", "Boss", "Here"};
constexpr int kDexToggleX[3] = {kDexX + 112, kDexX + 236, kDexX + 360}, kDexToggleW = 120;
bool DexHereKnown(const GameState& s);
int DexHiding(const BestiaryEntry& e, const GameState& s, int filters);  // the filters that leave it out (0: shown)
// The list as it shows: the entries the filters keep, in their groups, a header above each (none for a group with nothing shown); a
// folded group (View::dex_folded) shows its header alone
std::vector<DexRow> DexList(const GameState& s, const View& v);
// The rail: the groups the list shows, in its order; a cell's key (rl:<lit>:<value>:<name>) and picture (kDexRailW x kDexRailH); its
// label, the game's own when it is short (7 letters at most), else the entry name cut to 4 letters ("Plan."), "Other" without a race
std::vector<Race> DexRaces(const GameState& s, const View& v);
std::string RailKey(const Race& r, const View& v);
Canvas RailPicture(const std::string& key, const Art& a);
std::string RailLabel(const Art& a, const Race& r);
// A row's picture: its key ("dx:..." under module:ffr:) names what it shows (a header: its race and count; an entry: the list's width,
// chosen, boss, level, face, id), so a new choice re-keys two rows alone; the picture is drawn from the key (kDexListW x kDexRowH
// beside the rail, kDexW x kDexRowH without it)
std::string DexRowKey(const GameState& s, const View& v, const DexRow& r);
Canvas DexRowPicture(const std::string& key, const Art& a);
// A jump to row `row`: the follow target (a pixel of the region's content, applied right after its reset, offset 0) that shows the row
// at the top, its group's header with it when both fit in the view, the list's end at most; -1 for a row the list does not have
int DexJumpTarget(const std::vector<DexRow>& rows, int row);
// The list in its groups: by race, in the enum's order, "Other" (no race) last; the order within a group kept
std::vector<BestiaryEntry> GroupBestiary(std::vector<BestiaryEntry> list);
// The list's rows: a header above each group (entry: the group's first), then the group's entries (entry: index in the list)
struct DexRow {
    int entry = -1;
    bool header = false;
};
std::vector<DexRow> DexRows(const std::vector<BestiaryEntry>& dex);
// The Bestiary's sorts (View::dex_sort), a tab each above the list: the last battle first (BestiaryEntry::recent), the name, the
// level (lowest first), the wins (most first); View::dex_reverse the other way round, an arrow on the tab giving the key's way.
// The list is sorted by the module, which has the names (GameState::bestiary is in the page's order).
enum DexSort { kDexByRecent = 0, kDexByName, kDexByLevel, kDexByWins, kDexSortCount };
constexpr const char* kDexSortNames[kDexSortCount] = {"Recent", "Name", "Level", "Wins"};
// The list in the view's sort and way alone (equal keys keep their order; unknown values, no name and no battle dated in this
// launch for Recent, last either way)
std::vector<BestiaryEntry> SortBestiary(std::vector<BestiaryEntry> list, const View& v, const Art& a);
// The list as the view orders it: with Races, in its groups (GroupBestiary), the bosses first in each, then the sort; without, the
// sort alone
std::vector<BestiaryEntry> DexOrder(std::vector<BestiaryEntry> list, const View& v, const Art& a);
// A race's name as the game words it (ST_UI_Libra UI_Libra_Race_<entry>), else its entry name; "Other" without a race
std::string RaceLabel(const Art& a, const Race& r);

// What a tap on the battle page landed on, from the same layout the page draws
struct BattleTap {
    enum Kind { kNone, kEntry, kUnit, kBack, kFinish } kind = kNone;
    int index = -1;  // kEntry: index in menu.entries; kUnit: index in GameState::battle; kFinish: index in menu.finish
};
BattleTap BattleHit(const GameState& s, int x, int y);

// The Items tab: Items is where recovery items are used (an item, then the member), Equipment where a member's gear is changed (a
// member, a slot, then a piece), Key Items and Artifacts are lists. Taps land on one area (the module hit-tests them: ItemsHit).
constexpr int kItemTabCount = 5, kItemTabs[kItemTabCount] = {0, 1, 4, 2, 3};  // Items, Equipment, Visions, Key Items, Artifacts
constexpr int kVisionsCat = 4, kVisionSlot = 9;  // (the slot its changes go by: View::fx, busy_slot)
constexpr int kUseRows = 5, kUseCardY = 748, kUseCardH = 206;
constexpr int kEqChipY = 222, kEqChipH = 84, kEqSlotY = 320, kEqSlotH = 86, kEqSlotW = 500;
constexpr int kEqListX = 548, kEqListY = 388, kEqRowH = 112, kEqRows = 5;  // a piece: its name, its stat changes, what it does
struct ItemsTap {
    enum Kind { kNone, kRow, kTarget, kMember, kSlot, kChoice, kRemove, kVision, kAllVisions, kWearVision, kVisionTab } kind = kNone;
    int index = -1;  // kRow: index in the list; kMember: index in Roster; kSlot: slot; kVisionTab: the tab
    int id = -1;     // kTarget: unit id; kChoice: item id; kVision, kWearVision: vision id
};
ItemsTap ItemsHit(const GameState& s, const View& v, int x, int y);  // the cards, members and slots (the rows: ItemRowTap)
// The open list of the Items tab (Items, the Equipment's choices, Key Items, Artifacts) is the host's own scroll region (the manifest's
// irow templates): one module picture per row, kItemRowH tall (the choices: kEqRowH), its tap naming its row; a new category,
// member or slot goes back to the top. A row's key ("ir:..." under module:ffr:) says what it shows, so a new choice re-keys its row
// alone; its picture is drawn from the key and the page's state (an item's icon, a piece's changes and words).
constexpr int kItemMaxRows = 1024;  // the manifest's repeat (rows past it are not shown)
constexpr int kItemListW = kW - 60, kEqRowW = kW - 30 - kEqListX - 20;
std::vector<std::string> ItemRowKeys(const GameState& s, const View& v);
Canvas ItemRowPicture(const std::string& key, const GameState& s, const Art& a);
ItemsTap ItemRowTap(const GameState& s, const View& v, int row);  // what a tap on the open list's row does (kNone: no such row)

// Visions (the game's Equipment & Abilities): All Visions and a chip per member on top; below, the visions the player has (each with
// the member's Mastery Rank) and the chosen one's details: its Awakening Level, the member's Mastery Rank, their stats with it on, Equip
// or Remove, and its abilities. All Visions: a row per vision, the Mastery Rank of every member under their chip. Both lists are the
// Items tab's scroll region (irow); the abilities are a picture in strips, as the quest's (VisionDoc), in their own region (kVisDoc*).
constexpr int kVisAllW = 290, kVisChipGap = 8, kVisY = 322;
constexpr int kVisRowW = 470, kVisRowH = 90, kVisRows = 7, kVisAllRowH = 78, kVisAllRows = 8;
constexpr int kVisPanelX = 512, kVisPanelW = kW - 30 - kVisPanelX, kVisPanelH = kTabBarY - 14 - kVisY;
constexpr int kVisButtonX = kW - 30 - 14 - 196, kVisButtonY = kVisY + 14, kVisButtonW = 196, kVisButtonH = 68;
// the details' two tabs, over the abilities: Awakening Level (with the resonance), Mastery Bonuses
constexpr int kVisTabX = kVisPanelX + 12, kVisTabY = kVisY + 250, kVisTabH = 64, kVisTabW = (kVisPanelW - 24) / 2;
constexpr int kVisDocX = kVisPanelX + 4, kVisDocY = kVisY + 320, kVisDocW = kVisPanelW - 8, kVisDocH = kVisY + kVisPanelH - 4 - kVisDocY;
const UnitState* EquipMember(const GameState& s, const View& v);  // the member Equipment and Visions show, nullptr without one
int VisionShown(const GameState& s, const View& v);               // the vision the details show, -1 without any
// A member's place on a vision's mastery: its rank and the points around it (rank -1: the tables are not read)
struct MasterySpot { int rank = -1, points = 0, floor = 0, next = -1; };
MasterySpot MasteryOf(const GameState& s, int vision, int unit);
std::string MasteryLabel(const MasterySpot& m);  // "MR 3", "Master" at the top, "" unknown: the game's words
// The abilities of one of the details' tabs (View::vis_tab) as one picture: kVisDocW wide, a whole number of quest strips high. *text_h: how far it goes
Canvas VisionDoc(const GameState& s, int unit, int vision, int tab, const Art& a, int* text_h);

// The Quests tab: the game's journal (Main, Side), the list on the left, the chosen quest on the right with Track
constexpr int kQuestCatY = 128, kQuestListY = 222, kQuestRowH = 88, kQuestRows = 8, kQuestListW = 540;
constexpr int kQuestTrackY = 866, kQuestTrackH = 76;
constexpr int kTapPad = 12;  // the finger's room above and below a button (the tabs, Track): its tap area is that much taller than it
constexpr int kQuestTextX = 30 + kQuestListW + 20;  // the chosen quest's panel
// The chosen quest's name, place and story: one picture (QuestDoc) the host scrolls itself, in strips of kQuestStripH, inside the
// manifest's region over the panel (kQuestDoc*). Track stays below it, with room for its feedback line.
constexpr int kQuestDocX = kQuestTextX, kQuestDocY = kQuestListY + 8, kQuestDocW = kW - 30 - kQuestTextX;
constexpr int kQuestDocH = kQuestTrackY - 40 - kQuestDocY, kQuestStripH = 128, kQuestStripMax = 64;
struct QuestsTap {
    enum Kind { kNone, kCat, kRow, kTrack } kind = kNone;
    int index = -1;  // kCat: 0 main, 1 side; kRow: index in the list
};
QuestsTap QuestsHit(const GameState& s, const View& v, int x, int y);
std::vector<const Quest*> QuestsOf(const GameState& s, int cat);  // the journal's list: in progress first, then the completed
// Equipment: the slot's type (eEquipmentType: 1 weapon, 2 armor, 3 accessory), what the member wears there (-1 nothing)
int SlotType(int slot);
int SlotItem(const UnitState& u, int slot);
// The pieces of the slot's type the player has, for the game's check (in the list's order before it answers)
std::vector<int> EquipChoices(const GameState& s, const View& v);
// The members a recovery item can be used on (the party), and whether this one can take this item now (why not, when not)
std::vector<const UnitState*> UseTargets(const GameState& s);
bool UseTargetOk(const UnitState& u, const ConsumableInfo& c, const char** why = nullptr);

// A member's EXP line on the Party page and its bar: fill of span between this level's threshold and the next (span 0: no bar)
struct ExpLine { std::string text; int fill = 0, span = 0; };
ExpLine ExpProgress(const UnitState& u, const std::vector<int>& table);
// A member's Vision line on the Party page: its Mastery Rank (MR) and the points to the next milestone, with the bar between them
ExpLine SynchroProgress(const UnitState& u);
// The victory's Rewards: a member's EXP bar on its own curve, the final level's (several levels at once: that one): the part held
// before the battle, the part it brought (the rest in its text, "N EXP remaining" or "MAX"); span 0, no bar, when the curve does
// not bracket the level and EXP both before and after
struct RewardBar { int before = 0, gained = 0, span = 0; std::string text; };
RewardBar RewardBarOf(const BattleResult::Unit& u, const std::vector<int>& curve);
// A Vision's rank bar: its member's synchro (SynchroProgress) when the member wears it and shows the rank the results give; span 0 else
ExpLine VisionRankBar(const GameState& s, const BattleResult::Vision& w);
// What the levels after `from` up to `to` added, summed: "HP +12 · ATK +3 · Firaga · +1 skill" (the gains that are not 0, a column
// not read left out; a skill by its name, else only counted: never an id); "" for nothing
std::string LevelUpGains(const LevelGains& g, int from, int to, const Art& a);
// The victory's Report: the enemies defeated, by id in the order the game lists them (enemyDataList; refused, the battle's own enemies,
// each unit once), with their face, boss and base gil and EXP (the Bestiary's, else the unit table's, -1 not read), and NEW for a first
// win: no record, or none won, as the battle started (nothing is NEW when the records were not read then)
struct ReportFoe {
    int id = 0, count = 0, face = 0, exp = -1, gil = -1;
    bool boss = false, fresh = false;
};
std::vector<ReportFoe> ReportFoes(const GameState& s);
// Their base EXP and gil summed (each times its count): -1 for a sum with a value not read
std::pair<int, int> BaseTotals(const std::vector<ReportFoe>& foes);
// Where the Rewards' sections sit: the party's cards (their height), the Visions, the items' first row (kRewardsItemH tall)
constexpr int kRewardsItemH = 44;
struct RewardsGeom { int party_y = 0, card_h = 0, visions_y = 0, items_y = 0; };
RewardsGeom RewardsLayout(const BattleResult& r);
// An enemy card's affinities: only what the player has revealed (scanned, or seen in a battle: the save's record), "?" for the
// rest; "Not analyzed" before anything is, "Affinities n/a" when the reads were refused
std::string AffinityLine(const Affinities& a, const GameState& s, int id);
// A card's status row: each status by its name, kMaxStatusPills at most as the game (CPP_DA_UI_StatusCondition.MaxNumDisplay, 5 on
// 1.0.1: diagnostic 4); at most `room` pills, the last of them "+n" for the n not shown. No texture is known for the game's status
// icons (they go by GameplayTag), so the pills are text.
constexpr int kMaxStatusPills = 5;
std::vector<std::string> StatusPills(const std::vector<UnitStatus>& st, int room);
// The command window's left side while a target is chosen: the enemy under the game's pointer (index in GameState::battle), -1 when
// no target is chosen or it is not an enemy (the acting character's view stays)
int TargetedEnemy(const GameState& s);
// What that side shows of the enemy: its picture (its timeline face; no larger one is known: null for text only), name, level and
// boss, HP, break gauge or "Staggered", revealed affinities (as its card), statuses, and the others an area action reaches
struct TargetSheet {
    const Image* picture = nullptr;
    std::string name, level, hp, gauge, affinities, others, reaction;
    std::vector<std::string> status;
    std::vector<int> kinds;  // each status's StatusKind (its pill's colour)
};
TargetSheet TargetOf(const Art& a, const GameState& s, int i);
// The Bestiary card's rows (label, value) for an enemy: "Not readable yet" where nothing is read, "?" for what the game hides until
// the monster is scanned (its HP and MP: Scanned); the affinities as far as they are revealed (AffinityLine)
std::vector<std::pair<std::string, std::string>> BestiaryCard(const BestiaryEntry& e, const GameState& s);
std::vector<std::vector<RichRun>> BestiaryDescription(const BestiaryEntry& e, const Art& a, int width);
// The monsters met on a map (this launch's battles there), in the Bestiary's order
std::vector<const BestiaryEntry*> DrawerMonsters(const GameState& s, int map_id);
// What they drop, by item in the order first met (an item not read or 0 is left out): each monster, normal or rare, its raw rate
struct LootDrop {
    int monster = 0;
    bool rare = false;
    int rate = -1;
};
struct LootRow {
    int item = 0;
    std::vector<LootDrop> from;
};
std::vector<LootRow> DrawerLoot(const GameState& s, int map_id);
std::string LootLine(const LootDrop& d, const Art& a);  // "Goblin · Rare · rate 5" ("rate ?" not read; no unit before the recette)
// The panels (kDrawerW x kDrawerH: the frame, the title and the count), a row of each (kDrawerRowW x kDrawerRowH), and a handle
// (kHandleW x kHandleH: the Bestiary's TabIcon or kLootIcon, or the drawn one when it could not be read; an arrow out, or in once open).
// The monsters' list holds those seen on the map in this launch, not yet every monster that lives there: its title says so
constexpr const char* kDrawerMonstersTitle = "Monsters seen here";
Canvas MonsterDrawer(const GameState& s, int map_id, const Art& a);
Canvas LootDrawer(const GameState& s, int map_id, const Art& a);
Canvas MonsterDrawerRow(const BestiaryEntry& e, const GameState& s, const Art& a);
Canvas LootDrawerRow(const LootRow& r, const GameState& s, const Art& a);
Canvas DrawerHandle(const Image* icon, bool left, bool open);
// The Map page's text under the live map widget ("" over a map)
std::string MapHint(const MapState& m);
// The Logs page's header texts, top to bottom (the place's name, "Dialog Log" without one)
std::vector<std::string> DialogHeading(const GameState& s);
// A tab's game icon (a texture path; its own pictogram is drawn while the picture is missing), empty out of range
std::string TabIcon(int tab);
inline constexpr const char* kLootIcon = "FFRS/Content/UI/Textures/Icon/Menu/ICON_Battle_Item.uasset";  // the bag, for the map's loot drawer
// The side of a tab's picture: 52 px, the Logs talk bubble twice that (recette 30:11); a pictogram always takes 52
int TabIconSize(int tab);
void Background(Canvas& c);
void ComposePage(Canvas& c, const GameState& s, const View& v, const Art& a);
// The quest's detail picture: kQuestDocW wide, a whole number of strips high (kQuestStripMax at most), transparent where nothing is
// drawn. *text_h: how far its text goes (the scroll's extent).
Canvas QuestDoc(const Quest& q, const Art& a, int* text_h);
// The Logs window's picture, laid out (DialogDoc) where the fonts are at hand and drawn a strip at a time (DialogStrip)
struct DialogLayout {
    int h = 0;                      // its height: Earlier, its lines and a margin; at least the region's (a short log sits at its foot)
    int first = 0, total = 0;       // the log's index of its first line, and the log's size (the newest line is framed)
    std::vector<DialogLine> lines;  // oldest first
    std::vector<int> y;             // where each line starts, then where the last ends (lines.size() + 1)
};
// kDialogStripMax strips at most: past them, the lines farthest from the newest are left out (Earlier, or Latest, reaches them)
DialogLayout DialogDoc(const GameState& s, const Art& a);
// Strip `strip` of the picture: kW x kDialogStripH, transparent where nothing is drawn
Canvas DialogStrip(const DialogLayout& d, int strip, const Art& a);

// Items of one category in display order (shared by the page and the module's selection logic).
std::vector<ItemStack> ItemsOf(const GameState& s, int cat);
// The roster shown on the party page: party first, then the others who have joined.
std::vector<const UnitState*> Roster(const GameState& s);
// The name the game shows for a battle command entry (a command list, a skill or an item).
std::string ActionDescription(const Art& a, const GameState& s);
std::string ActionDetails(const GameState& s);
// An item's description, as the game words it (its tokens filled from its skill or its passives)
std::string ItemDesc(const Art& a, const GameState& s, int id);
// A description's tokens, in single or double braces: {{EffectNParamM}} the Mth parameter of the Nth effect, {EffectNTurn} its
// turns (both counted from kTokenBase). Any other token, or one the effects do not hold, becomes kTokenUnknown: braces never show.
// {Arg}|plural(...) shows the form the value picks, any other modifier goes (the value stays); rich text tags stay, for RichWrap
// to draw (ffr_rich.h) once the tokens are filled; a backtick escapes a character.
constexpr int kTokenBase = 1;  // TODO: confirm on Switch 1.0.1 (HUMAN-TODO: Ferocity must read 40%)
constexpr const char* kTokenUnknown = "?";
std::string ResolveTokens(const std::string& text, const EffectParams* effects);
std::string ActionName(const Art& a, const ActionRef& r);

} // namespace ffr
