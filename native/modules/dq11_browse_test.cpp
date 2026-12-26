// Host test for dq11_browse: how far the player is, from made-up save flags; the list of areas; what is marked on other maps.
#include "dq11_browse.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>

using namespace dq11;

namespace {
int Area(const char* id) {
    for (int i = 0; i < int(std::size(kAreas)); ++i)
        if (std::strcmp(kAreas[i].id, id) == 0) return i;
    assert(false);
    return -1;
}
int Row(const char* name) {
    for (int i = 0; i < int(std::size(kRows)); ++i)
        if (std::strcmp(kRows[i].row, name) == 0) return i;
    assert(false);
    return -1;
}
/// Titles made up: every row's is `text`.
std::vector<u8> Titles(const std::map<int, std::string>& at) {
    std::vector<u8> t(std::size_t{*std::max_element(std::begin(kRowTitleAt), std::end(kRowTitleAt))} + 256, 0);
    for (const auto& [row, s] : at) {
        const std::int32_t n = std::int32_t(s.size()) + 1;
        std::memcpy(&t[kRowTitleAt[row]], &n, 4), std::memcpy(&t[kRowTitleAt[row] + 4], s.c_str(), s.size() + 1);
    }
    return t;
}

void Stories() {
    const auto s = ParseStory(U"/A010/\u226A050\u4E00");
    assert(s && s->act == 0 && s->chapter == 10 && s->step == 50 && s->Key() == 10050 && s->Bit() == kActA);
    assert(ParseStory(U"/S020/\u226A010")->Key() < ParseStory(U"/B010/\u226A010")->Key() && ParseStory(U"/S020/\u226A010")->Bit() == kActB);
    assert(ParseStory(U"/C300/\u226A999")->Bit() == kActC);
    for (const char32_t* t : {U"", U"/", U"1", U"/A_010", U"/X010/\u226A050", U"/CS_A010/A_010_CS_110", U"/A010/abcdef050", U"/A010/\u226A05"}) assert(!ParseStory(t));
}

void Tables() {
    std::set<int> rows;
    std::set<std::string> ids;
    int first = 0;
    for (const auto& a : kAreas) {
        assert(ids.insert(a.id).second && a.group >= 0 && a.group < int(std::size(kAreaGroups)) && FindUi(a.icon) >= 0);
        assert(a.first == first && a.count > 0 && (a.parts == 1 || a.parts == 2));
        assert(a.base < 0 || (kAreas[a.base].base < 0 && std::strncmp(a.id, kAreas[a.base].id, std::strlen(kAreas[a.base].id)) == 0));
        first += a.count;
    }
    assert(first == int(std::size(kAreaRows)) && std::strcmp(kAreas[kWorldMap].id, "Z01") == 0);
    for (const int r : kAreaRows) assert(r < int(std::size(kRows)) && rows.insert(r).second);
    for (const auto& z : kZooms) assert(z.x > 0 && z.x < 1000 && z.y > 0 && z.y < 1000 && z.area > 0 && z.area < int(std::size(kAreas)) && z.flags[0]);
    for (const auto& w : kLevelWhen)
        for (const auto& s : w.spans) assert(s.from < s.to || (s.from == 0 && s.to == 0));
    for (const auto& s : kStoryPins) assert(s.pickup >= 0 && s.pickup < int(std::size(kPickups)) && s.acts > 0 && s.acts < 16);
    for (const char* name : {"zoom", "anchor", "arrow", "village", "hero"}) assert(FindUi(name) >= 0);
}

Progress Start() { return {ParseStory(U"/A010/\u226A050"), std::vector<bool>(std::size(kRows), false), std::vector<bool>(std::size(kZooms), false), std::vector<u64>(std::size(kZooms), 0)}; }

void Lists() {
    auto p = Start();
    const int village = Area("M01"), ruins = Area("M01_S1"), bastion = Area("M01_H"), tor = Area("D01"), city = Area("C01");
    const auto titles = Titles({{kAreas[kWorldMap].title_row, "World Map"}, {kAreas[village].title_row, "Village"}, {kAreas[tor].title_row, "The Rock - Base"},
                                {kAreas[city].title_row, "<LM_IfList(The City,the City)>"}, {kAreas[Area("M02")].title_row, "A Town - Gate"}});
    auto list = AreaList(titles, p, false);
    assert(list.size() == 1 && list[0].area == kWorldMap && list[0].text == "World Map"); // nothing visited: only the world map
    for (const char* r : {"M01_1F_01", "M01_1F_02", "D01_1F_01", "D01_3F_02", "D01_3F_03", "C01_1F_01", "M02_1F_01"}) p.rows[Row(r)] = true;
    list = AreaList(titles, p, false);
    std::vector<std::string> text;
    for (const auto& e : list) text.push_back((e.area < 0 ? "# " : "") + e.text);
    assert((text == std::vector<std::string>{"World Map", "# Towns and Castles", "The City", "A Town", "Village", "# Caves and Dungeons", "The Rock"}) ||
           (text == std::vector<std::string>{"World Map", "# Towns and Castles", "A Town", "The City", "Village", "# Caves and Dungeons", "The Rock"}));
    assert(AreaMaps(tor, p, false) == (std::vector<int>{Row("D01_1F_01"), Row("D01_3F_02")})); // one for each picture, only those seen
    assert(AreaMaps(tor, p, true).size() == 3);
    assert(AreaOfRow(Row("IDO_F01")) == Area("F01") && AreaOfRow(Row("IDO_F01_H")) == Area("F01_H")); // a well: the last floor of its area
    assert(AreaMaps(Area("F01"), p, true).back() == Row("IDO_F01"));
    const auto all = AreaList(titles, p, true);
    assert(all.size() > list.size() && all.size() <= 128); // gen_manifest.py MAX_AREAS

    // Cobblestone's three copies: the one of the present act, once seen
    assert(PresentCopy(village, p, false) == village && PresentCopy(bastion, p, true) == village);
    p.rows[Row("M01_S1_1F_01")] = true;
    assert(PresentCopy(village, p, false) == ruins);
    p.story = ParseStory(U"/B020/\u226A010");
    assert(PresentCopy(village, p, false) == ruins && PresentCopy(kWorldMap, p, false) == Area("Z01_H"));
    p.rows[Row("M01_H_1F_01")] = true;
    assert(PresentCopy(village, p, false) == bastion);
    p.story = ParseStory(U"/C030/\u226A010");
    assert(PresentCopy(village, p, false) == village && PresentCopy(kWorldMap, p, false) == kWorldMap);
    p.story.reset(); // not known: act 1
    assert(PresentCopy(village, p, false) == ruins);
    assert(AreaOfRow(Row("D01_3F_03")) == tor && AreaOfRow(-1) == -1);
    assert(TitleOf(titles, kAreas[city].title_row) == "The City" && TitleOf(titles, -1).empty());
}

void Elsewhere() {
    const auto count = [](const std::vector<Mark>& marks, int area, int kind, int place, Mark what) {
        int n = 0;
        for (const auto& pin : PagePins(int(kRows[kAreaRows[kAreas[area].first]].picture), kRows[kAreaRows[kAreas[area].first]].camera)) {
            const auto& p = kPickups[pin.pickup];
            n += p.kind == kind && (place < 0 || p.place == place) && marks[pin.pickup] == what;
        }
        return n;
    };
    const int village = Area("M01"), hotto = Area("M03");
    std::vector<bool> none(std::size(kPickups), false);
    auto now = MarksElsewhere(village, ParseStory(U"/A010/\u226A050"), none);
    // the same as the running game had there at this step
    assert(count(now, village, kChest, -1, Mark::kHere) == 3 && count(now, village, kSparkle, -1, Mark::kHere) == 4 && count(now, village, kPot, -1, Mark::kHere) == 17);
    assert(count(now, village, kService, -1, Mark::kHere) == 2);
    for (std::size_t i = 0; i < std::size(kPickups); ++i)
        if (kPickups[i].flag && std::strcmp(kPickups[i].flag, "/Treasure/M01_004") == 0) none[i] = true;
    now = MarksElsewhere(village, ParseStory(U"/A010/\u226A050"), none);
    assert(count(now, village, kChest, -1, Mark::kTaken) == 1 && count(now, village, kChest, -1, Mark::kHere) == 2);
    // its quest: marked once it can be had, by its giver; grey when finished
    int quest = 0;
    while (std::strcmp(kQuests[quest].id, "Q_010") != 0) ++quest;
    for (const auto& [state, mark] : std::map<int, Mark>{{kQuestUnknown, Mark::kNone}, {kQuestOpen, Mark::kHere}, {kQuestAchieved, Mark::kHere}, {kQuestDone, Mark::kTaken}}) {
        auto marks = now;
        std::vector<int> states(std::size(kQuests), kQuestUnknown);
        states[quest] = state;
        MarkQuests(marks, states);
        for (std::size_t i = 0; i < marks.size(); ++i)
            if (kPickups[i].kind == kQuest) assert(marks[i] == (kPickups[i].place == quest ? mark : Mark::kNone));
    }
    // towns whose shopkeepers are other people in every act: never two of the same shop in one spot (Hotto has two item shops)
    for (const char32_t* t : {U"/A060/\u226A010", U"/A110/\u226A010", U"/B100/\u226A010", U"/C010/\u226A010"})
        for (int a = 0; a < int(std::size(kAreas)); ++a) {
            const auto marks = MarksElsewhere(a, ParseStory(t), {});
            for (std::size_t i = 0; i < marks.size(); ++i)
                for (std::size_t j = i + 1; j < marks.size() && marks[i] == Mark::kHere && kPickups[i].kind == kService; ++j)
                    assert(marks[j] != Mark::kHere || kPickups[j].kind != kService || kPickups[i].place != kPickups[j].place ||
                           std::abs(kPickups[i].x - kPickups[j].x) + std::abs(kPickups[i].y - kPickups[j].y) > 300);
        }
    assert(count(MarksElsewhere(hotto, ParseStory(U"/A110/\u226A010"), {}), hotto, kService, -1, Mark::kHere) >= 4);
}

/// A made-up list of save flags in memory.
struct Game {
    std::map<u64, std::string> bytes;
    u64 next = 0x4000000000;
    void Put(u64 at, const void* p, std::size_t n) { bytes[at] = std::string(static_cast<const char*>(p), n); }
    template <class T> void Set(u64 at, T v) { Put(at, &v, sizeof v); }
    u64 New() { return next += 0x10000; }
    MemRead Reader() const {
        return [this](u64 at, void* out, std::size_t n) {
            auto it = bytes.upper_bound(at);
            if (it == bytes.begin() || at + n > (--it)->first + it->second.size()) return false;
            std::memcpy(out, it->second.data() + (at - it->first), n);
            return true;
        };
    }
};

void Read() {
    constexpr u64 Main = 0x7a00000000;
    Game g;
    const u64 engine = g.New(), instance = g.New(), manager = g.New(), groups = g.New(), table = g.New(), chunk = g.New();
    g.Set(Main + kGEngine, engine), g.Set(engine + 0xC90, instance), g.Set(instance + 0x108, manager), g.Set(Main + kGNames, table), g.Set(table, chunk);
    std::uint32_t names = 0;
    const auto group = [&](int kind, const std::vector<std::pair<std::string, std::u32string>>& flags) {
        const u64 at = g.New(), list = g.New();
        std::vector<SaveFlag> f;
        for (const auto& [name, value] : flags) {
            const u64 entry = g.New(), text = g.New();
            char e[0x10 + 64]{};
            const std::int32_t index = std::int32_t(++names << 1);
            std::memcpy(e, &index, 4), std::strcpy(e + 0x10, name.c_str());
            g.Put(entry, e, sizeof e), g.Set(chunk + 8 * names, entry), g.Put(text, value.c_str(), (value.size() + 1) * 4);
            f.push_back({names, 0, text, int(value.size()) + 1, 64, -1, 0});
        }
        g.Put(list, f.data(), f.size() * sizeof(SaveFlag));
        struct { u64 data; std::int32_t count, room; } a{list, int(f.size()), int(f.size())};
        g.Set(at + 0x34, kind), g.Put(at + 0x38, &a, sizeof a);
        return at;
    };
    const u64 all[3]{group(3, {{"x", U"1"}, {"x", U"/A010/\u226A050\u4E00\u6669\u660E\u3051\u305F\u5F8C\u226B"}}), group(4, {{"/Rura/Rura0008", U"0"}, {"/Rura/Rura0008_H", U"1"}, {"/Rura/Rura0001", U"0"}}),
                     group(13, {{"M01", U"t"}, {"M01_1F_01", U"t"}, {"M01_1F_02", U"f"}})};
    g.Put(groups, all, sizeof all);
    struct { u64 data; std::int32_t count, room; } a{groups, 3, 4};
    g.Put(manager + 0x60, &a, sizeof a);
    std::map<std::uint32_t, std::string> known;
    ProgressIndex index;
    for (int twice = 0; twice < 2; ++twice) {
        const auto p = ReadProgress(g.Reader(), Main, known, index);
        assert(p && p->story && p->story->Key() == 10050 && p->rows[Row("M01_1F_01")] && !p->rows[Row("M01_1F_02")]);
        assert(std::count(p->rows.begin(), p->rows.end(), true) == 1 && std::count(p->zooms.begin(), p->zooms.end(), true) == 1);
        assert(kAreas[kZooms[std::find(p->zooms.begin(), p->zooms.end(), true) - p->zooms.begin()].area].id == std::string("M01"));
        // the flag that is up gives the name to ask the helper about ("Rura0008_H", the second of its group), none for the others
        assert(p->zoom_flags.size() == p->zooms.size());
        for (std::size_t i = 0; i < p->zooms.size(); ++i) assert((p->zoom_flags[i] != 0) == p->zooms[i] && (!p->zooms[i] || p->zoom_flags[i] == 4));
    }
    const auto put = [&](const char* open, const char32_t* state, const char32_t* valid) {
        const u64 quests = group(6, {{std::string("/Quest/Progress_") + open, state}, {std::string("/Quest/IsValid_") + open, valid}, {"/Quest/Progress_Q_030", U"x"}});
        const u64 now[3]{quests, all[1], all[2]};
        g.Put(groups, now, sizeof now);
        QuestIndex at;
        const auto s = ReadQuests(g.Reader(), Main, known, at);
        assert(s && s->size() == std::size(kQuests));
        int found = 0;
        for (std::size_t i = 0; i < s->size(); ++i)
            if ((*s)[i]) assert(std::strcmp(kQuests[i].id, open) == 0), found = (*s)[i];
        return found;
    };
    assert(put("Q_010", U"0", U"f") == 0 && put("Q_010", U"1", U"f") == 0 && put("Q_010", U"1", U"t") == 0 && put("Q_010", U"2", U"f") == 0);
    assert(put("Q_010", U"2", U"t") == kQuestOpen && put("Q_600", U"3", U"f") == kQuestAccepted && put("Q_020", U"9", U"t") == kQuestAchieved && put("Q_020", U"10", U"t") == kQuestDone);
    g.Set(manager + 0x60, u64{0});
    assert(!ReadProgress(g.Reader(), Main, known, index));
}
} // namespace

int main() {
    Stories();
    Tables();
    Lists();
    Elsewhere();
    Read();
    std::puts("dq11 browse: ok");
}
