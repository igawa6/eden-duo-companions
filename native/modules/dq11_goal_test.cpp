// Host test for dq11_goal: which hint stands, from made-up save flags; its words; the way there.
#include "dq11_goal.h"
#include "dq11_items.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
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
int Goal(const char* id) {
    for (int i = 0; i < int(std::size(kGoals)); ++i)
        if (std::strcmp(kGoals[i].id, id) == 0) return i;
    assert(false);
    return -1;
}
int Row(const char* name) {
    for (int i = 0; i < int(std::size(kRows)); ++i)
        if (std::strcmp(kRows[i].row, name) == 0) return i;
    assert(false);
    return -1;
}

void Tables() {
    const std::string_view acts = "ASBC";
    std::set<std::string> ids;
    for (std::size_t i = 0; i < std::size(kGoals); ++i) {
        const auto& g = kGoals[i];
        assert(ids.insert(g.id).second && g.area >= -1 && g.area < int(std::size(kAreas)) && g.text_at + 4 < kGuideText.raw);
        assert(g.area < 0 || kAreas[g.area].base < 0);
        if (i == 0) continue;
        const auto a = acts.find(kGoals[i - 1].id[0]), b = acts.find(g.id[0]);
        assert(a < b || (a == b && std::strcmp(kGoals[i - 1].id, g.id) < 0)); // the story's order
    }
    std::set<u32> flags;
    for (std::size_t i = 0; i < std::size(kGoalSteps); ++i) assert(flags.insert(kGoalSteps[i].flag).second && (i == 0 || kGoalSteps[i - 1].chapter <= kGoalSteps[i].chapter));
    int alone = 0;
    for (const auto& g : kGoals) {
        assert(g.step >= -1 && g.step < int(std::size(kGoalSteps)) && g.need >= 0 && g.needs >= 0 && g.need + g.needs <= int(std::size(kGoalNeeds)));
        alone += g.step < 0;
    }
    for (const auto& n : kGoalNeeds) assert(((n.kind == 1 || n.kind == 2 || n.kind == 9) && n.id && !n.flag) || ((n.kind == 3 || n.kind == 5 || n.kind == 7) && !n.id && n.flag));
    for (const auto& n : kGoalNeeds) assert(n.kind != 9 || std::any_of(std::begin(kItems), std::end(kItems), [&](const auto& i) { return std::strcmp(i.id, n.id) == 0; }));
    for (const auto& f : kGoalsFirst) assert(f.goal == -1 || kGoals[f.goal].step == -1), alone -= f.goal >= 0;
    assert(alone == 0);
    for (const auto& w : kWays) {
        assert(w.from != w.to && kAreas[w.from].base < 0 && kAreas[w.to].base < 0 && w.pictures[0] >= 0);
        for (const int p : w.pictures) assert(p >= -1 && p < int(std::size(kPictures)));
    }
    assert(FindUi("goal") >= 0 && FindUi("quest") >= 0);
}

void Ways() {
    const int region = Area("F01"), city = Area("C01"), village = Area("M01"), tor = Area("D01"), slums = Area("M02");
    const int go = Goal("A010_00600"); // to the city
    assert(kGoals[go].area == city);
    assert(NextArea(region, go) == city && NextArea(village, go) == region && NextArea(tor, go) == village && NextArea(city, go) == -1);
    assert(NextArea(Area("F01_H"), go) == city); // another act's copy counts as the area
    const int flight = Goal("A030_01200"); // from the city to the village, but not by the front gate
    assert(kGoals[flight].area == village && kGoals[flight].gate_shut && NextArea(city, flight) == slums);
    assert(NextArea(-1, go) == -1 && NextArea(region, -1) == -1);
    int none = 0;
    while (kGoals[none].area >= 0) ++none;
    assert(NextArea(region, none) == -1);

    const auto& row = kRows[Row("F01_1F_01")];
    const auto spot = SpotFor(go, region, int(row.picture), row.camera, nullptr);
    const auto& c = kCameras[row.camera];
    assert(spot && std::abs(spot->x - ((11878 - double{c.cx}) / c.width + 0.5) * 1000) < 0.01 && std::abs(spot->y - (0.5 - (26971 - double{c.cy}) / c.width) * 1000) < 0.01);
    assert(!SpotFor(go, city, int(kRows[Row("C01_1F_01")].picture), kRows[Row("C01_1F_01")].camera, nullptr)); // he is there
    assert(!SpotFor(go, region, int(row.picture) + 40, row.camera, nullptr) && !SpotFor(go, region, int(row.picture), -1, nullptr) && !SpotFor(none, region, int(row.picture), row.camera, nullptr));
    const auto world = SpotFor(go, kWorldMap, 0, 0, nullptr);
    assert(world && world->x > 0 && world->x < 1000);
    // two ways lead from the region to the coast: the nearer one
    const int coast = Goal("A050_00450");
    assert(kGoals[coast].area == Area("F04"));
    const auto any = SpotFor(coast, region, int(row.picture), row.camera, nullptr);
    assert(any);
    std::set<std::pair<double, double>> seen;
    for (double x = 0; x <= 1000; x += 100)
        for (double y = 0; y <= 1000; y += 100) {
            const double at[2]{x, y};
            const auto s = SpotFor(coast, region, int(row.picture), row.camera, at);
            seen.insert({s->x, s->y});
        }
    assert(seen.size() == 2);
}

