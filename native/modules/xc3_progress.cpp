// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "xc3_progress.h"

#include <algorithm>
#include <cstdio>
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
constexpr u32 MapPointTable = 0x7D09789D, MapPointGimmick = 0xF324975C, MapPointMap = 0xF96161CE;
constexpr u32 LocationCondition = 0x591E3B51;
constexpr u32 GimmickTable = 0xCB74AC0D, GimmickLocation = 0xCE48890E, GimmickX = 0x2814D70C,
              GimmickY = 0xDD29F651, GimmickZ = 0x3DBAC09D, GimmickSequential = 0x61EB3803;
// SYS_GimmickLocation also names each location's type (Murmur3 of its map.bdat table's suffix)
// and its group, the id of the table row it belongs to.
constexpr u32 GimmickType = 0x28D3A8B7, GimmickGroup = 0x6C50B44E;
// mnu.bdat map gimmick kinds: the area map's icon (a cell of icon_field) per kind.
constexpr u32 GimmickKindTable = 0xF9349351, GimmickKindIcon = 0x76DDA449;
// map.bdat <region>_GMK_Object: its object type, a row of fld.bdat's object types, whose map
// kind is 0 for an object the map leaves out. <region>_GMK_IconLocator: its kind.
constexpr u32 ObjectType = 0x5BA4BC44, ObjectTypeTable = 0xE44BEAA2, ObjectTypeKind = 0xC23E4D83;
constexpr u32 IconLocatorKind = 0x7FDAC4D9;
// The gimmick tables the area map draws, and their kind: fixed, or read from a column.
struct GimmickSource {
    const char* table;
    u32 kind = 0, kind_column = 0;
};
constexpr GimmickSource GimmickSources[]{
    {"TreasureBox", u32(GimmickKind::Container)},
    {"EtherPoint", u32(GimmickKind::EtherChannel)},
    {"Grave", 13},
    {"Door", 1},
    {"Elevator", 2},
    {"IconLocator", 0, IconLocatorKind},
    {"Object", 0, ObjectType},
};
constexpr const char* Regions[]{"ma01a", "ma04a", "ma07a", "ma09a", "ma11a",
                                "ma14a", "ma15a", "ma17a", "ma21a", "ma22a"};
// map.bdat <region>_GMK_Collection: ten collectible ids. The leading u16 is not an item.
constexpr u32 CollectionItems[]{0x2219A23B, 0x05D15E4D, 0x2D76C023, 0x87F62F97, 0x181B1C36,
                                0x4EC6042A, 0x90467823, 0xB1813D5F, 0x1EE60CE6, 0xC7957F93};
// mnu.bdat floor list and gb/game/menu.bdat titles, the same tables the map menu uses.
constexpr u32 FloorListTable = 0xAA6D70CA, FloorListId = 0x2E5761D4, FloorListTitle = 0x5EBFB0FB;
constexpr u32 FloorTitleTable = 0x5DFDA895, FloorTitleName = 0xDBAF43F0;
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
// The item tables' icon (u8) and worth: a collectible's "Value", an accessory's "Price" (u32).
constexpr u32 ItemIconColumn = 0x7FDAC4D9, CollectibleValueColumn = 0xC8345C85,
              AccessoryPriceColumn = 0x439CC54E;
// sys.bdat: a collectible's icon (from 1) is a row here, whose u8 is its cell on the menu's item
// icon sheet. An accessory's icon (from 0) is a cell after AccessoryIconBase.
constexpr u32 ItemIconTable = 0x173D04D6, ItemIconCellColumn = 0x9D56F17E;
constexpr u32 AccessoryIconBase = 40, CylinderIconCell = 33, KeyItemIconCell = 26;
// btl.bdat skills: the cell on the menu's skill icon sheet (u8). Arts: the kind the menu draws
// its icon from, and the nation whose button shape it takes (u8 each).
constexpr u32 ArtKindColumn = 0x93C58FAC, ArtNationColumn = 0x7AC91578;

struct ItemTables {
    u32 type, items, names; ///< inventory type, sys.bdat table, gb/game/system.bdat table
};
constexpr ItemTables ItemSources[]{
    {1, 0xEBE6EBF4, 0x24810A75}, // cylinders
    {3, 0x34E61888, 0x133CD173}, // collectibles
    {5, 0x9590836C, 0x9AA4C028}, // accessories
    {7, 0x5A69FC7A, 0x3550B295}, // key items
    {2, 0xB1B9843D, 0xD0A5476B}, // gems (ITM_Gem, msg_item_gem)
};
// btl.bdat: an Ouroboros form's Soul Tree, one table per form in form order.
constexpr u32 TreeTables[]{0xE0E1A313, 0x15728D92, 0x91F54F44, 0x758629C4, 0xF58F35C6, 0x9A4C2763};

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

/// A column of any number type, by its name's hash.
struct Col {
    u32 at = 0;
    u8 type = 0;
};
std::optional<Col> AnyColumn(const BdatTable& t, u32 hash) {
    static constexpr u8 Sizes[]{0, 1, 2, 4, 1, 2, 4, 4, 4, 4, 1, 4, 1, 2};
    u32 at = 0;
    for (u32 c = 0; c < t.cols; ++c) {
        const u8* col = &t.t[t.col_off + c * 3];
        if (col[0] >= std::size(Sizes))
            return std::nullopt;
        const u32 name = dsmod_sdk::Le16(col + 1);
        if (name + 4 <= t.str_size && dsmod_sdk::Le32(&t.t[t.str_off + name]) == hash)
            return Col{at, col[0]};
        at += Sizes[col[0]];
    }
    return std::nullopt;
}

