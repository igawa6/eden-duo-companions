// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "xc3_progress.h"

#include <algorithm>
#include <cstring>
#include <optional>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "xc3_assets.h"
#include "xc3_layout.h"

namespace xc3 {
namespace {
using namespace dsmod_sdk::int_types;

// qst.bdat quest list.
constexpr u32 QuestTable = 0x07705A00, QuestName = 0x3C433B53, QuestKind = 0x4A7DF029,
              QuestFlag = 0x9D810ADA, QuestLevel = 0x195A67F5, QuestSummary = 0xA3A34068,
              QuestDoneSummary = 0x1D2066C9, QuestRewardRow = 0x81F47B72, QuestHidden = 0x28947DB8;
// sys.bdat quest rewards: four (item u16, count u8) pairs, EXP u32, gold u32, SP u16.
constexpr u32 RewardTable = 0x49125B68, RewardExp = 0x77087444, RewardGold = 0x3948DC33,
              RewardSp = 0x03F4193A;
constexpr std::pair<u32, u32> RewardItems[]{{0xBEBE21A6, 0x58FB2440},
                                            {0x1ECE883A, 0x6E002632},
                                            {0x802132E0, 0x9E428159},
                                            {0xAE9E7F29, 0x645445D7}};
// sys.bdat Collectopaedia cards: colony u8, accessory u16, request message u16 (system.bdat
// CardTextTable), up to ten collectible u16s.
constexpr u32 CardTable = 0xDCD7C228, CardColony = 0x6F003460, CardReward = 0xBEBE21A6,
              CardRequest = 0xD0569933, CardTextTable = 0xBEDB6533;
constexpr u32 CardItems[]{0x4B01A7A2, 0x7C77D821, 0xDDCCF720, 0x04473917, 0xD6B61845,
                          0x09F65D30, 0x607FACD4, 0xACCE04F4, 0xF44E371E, 0x6FE92D9C};
// fld.bdat colony list: name message (system.bdat ColonyTextTable).
constexpr u32 ColonyTable = 0x0828980E, ColonyNameColumn = 0x25EFA387, ColonyTextTable = 0xC617D216;
// map.bdat <region>_GMK_Location: id hash, name message (system.bdat LocationTextTable),
// category, map point (a row of sys.bdat MapPointTable, 0 for none). prg.bdat
// SYS_GimmickLocation: gimmick id hash, position. A location's own gimmick is the volume that
// discovers it; its map point, where the game draws its icon, is another gimmick.
constexpr u32 LocationId = 0xDBEA0DF4, LocationName = 0x32558214, LocationCategory = 0xD8485D1F,
              LocationPoint = 0x8D5D1243, LocationTextTable = 0x28E8B08C;
constexpr u32 MapPointTable = 0x7D09789D, MapPointGimmick = 0xF324975C;
constexpr u32 GimmickTable = 0xCB74AC0D, GimmickLocation = 0xCE48890E, GimmickX = 0x2814D70C,
              GimmickY = 0xDD29F651, GimmickZ = 0x3DBAC09D;
constexpr const char* Regions[]{"ma01a", "ma04a", "ma07a", "ma09a", "ma11a",
                                "ma14a", "ma15a", "ma17a", "ma21a", "ma22a"};
// BDAT column types: hash (u32), f32.
constexpr u8 HashType = 9, FloatType = 8;
// qst.bdat quest steps: quest id, task id (a row of the task table), state flag.
constexpr u32 StepTable = 0xFF0E544C, StepQuest = 0xCF88D32B, StepTask = 0x957BD833,
              StepFlag = 0xE54B6507;
// qst.bdat tasks: up to four objective message ids.
constexpr u32 TaskTable = 0x6F5361AF;
constexpr u32 TaskTexts[]{0xF6035A35, 0xCBE408D8, 0x8227D03B, 0x7F3C23A3};
// gb/game/quest.bdat texts.
constexpr u32 QuestTextTable = 0xAD40857C;
// The English text tables' string column.
constexpr u32 TextColumn = 0xDBAF43F0;
// sys.bdat item tables' name message id (u16, typed 13 or 2) and the collectibles' rarity (u8:
// common, rare, legendary; one row per rarity under the same name).
constexpr u32 ItemNameColumn = 0x25EFA387, ItemRarityColumn = 0x2647E765;

struct ItemTables {
    u32 type, items, names; ///< inventory type, sys.bdat table, gb/game/system.bdat table
};
constexpr ItemTables ItemSources[]{
    {1, 0xEBE6EBF4, 0x24810A75}, // cylinders
    {3, 0x34E61888, 0x133CD173}, // collectibles
    {5, 0x9590836C, 0x9AA4C028}, // accessories
    {7, 0x5A69FC7A, 0x3550B295}, // key items
};

constexpr u64 ReadTicks = 30;
constexpr u64 FogReads = 4;
constexpr u32 MaxQuestId = 0x1000;

u64 Read64(const EdenDsmodHostApi& host, u64 a) {
    u64 v = 0;
    return a && dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, a, &v, 8) ? v : 0;
}

std::optional<u32> U16Column(const BdatTable& t, u32 hash) {
    if (const auto at = t.Column(hash, 13))
        return at;
    return t.Column(hash, 2);
}

u32 U32(const BdatTable& t, u32 r, u32 at) {
    return dsmod_sdk::Le32(t.Row(r) + at);
}

float F32(const BdatTable& t, u32 r, u32 at) {
    float f;
    std::memcpy(&f, t.Row(r) + at, sizeof f);
    return f;
}

/// MurmurHash3 x86_32, seed 0: the BDAT name hash.
u32 Murmur3(std::string_view key) {
    constexpr u32 c1 = 0xCC9E2D51, c2 = 0x1B873593;
    const auto rotl = [](u32 x, int r) { return (x << r) | (x >> (32 - r)); };
    const size_t n = key.size(), body = n / 4 * 4;
    u32 h = 0;
    for (size_t i = 0; i < body; i += 4) {
        u32 k = u32(u8(key[i])) | u32(u8(key[i + 1])) << 8 | u32(u8(key[i + 2])) << 16 |
                u32(u8(key[i + 3])) << 24;
        h ^= rotl(k * c1, 15) * c2;
        h = rotl(h, 13) * 5 + 0xE6546B64;
    }
    u32 k = 0;
    for (size_t i = body; i < n; ++i)
        k |= u32(u8(key[i])) << (8 * (i - body));
    if (n > body)
        h ^= rotl(k * c1, 15) * c2;
    h ^= u32(n);
    h ^= h >> 16;
    h *= 0x85EBCA6B;
    h ^= h >> 13;
    h *= 0xC2B2AE35;
    return h ^ (h >> 16);
}

/// A text table's string for message `id`, its hand line breaks turned into spaces.
std::string OneLine(const std::optional<BdatTable>& table, u32 id) {
    const auto at = table ? table->Column(TextColumn, 7) : std::nullopt;
    std::string s = at ? std::string(table->Text(id, *at)) : std::string();
    std::replace(s.begin(), s.end(), '\n', ' ');
    return s;
}

const layout::ItemArray& Array(ItemCategory c) {
    switch (c) {
    case ItemCategory::Collectibles:
        return layout::Collectibles;
    case ItemCategory::Accessories:
        return layout::Accessories;
    case ItemCategory::KeyItems:
        return layout::KeyItems;
    default:
        return layout::Cylinders;
    }
}
} // namespace

