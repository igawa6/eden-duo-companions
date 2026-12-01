// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Xenoblade Chronicles 3 quests, inventory, Collectopaedia and map locations.
//   bdat/qst.bdat             quest list (name, kind, summaries, reward row, state flag, level),
//                             quest steps (quest, task, state flag) and tasks (up to four
//                             objective texts)
//   bdat/gb/game/quest.bdat   the quests' English texts
//   bdat/sys.bdat             item tables per inventory type (name message id), the quest rewards
//                             (EXP, gold, SP, up to four items) and the Collectopaedia cards
//                             (colony, request text, up to ten collectibles, an accessory)
//   bdat/fld.bdat             the colony list (name)
//   bdat/map.bdat             per region, <region>_GMK_Location: name, category
//                             and the gimmick tables the area map draws icons for
//   bdat/prg.bdat             SYS_GimmickLocation: the locations' world positions
//   bdat/mnu.bdat             the map gimmick kinds' icons
//   bdat/gb/game/system.bdat  item, colony, location names and the cards' requests
// The live states come from the game data component (xc3_layout.h).
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "xc3_chars.h"
#include "xc3_fog.h"

namespace xc3 {

class Assets;

struct QuestStep {
    std::uint16_t flag = 0;
    std::string objective; ///< the step's task texts, one per line
};

struct QuestInfo {
    std::string name;
    std::string summary, done_summary; ///< in progress / completed, one line each
    std::uint8_t kind = 0;  ///< qst.bdat's: 0 the main story, 2 a hero quest, 1 / 3 side quests
    std::uint8_t level = 0; ///< recommended level
    std::uint16_t flag = 0;
    std::uint16_t reward = 0; ///< row of the reward table (from 1), 0 = none
    bool hidden = false; ///< a later stage of another quest; the game's quest log leaves it out
    std::vector<QuestStep> steps; ///< in table order
};

struct QuestReward {
    std::uint32_t exp = 0, gold = 0, sp = 0;
    std::vector<std::pair<std::uint16_t, std::uint8_t>> items; ///< item id, count
};

struct CardInfo {
    std::uint16_t id = 0;     ///< the card's item id (from 4001)
    std::uint8_t colony = 0;  ///< fld.bdat colony list id, 0 = none
    std::string request;      ///< one line
    std::vector<std::uint16_t> items; ///< collectible ids
    std::uint16_t reward = 0; ///< accessory id, 0 = none
};

struct Landmark {
    std::string region, name;
    std::uint8_t category = 0; ///< 0 rest spot, 1 secret area, 2 landmark, 3 colony, 4 location, 5 area
    float x = 0, y = 0, z = 0;
    std::uint16_t id = 0;        ///< its row id: the game's discovered flag is LocationFlagBase + id
    std::uint16_t condition = 0; ///< the condition the game shows it under, 0 = always
    /// Its skip travel point (sys.bdat map point): the map id and the jump gimmick's id; 0 when
    /// the game offers no travel there.
    std::uint16_t jump_map = 0;
    std::uint32_t jump = 0;
};

/// The area map's gimmick kinds (mnu.bdat map gimmick table rows) the companion tells apart.
enum class GimmickKind : std::uint8_t {
    Container = 8,
    EtherChannel = 12,
    Ladder = 14,
    ClimbableWall = 15,
    Grapple = 16,
};

/// A gimmick the area map draws an icon for: a container (map.bdat `<region>_GMK_TreasureBox`),
/// an ether channel, a grave, a door, an elevator, a traversal point or a field object.
struct Gimmick {
    std::string region;
    float x = 0, y = 0, z = 0;
    /// SYS_GimmickLocation SequentialID. A container's opened flag is ContainerFlagBase + index;
    /// 0 when the row had none, and such a box stays drawn.
    std::uint16_t index = 0;
    std::uint8_t kind = 0; ///< its row of the map gimmick table (GimmickKind)
    std::uint8_t icon = 0; ///< its cell on /menu/image/icon_field (72 px cells, six a row)
};

/// Quest and item names, read once from the romfs.
/// One test of a game flag (xc3_layout.h GameFlags*): the `bits`-wide flag `index` lies in
/// min .. max, or outside it when `negate`.
struct FlagTerm {
    std::uint8_t bits = 0; ///< 1, 2 or 16
    std::uint32_t index = 0, min = 0, max = 0;
    bool negate = false;
};
/// One entry of the game's condition list (fld.bdat): every term holds. `next` joins it to the
/// entry after it: 0 none, 1 and, 2 or.
struct ConditionRow {
    std::vector<FlagTerm> terms;
    std::uint8_t next = 0;
};
/// An entry and the ones joined to it. Empty for a kind this module does not judge.
using Condition = std::vector<ConditionRow>;

class GameText {
public:
    /// Reads every table; slow, so call it off the tick thread. ready() is true afterwards even
    /// when a table was missing.
    void Load(Assets& assets, const EdenDsmodHostApi& host);
    bool ready() const { return ready_.load(std::memory_order_acquire); }
    /// The quest with this qst.bdat id (from 1); null before ready() or for an unknown id.
    const QuestInfo* Quest(std::uint32_t id) const;
    std::uint32_t QuestCount() const;
    /// "" before ready() or for an unknown item.
    std::string_view ItemName(std::uint32_t type, std::uint32_t id) const;
    /// 0 common, 1 rare, 2 legendary; 0 for items without a rarity.
    std::uint32_t ItemRarity(std::uint32_t type, std::uint32_t id) const;
    /// Its cell on the menu's item icon sheet (40 px cells, 10 a row).
    std::uint32_t ItemIcon(std::uint32_t type, std::uint32_t id) const;
    /// What the item menu shows as its Value, in G; 0 for items without one.
    std::uint32_t ItemValue(std::uint32_t type, std::uint32_t id) const;
    /// An item of any inventory type by its id (the ranges do not overlap); "" when unknown.
    std::string_view AnyItemName(std::uint32_t id) const;
    /// A reward table row (from 1); null before ready() or for an unknown row.
    const QuestReward* Reward(std::uint32_t row) const;
    /// The Collectopaedia cards with a request, in table order (empty before ready()).
    const std::vector<CardInfo>& Cards() const;
    /// A colony's name; "" when unknown.
    std::string_view ColonyName(std::uint32_t id) const;
    /// Where a collectible is gathered, from the region's collection spots: "Fornis",
    /// "Fornis, Aetia" or "Fornis, Aetia +" when it grows in more than two. "" when unknown.
    std::string_view CollectWhere(std::uint32_t id) const;
    /// Class, art, skill and gem names by their battle ids (from 1). "" when unknown.
    std::string_view ClassName(std::uint32_t id) const;
    std::string_view ArtName(std::uint32_t id) const;
    std::string_view SkillName(std::uint32_t id) const;
    /// A skill's cell on the menu's skill icon sheet (64 px cells, 8 a row).
    std::uint32_t SkillIcon(std::uint32_t id) const;
    /// An art's cell on the menu's art icon sheet (48 px cells, 7 a row).
    std::uint32_t ArtIcon(std::uint32_t id) const;
    /// Whether an art is an Agnian class's (the menu draws those in a diamond, Kevesi in a circle).
    bool ArtIsAgnian(std::uint32_t id) const;
    /// A gem by its kind (0 .. 19, ITM_Gem's Category - 1) and level (1 .. 10): its name and what
    /// it does, in one line. "" when unknown.
    std::string_view GemName(std::uint32_t kind, std::uint32_t level) const;
    std::string_view GemText(std::uint32_t kind, std::uint32_t level) const;
    /// A gem kind's colour on the menu's gem sheet: 0 blue (defender), 1 red (attacker), 2 green
    /// (healer), 3 orange.
    std::uint32_t GemColour(std::uint32_t kind) const;
    /// What a skill does at a level (1 .. 5), an art's short line, an accessory's effect.
    std::string_view SkillText(std::uint32_t id, std::uint32_t level) const;
    std::string_view ArtText(std::uint32_t id) const;
    std::string_view AccessoryText(std::uint32_t id) const;
    /// The total experience a level starts at, and how much the next level takes; 0 past the
    /// table.
    std::uint32_t LevelStart(std::uint32_t level) const;
    std::uint32_t LevelNeeds(std::uint32_t level) const;
    /// The level that unlocks a second (which = 0) or third (1) slot: accessories, or the
    /// arts / skills / gems, which share theirs. 0 when unknown.
    std::uint32_t SlotLevel(bool accessory, std::uint32_t which) const;
    /// How many nodes an Ouroboros form's Soul Tree has (form from 1); 0 when unknown.
    std::uint32_t TreeNodes(std::uint32_t form) const;
    /// A form's Soul Tree, index = node - 1; empty when unknown.
    std::span<const TreeNode> Tree(std::uint32_t form) const;
    /// What a class gives one of the six party members as it ranks up; null when unknown. Of
    /// the arts only those a class or master art slot takes are listed (not talent arts).
    const ClassGrowth* Growth(std::uint32_t klass, std::uint32_t character) const;
    /// A class's nation: 1 Kevesi, 2 Agnian; 0 when unknown.
    std::uint32_t ClassNation(std::uint32_t klass) const;
    /// How many classes the party can hold (the playable ones come first in the class table).
    std::uint32_t PlayableClasses() const { return 27; }
    /// A meal (kind 1 one Manana cooked, 2 a canteen's; its recipe row): the name and its
    /// effects as "EXP Boost 5%" lines. Null when unknown.
    struct Meal {
        std::string name;
        std::vector<std::string> effects;
    };
    const Meal* MealOf(std::uint32_t kind, std::uint32_t id) const;
    /// Every region's named locations that have a position (empty before ready()).
    const std::vector<Landmark>& Landmarks() const;
    /// Every region's map gimmicks that have a position, one per gimmick location (empty
    /// before ready()).
    const std::vector<Gimmick>& Gimmicks() const;
    /// The condition a floor's map variant shows under (FloorVariant::condition); null before
    /// ready() or when it is not one of those.
    const Condition* MapCondition(std::uint32_t id) const;

private:
    std::vector<QuestInfo> quests_;
    std::vector<QuestReward> rewards_;
    std::vector<CardInfo> cards_;
    std::vector<Landmark> landmarks_;
    std::vector<Gimmick> gimmicks_;
    std::unordered_map<std::uint32_t, std::string> colonies_;
    std::unordered_map<std::uint32_t, std::string> collect_where_; ///< collectible id -> region label
    std::vector<std::string> classes_, arts_, skills_; ///< index = id, 0 unused
    std::unordered_map<std::uint32_t, std::string> items_;  ///< key: type << 16 | id
    std::unordered_map<std::uint32_t, std::uint8_t> rarity_; ///< key: type << 16 | id
    std::unordered_map<std::uint32_t, std::uint8_t> icons_;  ///< key: type << 16 | id
    std::unordered_map<std::uint32_t, std::uint32_t> values_; ///< key: type << 16 | id
    std::vector<std::uint8_t> skill_icons_, art_kinds_, art_nations_; ///< index = id
    std::vector<std::string> gem_names_, gem_texts_; ///< index = kind * 10 + level - 1
    std::array<std::uint8_t, 20> gem_colours_{};
    std::vector<std::array<std::string, 5>> skill_texts_; ///< index = id, then level - 1
    std::vector<std::string> art_texts_;                  ///< index = id
    std::unordered_map<std::uint32_t, std::string> accessory_texts_;
    std::vector<std::uint32_t> level_exp_; ///< index = level: what reaching it took
    std::array<std::uint32_t, 2> accessory_slot_levels_{}, slot_levels_{};
    std::array<std::vector<TreeNode>, 6> trees_;
    std::array<std::vector<ClassGrowth>, 6> growth_; ///< per character, index = class id
    std::unordered_map<std::uint32_t, Meal> meals_; ///< key: kind << 16 | id
    std::unordered_map<std::uint32_t, Condition> map_conditions_; ///< key: the entry's id hash
    std::atomic<bool> ready_ = false;
};

struct ItemStack {
    std::uint16_t id = 0, amount = 0;
    std::uint32_t serial = 0; ///< pickup order across all categories; higher is newer
    std::uint16_t index = 0;  ///< its place in the category's inventory array
};

/// Inventory categories in page order.
enum class ItemCategory : std::uint8_t { Collectibles, Accessories, KeyItems, Cylinders, Gems, Count };
inline constexpr std::size_t ItemCategories = std::size_t(ItemCategory::Count);
/// The inventory slot type of a category.
std::uint32_t ItemType(ItemCategory c);

/// Quest states, the tracked quest and the inventory, re-read from the game data component
/// twice a second; the fog grid's explored-cells bitmap every two seconds.
class Progress {
public:
    /// `quest_state`: the quest menu state object (Locator::quest_state()), 0 when not found;
    /// the tracked quest then comes from the game data's copy, which can lag until a save.
    void Tick(const EdenDsmodHostApi& host, std::uint64_t quest_state);
    bool valid() const { return block_ != 0; }
    /// The game-data block the reads come from, 0 before the first successful read.
    std::uint64_t block() const { return block_; }
    /// Counts the reads that changed something.
    std::uint64_t generation() const { return generation_; }
    /// A quest flag's state: 0 not started, 1 in progress, 2 done.
    std::uint32_t State(std::uint32_t flag) const;
    /// Whether a condition holds now, read from the game's flags; none while they are out of
    /// reach or for a condition this module does not judge.
    std::optional<bool> Holds(const EdenDsmodHostApi& host, const Condition& condition) const;
    std::uint32_t tracked() const { return tracked_; }
    const std::vector<ItemStack>& Items(ItemCategory c) const { return items_[std::size_t(c)]; }
    /// The amount held of an item; 0 when none.
    std::uint32_t Amount(ItemCategory c, std::uint32_t id) const;
    /// The level crafted of a gem kind (0 .. 19): 1 .. 10, or 0 for none.
    std::uint32_t GemLevel(std::uint32_t kind) const;
    /// The meal in effect: its kind (0 none), recipe row and the seconds left / it lasts.
    struct MealState {
        std::uint32_t kind = 0, id = 0;
        float left = 0, lasts = 0;
    };
    const MealState& meal() const { return meal_; }
    /// The floor whose explored-cells bitmap to read (Fog::Grid); none to stop. A new grid is
    /// read on the next tick.
    void SetFogGrid(const std::optional<FogGrid>& grid);
    const std::optional<FogGrid>& fog_grid() const { return fog_grid_; }
    /// The fog grid's bitmap (xc3_layout.h GameFog), empty while unknown.
    const std::vector<std::uint8_t>& fog() const { return fog_; }
    /// Counts the fog reads that changed it, and the grid changes.
    std::uint64_t fog_generation() const { return fog_generation_; }

private:
    bool Read(const EdenDsmodHostApi& host, std::uint64_t quest_state);
    void ReadFog(const EdenDsmodHostApi& host);

    std::uint64_t ticks_ = 0, block_ = 0, generation_ = 0, fog_generation_ = 0;
    std::uint32_t tracked_ = 0;
    std::optional<FogGrid> fog_grid_;
    bool fog_due_ = false;
    std::vector<std::uint8_t> flags_, fog_;
    std::array<std::vector<ItemStack>, ItemCategories> items_;
    std::array<std::uint16_t, 20> gem_levels_{};
    MealState meal_;
};

} // namespace xc3
