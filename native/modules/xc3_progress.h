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
//   bdat/prg.bdat             SYS_GimmickLocation: the locations' world positions
//   bdat/gb/game/system.bdat  item, colony, location names and the cards' requests
// The live states come from the game data component (xc3_layout.h).
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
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
    std::uint8_t category = 0; ///< 1 secret area, 2 landmark, 3 colony, 4 location, 5 area
    float x = 0, y = 0, z = 0;
};

/// Quest and item names, read once from the romfs.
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
    /// An item of any inventory type by its id (the ranges do not overlap); "" when unknown.
    std::string_view AnyItemName(std::uint32_t id) const;
    /// A reward table row (from 1); null before ready() or for an unknown row.
    const QuestReward* Reward(std::uint32_t row) const;
    /// The Collectopaedia cards with a request, in table order (empty before ready()).
    const std::vector<CardInfo>& Cards() const;
    /// A colony's name; "" when unknown.
    std::string_view ColonyName(std::uint32_t id) const;
    /// Every region's named locations that have a position (empty before ready()).
    const std::vector<Landmark>& Landmarks() const;

private:
    std::vector<QuestInfo> quests_;
    std::vector<QuestReward> rewards_;
    std::vector<CardInfo> cards_;
    std::vector<Landmark> landmarks_;
    std::unordered_map<std::uint32_t, std::string> colonies_;
    std::unordered_map<std::uint32_t, std::string> items_;  ///< key: type << 16 | id
    std::unordered_map<std::uint32_t, std::uint8_t> rarity_; ///< key: type << 16 | id
    std::atomic<bool> ready_ = false;
};

struct ItemStack {
    std::uint16_t id = 0, amount = 0;
    std::uint32_t serial = 0; ///< pickup order across all categories; higher is newer
};

/// Inventory categories in page order.
enum class ItemCategory : std::uint8_t { Collectibles, Accessories, KeyItems, Cylinders, Count };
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
    /// Counts the reads that changed something.
    std::uint64_t generation() const { return generation_; }
    /// A quest flag's state: 0 not started, 1 in progress, 2 done.
    std::uint32_t State(std::uint32_t flag) const;
    std::uint32_t tracked() const { return tracked_; }
    const std::vector<ItemStack>& Items(ItemCategory c) const { return items_[std::size_t(c)]; }
    /// The amount held of an item; 0 when none.
    std::uint32_t Amount(ItemCategory c, std::uint32_t id) const;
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
};

} // namespace xc3
