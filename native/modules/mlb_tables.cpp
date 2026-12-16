// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_tables.h"

#include <algorithm>
#include <type_traits>
#include <cstring>
#include <optional>

namespace MlbTables {
namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;

class Reader {
public:
    explicit Reader(std::span<const u8> d, std::size_t at = 0) : d{d}, at{at} {}
    bool Ok() const { return ok; }
    void Fail() { ok = false; }
    std::size_t At() const { return at; }
    template <class T>
    T Get() {
        T v{};
        if (at + sizeof(T) > d.size()) {
            ok = false;
            return v;
        }
        std::memcpy(&v, d.data() + at, sizeof(T));
        at += sizeof(T);
        return v;
    }
    std::string Bytes(std::size_t n) {
        if (at + n > d.size()) {
            ok = false;
            return {};
        }
        std::string s(reinterpret_cast<const char*>(d.data() + at), n);
        at += n;
        return s;
    }

private:
    std::span<const u8> d;
    std::size_t at;
    bool ok{true};
};

// A single-export zen package (a data table): its name map and where its export data starts.
struct Package {
    std::vector<std::string> names;
    std::size_t data{};
};

std::optional<Package> Open(std::span<const u8> pkg) {
    // FPackageSummary: names at +0x18 (offset, size), graph data at +0x34 (offset, size); the export follows the graph
    Reader h{pkg, 0x18};
    const auto names_at = h.Get<std::int32_t>(), names_size = h.Get<std::int32_t>();
    Reader g{pkg, 0x34};
    const auto graph = g.Get<std::int32_t>(), graph_size = g.Get<std::int32_t>();
    if (!h.Ok() || !g.Ok() || names_at < 0 || names_size < 0 || graph < 0 || graph_size < 0 ||
        static_cast<std::size_t>(names_at) + names_size > pkg.size())
        return std::nullopt;
    Package p;
    p.data = static_cast<std::size_t>(graph) + graph_size;
    std::size_t at = names_at;
    while (at + 2 <= static_cast<std::size_t>(names_at) + names_size) {
        const u32 head = pkg[at] << 8 | pkg[at + 1];
        const std::size_t len = (head & 0x7FFF) * (head & 0x8000 ? 2 : 1);
        at += 2;
        if (at + len > pkg.size())
            return std::nullopt;
        // wide names keep their low bytes (only used by Asian text the module never matches)
        std::string name;
        for (std::size_t i = 0; i < len; i += head & 0x8000 ? 2 : 1)
            name += static_cast<char>(pkg[at + i]);
        p.names.push_back(std::move(name));
        at += len;
    }
    return p.data < pkg.size() ? std::optional{std::move(p)} : std::nullopt;
}

std::string Name(const Package& p, Reader& r) {
    const auto index = r.Get<u32>(), number = r.Get<u32>();
    if (index >= p.names.size())
        return {};
    return number ? p.names[index] + "_" + std::to_string(number - 1) : p.names[index];
}

std::string String(Reader& r) {
    const auto len = r.Get<std::int32_t>();
    if (len <= 0)
        return len < 0 ? (r.Bytes(static_cast<std::size_t>(-len) * 2), std::string{}) : std::string{};
    std::string s = r.Bytes(static_cast<std::size_t>(len));
    if (!s.empty())
        s.pop_back();
    return s;
}

// An unversioned property header: which of the struct's properties follow (by index), and which of those are zero.
struct Present {
    std::vector<std::pair<int, bool>> props; // index, zero (default: nothing serialized)
};

Present Header(Reader& r) {
    Present out;
    std::vector<std::pair<int, bool>> zero_capable;
    int index = 0;
    for (bool last = false; !last && r.Ok();) {
        const auto frag = r.Get<std::uint16_t>();
        index += frag & 0x7F;
        const bool zeroes = frag & 0x80;
        last = frag & 0x100;
        for (int k = 0; k < frag >> 9; ++k)
            out.props.emplace_back(index++, zeroes);
    }
    const auto count = std::count_if(out.props.begin(), out.props.end(), [](const auto& p) { return p.second; });
    if (!count)
        return out;
    // the zero mask: one bit per value of the fragments that have zeroes (a byte, a u16, or u32 words)
    std::vector<u32> mask;
    if (count <= 16)
        mask.push_back(count <= 8 ? r.Get<u8>() : r.Get<std::uint16_t>());
    else
        for (auto n = (count + 31) / 32; n-- > 0;)
            mask.push_back(r.Get<u32>());
    std::size_t bit = 0;
    for (auto& [idx, zero] : out.props)
        if (zero)
            zero = mask[bit / 32] >> (bit % 32) & 1, ++bit;
    return out;
}

// A data table: the rows after the table's own header, row struct import, object guid flag and row count.
template <class Row>
void Rows(std::span<const u8> pkg, Row&& row) {
    const auto p = Open(pkg);
    if (!p)
        return;
    Reader r{pkg, p->data + 10};
    const auto count = r.Get<std::int32_t>();
    for (std::int32_t i = 0; i < count && r.Ok(); ++i) {
        const std::string name = Name(*p, r);
        row(*p, r, Header(r), name);
    }
}

// The serialized shapes of the drift tables' properties (unversioned: in the row struct's declaration order).
enum class Kind { I32, F32, U8, Name, Str, Vec, Soft, I32s, F32s, Names, Strs, Vecs, NameVecMap, NameNameMap, Text };

// One property's value: numbers in `f` (a vector's three floats each), texts in `s` (a map's keys and values in turn).
struct Value {
    std::int64_t i{};
    std::vector<float> f;
    std::vector<std::string> s;
};

Value Read(const Package& p, Reader& r, Kind kind) {
    Value v;
    const auto count = [&] {
        const auto n = r.Get<std::int32_t>();
        if (n < 0 || n > 100000)
            r.Fail();
        return r.Ok() ? n : 0;
    };
    const auto vec = [&] {
        for (int k = 0; k < 3; ++k)
            v.f.push_back(r.Get<float>());
    };
    switch (kind) {
    case Kind::I32: v.i = r.Get<std::int32_t>(); break;
    case Kind::U8: v.i = r.Get<u8>(); break;
    case Kind::F32: v.f.push_back(r.Get<float>()); break;
    case Kind::Name: v.s.push_back(Name(p, r)); break;
    case Kind::Str: v.s.push_back(String(r)); break;
    case Kind::Vec: vec(); break;
    case Kind::Soft: v.s.push_back(Name(p, r)), String(r); break;
    case Kind::Text: {
        // an FText: flags, history; its gametext key (a base text's source string, a string table entry's key)
        r.Get<std::uint32_t>();
        const auto history = r.Get<std::int8_t>();
        if (history == -1) {
            v.s.push_back(r.Get<std::uint32_t>() ? String(r) : std::string{});
        } else if (history == 0) {
            String(r), String(r);
            v.s.push_back(String(r));
        } else if (history == 11) {
            Name(p, r);
            v.s.push_back(String(r));
        } else {
            r.Fail();
        }
        break;
    }
    case Kind::I32s:
        for (auto n = count(); n-- > 0 && r.Ok();)
            v.f.push_back(static_cast<float>(r.Get<std::int32_t>()));
        break;
    case Kind::F32s:
        for (auto n = count(); n-- > 0 && r.Ok();)
            v.f.push_back(r.Get<float>());
        break;
    case Kind::Names:
        for (auto n = count(); n-- > 0 && r.Ok();)
            v.s.push_back(Name(p, r));
        break;
    case Kind::Strs:
        for (auto n = count(); n-- > 0 && r.Ok();)
            v.s.push_back(String(r));
        break;
    case Kind::Vecs:
        for (auto n = count(); n-- > 0 && r.Ok();)
            vec();
        break;
    case Kind::NameVecMap:
    case Kind::NameNameMap:
        count(); // keys to remove
        for (auto n = count(); n-- > 0 && r.Ok();) {
            v.s.push_back(Name(p, r));
            if (kind == Kind::NameVecMap)
                vec();
            else
                v.s.push_back(Name(p, r));
        }
        break;
    }
    return v;
}

template <std::size_t N, class Row>
void Table(std::span<const u8> pkg, const std::array<Kind, N>& kinds, Row&& row) {
    Rows(pkg, [&](const Package& p, Reader& r, const Present& h, const std::string& name) {
        std::array<Value, N> v;
        for (const auto& [index, zero] : h.props) {
            if (index < 0 || static_cast<std::size_t>(index) >= N)
                return r.Fail();
            if (!zero)
                v[static_cast<std::size_t>(index)] = Read(p, r, kinds[static_cast<std::size_t>(index)]);
        }
        if (r.Ok())
            row(name, v);
    });
}

std::string First(const Value& v) {
    return v.s.empty() ? std::string{} : v.s.front();
}
float Number(const Value& v) {
    return v.f.empty() ? 0.0f : v.f.front();
}
std::vector<std::array<float, 2>> Points(const Value& v) {
    std::vector<std::array<float, 2>> out;
    for (std::size_t k = 0; k + 2 < v.f.size(); k += 3)
        out.push_back({v.f[k], v.f[k + 1]});
    return out;
}

} // namespace

