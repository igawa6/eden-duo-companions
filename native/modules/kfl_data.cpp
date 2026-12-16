// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "kfl_data.h"
#include "kfl_enums.h"

#include <cstring>

namespace KflData {
namespace {
using KirbyAssets::YamlNode;
using u8 = std::uint8_t;

std::uint32_t U32(std::span<const u8> s, std::uint64_t at) {
    std::uint32_t v;
    std::memcpy(&v, s.data() + at, 4);
    return v;
}

bool Fits(std::span<const u8> s, std::uint64_t at, std::uint64_t n) {
    return at <= s.size() && n <= s.size() - at;
}

std::optional<std::string> Str(std::span<const u8> s, std::uint64_t at) {
    if (!Fits(s, at, 4) || !Fits(s, at + 4, U32(s, at)))
        return std::nullopt;
    return std::string{reinterpret_cast<const char*>(s.data() + at + 4), U32(s, at)};
}

std::optional<YamlNode> Node(std::span<const u8> s, std::uint64_t at, int depth) {
    if (depth > 16 || !Fits(s, at, 8))
        return std::nullopt;
    YamlNode n;
    const std::uint32_t count = U32(s, at + 4);
    switch (U32(s, at)) {
    case 1:
        n.kind = YamlNode::Kind::Int, n.number = static_cast<std::int32_t>(count);
        return n;
    case 2:
        n.kind = YamlNode::Kind::Float;
        float f;
        std::memcpy(&f, s.data() + at + 4, 4);
        n.real = f;
        return n;
    case 3:
        n.kind = YamlNode::Kind::Bool, n.number = count != 0;
        return n;
    case 4:
        if (auto t = Str(s, count)) {
            n.kind = YamlNode::Kind::String, n.text = std::move(*t);
            return n;
        }
        return std::nullopt;
    case 5:
        if (count > 4096 || !Fits(s, at + 8, std::uint64_t{count} * 8))
            return std::nullopt;
        n.kind = YamlNode::Kind::Map;
        for (std::uint32_t i = 0; i < count; ++i) {
            auto key = Str(s, U32(s, at + 8 + 8 * std::uint64_t{i}));
            auto value = Node(s, U32(s, at + 12 + 8 * std::uint64_t{i}), depth + 1);
            if (!key || !value)
                return std::nullopt;
            n.map.emplace_back(std::move(*key), std::move(*value));
        }
        return n;
    case 6:
        if (count > 4096 || !Fits(s, at + 8, std::uint64_t{count} * 4))
            return std::nullopt;
        n.kind = YamlNode::Kind::List;
        for (std::uint32_t i = 0; i < count; ++i) {
            auto value = Node(s, U32(s, at + 8 + 4 * std::uint64_t{i}), depth + 1);
            if (!value)
                return std::nullopt;
            n.list.push_back(std::move(*value));
        }
        return n;
    default:
        return std::nullopt;
    }
}

std::string OneLine(std::string s) {
    for (auto& c : s)
        if (c == '\n' || c == '\r')
            c = ' ';
    return s;
}

std::optional<std::string> Text(const std::optional<KirbyAssets::Bytes>& msbt, const std::string& label) {
    if (!msbt)
        return std::nullopt;
    const auto t = KirbyAssets::MsbtText(*msbt, label);
    return t ? std::optional{Utf8(*t)} : std::nullopt;
}

std::u32string U32Str(const std::string& ascii) {
    return {ascii.begin(), ascii.end()};
}

// the world (1..7) and the stage counts: Level0 1, Level1-5 5, Level6 6, Level7 1
constexpr int Counts[8] = {1, 5, 5, 5, 5, 5, 6, 1};
} // namespace

std::string Utf8(const std::u32string& s) {
    std::string o;
    for (char32_t c : s) {
        if (c < 0x80) {
            o += static_cast<char>(c);
        } else if (c < 0x800) {
            o += static_cast<char>(0xC0 | (c >> 6));
            o += static_cast<char>(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            o += static_cast<char>(0xE0 | (c >> 12));
            o += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            o += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            o += static_cast<char>(0xF0 | (c >> 18));
            o += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            o += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            o += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return o;
}

std::optional<YamlNode> ReadXbin4(std::span<const u8> bin) {
    if (!Fits(bin, 0, 0x24) || std::memcmp(bin.data(), "XBIN", 4) != 0 || bin[6] != 4 ||
        std::memcmp(bin.data() + 0x14, "YAML", 4) != 0)
        return std::nullopt;
    return Node(bin, 0x1C, 0);
}

int StageWorld(int index) {
    if (index < 1 || index >= KflProgress::StageCount)
        return -1;
    int first = 1;
    for (int w = 0; w < 8; ++w) {
        if (index < first + Counts[w])
            return w;
        first += Counts[w];
    }
    return -1;
}

int StageNumber(int index) {
    const int w = StageWorld(index);
    if (w < 0)
        return 0;
    int first = 1;
    for (int k = 0; k < w; ++k)
        first += Counts[k];
    return index - first + 1;
}

int StageIndex(int world, int stage) {
    if (world < 0 || world > 7 || stage < 1 || stage > Counts[world])
        return -1;
    int first = 1;
    for (int k = 0; k < world; ++k)
        first += Counts[k];
    return first + stage - 1;
}

int StagesInWorld(int world) {
    return world >= 0 && world < 8 ? Counts[world] : 0;
}

std::string StageKey(int index) {
    const int w = StageWorld(index);
    return w < 0 ? std::string{} : "Level" + std::to_string(w) + "Stage" + std::to_string(StageNumber(index));
}

std::string MissionText(std::span<const u8> mission_msbt, std::span<const u8> ability_msbt, const YamlNode& m) {
    const auto* label = m.Find("Label");
    const auto* kind = m.Find("Kind");
    const std::string key = "Title_" + (label ? label->text : kind ? kind->text : std::string{});
    const auto* count = m.Find("Count");
    const auto* time = m.Find("TimeLimitSec");
    std::u32string ability;
    for (const auto& [field, prefix] : {std::pair{"CopyAbilityName", "Copy_"}, std::pair{"DeformAbilityName", "Deform_"}})
        if (const auto* a = m.Find(field); a && ability.empty()) {
            const auto name = KirbyAssets::MsbtText(ability_msbt, prefix + a->text);
            ability = name ? *name : U32Str(a->text);
        }
    const auto text = KirbyAssets::MsbtFilled(mission_msbt, key, [&](std::uint16_t group, std::uint16_t type) {
        if (group != 3)
            return std::u32string{};
        if (type == 1)
            return count ? U32Str(std::to_string(count->number)) : std::u32string{};
        if (type == 3 && time) {
            const auto sec = time->number;
            const std::string ss = std::to_string(sec % 60);
            return U32Str(std::to_string(sec / 60) + ":" + (ss.size() < 2 ? "0" + ss : ss));
        }
        if (type == 10)
            return ability;
        return std::u32string{}; // 3.28 / 3.29: the game's progress counter
    });
    if (!text)
        return {};
    std::string out = OneLine(Utf8(*text));
    // the progress tags leave trailing spaces (and double ones where a tag sat between words)
    std::string tidy;
    for (char c : out)
        if (!(c == ' ' && (tidy.empty() || tidy.back() == ' ')))
            tidy += c;
    while (!tidy.empty() && tidy.back() == ' ')
        tidy.pop_back();
    return tidy;
}

namespace {
// Half stars from the shop's 0..5 value; -1 when it is not a number.
int HalfStars(const YamlNode* n) {
    if (!n)
        return -1;
    const double v = n->kind == YamlNode::Kind::Float ? n->real : n->kind == YamlNode::Kind::Int ? static_cast<double>(n->number) : -1;
    return v < 0 ? -1 : static_cast<int>(v * 2 + 0.5);
}

// The collection pages: abilities, figures and Treasure Roads. Every part is optional.
void LoadCollection(const KirbyAssets::RomfsReader& read, const std::string& msg, Data& d) {
    const auto ability_msbt = read(msg + "Name/AbilityName.msbt");
    const auto detail_msbt = read(msg + "AbilityList.msbt");
    const auto room_file = read("/yaml/Scn/Step/Map/TownAbilityRoomData.bin");
    const auto room = room_file ? ReadXbin4(*room_file) : std::nullopt;
    const auto* perf = room ? room->Find("Performance") : nullptr;
    for (std::size_t i = 1; i < d.abilities.size() && i < KflEnums::SubKinds.size(); ++i) {
        const std::string kind(KflEnums::SubKinds[i]);
        auto& a = d.abilities[i];
        if (auto t = Text(ability_msbt, "Copy_" + kind))
            a.name = OneLine(*t);
        if (auto t = Text(detail_msbt, "CopyAbility_Detail_" + kind))
            a.detail = OneLine(*t);
        if (const auto* p = perf ? perf->Find(kind) : nullptr) {
            a.attack2 = HalfStars(p->Find("Attack"));
            a.rapid2 = HalfStars(p->Find("RapidFire"));
        }
    }
    const auto figure_msbt = read(msg + "Name/FigureName.msbt");
    for (std::size_t i = 1; i < d.figures.size() && i < KflEnums::FigureKinds.size(); ++i)
        if (auto t = Text(figure_msbt, std::string(KflEnums::FigureKinds[i])))
            d.figures[i] = OneLine(*t);
    const auto road_msbt = read(msg + "Name/CstageName.msbt");
    for (std::size_t i = 1; i < d.roads.size() && i < KflEnums::CstageKinds.size(); ++i)
        if (auto t = Text(road_msbt, std::string(KflEnums::CstageKinds[i]))) {
            const auto nl = t->find('\n');
            d.roads[i].title = OneLine(t->substr(0, nl));
            d.roads[i].name = nl == std::string::npos ? std::string{} : OneLine(t->substr(nl + 1));
        }
    const auto map_file = read("/yaml/Scn/Step/Map/WmapData.bin");
    const auto map = map_file ? ReadXbin4(*map_file) : std::nullopt;
    const auto* cstage = map ? map->Find("Cstage") : nullptr;
    for (int w = 1; cstage && w < static_cast<int>(d.world_roads.size()); ++w) {
        const auto* level = cstage->Find("Level" + std::to_string(w));
        if (!level || level->kind != YamlNode::Kind::Map)
            continue;
        for (const auto& [group, list] : level->map)
            for (const auto& e : list.list)
                if (const auto* kind = e.Find("StageKind"))
                    for (std::size_t i = 1; i < KflEnums::CstageKinds.size(); ++i)
                        if (KflEnums::CstageKinds[i] == kind->text)
                            d.world_roads[w].push_back(static_cast<int>(i));
    }
}
} // namespace

std::optional<Data> Load(const KirbyAssets::RomfsReader& read, const std::string& lang) {
    const auto missions_file = read("/yaml/Scn/Step/Mission/CustomMissionData.bin");
    const auto doc = missions_file ? ReadXbin4(*missions_file) : std::nullopt;
    const std::string msg = "/msg/Kirby15/" + lang + "/";
    const auto mission_msbt = read(msg + "Mission.msbt");
    const auto stage_msbt = read(msg + "Name/StageName.msbt");
    const auto area_msbt = read(msg + "Name/AreaName.msbt");
    const auto ability_msbt = read(msg + "Name/AbilityName.msbt");
    const auto town_msbt = read(msg + "Town.msbt");
    if (!doc || !mission_msbt || !stage_msbt || !area_msbt)
        return std::nullopt;
    Data d;
    const KirbyAssets::Bytes no_names;
    for (int i = 1; i < KflProgress::StageCount; ++i) {
        auto& s = d.stages[i];
        const std::string key = StageKey(i);
        if (auto one = Text(stage_msbt, key + "__SingleLine"))
            s.name = *one;
        else if (auto two = Text(stage_msbt, key))
            s.name = OneLine(*two);
        const std::string path = "Level" + std::to_string(StageWorld(i)) + "/Stage" + std::to_string(StageNumber(i));
        const auto* list = doc->Find(path);
        if (!list || list->kind != YamlNode::Kind::List)
            continue;
        for (std::size_t k = 0; k < list->list.size() && k < s.missions.size(); ++k) {
            const auto& m = list->list[k];
            s.missions[k] = MissionText(*mission_msbt, ability_msbt ? *ability_msbt : no_names, m);
            const auto* kind = m.Find("Kind");
            const auto* count = m.Find("Count");
            if (count && count->number > 0 && count->number <= 9999)
                s.target[k] = static_cast<int>(count->number);
            if (kind && kind->text == "RescueWaddleDee" && count) {
                s.hidden = static_cast<int>(count->number);
                s.rescue = static_cast<int>(k);
            }
        }
    }
    for (int w = 0; w < 8; ++w)
        if (auto t = Text(area_msbt, "Level" + std::to_string(w)))
            d.worlds[w] = OneLine(*t);
    if (town_msbt)
        for (const auto& label : KirbyAssets::MsbtLabels(*town_msbt))
            if (label.starts_with("Title_"))
                if (auto t = Text(town_msbt, label))
                    d.town[label] = OneLine(*t);
    LoadCollection(read, msg, d);
    return d;
}

} // namespace KflData