u32 ItemType(ItemCategory c) {
    return Array(c).type;
}

void GameText::Load(Assets& assets, const EdenDsmodHostApi& host) {
    const auto qst = assets.ReadFile(host, "/bdat/qst.bdat");
    const auto qtext = assets.ReadFile(host, "/bdat/gb/game/quest.bdat");
    const auto list = qst ? FindBdatTable(*qst, QuestTable) : std::nullopt;
    const auto steps = qst ? FindBdatTable(*qst, StepTable) : std::nullopt;
    const auto tasks = qst ? FindBdatTable(*qst, TaskTable) : std::nullopt;
    const auto texts = qtext ? FindBdatTable(*qtext, QuestTextTable) : std::nullopt;
    const auto text_at = texts ? texts->Column(TextColumn, 7) : std::nullopt;
    // The game breaks its lines by hand; the companion wraps its own.
    const auto text = [&](u32 id) {
        std::string s = text_at ? std::string(texts->Text(id, *text_at)) : std::string();
        std::replace(s.begin(), s.end(), '\n', ' ');
        return s;
    };
    if (list && text_at) {
        const auto name = list->Column(QuestName, 13), kind = list->Column(QuestKind, 1),
                   flag = list->Column(QuestFlag, 2), level = list->Column(QuestLevel, 1);
        const auto summary = list->Column(QuestSummary, 13),
                   done_summary = list->Column(QuestDoneSummary, 13),
                   reward = list->Column(QuestRewardRow, 2), hidden = list->Column(QuestHidden, 1);
        if (name && kind && flag && level) {
            quests_.resize(list->rows);
            for (u32 r = 0; r < list->rows; ++r) {
                QuestInfo& q = quests_[r];
                q.name = text(list->U16(r, *name));
                q.kind = list->U8(r, *kind);
                q.flag = u16(list->U16(r, *flag));
                q.level = list->U8(r, *level);
                if (summary)
                    q.summary = text(list->U16(r, *summary));
                if (done_summary)
                    q.done_summary = text(list->U16(r, *done_summary));
                if (reward)
                    q.reward = u16(list->U16(r, *reward));
                q.hidden = hidden && list->U8(r, *hidden);
            }
        }
    }
    if (steps && tasks && text_at && !quests_.empty()) {
        const auto quest = steps->Column(StepQuest, 2), task = steps->Column(StepTask, 2),
                   flag = steps->Column(StepFlag, 2);
        std::vector<std::optional<u32>> task_text;
        for (const u32 hash : TaskTexts)
            task_text.push_back(tasks->Column(hash, 13));
        if (quest && task && flag)
            for (u32 r = 0; r < steps->rows; ++r) {
                const u32 id = steps->U16(r, *quest);
                if (id < list->base || id - list->base >= quests_.size())
                    continue;
                QuestStep step{u16(steps->U16(r, *flag)), {}};
                const u32 t = steps->U16(r, *task);
                if (t >= tasks->base && t - tasks->base < tasks->rows)
                    for (const auto& at : task_text) {
                        const std::string s = at ? text(tasks->U16(t - tasks->base, *at)) : "";
                        if (!s.empty())
                            step.objective += (step.objective.empty() ? "" : "\n") + s;
                    }
                quests_[id - list->base].steps.push_back(std::move(step));
            }
    }
    const auto sys = assets.ReadFile(host, "/bdat/sys.bdat");
    const auto stext = assets.ReadFile(host, "/bdat/gb/game/system.bdat");
    for (const ItemTables& src : ItemSources) {
        const auto items = sys ? FindBdatTable(*sys, src.items) : std::nullopt;
        const auto names = stext ? FindBdatTable(*stext, src.names) : std::nullopt;
        const auto msg = items ? U16Column(*items, ItemNameColumn) : std::nullopt;
        const auto at = names ? names->Column(TextColumn, 7) : std::nullopt;
        if (!msg || !at)
            continue;
        const auto rarity = items->Column(ItemRarityColumn, 1);
        for (u32 r = 0; r < items->rows; ++r) {
            const u32 key = src.type << 16 | (items->base + r);
            const std::string_view s = names->Text(items->U16(r, *msg), *at);
            if (!s.empty())
                items_.emplace(key, std::string(s));
            if (rarity && items->U8(r, *rarity))
                rarity_.emplace(key, items->U8(r, *rarity));
        }
    }
    if (const auto t = sys ? FindBdatTable(*sys, RewardTable) : std::nullopt) {
        const auto exp = t->Column(RewardExp, 3), gold = t->Column(RewardGold, 3),
                   sp = t->Column(RewardSp, 2);
        std::vector<std::pair<std::optional<u32>, std::optional<u32>>> pairs;
        for (const auto& [item, count] : RewardItems)
            pairs.emplace_back(t->Column(item, 2), t->Column(count, 1));
        if (exp && gold && sp && t->base == 1)
            for (u32 r = 0; r < t->rows; ++r) {
                xc3::QuestReward& w = rewards_.emplace_back();
                w.exp = U32(*t, r, *exp);
                w.gold = U32(*t, r, *gold);
                w.sp = t->U16(r, *sp);
                for (const auto& [item, count] : pairs)
                    if (item && count && t->U16(r, *item))
                        w.items.emplace_back(u16(t->U16(r, *item)),
                                             std::max<u8>(1, t->U8(r, *count)));
            }
    }
    const auto table = [&](const std::optional<std::vector<u8>>& file, u32 hash) {
        return file ? FindBdatTable(*file, hash) : std::nullopt;
    };
    if (const auto t = table(sys, CardTable)) {
        const auto texts = table(stext, CardTextTable);
        const auto colony = t->Column(CardColony, 1), reward = t->Column(CardReward, 2),
                   request = t->Column(CardRequest, 2);
        std::vector<std::optional<u32>> slots;
        for (const u32 hash : CardItems)
            slots.push_back(t->Column(hash, 2));
        if (colony && reward && request)
            for (u32 r = 0; r < t->rows; ++r) {
                CardInfo card{u16(t->base + r), t->U8(r, *colony),
                              OneLine(texts, t->U16(r, *request)), {}, u16(t->U16(r, *reward))};
                for (const auto& at : slots)
                    if (at && t->U16(r, *at))
                        card.items.push_back(u16(t->U16(r, *at)));
                if (!card.request.empty() && !card.items.empty())
                    cards_.push_back(std::move(card));
            }
    }
    const auto fld = assets.ReadFile(host, "/bdat/fld.bdat");
    if (const auto t = table(fld, ColonyTable)) {
        const auto texts = table(stext, ColonyTextTable);
        if (const auto at = U16Column(*t, ColonyNameColumn))
            for (u32 r = 0; r < t->rows; ++r)
                if (std::string s = OneLine(texts, t->U16(r, *at)); !s.empty())
                    colonies_.emplace(t->base + r, std::move(s));
    }
    const auto map = assets.ReadFile(host, "/bdat/map.bdat");
    const auto prg = assets.ReadFile(host, "/bdat/prg.bdat");
    if (const auto g = table(prg, GimmickTable)) {
        const auto names = table(stext, LocationTextTable);
        const auto loc = g->Column(GimmickLocation, HashType), x = g->Column(GimmickX, FloatType),
                   y = g->Column(GimmickY, FloatType), z = g->Column(GimmickZ, FloatType);
        std::unordered_map<u32, u32> row_of; // gimmick id hash -> first gimmick row
        if (loc && x && y && z)
            for (u32 r = 0; r < g->rows; ++r)
                row_of.emplace(U32(*g, r, *loc), r);
        const auto points = table(sys, MapPointTable);
        const auto point_gimmick = points ? points->Column(MapPointGimmick, HashType) : std::nullopt;
        for (const char* region : Regions) {
            const auto t = table(map, Murmur3(std::string(region) + "_GMK_Location"));
            const auto id = t ? t->Column(LocationId, HashType) : std::nullopt;
            const auto name = t ? t->Column(LocationName, 2) : std::nullopt;
            const auto category = t ? t->Column(LocationCategory, 2) : std::nullopt;
            const auto point = t ? t->Column(LocationPoint, 2) : std::nullopt;
            if (!id || !name || !category)
                continue;
            for (u32 r = 0; r < t->rows; ++r) {
                auto at = row_of.find(U32(*t, r, *id));
                std::string s = OneLine(names, t->U16(r, *name));
                if (at == row_of.end() || s.empty())
                    continue;
                if (const u32 p = point ? t->U16(r, *point) : 0;
                    point_gimmick && p >= points->base && p - points->base < points->rows)
                    if (const auto icon = row_of.find(U32(*points, p - points->base, *point_gimmick));
                        icon != row_of.end())
                        at = icon;
                landmarks_.push_back({region, std::move(s), u8(t->U16(r, *category)),
                                      F32(*g, at->second, *x), F32(*g, at->second, *y),
                                      F32(*g, at->second, *z)});
            }
        }
    }
    ready_.store(true, std::memory_order_release);
}