std::vector<Challenge> Challenges(std::span<const u8> package) {
    using enum Kind;
    // ChallengeData: Id, Title, Explain, ProgressLabel, IconTexID, Val1, Val2, Val3, OpenFlagLabel, Hidden, RewardItem,
    // RewardNum, UnlockCond
    std::vector<Challenge> out;
    Table(package, std::array{I32, Name, Name, Name, I32, I32, I32, I32, Name, U8, Names, I32s, Names}, [&](const std::string& name, auto& v) {
        Challenge c{name, static_cast<std::int32_t>(v[0].i), static_cast<std::int32_t>(v[4].i), static_cast<std::int32_t>(v[5].i),
                    First(v[1]), First(v[2]), First(v[3]), First(v[8])};
        for (std::size_t k = 0; k < v[10].s.size(); ++k)
            if (v[10].s[k] != "None" && k < v[11].f.size() && v[11].f[k] > 0)
                c.rewards.emplace_back(v[10].s[k], static_cast<std::int32_t>(v[11].f[k]));
        for (const auto& u : v[12].s)
            if (u != "None")
                c.unlock.push_back(u);
        if (c.open_flag == "None")
            c.open_flag.clear();
        out.push_back(std::move(c));
    });
    std::sort(out.begin(), out.end(), [](const Challenge& a, const Challenge& b) { return a.id < b.id; });
    return out;
}