/// The column's number in row `r` (from 0); 0 for a missing column or a string.
double Num(const BdatTable& t, u32 r, const std::optional<Col>& c) {
    if (!c || r >= t.rows)
        return 0;
    const u8* p = t.Row(r) + c->at;
    switch (c->type) {
    case 1:
    case 10:
    case 12:
        return p[0];
    case 4:
        return s8(p[0]);
    case 2:
    case 13:
        return dsmod_sdk::Le16(p);
    case 5:
        return s16(dsmod_sdk::Le16(p));
    case 3:
    case 9:
    case 11:
        return dsmod_sdk::Le32(p);
    case 6:
        return s32(dsmod_sdk::Le32(p));
    case 8: {
        float f;
        std::memcpy(&f, p, sizeof f);
        return f;
    }
    default:
        return 0;
    }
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
    case ItemCategory::Gems:
        return layout::Gems;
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
        const auto icon = items->Column(ItemIconColumn, 1);
        const auto value = items->Column(src.type == 5 ? AccessoryPriceColumn : CollectibleValueColumn, 3);
        const auto cells = sys ? FindBdatTable(*sys, ItemIconTable) : std::nullopt;
        const auto cell_at = cells ? cells->Column(ItemIconCellColumn, 1) : std::nullopt;
        for (u32 r = 0; r < items->rows; ++r) {
            const u32 key = src.type << 16 | (items->base + r);
            const std::string_view s = names->Text(items->U16(r, *msg), *at);
            if (!s.empty())
                items_.emplace(key, std::string(s));
            if (rarity && items->U8(r, *rarity))
                rarity_.emplace(key, items->U8(r, *rarity));
            if (value && U32(*items, r, *value))
                values_.emplace(key, U32(*items, r, *value));
            if (!icon)
                continue;
            const u32 n = items->U8(r, *icon);
            if (src.type == 5)
                icons_.emplace(key, u8(AccessoryIconBase + n));
            else if (cell_at && n >= cells->base && n - cells->base < cells->rows)
                icons_.emplace(key, cells->U8(n - cells->base, *cell_at));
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
    // The conditions the floors' map variants show under. An entry is a scenario range (the
    // story flag inside one range and outside another), quest flags or one flag.
    if (const auto list = table(fld, Murmur3("FLD_ConditionList"))) {
        const auto scenario = table(fld, Murmur3("FLD_ConditionScenario"));
        const auto quest = table(fld, Murmur3("FLD_ConditionQuest"));
        const auto flag = table(fld, Murmur3("FLD_ConditionFlag"));
        const auto id = AnyColumn(*list, Murmur3("ID")), type = AnyColumn(*list, Murmur3("ConditionType")),
                   which = AnyColumn(*list, Murmur3("Condition")),
                   next = AnyColumn(*list, Murmur3("NextPremise"));
        const auto col = [](const std::optional<BdatTable>& t, const std::string& name) {
            return t ? AnyColumn(*t, Murmur3(name)) : std::nullopt;
        };
        // The row of `t` with this id, when it has one.
        const auto row_of = [](const std::optional<BdatTable>& t, u32 row) -> std::optional<u32> {
            if (!t || row < t->base || row - t->base >= t->rows)
                return std::nullopt;
            return row - t->base;
        };
        const auto entry = [&](u32 r) -> std::optional<ConditionRow> {
            ConditionRow out;
            out.next = u8(Num(*list, r, next));
            const u32 kind = u32(Num(*list, r, type));
            const auto at = row_of(kind == 2 ? scenario : kind == 3 ? quest : flag,
                                   u32(Num(*list, r, which)));
            if (!at || out.next > 2)
                return std::nullopt;
            if (kind == 2) {
                const auto n = [&](const char* name) { return u32(Num(*scenario, *at, col(scenario, name))); };
                out.terms.push_back({16, layout::ScenarioFlag, n("ScenarioMin"), n("ScenarioMax"), false});
                if (n("NotScenarioMin") || n("NotScenarioMax"))
                    out.terms.push_back({16, layout::ScenarioFlag, n("NotScenarioMin"),
                                         n("NotScenarioMax"), true});
            } else if (kind == 3) {
                for (const char* prefix : {"", "Not"})
                    for (const char* i : {"1", "2"}) {
                        const auto n = [&](const char* name) {
                            return u32(Num(*quest, *at, col(quest, std::string(prefix) + name + i)));
                        };
                        if (!n("QuestFlag"))
                            continue;
                        if (n("IsQuestList")) // a quest id rather than a flag
                            return std::nullopt;
                        out.terms.push_back({2, n("QuestFlag"), n("QuestFlagMin"), n("QuestFlagMax"),
                                             prefix[0] != 0});
                    }
            } else if (kind == 5) {
                const auto n = [&](const char* name) { return u32(Num(*flag, *at, col(flag, name))); };
                const u32 bits = n("FlagType");
                if (bits != 1 && bits != 2 && bits != 16)
                    return std::nullopt;
                out.terms.push_back({u8(bits), n("FlagID"), n("FlagMin"), n("FlagMax"), false});
            }
            if (out.terms.empty())
                return std::nullopt;
            return out;
        };
        constexpr size_t MaxJoined = 8;
        std::unordered_map<u32, u32> rows; // id hash -> row
        for (u32 r = 0; id && r < list->rows; ++r)
            rows.emplace(u32(Num(*list, r, id)), r);
        for (const Floor& f : assets.Floors(host))
            for (const FloorVariant& v : f.variants) {
                const auto first = rows.find(v.condition);
                if (first == rows.end())
                    continue;
                Condition c;
                for (u32 r = first->second; r < list->rows && c.size() < MaxJoined; ++r) {
                    auto e = entry(r);
                    if (!e) {
                        c.clear();
                        break;
                    }
                    c.push_back(std::move(*e));
                    if (!c.back().next)
                        break;
                }
                if (!c.empty() && c.back().next)
                    c.clear();
                map_conditions_.emplace(v.condition, std::move(c));
            }
    }
    const auto map = assets.ReadFile(host, "/bdat/map.bdat");
    const auto prg = assets.ReadFile(host, "/bdat/prg.bdat");
    const auto mnu = assets.ReadFile(host, "/bdat/mnu.bdat");
    if (const auto g = table(prg, GimmickTable)) {
        const auto names = table(stext, LocationTextTable);
        const auto loc = g->Column(GimmickLocation, HashType), x = g->Column(GimmickX, FloatType),
                   y = g->Column(GimmickY, FloatType), z = g->Column(GimmickZ, FloatType);
        const auto sequential = g->Column(GimmickSequential, 2);
        std::unordered_map<u32, u32> row_of; // gimmick id hash -> first gimmick row
        if (loc && x && y && z)
            for (u32 r = 0; r < g->rows; ++r)
                row_of.emplace(U32(*g, r, *loc), r);
        const auto points = table(sys, MapPointTable);
        const auto point_gimmick = points ? points->Column(MapPointGimmick, HashType) : std::nullopt;
        const auto point_map = points ? points->Column(MapPointMap, 2) : std::nullopt;
        for (const char* region : Regions) {
            const auto t = table(map, Murmur3(std::string(region) + "_GMK_Location"));
            const auto id = t ? t->Column(LocationId, HashType) : std::nullopt;
            const auto name = t ? t->Column(LocationName, 2) : std::nullopt;
            const auto category = t ? t->Column(LocationCategory, 2) : std::nullopt;
            const auto point = t ? t->Column(LocationPoint, 2) : std::nullopt;
            const auto condition = t ? t->Column(LocationCondition, 2) : std::nullopt;
            if (!id || !name || !category)
                continue;
            for (u32 r = 0; r < t->rows; ++r) {
                auto at = row_of.find(U32(*t, r, *id));
                std::string s = OneLine(names, t->U16(r, *name));
                if (s.empty())
                    continue;
                u32 jump = 0, jump_map = 0;
                if (const u32 p = point ? t->U16(r, *point) : 0;
                    point_gimmick && p >= points->base && p - points->base < points->rows)
                    if (const auto icon = row_of.find(U32(*points, p - points->base, *point_gimmick));
                        icon != row_of.end()) {
                        at = icon;
                        jump = icon->first;
                        jump_map = point_map ? points->U16(p - points->base, *point_map) : 0;
                    }
                // A rest spot has no gimmick of its own, only its map point's.
                if (at == row_of.end())
                    continue;
                landmarks_.push_back({region, std::move(s), u8(t->U16(r, *category)),
                                      F32(*g, at->second, *x), F32(*g, at->second, *y),
                                      F32(*g, at->second, *z)});
                Landmark& l = landmarks_.back();
                l.id = u16(t->base + r);
                l.condition = condition ? t->U16(r, *condition) : 0;
                if (jump && jump_map) {
                    l.jump = jump;
                    l.jump_map = u16(jump_map);
                }
            }
        }
        // Map gimmicks: the same gimmick positions, from each region's gimmick tables. A row's
        // first column is its id; every location of that type whose group is the id is one of
        // its icons (a ladder's rungs, a channel's vents).
        const auto fld_kinds = table(fld, ObjectTypeTable);
        const auto kinds = table(mnu, GimmickKindTable);
        const auto kind_icon = kinds ? AnyColumn(*kinds, GimmickKindIcon) : std::nullopt;
        const auto type = g->Column(GimmickType, HashType);
        const auto group = AnyColumn(*g, GimmickGroup);
        std::unordered_multimap<u64, u32> at_group; // type hash << 32 | group id -> gimmick row
        if (type && group && x && y && z)
            for (u32 r = 0; r < g->rows; ++r)
                at_group.emplace(u64(U32(*g, r, *type)) << 32 | u32(Num(*g, r, group)), r);
        const auto object_kind = fld_kinds ? AnyColumn(*fld_kinds, ObjectTypeKind) : std::nullopt;
        for (const char* region : Regions)
            for (const GimmickSource& src : GimmickSources) {
                const auto t = table(map, Murmur3(std::string(region) + "_GMK_" + src.table));
                const auto id = t ? AnyColumn(*t, LocationId) : std::nullopt;
                const auto kind_at = t && src.kind_column ? AnyColumn(*t, src.kind_column) : std::nullopt;
                if (!id || (src.kind_column && !kind_at))
                    continue;
                const u64 type_hash = u64(Murmur3(src.table)) << 32;
                for (u32 r = 0; r < t->rows; ++r) {
                    u32 kind = src.kind;
                    if (kind_at) {
                        kind = u32(Num(*t, r, kind_at));
                        if (src.kind_column == ObjectType)
                            kind = fld_kinds && kind >= fld_kinds->base
                                       ? u32(Num(*fld_kinds, kind - fld_kinds->base, object_kind))
                                       : 0;
                    }
                    if (!kinds || kind < kinds->base || kind - kinds->base >= kinds->rows)
                        continue;
                    const u8 icon = u8(Num(*kinds, kind - kinds->base, kind_icon));
                    const auto [first, last] = at_group.equal_range(type_hash | u32(Num(*t, r, id)));
                    for (auto it = first; it != last; ++it)
                        gimmicks_.push_back(
                            {region, F32(*g, it->second, *x), F32(*g, it->second, *y),
                             F32(*g, it->second, *z),
                             sequential ? u16(g->U16(it->second, *sequential)) : u16(0), u8(kind),
                             icon});
                }
            }
    }
    std::unordered_map<std::string, std::string> region_name;
    const auto menu = assets.ReadFile(host, "/bdat/gb/game/menu.bdat");
    if (const auto floors = table(mnu, FloorListTable)) {
        const auto titles = table(menu, FloorTitleTable);
        const auto id = floors->Column(FloorListId, 7);
        const auto title = floors->Column(FloorListTitle, 2);
        const auto name = titles ? titles->Column(FloorTitleName, 7) : std::nullopt;
        if (id && title && name)
            for (u32 r = 0; r < floors->rows; ++r) {
                const u32 t = floors->U16(r, *title);
                if (t < titles->base || t - titles->base >= titles->rows)
                    continue;
                std::string label(titles->String(
                    dsmod_sdk::Le32(titles->Row(t - titles->base) + *name)));
                if (label.ends_with(", Full"))
                    label.resize(label.size() - 6);
                if (label.ends_with(" Region"))
                    label.resize(label.size() - 7);
                region_name.emplace(std::string(floors->String(dsmod_sdk::Le32(floors->Row(r) + *id))),
                                    std::move(label));
            }
    }
    std::unordered_map<u32, std::vector<std::string>> grown;
    for (const char* region : Regions) {
        const auto t = table(map, Murmur3(std::string(region) + "_GMK_Collection"));
        if (!t)
            continue;
        const auto named = region_name.find(std::string(region) + "_01");
        const std::string label = named == region_name.end() || named->second.empty()
                                      ? region
                                      : named->second;
        std::vector<u32> slots;
        for (const u32 hash : CollectionItems)
            if (const auto at = t->Column(hash, 2))
                slots.push_back(*at);
        for (u32 r = 0; r < t->rows; ++r)
            for (const u32 at : slots)
                if (const u32 item = t->U16(r, at)) {
                    auto& where = grown[item];
                    if (std::find(where.begin(), where.end(), label) == where.end())
                        where.push_back(label);
                }
    }
    for (auto& [item, where] : grown) {
        std::string s = where[0];
        if (where.size() > 1)
            s += ", " + where[1];
        if (where.size() > 2)
            s += " +";
        collect_where_.emplace(item, std::move(s));
    }
    const auto battle = assets.ReadFile(host, "/bdat/gb/game/battle.bdat");
    const auto btl = assets.ReadFile(host, "/bdat/btl.bdat");
    // Class, art and skill ids are rows of btl.bdat tables, whose name column is a message id in
    // battle.bdat's text table of that kind.
    const auto fill_named = [&](u32 rows_hash, u32 text_hash, std::vector<std::string>& out) {
        const auto rows = table(btl, rows_hash);
        const auto names = table(battle, text_hash);
        const auto msg = rows ? U16Column(*rows, ItemNameColumn) : std::nullopt;
        const auto at = names ? names->Column(TextColumn, 7) : std::nullopt;
        if (!msg || !at)
            return;
        out.assign(rows->base + rows->rows, {});
        for (u32 r = 0; r < rows->rows; ++r)
            out[rows->base + r] = std::string(names->Text(rows->U16(r, *msg), *at));
    };
    fill_named(Murmur3("BTL_Talent"), 0xEA640EBA, classes_);
    fill_named(0xE93EBDDC, 0xAC73A945, arts_);   // BTL_Arts_PC, msg_btl_arts_name
    fill_named(0xE1BC18F7, 0xDC74E779, skills_); // BTL_Skill_PC, msg_btl_skill_name
    const auto fill_u8 = [&](u32 rows_hash, u32 column, std::vector<u8>& out) {
        const auto rows = table(btl, rows_hash);
        const auto at = rows ? rows->Column(column, 1) : std::nullopt;
        if (!at)
            return;
        out.assign(rows->base + rows->rows, 0);
        for (u32 r = 0; r < rows->rows; ++r)
            out[rows->base + r] = rows->U8(r, *at);
    };
    fill_u8(0xE1BC18F7, ItemIconColumn, skill_icons_);
    fill_u8(0xE93EBDDC, ArtKindColumn, art_kinds_);
    fill_u8(0xE93EBDDC, ArtNationColumn, art_nations_);

    // An effect row's caption with its numbers filled in: "[ML:EnhanceParam paramtype=1 ]" is
    // the row's Param1, 2 its Param2 and 3 the Param of the row's effect kind (a cap or a
    // threshold shared by every strength of the effect). Other markup is dropped.
    const auto enhance = table(btl, Murmur3("BTL_Enhance"));
    const auto captions = table(battle, Murmur3("msg_btl_enhance_cap"));
    const auto enh_caption = enhance ? AnyColumn(*enhance, Murmur3("Caption")) : std::nullopt;
    const std::optional<Col> enh_params[]{enhance ? AnyColumn(*enhance, Murmur3("Param1")) : std::nullopt,
                                          enhance ? AnyColumn(*enhance, Murmur3("Param2")) : std::nullopt};
    const auto kinds = table(btl, Murmur3("BTL_EnhanceEff"));
    const auto enh_kind = enhance ? AnyColumn(*enhance, Murmur3("EnhanceEffect")) : std::nullopt;
    const auto kind_param = kinds ? AnyColumn(*kinds, Murmur3("Param")) : std::nullopt;
    const auto effect = [&](u32 id) {
        std::string out;
        if (!enhance || !captions || id < enhance->base || id - enhance->base >= enhance->rows)
            return out;
        const u32 r = id - enhance->base;
        const std::string raw = OneLine(captions, u32(Num(*enhance, r, enh_caption)));
        for (size_t i = 0; i < raw.size();) {
            if (raw[i] != '[') {
                out += raw[i++];
                continue;
            }
            const size_t end = raw.find(']', i);
            if (end == std::string::npos)
                break;
            const std::string_view tag(raw.data() + i, end - i);
            if (const size_t at = tag.find("paramtype="); tag.find("EnhanceParam") != tag.npos &&
                                                          at != tag.npos && at + 10 < tag.size()) {
                const u32 which = u32(tag[at + 10] - '1');
                double v = 0;
                if (which < 2) {
                    v = Num(*enhance, r, enh_params[which]);
                } else if (const u32 k = u32(Num(*enhance, r, enh_kind));
                           which == 2 && kinds && k >= kinds->base) {
                    v = Num(*kinds, k - kinds->base, kind_param);
                }
                char num[32];
                std::snprintf(num, sizeof num, "%.10g", v);
                out += num;
            }
            i = end + 1;
        }
        return out;
    };
    if (const auto t = table(sys, 0xB1B9843D)) { // ITM_Gem
        const auto names = table(stext, 0xD0A5476B);
        const auto name = AnyColumn(*t, ItemNameColumn), kind = AnyColumn(*t, Murmur3("Category")),
                   level = AnyColumn(*t, Murmur3("GemLv")), icon = AnyColumn(*t, ItemIconColumn),
                   enh = AnyColumn(*t, Murmur3("Enhance"));
        const auto icons = table(sys, Murmur3("RSC_GemIcon"));
        const auto colour = icons ? AnyColumn(*icons, Murmur3("MenuIcon")) : std::nullopt;
        gem_names_.assign(layout::GemKinds * layout::GemLevels, {});
        gem_texts_.assign(layout::GemKinds * layout::GemLevels, {});
        for (u32 r = 0; r < t->rows; ++r) {
            const u32 k = u32(Num(*t, r, kind)), lv = u32(Num(*t, r, level));
            if (k < 1 || k > layout::GemKinds || lv < 1 || lv > layout::GemLevels)
                continue;
            const size_t at = (k - 1) * layout::GemLevels + lv - 1;
            gem_names_[at] = OneLine(names, u32(Num(*t, r, name)));
            gem_texts_[at] = effect(u32(Num(*t, r, enh)));
            // The menu's sheet: blue, red, green, orange; the table numbers them 0, 1, 2, 3.
            const u32 row = u32(Num(*t, r, icon));
            if (icons && row >= icons->base && row - icons->base < icons->rows)
                gem_colours_[k - 1] = u8(std::min(3.0, Num(*icons, row - icons->base, colour)));
        }
    }
    if (const auto t = table(btl, 0xE1BC18F7)) { // BTL_Skill_PC
        std::optional<Col> levels[5];
        for (u32 i = 0; i < 5; ++i)
            levels[i] = AnyColumn(*t, Murmur3("Enhance" + std::to_string(i + 1)));
        skill_texts_.assign(t->base + t->rows, {});
        for (u32 r = 0; r < t->rows; ++r)
            for (u32 i = 0; i < 5; ++i)
                if (const u32 id = u32(Num(*t, r, levels[i])))
                    skill_texts_[t->base + r][i] = effect(id);
    }
    if (const auto t = table(btl, 0xE93EBDDC)) { // BTL_Arts_PC
        const auto texts = table(battle, Murmur3("msg_btl_arts_caption"));
        const auto caption = AnyColumn(*t, Murmur3("Caption"));
        art_texts_.assign(t->base + t->rows, {});
        for (u32 r = 0; r < t->rows; ++r)
            if (const u32 id = u32(Num(*t, r, caption)))
                art_texts_[t->base + r] = OneLine(texts, id);
    }
    if (const auto t = table(sys, 0x9590836C)) { // ITM_Accessory
        const auto enh = AnyColumn(*t, Murmur3("Enhance"));
        for (u32 r = 0; r < t->rows; ++r)
            if (std::string s = effect(u32(Num(*t, r, enh))); !s.empty())
                accessory_texts_.emplace(t->base + r, std::move(s));
    }
    if (const auto t = table(btl, Murmur3("BTL_Grow"))) {
        // Row = level: the experience reaching it took, and the slot counts it brings: 2 or 3
        // on the level that opens a second or third slot.
        const auto exp = AnyColumn(*t, Murmur3("LevelExp")), acc = AnyColumn(*t, 0x76ED277F),
                   other = AnyColumn(*t, 0x357451BB);
        level_exp_.assign(t->base + t->rows, 0);
        for (u32 r = 0; r < t->rows; ++r) {
            const u32 level = t->base + r;
            level_exp_[level] = u32(Num(*t, r, exp));
            if (const u32 n = u32(Num(*t, r, acc)); n == 2 || n == 3)
                accessory_slot_levels_[n - 2] = level;
            if (const u32 n = u32(Num(*t, r, other)); n == 2 || n == 3)
                slot_levels_[n - 2] = level;
        }
    }
    for (size_t i = 0; i < std::size(TreeTables); ++i)
        if (const auto t = table(btl, TreeTables[i])) {
            const auto kind = AnyColumn(*t, Murmur3("Type")), param = AnyColumn(*t, Murmur3("Param")),
                       cost = AnyColumn(*t, Murmur3("NeedSp"));
            std::optional<Col> links[5];
            for (u32 l = 0; l < 5; ++l)
                links[l] = AnyColumn(*t, Murmur3("Link" + std::to_string(l + 1)));
            trees_[i].resize(t->rows);
            for (u32 r = 0; r < t->rows; ++r) {
                TreeNode& n = trees_[i][r];
                n = {u8(Num(*t, r, kind)), u16(Num(*t, r, param)), u16(Num(*t, r, cost)), {}};
                for (u32 l = 0; l < 5; ++l)
                    n.links[l] = u8(Num(*t, r, links[l]));
            }
        }
    // A class's growth: BTL_Talent's GrowSetting is a row of the growth table, 40 steps of
    // {the rank, the kind, a parameter}. An art step's parameter is a row of the table that
    // gives each of the six party members their own art for it.
    if (const auto t = table(btl, Murmur3("BTL_Talent"))) {
        const auto grow = table(btl, 0xD9D339FE), by_member = table(btl, 0xE29EF7E9);
        const auto arts = table(btl, 0xE93EBDDC);
        const auto category = arts ? AnyColumn(*arts, Murmur3("ArtsCategory")) : std::nullopt;
        const auto nation = AnyColumn(*t, Murmur3("Region")), setting = AnyColumn(*t, Murmur3("GrowSetting"));
        constexpr u32 Steps = 40;
        std::array<std::optional<Col>, Steps> rank, kind, param;
        const auto numbered = [](const char* name, u32 i) {
            char s[16];
            std::snprintf(s, sizeof s, "%s%02u", name, i + 1);
            return std::string(s);
        };
        for (u32 i = 0; grow && i < Steps; ++i) {
            rank[i] = AnyColumn(*grow, Murmur3(numbered("Num", i)));
            kind[i] = AnyColumn(*grow, Murmur3(numbered("Type", i)));
            param[i] = AnyColumn(*grow, Murmur3(numbered("Param", i)));
        }
        for (u32 who = 0; grow && who < growth_.size(); ++who) {
            const auto art_of = by_member ? AnyColumn(*by_member, Murmur3(numbered("PC", who)))
                                          : std::nullopt;
            growth_[who].assign(t->base + t->rows, {});
            for (u32 r = 0; r < t->rows; ++r) {
                ClassGrowth& g = growth_[who][t->base + r];
                g.nation = u8(Num(*t, r, nation));
                const u32 row = u32(Num(*t, r, setting));
                if (row < grow->base || row - grow->base >= grow->rows)
                    continue;
                for (u32 i = 0; i < Steps; ++i) {
                    GrowthStep step{u8(Num(*grow, row - grow->base, rank[i])),
                                    Grow(u8(Num(*grow, row - grow->base, kind[i]))),
                                    u16(Num(*grow, row - grow->base, param[i]))};
                    if (!step.rank)
                        continue;
                    if (step.kind == Grow::Art || step.kind == Grow::MasterArt) {
                        // The member's art for the step; only a plain art (category 1) goes
                        // in a class or master art slot.
                        const u32 at = step.id;
                        step.id = by_member && at >= by_member->base && at - by_member->base < by_member->rows
                                      ? u16(Num(*by_member, at - by_member->base, art_of))
                                      : 0;
                        if (!arts || step.id < arts->base || step.id - arts->base >= arts->rows ||
                            u32(Num(*arts, step.id - arts->base, category)) != 1)
                            step.id = 0;
                    } else if (step.kind == Grow::ArtLevel || step.kind == Grow::SkillLevel) {
                        step.id = 0;
                    }
                    g.steps.push_back(step);
                }
            }
        }
    }
    // Meals: a recipe's name and the timed effects it gives (up to three, each with a number).
    const auto ftext = assets.ReadFile(host, "/bdat/gb/game/field.bdat");
    const auto perks = table(fld, Murmur3("FLD_PerkTemporary"));
    const auto perk_names = table(ftext, Murmur3("msg_fld_perk_name"));
    const auto meals = [&](u32 kind, u32 recipes, u32 names_hash) {
        const auto t = table(fld, recipes);
        const auto names = table(ftext, names_hash);
        if (!t)
            return;
        const auto name = AnyColumn(*t, ItemNameColumn), buff = AnyColumn(*t, Murmur3("CraftBuff"));
        for (u32 r = 0; r < t->rows; ++r) {
            Meal meal{OneLine(names, u32(Num(*t, r, name))), {}};
            const u32 perk = u32(Num(*t, r, buff));
            if (perks && perk >= perks->base && perk - perks->base < perks->rows)
                for (u32 i = 1; i <= 3; ++i) {
                    const u32 pr = perk - perks->base;
                    const u32 msg = u32(Num(*perks, pr, AnyColumn(*perks, Murmur3("Name" + std::to_string(i)))));
                    const u32 v = u32(Num(*perks, pr, AnyColumn(*perks, Murmur3("Value" + std::to_string(i)))));
                    if (std::string s = OneLine(perk_names, msg); msg && !s.empty())
                        meal.effects.push_back(s + (v ? " " + std::to_string(v) + "%" : ""));
                }
            if (!meal.name.empty())
                meals_.emplace(kind << 16 | (t->base + r), std::move(meal));
        }
    };
    meals(1, Murmur3("FLD_CookRecipe"), 0x8B7D949B);
    meals(2, Murmur3("FLD_MealRecipe"), 0x0103F5B8);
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

std::string_view GameText::CollectWhere(u32 id) const {
    if (!ready())
        return {};
    const auto it = collect_where_.find(id);
    return it == collect_where_.end() ? std::string_view{} : std::string_view(it->second);
}

std::string_view Named(const std::vector<std::string>& names, u32 id) {
    return id < names.size() ? std::string_view(names[id]) : std::string_view{};
}

std::string_view GameText::ClassName(u32 id) const {
    return ready() ? Named(classes_, id) : std::string_view{};
}

std::string_view GameText::ArtName(u32 id) const {
    return ready() ? Named(arts_, id) : std::string_view{};
}

std::string_view GameText::SkillName(u32 id) const {
    return ready() ? Named(skills_, id) : std::string_view{};
}

const std::vector<Landmark>& GameText::Landmarks() const {
    static const std::vector<Landmark> none;
    return ready() ? landmarks_ : none;
}

const std::vector<Gimmick>& GameText::Gimmicks() const {
    static const std::vector<Gimmick> none;
    return ready() ? gimmicks_ : none;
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

u32 GameText::ItemIcon(u32 type, u32 id) const {
    if (!ready())
        return KeyItemIconCell;
    const auto it = icons_.find(type << 16 | id);
    return it != icons_.end() ? it->second : type == 1 ? CylinderIconCell : KeyItemIconCell;
}

u32 GameText::ItemValue(u32 type, u32 id) const {
    if (!ready())
        return 0;
    const auto it = values_.find(type << 16 | id);
    return it == values_.end() ? 0 : it->second;
}

std::string_view GameText::GemName(u32 kind, u32 level) const {
    const size_t at = size_t(kind) * layout::GemLevels + level - 1;
    return ready() && level >= 1 && level <= layout::GemLevels && at < gem_names_.size()
               ? std::string_view(gem_names_[at])
               : std::string_view{};
}

std::string_view GameText::GemText(u32 kind, u32 level) const {
    const size_t at = size_t(kind) * layout::GemLevels + level - 1;
    return ready() && level >= 1 && level <= layout::GemLevels && at < gem_texts_.size()
               ? std::string_view(gem_texts_[at])
               : std::string_view{};
}

u32 GameText::GemColour(u32 kind) const {
    return ready() && kind < gem_colours_.size() ? gem_colours_[kind] : 0;
}

std::string_view GameText::SkillText(u32 id, u32 level) const {
    if (!ready() || id >= skill_texts_.size())
        return {};
    // A level without a row of its own reads as the highest one below it.
    for (u32 i = std::min<u32>(std::max<u32>(level, 1), 5); i >= 1; --i)
        if (!skill_texts_[id][i - 1].empty())
            return skill_texts_[id][i - 1];
    return {};
}

std::string_view GameText::ArtText(u32 id) const {
    return ready() ? Named(art_texts_, id) : std::string_view{};
}

std::string_view GameText::AccessoryText(u32 id) const {
    if (!ready())
        return {};
    const auto it = accessory_texts_.find(id);
    return it == accessory_texts_.end() ? std::string_view{} : std::string_view(it->second);
}

u32 GameText::LevelStart(u32 level) const {
    u32 sum = 0;
    for (u32 i = 1; ready() && i <= level && i < level_exp_.size(); ++i)
        sum += level_exp_[i];
    return sum;
}

u32 GameText::LevelNeeds(u32 level) const {
    return ready() && level + 1 < level_exp_.size() ? level_exp_[level + 1] : 0;
}

u32 GameText::SlotLevel(bool accessory, u32 which) const {
    return ready() && which < 2 ? (accessory ? accessory_slot_levels_ : slot_levels_)[which] : 0;
}

u32 GameText::TreeNodes(u32 form) const {
    return u32(Tree(form).size());
}

std::span<const TreeNode> GameText::Tree(u32 form) const {
    return ready() && form >= 1 && form <= trees_.size() ? std::span<const TreeNode>(trees_[form - 1])
                                                         : std::span<const TreeNode>{};
}

const ClassGrowth* GameText::Growth(u32 klass, u32 character) const {
    if (!ready() || character < 1 || character > growth_.size() || klass < 1 ||
        klass >= growth_[character - 1].size())
        return nullptr;
    const ClassGrowth& g = growth_[character - 1][klass];
    return g.steps.empty() ? nullptr : &g;
}

const GameText::Meal* GameText::MealOf(u32 kind, u32 id) const {
    if (!ready())
        return nullptr;
    const auto it = meals_.find(kind << 16 | id);
    return it == meals_.end() ? nullptr : &it->second;
}

u32 GameText::ClassNation(u32 klass) const {
    return ready() && klass >= 1 && klass < growth_[0].size() ? growth_[0][klass].nation : 0;
}

u32 GameText::SkillIcon(u32 id) const {
    return ready() && id < skill_icons_.size() ? skill_icons_[id] : 0;
}

u32 GameText::ArtIcon(u32 id) const {
    // The menu's art icon sheet by the art's type: an attack's sword, a defence's shield, a
    // heal's heart, a field's arrow, and the three circles of a buff, debuff, taunt or stance.
    switch (ready() && id < art_kinds_.size() ? art_kinds_[id] : 0) {
    case 3:
        return 2;
    case 8:
        return 1;
    case 9:
        return 14;
    case 4:
    case 5:
    case 6:
    case 7:
    case 17:
        return 3;
    default:
        return 0;
    }
}

bool GameText::ArtIsAgnian(u32 id) const {
    return ready() && id < art_nations_.size() && art_nations_[id] == 2;
}

const Condition* GameText::MapCondition(u32 id) const {
    if (!ready())
        return nullptr;
    const auto it = map_conditions_.find(id);
    return it == map_conditions_.end() ? nullptr : &it->second;
}

std::optional<bool> Progress::Holds(const EdenDsmodHostApi& host, const Condition& condition) const {
    if (!block_ || condition.empty())
        return std::nullopt;
    // Flags narrower than a byte sit in 32-bit words, from bit 0.
    const auto value = [&](const FlagTerm& t) -> std::optional<u32> {
        const u32 count = t.bits == 1   ? layout::Flags1Count
                          : t.bits == 2 ? layout::Flags2Count
                                        : layout::Flags16Count;
        if (t.index >= count)
            return std::nullopt;
        if (t.bits == 16) {
            u16 v = 0;
            if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
                    host, block_ + layout::GameFlags16 + u64(t.index) * 2, &v, 2))
                return std::nullopt;
            return v;
        }
        const u32 per_word = 32 / t.bits;
        u32 word = 0;
        if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
                host,
                block_ + (t.bits == 1 ? layout::GameFlags1 : layout::GameFlags2) +
                    u64(t.index / per_word) * 4,
                &word, 4))
            return std::nullopt;
        return (word >> (t.index % per_word * t.bits)) & ((1u << t.bits) - 1);
    };
    std::optional<bool> all;
    u8 join = 0;
    for (const ConditionRow& row : condition) {
        bool holds = true;
        for (const FlagTerm& t : row.terms) {
            const auto v = value(t);
            if (!v)
                return std::nullopt;
            holds = holds && (*v >= t.min && *v <= t.max) != t.negate;
        }
        all = !all ? holds : join == 1 ? *all && holds : *all || holds;
        join = row.next;
    }
    return all;
}