std::string_view GameText::AnyItemName(u32 id) const {
    for (const ItemTables& src : ItemSources)
        if (const auto name = ItemName(src.type, id); !name.empty())
            return name;
    return {};
}

const QuestReward* GameText::Reward(u32 row) const {
    return ready() && row >= 1 && row <= rewards_.size() ? &rewards_[row - 1] : nullptr;
}

const std::vector<CardInfo>& GameText::Cards() const {
    static const std::vector<CardInfo> none;
    return ready() ? cards_ : none;
}

std::string_view GameText::ColonyName(u32 id) const {
    if (!ready())
        return {};
    const auto it = colonies_.find(id);
    return it == colonies_.end() ? std::string_view{} : std::string_view(it->second);
}

const std::vector<Landmark>& GameText::Landmarks() const {
    static const std::vector<Landmark> none;
    return ready() ? landmarks_ : none;
}

const QuestInfo* GameText::Quest(u32 id) const {
    return ready() && id >= 1 && id <= quests_.size() ? &quests_[id - 1] : nullptr;
}

u32 GameText::QuestCount() const {
    return ready() ? u32(quests_.size()) : 0;
}

std::string_view GameText::ItemName(u32 type, u32 id) const {
    if (!ready())
        return {};
    const auto it = items_.find(type << 16 | id);
    return it == items_.end() ? std::string_view{} : std::string_view(it->second);
}