std::unordered_map<std::string, Item> Items(std::span<const u8> package, bool consumable) {
    using enum Kind;
    // a row struct's own properties come before its base's (ItemDataBaseTableRow: ShowOrder, Category, NameLabel,
    // ExplainLabel, HaveLimit, DispLimit, PurchasingLimit, AvailIDs, Values, Icon, ActorPath)
    // ItemDataConsumableTableRow: BuyPrice, SellPrice, ConsumableType, UseField, UseBattle, ItemActionType, SeLabel,
    // VoiceType, EffectAsset, PlugBonusBuffs, PlugBonusValues, PlugBonusTurns
    // ItemDataEquipmentTableRow: BuyPrice, SellPrice, EquipmentType, UIValType, EquipBonusTypes (enum names),
    // EquipBonusValues, EquipBonusLabels, EquipBonusLabelValues, EquipBonusTurns, TargetEquipmentRank
    constexpr std::array Base{I32, U8, Str, Str, I32, I32, I32, Names, I32s, I32, I32};
    std::unordered_map<std::string, Item> out;
    const auto row = [&](std::size_t own) {
        return [&, own](const std::string& name, auto& v) { out[name] = {First(v[own + 2]), static_cast<std::int32_t>(v[own + 9].i)}; };
    };
    if (consumable) {
        constexpr std::array Own{I32, I32, U8, U8, U8, U8, Str, U8, Soft, Names, I32s, I32s};
        std::array<Kind, Own.size() + Base.size()> kinds;
        std::copy(Base.begin(), Base.end(), std::copy(Own.begin(), Own.end(), kinds.begin()));
        Table(package, kinds, row(Own.size()));
    } else {
        constexpr std::array Own{I32, I32, U8, Name, Names, I32s, Names, I32s, I32s, I32};
        std::array<Kind, Own.size() + Base.size()> kinds;
        std::copy(Base.begin(), Base.end(), std::copy(Own.begin(), Own.end(), kinds.begin()));
        Table(package, kinds, row(Own.size()));
    }
    return out;
}

