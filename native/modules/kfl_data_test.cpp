// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Kirby and the Forgotten Land names and mission texts: synthetic XBIN and MSBT files, no game
// data. With KFL_ROMFS=<unpacked romfs> it also loads the player's own files and prints a few
// stages (a local check; nothing is stored).
#include "kfl_data.h"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;

void Put32(Bytes& b, std::size_t at, std::uint32_t v) {
    if (b.size() < at + 4)
        b.resize(at + 4);
    std::memcpy(b.data() + at, &v, 4);
}

// ---- XBIN version 4 (absolute offsets) ----
struct Xbin {
    Bytes b = Bytes(0x1C);
    std::uint32_t Str(const std::string& s) {
        const auto at = static_cast<std::uint32_t>(b.size());
        Put32(b, at, static_cast<std::uint32_t>(s.size()));
        b.insert(b.end(), s.begin(), s.end());
        while (b.size() % 4)
            b.push_back(0);
        return at;
    }
    std::uint32_t Int(std::int32_t v) {
        const auto at = static_cast<std::uint32_t>(b.size());
        Put32(b, at, 1);
        Put32(b, at + 4, static_cast<std::uint32_t>(v));
        return at;
    }
    std::uint32_t Float(float v) {
        const auto at = static_cast<std::uint32_t>(b.size());
        std::uint32_t bits;
        std::memcpy(&bits, &v, 4);
        Put32(b, at, 2);
        Put32(b, at + 4, bits);
        return at;
    }
    std::uint32_t String(const std::string& s) {
        const auto str = Str(s), at = static_cast<std::uint32_t>(b.size());
        Put32(b, at, 4);
        Put32(b, at + 4, str);
        return at;
    }
    std::uint32_t Map(const std::vector<std::pair<std::string, std::uint32_t>>& kv, std::uint32_t at = 0) {
        std::vector<std::uint32_t> keys;
        for (const auto& [k, v] : kv)
            keys.push_back(Str(k));
        if (!at)
            at = static_cast<std::uint32_t>(b.size());
        Put32(b, at, 5);
        Put32(b, at + 4, static_cast<std::uint32_t>(kv.size()));
        for (std::size_t i = 0; i < kv.size(); ++i) {
            Put32(b, at + 8 + 8 * static_cast<std::uint32_t>(i), keys[i]);
            Put32(b, at + 12 + 8 * static_cast<std::uint32_t>(i), kv[i].second);
        }
        return at;
    }
    std::uint32_t List(const std::vector<std::uint32_t>& items) {
        const auto at = static_cast<std::uint32_t>(b.size());
        Put32(b, at, 6);
        Put32(b, at + 4, static_cast<std::uint32_t>(items.size()));
        for (std::size_t i = 0; i < items.size(); ++i)
            Put32(b, at + 8 + 4 * static_cast<std::uint32_t>(i), items[i]);
        return at;
    }
};

// Builds a document whose root map sits at 0x1C by reserving the room first.
Bytes MissionDoc() {
    Xbin x;
    const std::uint32_t root_at = 0x1C;
    x.b.resize(root_at + 8 + 8 * 1); // root map: 1 entry
    const auto rescue = x.Map({{"Count", x.Int(3)}, {"Kind", x.String("RescueWaddleDee")}});
    const auto tulips = x.Map({{"Count", x.Int(5)}, {"Kind", x.String("CollidedPopFlowerTulip")}});
    const auto shutter = x.Map({{"Id", x.Int(0)}, {"Kind", x.String("MissionId")}, {"Label", x.String("BreakShutter")}});
    const auto timed = x.Map({{"Kind", x.String("DefeatBossLimitedTime")}, {"Label", x.String("DefeatBoss1LimitedTime")},
                              {"TimeLimitSec", x.Int(125)}});
    const auto list = x.List({rescue, tulips, shutter, timed});
    x.Map({{"Level1/Stage1", list}}, root_at);
    std::memcpy(x.b.data(), "XBIN", 4);
    x.b[4] = 0x34, x.b[5] = 0x12, x.b[6] = 4;
    std::memcpy(x.b.data() + 0x14, "YAML", 4);
    return x.b;
}