u32 GameText::ItemRarity(u32 type, u32 id) const {
    if (!ready())
        return 0;
    const auto it = rarity_.find(type << 16 | id);
    return it == rarity_.end() ? 0 : it->second;
}

u32 Progress::State(u32 flag) const {
    const size_t byte = flag / 4;
    return byte < flags_.size() ? (flags_[byte] >> (2 * (flag % 4))) & 3 : 0;
}

u32 Progress::Amount(ItemCategory c, u32 id) const {
    u32 n = 0;
    for (const ItemStack& s : Items(c))
        if (s.id == id)
            n += s.amount;
    return n;
}

bool Progress::Read(const EdenDsmodHostApi& host, u64 quest_state) {
    const u64 main = host.main_base;
    u32 type_id = 0;
    const u64 type_at = Read64(host, main + layout::GameTypeId);
    if (!type_at ||
        !dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, type_at, &type_id, 4) ||
        type_id > 0x100)
        return false;
    u64 a = Read64(host, Read64(host, main + layout::GameRoot));
    a = Read64(host, Read64(host, a ? a + layout::GameContext : 0));
    a = Read64(host, a ? a + layout::GameComponents : 0);
    a = Read64(host, a ? a + layout::GameComponentArray : 0);
    block_ = Read64(host, a ? a + 8 * u64(type_id) : 0);
    if (!block_)
        return false;
    std::vector<u8> flags(layout::GameQuestFlagsSize);
    u32 tracked = 0;
    if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
            host, block_ + layout::GameQuestFlags, flags.data(), flags.size()) ||
        !dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
            host, block_ + layout::GameTrackedQuest, &tracked, 4))
        return false;
    static_assert(layout::QuestStateTracked == layout::QuestStateTrackedHero + 4);
    if (u32 live[2] = {}; quest_state &&
                          dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
                              host, quest_state + layout::QuestStateTrackedHero, live, 8) &&
                          live[0] < MaxQuestId && live[1] < MaxQuestId)
        tracked = live[1] ? live[1] : live[0];
    bool changed = flags != flags_ || tracked != tracked_;
    flags_ = std::move(flags);
    tracked_ = tracked;
    std::vector<u8> raw;
    for (size_t c = 0; c < ItemCategories; ++c) {
        const layout::ItemArray& arr = Array(ItemCategory(c));
        raw.resize(size_t(arr.capacity) * layout::ItemSlotSize);
        std::vector<ItemStack> items;
        if (dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, block_ + arr.offset,
                                                                     raw.data(), raw.size()))
            for (size_t s = 0; s < arr.capacity; ++s) {
                const u8* slot = &raw[s * layout::ItemSlotSize];
                const u16 id = dsmod_sdk::Le16(slot), amount = dsmod_sdk::Le16(slot + 12);
                if (id && amount && dsmod_sdk::Le32(slot + 4) == arr.type)
                    items.push_back({id, amount, dsmod_sdk::Le32(slot + 8)});
            }
        const auto same = [](const ItemStack& x, const ItemStack& y) {
            return x.id == y.id && x.amount == y.amount && x.serial == y.serial;
        };
        if (!std::equal(items.begin(), items.end(), items_[c].begin(), items_[c].end(), same)) {
            items_[c] = std::move(items);
            changed = true;
        }
    }
    if (changed)
        ++generation_;
    if (fog_due_ || ticks_ % (ReadTicks * FogReads) == 1)
        ReadFog(host);
    return true;
}

void Progress::ReadFog(const EdenDsmodHostApi& host) {
    fog_due_ = false;
    std::vector<u8> fog(fog_grid_ ? fog_grid_->bytes() : 0);
    if (!fog.empty() && !dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
                            host, block_ + fog_grid_->offset, fog.data(), fog.size()))
        fog.clear();
    if (fog != fog_) {
        fog_ = std::move(fog);
        ++fog_generation_;
    }
}

void Progress::SetFogGrid(const std::optional<FogGrid>& grid) {
    if (grid == fog_grid_)
        return;
    fog_grid_ = grid;
    fog_.clear();
    fog_due_ = true;
    ++fog_generation_;
}

void Progress::Tick(const EdenDsmodHostApi& host, u64 quest_state) {
    if (ticks_++ % ReadTicks != 0)
        return;
    const bool was_valid = valid();
    if (Read(host, quest_state))
        return;
    block_ = 0;
    tracked_ = 0;
    flags_.clear();
    if (!fog_.empty()) {
        fog_.clear();
        ++fog_generation_;
    }
    for (auto& items : items_)
        items.clear();
    if (was_valid)
        ++generation_;
}

} // namespace xc3