std::vector<ItemRow> ItemRows(std::span<const u8> package, ItemTable table) {
    using enum Kind;
    // as in Items: the row's own properties, then ItemDataBaseTableRow's; ItemDataResourceTableRow adds
    // NotSaveItemStorage, ItemDataValuableTableRow BuyPrice and ConneryCost
    constexpr std::array Base{I32, U8, Str, Str, I32, I32, I32, Names, I32s, I32, I32};
    std::vector<ItemRow> out;
    const auto run = [&](const auto& own) {
        const std::size_t b = own.size();
        std::array<Kind, std::tuple_size_v<std::remove_cvref_t<decltype(own)>> + Base.size()> kinds;
        std::copy(Base.begin(), Base.end(), std::copy(own.begin(), own.end(), kinds.begin()));
        Table(package, kinds, [&](const std::string& name, auto& v) {
            ItemRow row{name, First(v[b + 2]), First(v[b + 3])};
            row.order = static_cast<std::int32_t>(v[b].i), row.icon = static_cast<std::int32_t>(v[b + 9].i);
            row.category = static_cast<std::uint8_t>(v[b + 1].i);
            row.avails = v[b + 7].s;
            for (const float f : v[b + 8].f)
                row.values.push_back(static_cast<std::int32_t>(f));
            if (table == ItemTable::Consumable) {
                row.kind = static_cast<std::uint8_t>(v[2].i), row.field = v[3].i != 0, row.battle = v[4].i != 0;
                row.sound = First(v[6]), row.voice = static_cast<std::uint8_t>(v[7].i);
            }
            out.push_back(std::move(row));
        });
    };
    if (table == ItemTable::Consumable)
        run(std::array{I32, I32, U8, U8, U8, U8, Str, U8, Soft, Names, I32s, I32s});
    else if (table == ItemTable::Resource)
        run(std::array{U8});
    else
        run(std::array{I32, I32});
    std::sort(out.begin(), out.end(), [](const ItemRow& a, const ItemRow& b) { return a.order < b.order; });
    return out;
}

std::vector<EquipRow> EquipRows(std::span<const u8> package) {
    using enum Kind;
    // ItemDataEquipmentTableRow's own properties (BuyPrice, SellPrice, EquipmentType, UIValType, EquipBonusTypes,
    // EquipBonusValues, EquipBonusLabels, EquipBonusLabelValues, EquipBonusTurns, TargetEquipmentRank), then
    // ItemDataBaseTableRow's (as in Items)
    constexpr std::array Own{I32, I32, U8, Name, Names, I32s, Names, I32s, I32s, I32};
    constexpr std::array Base{I32, U8, Str, Str, I32, I32, I32, Names, I32s, I32, I32};
    std::array<Kind, Own.size() + Base.size()> kinds;
    std::copy(Base.begin(), Base.end(), std::copy(Own.begin(), Own.end(), kinds.begin()));
    std::vector<EquipRow> out;
    const std::size_t b = Own.size();
    Table(package, kinds, [&](const std::string& name, auto& v) {
        EquipRow row{name, First(v[b + 2]), First(v[b + 3]), First(v[3])};
        row.order = static_cast<std::int32_t>(v[b].i), row.icon = static_cast<std::int32_t>(v[b + 9].i);
        row.type = static_cast<u8>(v[2].i);
        row.avails = v[b + 7].s, row.bonus_types = v[4].s;
        for (const float f : v[b + 8].f)
            row.values.push_back(static_cast<std::int32_t>(f));
        for (const float f : v[5].f)
            row.bonus_values.push_back(static_cast<std::int32_t>(f));
        out.push_back(std::move(row));
    });
    std::sort(out.begin(), out.end(), [](const EquipRow& a, const EquipRow& c) { return a.order < c.order; });
    return out;
}