void Words() {
    std::vector<u8> t(kGuideText.raw, 0);
    const auto put = [&](int goal, const char* s) {
        const std::int32_t n = std::int32_t(std::strlen(s)) + 1;
        std::memcpy(&t[kGoals[goal].text_at], &n, 4), std::memcpy(&t[kGoals[goal].text_at + 4], s, std::size_t(n));
    };
    put(0, "Go north."), put(2, "Ask <pc> twice."), put(4, "Odd <thing(1)>.");
    const auto s = GoalTexts(t);
    assert(s.size() == std::size(kGoals) && s[0] == "Go north." && s[2] == "Ask the hero twice." && s[4].empty() && s[6].empty());
    assert(GoalTexts({}).size() == std::size(kGoals));
}

/// Made-up save flags in memory.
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

/// A one-character name with this key (each step of FlagKey can be undone).
std::u32string Named(u32 key) {
    u32 inverse = 1;
    for (int i = 0; i < 5; ++i) inverse *= 2 - 0x01000193 * inverse;
    const std::u32string s(1, char32_t(key * inverse ^ 0x811C9DC5));
    assert(FlagKey(s) == key);
    return s;
}
using Up = std::vector<std::pair<int, std::u32string>>; ///< kind, name

int Standing(int step, const Up& others, GoalPlace place = {"F01", "F01_1F_01"}, std::set<std::string_view> bag = {}, bool narrow = false) {
    constexpr u64 Main = 0x7a00000000;
    Game g;
    const u64 engine = g.New(), instance = g.New(), manager = g.New(), groups = g.New(), table = g.New(), chunk = g.New();
    g.Set(Main + kGEngine, engine), g.Set(engine + 0xC90, instance), g.Set(instance + 0x108, manager), g.Set(Main + kGNames, table), g.Set(table, chunk);
    std::map<int, std::vector<SaveFlag>> f{{3, {}}, {5, {}}, {7, {}}, {14, {}}};
    std::uint32_t names = 0;
    const auto add = [&](int kind, const std::u32string& name, const std::u32string& value) {
        const u64 entry = g.New(), text = g.New();
        std::string e(0x10 + (narrow && kind != 5 && kind != 3 ? (name.size() + 8) / 8 * 8 : (name.size() * 4 + 11) / 8 * 8), '\0'); // to the entry's last word, no further
        const bool wide = !(narrow && kind != 5 && kind != 3);
        const std::int32_t index = std::int32_t(++names << 1 | std::uint32_t(wide));
        std::memcpy(e.data(), &index, 4);
        for (std::size_t i = 0; i < name.size(); ++i)
            if (wide) std::memcpy(&e[0x10 + 4 * i], &name[i], 4); else e[0x10 + i] = char(name[i]);
        g.Put(entry, e.data(), e.size()), g.Set(chunk + 8 * names, entry), g.Put(text, value.c_str(), (value.size() + 1) * 4);
        f[kind].push_back({names, 0, text, int(value.size()) + 1, 64, -1, 0});
    };
    add(3, U"Other", U"x"), add(3, Named(kGoalStep), step < 0 ? U"" : Named(kGoalSteps[step].flag));
    for (int s = 0; s < int(std::size(kGoalSteps)); ++s) add(5, Named(kGoalSteps[s].flag), s <= step && kGoalSteps[s].chapter == kGoalSteps[step].chapter ? U"t" : U"f");
    add(7, U"/CS_X", U"t"), add(14, U"Other", U"1");
    for (const auto& [kind, name] : others) add(kind, name, kind == 14 ? U"2" : U"t");
    std::vector<u64> all;
    for (const auto& [kind, list] : f) {
        const u64 group = g.New(), at = g.New();
        struct { u64 data; std::int32_t count, room; } a{at, int(list.size()), int(list.size())};
        g.Put(at, list.data(), list.size() * sizeof(SaveFlag)), g.Set(group + 0x34, kind), g.Put(group + 0x38, &a, sizeof a), all.push_back(group);
    }
    struct { u64 data; std::int32_t count, room; } b{groups, int(all.size()), 8};
    g.Put(groups, all.data(), all.size() * 8), g.Put(manager + 0x60, &b, sizeof b);
    GoalIndex index;
    const auto carries = [&](std::string_view id) { return bag.contains(id); };
    const auto first = ReadGoal(g.Reader(), Main, index, place, carries), again = ReadGoal(g.Reader(), Main, index, place, carries);
    assert(first && first == again);
    g.Set(manager + 0x60, u64{0});
    assert(!ReadGoal(g.Reader(), Main, index, place, carries));
    return *first;
}

