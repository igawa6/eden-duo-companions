// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The game's data tables the module needs, read from their cooked zen packages: the game flags' bit numbers
// (Flags/BitFlagDb) and the objective lines (Database/Island/RemindPurposeData).
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace MlbTables {

// flag name -> bit number in the game's flag words
std::unordered_map<std::string, std::uint32_t> FlagIndex(std::span<const std::uint8_t> package);

// one objective line: shown on `level` (an island's level name, or "Common" anywhere) while `valid` holds and
// `invalid` does not (empty: no condition)
struct Remind {
    std::string level, valid, invalid, message;
    std::int32_t priority{};
};
std::vector<Remind> Reminders(std::span<const std::uint8_t> package);

// The ocean chart's tables (Database/DriftIsland), in world units: x forward (the chart's up), y right.
// A current: a closed spline through `points`, with each point's type (Unreal's ESplinePointType: 0 linear, the
// game's only one) and arriving and leaving tangents.
struct DriftLine {
    std::string label, sea, flag; // BelongSeaAreaLabel, AvailableFlagText (empty: always there)
    std::vector<std::array<float, 2>> points, arrive, leave;
    std::vector<std::uint8_t> types;
};
// A connection from a point of one current to a point of another (distances along their splines).
struct DriftConnect {
    std::string label, pair, from, to, fork;
    float from_distance{}, to_distance{};
    float duration{}; // MoveDuration: a long crossing between seas (0: a hop to a neighbouring current)
    std::int32_t cost{};
    std::vector<std::string> required; // RequiredFlagTexts
};
struct DriftSea {
    std::string label, flag, name; // OpenFlagText, SeaAreaNameTextLabel
    std::int32_t number{};
    std::array<float, 4> box{}; // x0, y0, x1, y1
};
// A drifting island, small island or landmark at its starting place.
struct DriftIsland {
    std::string label, line; // DefaultRidingLineLabel
    std::uint8_t type{}, status{};
    std::array<float, 2> at{};
};
// Something the chart shows at a place: a sea's name board, a hinted island, the lighthouse hint (`kind`: the actor
// class's name, e.g. NauticalChart3DIconSeaAreaBoard_C).
struct DriftIcon {
    std::string label, kind, valid, invalid, island; // ValidFlagLabel, InvalidFlagLabel, InvalidIslandLabel
    std::array<float, 2> at{};
    std::vector<float> numbers;       // FloatParameters (a hinted island's icon cell)
    std::vector<std::string> strings; // StringParameters (a board's NauticalChart_SeaName_<nnn>)
};
// A landmark reef's chart icon (its place is its DriftIslandDb row's, plus `offset`).
struct DriftUnique {
    std::string label;
    std::int32_t icon{}; // IconTexID: its drawing's cell in the reef atlas, the next cell its silhouette
    float size{};        // IconSize: world units across
    std::array<float, 2> offset{};
};
std::vector<DriftLine> DriftLines(std::span<const std::uint8_t> package);
std::vector<DriftIcon> DriftIcons(std::span<const std::uint8_t> package);
std::vector<DriftUnique> DriftUniques(std::span<const std::uint8_t> package);
std::vector<DriftConnect> DriftConnects(std::span<const std::uint8_t> package);
std::vector<DriftSea> DriftSeas(std::span<const std::uint8_t> package);
std::vector<DriftIsland> DriftIslands(std::span<const std::uint8_t> package);

// a battle challenge (ChallengeDB, ChallengeData): its row label, number, texts (gametext keys), medal (IconTexID: the
// row of UiTX_Menu_Challenge_Badge, 200 px, the recess on the left and the medal on the right; row 0 is empty),
// target, the story flag that opens it, its rewards and the challenges to clear first
struct Challenge {
    std::string label;
    std::int32_t id{}, icon{}, target{};
    std::string title, explain, progress, open_flag;
    std::vector<std::pair<std::string, std::int32_t>> rewards;
    std::vector<std::string> unlock;
};
std::vector<Challenge> Challenges(std::span<const std::uint8_t> package);

// an item's name (gametext key) and icon (a 72 px cell of UiTX_Icon, 16 to a row), from the item tables
struct Item {
    std::string name;
    std::int32_t icon{-1};
};
// ItemDataConsumableDB (consumable = true) or ItemDataEquipmentDB, by row label
std::unordered_map<std::string, Item> Items(std::span<const std::uint8_t> package, bool consumable);

// an item as the Items section shows it (ItemDataConsumableDB, ItemDataResourceDB, ItemDataValuableDB): its row
// label, place in the menu (ShowOrder), category (the game's item category; a consumable's own kind: ConsumableType),
// name and explanation (gametext keys),
// UiTX_Icon cell, whether it is used in the field and in battles, the sound and voice its use plays (consumables), its
// effects (AvailIDs with their Values)
struct ItemRow {
    std::string label, name, explain, sound;
    std::int32_t order{}, icon{-1};
    std::uint8_t category{}, kind{}, voice{};
    bool field{}, battle{};
    std::vector<std::string> avails;
    std::vector<std::int32_t> values;
};
enum class ItemTable { Consumable, Resource, Valuable };
std::vector<ItemRow> ItemRows(std::span<const std::uint8_t> package, ItemTable table);

// a piece of gear (ItemDataEquipmentDB): its row label, names (gametext keys), menu order, UiTX_Icon cell, slot type
// (EquipmentType), stat effects (AvailIDs with their Values) and special effects (EquipBonusTypes, as their enum names,
// with EquipBonusValues)
struct EquipRow {
    std::string label, name, explain, ui_val;
    std::int32_t order{}, icon{-1};
    std::uint8_t type{};
    std::vector<std::string> avails, bonus_types;
    std::vector<std::int32_t> values, bonus_values;
};
std::vector<EquipRow> EquipRows(std::span<const std::uint8_t> package);

// a battle plug (ItemDataBattlePlugDB, ItemDataBattlePlug): its row label, names (gametext keys), menu order (ShowOrder),
// UiTX_Icon cell, category (PlugCategory: 0 attack, 1 defense, 2 special), type (PlugType; 60-62 the countdown plugs),
// charges (RemainCount), recharge turns (RecastTurn), its effects' values (Values) and how the description shows them
// (UIValType: SUB100, DIV100, SUB_ABS_100 or none)
struct PlugRow {
    std::string label, name, explain, ui_val;
    std::int32_t order{}, icon{-1}, charges{}, recharge{};
    std::uint8_t category{}, type{};
    std::vector<std::int32_t> values;
};
std::vector<PlugRow> PlugRows(std::span<const std::uint8_t> package);

// a side quest's step (BP/SubQuest/Data/SubQuestData, SubQuestDataTable): its row label, category (the quest), next step,
// destination (an island's level label, or Island_ship), gametext keys (title, outline, hint, the outline once cleared),
// the flags that make it expire soon and expire (FinishNoticeValue, FinishValue), the list's order (ShowOrder), its step
// number (Index), its own status icon (StatusIconIndex, 0: by state), the rewards (ESubQuestRewardType, item row label,
// count) and whether they stay hidden, a crafting request (FlagDIY), hidden until accepted
struct SubQuestReward {
    std::uint8_t type{};
    std::string label;
    std::int32_t count{};
};
struct SubQuestRow {
    std::string label, category, next, island, title, outline, explain, clear_explain, finish_notice, finish;
    std::int32_t order{}, index{}, icon{};
    bool reward_hide{}, diy{}, hidden{};
    std::vector<SubQuestReward> rewards;
};
std::vector<SubQuestRow> SubQuestRows(std::span<const std::uint8_t> package);

// an effect (AvailDB, AvailData): what it changes (E_AVAIL_TYPE: 1 HP, 2 max HP, 3 BP, 4 max BP, 5 POW, 6 DEF, 7 SPEED,
// 8 STACHE, ...) and whom it reaches (TargettingType: 1 the user, 20 and 22 the one picked, 21 and 23 the party)
struct Avail {
    std::uint8_t type{}, target{};
};
std::unordered_map<std::string, Avail> Avails(std::span<const std::uint8_t> package);

// a flag condition: a flag name, or AND(...), OR(...), NOT(...) of conditions
bool Holds(std::string_view condition, const std::function<bool(std::string_view)>& flag);

// the objective's message label on the level `level` (a world name): the island's own valid line wins over the common
// ones, then the higher priority, then the later line
std::string Objective(const std::vector<Remind>& lines, std::string_view level, const std::function<bool(std::string_view)>& flag);

} // namespace MlbTables