std::vector<PlugRow> PlugRows(std::span<const u8> package) {
    using enum Kind;
    // ItemDataBattlePlug's own properties: UIValType, BuyPrice, SellPrice, PinType, PlugType, PassivePlug, IgnitionWait,
    // RemainCount, AvailWait, RemainTime, RemainTurn, IndividualTurn, DupeIndex, CostAvailID, CostValue, ConditionTypes
    // (an enum array: names), ConditionValues, RecastBattle, RecastField, LimitCount, RecastTurn, BoostValueRatio,
    // BoostValues, BoostLengthRatio, BoostLengths, EffectLabels, EffectValues, EffectTurns, UseViewType, PlayerOffset,
    // Ignition/Invoke/Avail SeLabel, VoiceType and EffectAsset (Avail's stored as 6 bytes, read as a string), UseOnly,
    // PlugEffectImagePath, PlugCategory, TutorialLabel; then ItemDataBaseTableRow's (as in Items)
    constexpr std::array Own{Name, I32, I32, U8, U8, U8, F32, I32, F32, F32, I32, U8, I32, Name, I32, Names, I32s, I32, I32, I32, I32, U8,
                             I32s, U8, I32s, Names, I32s, I32s, U8, F32s, Str, U8, Soft, Str, U8, Soft, Str, U8, Str, U8, Soft, U8, Name};
    constexpr std::array Base{I32, U8, Str, Str, I32, I32, I32, Names, I32s, I32, I32};
    std::array<Kind, Own.size() + Base.size()> kinds;
    std::copy(Base.begin(), Base.end(), std::copy(Own.begin(), Own.end(), kinds.begin()));
    std::vector<PlugRow> out;
    const std::size_t b = Own.size();
    Table(package, kinds, [&](const std::string& name, auto& v) {
        PlugRow row{name, First(v[b + 2]), First(v[b + 3]), First(v[0])};
        if (row.ui_val == "None")
            row.ui_val.clear();
        row.order = static_cast<std::int32_t>(v[b].i), row.icon = static_cast<std::int32_t>(v[b + 9].i);
        row.charges = static_cast<std::int32_t>(v[7].i), row.recharge = static_cast<std::int32_t>(v[20].i);
        row.category = static_cast<u8>(v[41].i), row.type = static_cast<u8>(v[4].i);
        for (const float f : v[b + 8].f)
            row.values.push_back(static_cast<std::int32_t>(f));
        out.push_back(std::move(row));
    });
    std::sort(out.begin(), out.end(), [](const PlugRow& a, const PlugRow& c) { return a.order < c.order; });
    return out;
}