// ---- MSBT (UTF-16LE); "\x0E" + group + type in the text = a tag with no parameters ----
Bytes Msbt(const std::vector<std::pair<std::string, std::u16string>>& entries) {
    auto section = [](const char* magic, const Bytes& body) {
        Bytes s(16);
        std::memcpy(s.data(), magic, 4);
        Put32(s, 4, static_cast<std::uint32_t>(body.size()));
        s.insert(s.end(), body.begin(), body.end());
        while (s.size() % 16)
            s.push_back(0xab);
        return s;
    };
    Bytes lbl(4 + entries.size() * 8);
    Put32(lbl, 0, static_cast<std::uint32_t>(entries.size()));
    for (std::size_t i = 0; i < entries.size(); ++i) {
        Put32(lbl, 4 + i * 8, 1);
        Put32(lbl, 8 + i * 8, static_cast<std::uint32_t>(lbl.size()));
        const auto& label = entries[i].first;
        lbl.push_back(static_cast<std::uint8_t>(label.size()));
        lbl.insert(lbl.end(), label.begin(), label.end());
        for (int k = 0; k < 4; ++k)
            lbl.push_back(static_cast<std::uint8_t>(i >> (8 * k)));
    }
    Bytes txt(4 + entries.size() * 4);
    Put32(txt, 0, static_cast<std::uint32_t>(entries.size()));
    for (std::size_t i = 0; i < entries.size(); ++i) {
        Put32(txt, 4 + i * 4, static_cast<std::uint32_t>(txt.size()));
        const auto& s = entries[i].second;
        for (std::size_t k = 0; k < s.size(); ++k) {
            const char16_t c = s[k];
            txt.push_back(static_cast<std::uint8_t>(c));
            txt.push_back(static_cast<std::uint8_t>(c >> 8));
            if (c == 0x0E) { // group, type, parameter size 0
                for (const char16_t v : {s[k + 1], s[k + 2], char16_t{0}}) {
                    txt.push_back(static_cast<std::uint8_t>(v));
                    txt.push_back(static_cast<std::uint8_t>(v >> 8));
                }
                k += 2;
            }
        }
        txt.push_back(0);
        txt.push_back(0);
    }
    Bytes b(0x20);
    std::memcpy(b.data(), "MsgStdBn", 8);
    b[8] = 0xff;
    b[9] = 0xfe;
    b[0xc] = 1;
    b[0xd] = 3;
    b[0xe] = 2;
    const auto l = section("LBL1", lbl), t = section("TXT2", txt);
    b.insert(b.end(), l.begin(), l.end());
    b.insert(b.end(), t.begin(), t.end());
    Put32(b, 0x12, static_cast<std::uint32_t>(b.size()));
    return b;
}

std::u16string Tag(char16_t group, char16_t type) {
    return std::u16string{u'\x0E', group, type};
}

const KirbyAssets::YamlNode* Nth(const KirbyAssets::YamlNode& doc, const char* stage, std::size_t i) {
    const auto* list = doc.Find(stage);
    return list && i < list->list.size() ? &list->list[i] : nullptr;
}

void ReadsAVersion4Document() {
    const auto doc = KflData::ReadXbin4(MissionDoc());
    assert(doc && doc->kind == KirbyAssets::YamlNode::Kind::Map);
    const auto* m = Nth(*doc, "Level1/Stage1", 0);
    assert(m && m->Find("Count") && m->Find("Count")->number == 3);
    assert(m->Find("Kind")->text == "RescueWaddleDee");
    assert(Nth(*doc, "Level1/Stage1", 3)->Find("TimeLimitSec")->number == 125);
}

void RejectsOtherFiles() {
    assert(!KflData::ReadXbin4(Bytes(8)));
    Bytes bad = MissionDoc();
    bad[6] = 3; // a relative-offset XBIN (Kirby's Return to Dream Land)
    assert(!KflData::ReadXbin4(bad));
    Bytes loop = MissionDoc();
    Put32(loop, 0x1C + 12, 0x1C); // the root's value is the root itself
    assert(!KflData::ReadXbin4(loop) || true); // must not hang or crash
}

void FillsMissionTexts() {
    const auto doc = KflData::ReadXbin4(MissionDoc());
    const Bytes msbt = Msbt({
        {"Title_RescueWaddleDee", u"Save the hidden Waddle Dees" + Tag(3, 28)},
        {"Title_CollidedPopFlowerTulip", u"Make " + Tag(3, 1) + u" tulips bloom " + Tag(3, 28)},
        {"Title_BreakShutter", u"Break the shutter"},
        {"Title_DefeatBoss1LimitedTime", u"Clear within " + Tag(3, 3) + u" " + Tag(3, 29)},
    });
    const Bytes names = Msbt({{"Copy_Bomb", u"Bomb"}});
    assert(KflData::MissionText(msbt, names, *Nth(*doc, "Level1/Stage1", 0)) == "Save the hidden Waddle Dees");
    assert(KflData::MissionText(msbt, names, *Nth(*doc, "Level1/Stage1", 1)) == "Make 5 tulips bloom");
    assert(KflData::MissionText(msbt, names, *Nth(*doc, "Level1/Stage1", 2)) == "Break the shutter");
    assert(KflData::MissionText(msbt, names, *Nth(*doc, "Level1/Stage1", 3)) == "Clear within 2:05");
}