void Standings() {
    const auto step = [](const char* id) { return kGoals[Goal(id)].step; };
    const std::u32string looked = U"A030_01100";
    const int met = step("A030_01100");
    // as in the running game: the step alone names the hint, and what he has looked at says nothing
    assert(Standing(met, {}) == Goal("A030_01100") && Standing(met, {{14, looked}, {14, U"A020_01100"}}) == Goal("A030_01100"));
    // the same step in the city or its slums; the area counts, not the map row; whichever way the names are written
    assert(Standing(met, {}, {"C01", "C01_1F_01"}) == Goal("A030_01200") && Standing(met, {}, {"m02", "M02_1F_01"}) == Goal("A030_01200") && Standing(met, {}, {"C01_01", "C01_01_1F_01"}) == Goal("A030_01100"));
    // a cutscene seen, with the names narrow as in the game, or wide
    for (const bool narrow : {true, false}) assert(Standing(met, {{7, U"/CS_A030/A_030_CS_031"}}, {"C01", ""}, {}, narrow) == Goal("A030_01400"));
    assert(Standing(step("A010_00100"), {}) == -1 && Standing(step("A010_00100"), {{7, U"/cs_a010/A_010_cs_040"}}) == Goal("A010_00100"));
    // a map row; what he carries, all of it
    assert(kGoalNeeds[kGoals[Goal("B100_00400")].need].kind == 2 && Standing(step("B100_00400"), {}, {"D16", "D16_3F_01"}) == Goal("B100_00400") && Standing(step("B100_00400"), {}, {"D16_3F_01", "D16"}) != Goal("B100_00400"));
    const std::set<std::string_view> five{"I_S_001", "I_S_002", "I_S_003", "I_S_004", "I_S_005"};
    auto six = five;
    six.insert("I_S_006");
    assert(Standing(step("A170_01470"), {}, {}, six) == Goal("A170_01470") && Standing(step("A170_01470"), {}, {}, five) != Goal("A170_01470"));
    // a step without a hint of its own: the one before in the chapter, never one of another chapter
    for (int s = 1; s < int(std::size(kGoalSteps)); ++s) {
        const int g = Standing(s, {}, {}, {});
        assert(g == -1 || (kGoals[g].step <= s && kGoalSteps[kGoals[g].step].chapter == kGoalSteps[s].chapter));
        if (s > 60) break;
    }
    assert(Standing(-1, {}) == -1);
    // an exception stands until he has looked at it, or until the flag asked for before it is up
    const int cave = Goal("A050_01000");
    assert(kGoals[cave].step == -1);
    const Up seen{{7, U"/CS_A050/A_050_CS_010"}};
    assert(Standing(met, seen) == cave);
    auto twice = seen, later = seen;
    twice.push_back({14, U"A050_01000"}), later.push_back({7, U"/CS_A050/A_050_CS_040"});
    assert(Standing(met, twice) == Goal("A030_01100") && Standing(met, later) == Goal("A030_01100"));
}
} // namespace

int main() {
    Tables();
    Ways();
    Words();
    Standings();
    std::vector<Mark> marks(std::size(kPickups), Mark::kHere);
    assert(OpenQuests(marks) == 61 && OpenQuests({}) == 0);
    std::puts("dq11 goal: ok");
}