std::vector<SubQuestRow> SubQuestRows(std::span<const u8> package) {
    using enum Kind;
    // SubQuestDataTable: CategoryLabel, NextLabel, ShowOrder, GossipOrder, Index, StatusIconIndex, Grade, icon, NoticeLabel,
    // TitleLabel, OrderOutlineLabel, ExplanationLabel, ClearExplanationLabel, IslandDataLabel, EventType, EventTextLabel,
    // EventNumValue, EventStrValue, ClearType, ClearTextLabel, ClearNumValue, ClearStrValue, FinishNoticeValue, FinishValue,
    // RewardHide, RewardType/DataLabel/NumValue A-C, FlagDIY, MaterialItemLabels, MaterialNums, HiddenBeforeAcceptance
    constexpr std::array kinds{Name, Name, I32, I32, I32, I32, U8, I32, Text, Text, Text, Text, Text, Name, U8, Text, I32, Name, U8,
                               Text, I32, Name, Name, Name, U8, U8, Name, I32, U8, Name, I32, U8, Name, I32, U8, Names, I32s, U8};
    const auto none = [](std::string s) { return s == "None" ? std::string{} : s; };
    std::vector<SubQuestRow> out;
    Table(package, kinds, [&](const std::string& name, auto& v) {
        SubQuestRow row{name, none(First(v[0])), none(First(v[1])), none(First(v[13])), First(v[9]), First(v[10]), First(v[11]), First(v[12]),
                        none(First(v[22])), none(First(v[23]))};
        row.order = static_cast<std::int32_t>(v[2].i), row.index = static_cast<std::int32_t>(v[4].i), row.icon = static_cast<std::int32_t>(v[5].i);
        row.reward_hide = v[24].i != 0, row.diy = v[34].i != 0, row.hidden = v[37].i != 0;
        for (int k = 0; k < 3; ++k)
            if (std::string label = none(First(v[26 + 3 * static_cast<std::size_t>(k)])); !label.empty())
                row.rewards.push_back({static_cast<std::uint8_t>(v[25 + 3 * static_cast<std::size_t>(k)].i), std::move(label),
                                       static_cast<std::int32_t>(v[27 + 3 * static_cast<std::size_t>(k)].i)});
        out.push_back(std::move(row));
    });
    return out;
}

std::unordered_map<std::string, Avail> Avails(std::span<const u8> package) {
    using enum Kind;
    // AvailData: AvailType, TargettingType, CalcType, CalcArgument, AvailValues, BattleActionID
    std::unordered_map<std::string, Avail> out;
    Table(package, std::array{U8, U8, U8, U8, I32s, Name}, [&](const std::string& name, auto& v) {
        out[name] = {static_cast<u8>(v[0].i), static_cast<u8>(v[1].i)};
    });
    return out;
}

std::unordered_map<std::string, u32> FlagIndex(std::span<const u8> package) {
    std::unordered_map<std::string, u32> out;
    const auto p = Open(package);
    if (!p)
        return out;
    // the row name is needed here, so the rows are walked by hand: {FName, header, Index (int32, absent when 0)}
    Reader r{package, p->data + 10};
    const auto count = r.Get<std::int32_t>();
    for (std::int32_t i = 0; i < count && r.Ok(); ++i) {
        std::string name = Name(*p, r);
        const Present h = Header(r);
        std::int32_t index = 0;
        if (!h.props.empty() && !h.props[0].second)
            index = r.Get<std::int32_t>();
        if (r.Ok() && index >= 0)
            out.emplace(std::move(name), static_cast<u32>(index));
    }
    return out;
}

std::vector<Remind> Reminders(std::span<const u8> package) {
    std::vector<Remind> out;
    // RemindPurposeTableRow: LevelName (name), ValidFlag, InvalidFlag (strings), Priority (int32), MessageLabel (string)
    Rows(package, [&](const Package& p, Reader& r, const Present& h, const std::string&) {
        Remind line;
        for (const auto& [index, zero] : h.props) {
            if (zero)
                continue;
            switch (index) {
            case 0: line.level = Name(p, r); break;
            case 1: line.valid = String(r); break;
            case 2: line.invalid = String(r); break;
            case 3: line.priority = r.Get<std::int32_t>(); break;
            case 4: line.message = String(r); break;
            default: break;
            }
        }
        if (r.Ok())
            out.push_back(std::move(line));
    });
    return out;
}