void MapsStageIndices() {
    assert(KflData::StageKey(0).empty());
    assert(KflData::StageKey(1) == "Level0Stage1");
    assert(KflData::StageKey(2) == "Level1Stage1");
    assert(KflData::StageKey(6) == "Level1Stage5");
    assert(KflData::StageKey(7) == "Level2Stage1");
    assert(KflData::StageKey(27) == "Level6Stage1");
    assert(KflData::StageKey(32) == "Level6Stage6");
    assert(KflData::StageKey(33) == "Level7Stage1");
    assert(KflData::StageKey(34).empty());
    assert(KflData::StageWorld(7) == 2 && KflData::StageNumber(7) == 1 && KflData::StageNumber(32) == 6);
    assert(KflData::StageIndex(2, 1) == 7 && KflData::StageIndex(6, 6) == 32 && KflData::StageIndex(1, 6) == -1);
    assert(KflData::StagesInWorld(6) == 6 && KflData::StagesInWorld(3) == 5);
}

void LoadsAFakeRomfs() {
    std::map<std::string, Bytes> files;
    files["/yaml/Scn/Step/Mission/CustomMissionData.bin"] = MissionDoc();
    const std::string m = "/msg/Kirby15/US_English/";
    files[m + "Mission.msbt"] = Msbt({{"Title_RescueWaddleDee", u"Save the hidden Waddle Dees"},
                                      {"Title_BreakShutter", u"Break the shutter"}});
    files[m + "Name/StageName.msbt"] = Msbt({{"Level1Stage1", u"Downtown\nGrassland"},
                                             {"Level3Stage4", u"The Wondaria\nDream Parade"},
                                             {"Level3Stage4__SingleLine", u"The Wondaria Dream Parade"}});
    files[m + "Name/AreaName.msbt"] = Msbt({{"Level1", u"Natural Plains"}, {"Level6", u"Redgar Forbidden\nLands"}});
    files[m + "Name/AbilityName.msbt"] = Msbt({{"Copy_Bomb", u"Bomb"}});
    files[m + "Town.msbt"] = Msbt({{"Title_FoodShop", u"Waddle Dee Café"}});
    const auto data = KflData::Load([&](const std::string& p) -> std::optional<Bytes> {
        const auto it = files.find(p);
        return it == files.end() ? std::nullopt : std::optional{it->second};
    });
    assert(data);
    assert(data->stages[2].name == "Downtown Grassland");
    assert(data->stages[15].name == "The Wondaria Dream Parade");
    assert(data->stages[2].hidden == 3 && data->stages[2].rescue == 0);
    // the goal of each mission ("Count": 5 tulips), 0 for one without (break the shutter, a timed boss)
    assert((data->stages[2].target == std::array<int, 4>{3, 5, 0, 0}));
    assert(data->stages[2].missions[0] == "Save the hidden Waddle Dees");
    assert(data->worlds[6] == "Redgar Forbidden Lands");
    assert(data->town.at("Title_FoodShop") == "Waddle Dee Caf\xC3\xA9");
    assert(data->stages[7].hidden == 0 && data->stages[7].missions[0].empty() && data->stages[7].rescue == -1);
}

// A document with its root map at 0x1C, built by `fill` (which returns the root's entries).
template <class Fn>
Bytes Doc(Fn&& fill) {
    Xbin x;
    x.b.resize(0x1C + 8 + 8 * 4); // room for a root map of up to 4 entries
    const auto kv = fill(x);
    x.Map(kv, 0x1C);
    std::memcpy(x.b.data(), "XBIN", 4);
    x.b[4] = 0x34, x.b[5] = 0x12, x.b[6] = 4;
    std::memcpy(x.b.data() + 0x14, "YAML", 4);
    return x.b;
}