u32 Progress::State(u32 flag) const {
    const size_t byte = flag / 4;
    return byte < flags_.size() ? (flags_[byte] >> (2 * (flag % 4))) & 3 : 0;
}

u32 Progress::GemLevel(u32 kind) const {
    if (kind >= gem_levels_.size() || gem_levels_[kind] < layout::GemItemBase)
        return 0;
    const u32 at = gem_levels_[kind] - layout::GemItemBase;
    return at / layout::GemLevels == kind ? at % layout::GemLevels + 1 : 0;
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
                    items.push_back({id, amount, dsmod_sdk::Le32(slot + 8), u16(s)});
            }
        const auto same = [](const ItemStack& x, const ItemStack& y) {
            return x.id == y.id && x.amount == y.amount && x.serial == y.serial &&
                   x.index == y.index;
        };
        if (!std::equal(items.begin(), items.end(), items_[c].begin(), items_[c].end(), same)) {
            items_[c] = std::move(items);
            changed = true;
        }
    }
    std::array<u16, 20> gems{};
    static_assert(sizeof gems == layout::GemKinds * 2);
    if (dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
            host, block_ + layout::GameGemLevels, gems.data(), sizeof gems) &&
        gems != gem_levels_) {
        gem_levels_ = gems;
        changed = true;
    }
    // The meal's clock runs all the time, so it does not count as a change.
    struct {
        u16 kind, id;
    } meal{};
    float times[2]{};
    static_assert(layout::GameMealTime == layout::GameMeal + 6);
    if (dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, block_ + layout::GameMeal,
                                                                 &meal, sizeof meal) &&
        dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
            host, block_ + layout::GameMealTime, times, sizeof times) &&
        meal.kind >= 1 && meal.kind <= 2 && times[0] > 0 && times[0] <= times[1] && times[1] < 100000)
        meal_ = {meal.kind, meal.id, times[0], times[1]};
    else
        meal_ = {};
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
    gem_levels_ = {};
    meal_ = {};
    if (was_valid)
        ++generation_;
}

} // namespace xc3