std::vector<DriftLine> DriftLines(std::span<const u8> package) {
    using enum Kind;
    // DriftLineDataTable: ObjectLocation, ObjectRotator, Points, PointTypes, ArriveTangents, LeaveTangents,
    // DriftIslandLabels, RandomDriftObjectLabels, AvailableFlagText, LineLapTime, RidingFlags, ConnectLabelsToOther,
    // ConnectLabelsFromOthers, BelongSeaAreaLabel
    std::vector<DriftLine> out;
    Table(package, std::array{Vec, Vec, Vecs, I32s, Vecs, Vecs, Names, Names, Str, F32, I32s, Names, Names, Name},
          [&](const std::string& name, auto& v) {
              std::vector<u8> types;
              for (const float t : v[3].f)
                  types.push_back(static_cast<u8>(t));
              out.push_back({name, First(v[13]), First(v[8]), Points(v[2]), Points(v[4]), Points(v[5]), std::move(types)});
          });
    return out;
}

std::vector<DriftConnect> DriftConnects(std::span<const u8> package) {
    using enum Kind;
    // DriftConnectDataTable: MoveCost, RequiredFlagTexts, PairConnectLabel, FromLineLabel, TargetLineLabel,
    // FromLineSplineDistance, TargetLineSplineDistance, EventType, PlayEvent, MoveIslandList, ChangeStatusIslandList,
    // MoveDuration, NextSameLineConnectLabel, PrevSameLineConnectLabel, PrevSameLineConnectDistance, ForkGroupLabel,
    // CompleteFlagsMappingAreaLabel, DiscoveredMappingAreaLabels
    std::vector<DriftConnect> out;
    Table(package,
          std::array{I32, Strs, Name, Name, Name, F32, F32, U8, Soft, NameVecMap, NameNameMap, F32, Name, Name, F32, Name, Name, Names},
          [&](const std::string& name, auto& v) {
              out.push_back({name, First(v[2]), First(v[3]), First(v[4]), First(v[15]), Number(v[5]), Number(v[6]), Number(v[11]),
                             static_cast<std::int32_t>(v[0].i), v[1].s});
          });
    return out;
}

std::vector<DriftSea> DriftSeas(std::span<const u8> package) {
    using enum Kind;
    // DriftSeaAreaDataTable: AreaMinLocation, AreaMaxLocation, OpenFlagText, SeaAreaNumber, SeaAreaNameTextLabel,
    // SeaAreaNameTextLabelWithRuby
    std::vector<DriftSea> out;
    Table(package, std::array{Vec, Vec, Str, I32, Str, Str}, [&](const std::string& name, auto& v) {
        const auto lo = Points(v[0]), hi = Points(v[1]);
        if (lo.empty() || hi.empty())
            return;
        out.push_back({name, First(v[2]), First(v[4]), static_cast<std::int32_t>(v[3].i), {lo[0][0], lo[0][1], hi[0][0], hi[0][1]}});
    });
    return out;
}

std::vector<DriftIsland> DriftIslands(std::span<const u8> package) {
    using enum Kind;
    // DriftIslandDataTable: ObjectType, OriginalLocation, OriginalRotation, BoundingExtent, DefaultRidingLineLabel,
    // LapSpeedRate, LapSpeedRateWhenSideEncountered, LapSpeedRateWhenCrossEncountered, OverrideDriftSpeed,
    // LevelDisplayTime, LevelRotationPeriod, StopSplineRateWhenNearToShip, IsInsideLine, IsTutorialIsland,
    // DefaultStatus, ApproachingFlags, IslandVisibleLength, UniqueObjectVisibleLength, VisibleAngle
    std::vector<DriftIsland> out;
    Table(package, std::array{U8, Vec, Vec, Vec, Name, F32, F32, F32, F32, F32, F32, F32, U8, U8, U8, I32s, F32, F32, F32},
          [&](const std::string& name, auto& v) {
              const auto at = Points(v[1]);
              out.push_back({name, First(v[4]), static_cast<u8>(v[0].i), static_cast<u8>(v[14].i),
                             at.empty() ? std::array<float, 2>{} : at[0]});
          });
    return out;
}