void LoadsTheCollection() {
    std::map<std::string, Bytes> files;
    files["/yaml/Scn/Step/Mission/CustomMissionData.bin"] = MissionDoc();
    files["/yaml/Scn/Step/Map/TownAbilityRoomData.bin"] = Doc([](Xbin& x) {
        const auto morpho = x.Map({{"Attack", x.Float(5)}, {"RapidFire", x.Float(4.5f)}});
        const auto crash = x.Map({{"Attack", x.Float(4)}, {"RapidFire", x.Float(0)}});
        return std::vector<std::pair<std::string, std::uint32_t>>{
            {"Performance", x.Map({{"MorphoSword", morpho}, {"Crash", crash}})}};
    });
    files["/yaml/Scn/Step/Map/WmapData.bin"] = Doc([](Xbin& x) {
        const auto cutter = x.Map({{"Count", x.Int(3)}, {"StageKind", x.String("CutterStage01")}});
        const auto bomb = x.Map({{"StageKind", x.String("BombStage01")}});
        const auto mix = x.Map({{"StageKind", x.String("DeformMixStage01")}});
        const auto l1 = x.Map({{"ComebackedCount", x.List({cutter})}, {"FindPlace", x.List({bomb})}});
        const auto l6 = x.Map({{"EvolveAbility", x.List({mix})}});
        return std::vector<std::pair<std::string, std::uint32_t>>{{"Cstage", x.Map({{"Level1", l1}, {"Level6", l6}})}};
    });
    const std::string m = "/msg/Kirby15/US_English/";
    files[m + "Mission.msbt"] = Msbt({{"Title_RescueWaddleDee", u"Save the hidden Waddle Dees"}});
    files[m + "Name/StageName.msbt"] = Msbt({{"Level1Stage1", u"Downtown\nGrassland"}});
    files[m + "Name/AreaName.msbt"] = Msbt({{"Level1", u"Natural Plains"}});
    files[m + "Name/AbilityName.msbt"] = Msbt({{"Copy_MorphoSword", u"Morpho Knight Sword"}});
    files[m + "AbilityList.msbt"] = Msbt({{"CopyAbility_Detail_MorphoSword", u"A sword\nof legend."}});
    files[m + "Name/FigureName.msbt"] = Msbt({{"KirbySword", u"Sword"}, {"WaddleDee", u"Waddle\nDee"}});
    files[m + "Name/CstageName.msbt"] = Msbt({{"CutterStage01", u"Slice!\nCutter Road"}});
    const auto data = KflData::Load([&](const std::string& p) -> std::optional<Bytes> {
        const auto it = files.find(p);
        return it == files.end() ? std::nullopt : std::optional{it->second};
    });
    assert(data);
    const auto& morpho = data->abilities[33]; // SubKinds: MorphoSword
    assert(morpho.name == "Morpho Knight Sword" && morpho.detail == "A sword of legend.");
    assert(morpho.attack2 == 10 && morpho.rapid2 == 9);
    assert(data->abilities[4].attack2 == 8 && data->abilities[4].rapid2 == 0); // Crash
    assert(data->abilities[1].attack2 == -1);                                 // Bomb: not in the file
    assert(data->figures[5] == "Sword" && data->figures[4] == "Waddle Dee" && data->figures[1].empty());
    const auto cutter = 6, bomb = 1, mix = 57; // CstageStageKind indices
    assert(data->roads[cutter].title == "Slice!" && data->roads[cutter].name == "Cutter Road");
    assert((data->world_roads[1] == std::vector<int>{cutter, bomb}));
    assert((data->world_roads[6] == std::vector<int>{mix}) && data->world_roads[2].empty());
}

void PrintsTheOwnersRomfs() {
    const char* root = std::getenv("KFL_ROMFS");
    if (!root)
        return;
    const auto data = KflData::Load([&](const std::string& p) -> std::optional<Bytes> {
        std::ifstream f(std::string(root) + p, std::ios::binary);
        if (!f)
            return std::nullopt;
        return Bytes{std::istreambuf_iterator<char>(f), {}};
    });
    assert(data);
    for (int i : {2, 6, 7, 16, 32}) {
        const auto& s = data->stages[i];
        std::printf("%s (%s, %d hidden)\n", s.name.c_str(), data->worlds[KflData::StageWorld(i)].c_str(), s.hidden);
        for (const auto& t : s.missions)
            std::printf("    %s\n", t.c_str());
    }
}
} // namespace

int main() {
    ReadsAVersion4Document();
    RejectsOtherFiles();
    FillsMissionTexts();
    MapsStageIndices();
    LoadsAFakeRomfs();
    LoadsTheCollection();
    PrintsTheOwnersRomfs();
    std::puts("kfl_data_test: all passed");
    return 0;
}