std::vector<DriftIcon> DriftIcons(std::span<const u8> package) {
    using enum Kind;
    // DriftIconDataTable: SpawnActorClass, AttachIslandLabel, SpawnLocation, FloatParameters, StringParameters,
    // ValidFlagLabel, InvalidFlagLabel, InvalidIslandLabel, NameTextLabel, DetailTextLabel, IsSelectable,
    // IsSelectableOnlyOnce, SelectionTextLabel, SelectedPlayEvent
    std::vector<DriftIcon> out;
    Table(package, std::array{Soft, Name, Vec, F32s, Strs, Name, Name, Name, Str, Str, U8, U8, Str, Soft},
          [&](const std::string& name, auto& v) {
              // the class path's object name: /Game/.../NauticalChart3DIconSeaAreaBoard.NauticalChart3DIconSeaAreaBoard_C
              std::string kind = First(v[0]);
              kind = kind.substr(kind.find_last_of('.') + 1);
              const auto at = Points(v[2]);
              out.push_back({name, kind, First(v[5]), First(v[6]), First(v[7]), at.empty() ? std::array<float, 2>{} : at[0], v[3].f, v[4].s});
          });
    return out;
}

std::vector<DriftUnique> DriftUniques(std::span<const u8> package) {
    using enum Kind;
    // DriftUniqueObjectDataTable: NameTextLabel, BelongSeaArea, UnknownOverlapTextLabel, DetailOverlapTextLabel,
    // LevelSplineTag, IconTexID, IconSize, IconOffsetX, IconOffsetY, MeshActor, MeshScale, DiscoverZoomDistance,
    // DiscoverCameraHeightOffset, DiscoverCameraPitchOffset, DiscoverCameraYawOffset
    std::vector<DriftUnique> out;
    Table(package, std::array{Str, I32, Str, Str, Name, I32, F32, F32, F32, Soft, F32, F32, F32, F32, F32},
          [&](const std::string& name, auto& v) {
              out.push_back({name, static_cast<std::int32_t>(v[5].i), Number(v[6]), {Number(v[7]), Number(v[8])}});
          });
    return out;
}

bool Holds(std::string_view c, const std::function<bool(std::string_view)>& flag) {
    while (!c.empty() && c.front() == ' ')
        c.remove_prefix(1);
    while (!c.empty() && c.back() == ' ')
        c.remove_suffix(1);
    for (const std::string_view op : {"AND(", "OR(", "NOT("}) {
        if (!c.starts_with(op) || !c.ends_with(')'))
            continue;
        const std::string_view inner = c.substr(op.size(), c.size() - op.size() - 1);
        std::vector<bool> values;
        int depth = 0;
        std::size_t from = 0;
        for (std::size_t i = 0; i <= inner.size(); ++i) {
            if (i < inner.size() && inner[i] == '(')
                ++depth;
            else if (i < inner.size() && inner[i] == ')')
                --depth;
            else if (i == inner.size() || (inner[i] == ',' && depth == 0)) {
                values.push_back(Holds(inner.substr(from, i - from), flag));
                from = i + 1;
            }
        }
        if (op == "AND(")
            return std::all_of(values.begin(), values.end(), [](bool v) { return v; });
        if (op == "OR(")
            return std::any_of(values.begin(), values.end(), [](bool v) { return v; });
        return !values.empty() && !values[0];
    }
    return !c.empty() && flag(c);
}

std::string Objective(const std::vector<Remind>& lines, std::string_view level, const std::function<bool(std::string_view)>& flag) {
    const Remind* best{};
    bool best_own = false;
    for (const Remind& line : lines) {
        // the game matches an island by the start of the level's name (Island_008b is Island_008's)
        const bool own = line.level != "Common" && !line.level.empty() && level.starts_with(line.level);
        if (!own && line.level != "Common")
            continue;
        if ((!line.valid.empty() && !Holds(line.valid, flag)) || (!line.invalid.empty() && Holds(line.invalid, flag)))
            continue;
        if (!best || own > best_own || (own == best_own && line.priority >= best->priority))
            best = &line, best_own = own;
    }
    return best ? best->message : std::string{};
}

} // namespace MlbTables
