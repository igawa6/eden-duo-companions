// Host test for dq11_goal: which hint stands, from made-up save flags; its words; the way there.
#include "dq11_goal.h"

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

int Standing(const std::vector<std::pair<std::string, std::u32string>>& flags) {
    constexpr u64 Main = 0x7a00000000;
    Game g;
    const u64 engine = g.New(), instance = g.New(), manager = g.New(), groups = g.New(), table = g.New(), chunk = g.New(), group = g.New(), list = g.New();
    g.Set(Main + kGEngine, engine), g.Set(engine + 0xC90, instance), g.Set(instance + 0x108, manager), g.Set(Main + kGNames, table), g.Set(table, chunk);
    std::vector<SaveFlag> f;
    std::uint32_t names = 0;
    for (const auto& [name, value] : flags) {
        const u64 entry = g.New(), text = g.New();
        char e[0x10 + 64]{};
        const std::int32_t index = std::int32_t(++names << 1);
        std::memcpy(e, &index, 4), std::strcpy(e + 0x10, name.c_str());
        g.Put(entry, e, sizeof e), g.Set(chunk + 8 * names, entry), g.Put(text, value.c_str(), (value.size() + 1) * 4);
        f.push_back({names, 0, text, int(value.size()) + 1, 64, -1, 0});
    }
    g.Put(list, f.data(), f.size() * sizeof(SaveFlag));
    struct { u64 data; std::int32_t count, room; } a{list, int(f.size()), int(f.size())}, b{groups, 1, 4};
    g.Set(group + 0x34, 14), g.Put(group + 0x38, &a, sizeof a), g.Set(groups, group), g.Put(manager + 0x60, &b, sizeof b);
    std::map<std::uint32_t, std::string> known;
    GoalIndex index;
    const auto first = ReadGoal(g.Reader(), Main, known, index), again = ReadGoal(g.Reader(), Main, known, index);
    assert(first && first == again);
    g.Set(manager + 0x60, u64{0});
    assert(!ReadGoal(g.Reader(), Main, known, index));
    return *first;
}
} // namespace

int main() {
    Tables();
    Ways();
    Words();
    assert(Standing({{"A010_00400", U"2"}, {"B010_00100", U"f"}, {"A010_00600", U"2"}, {"A010_00500", U"1"}, {"Other", U"1"}}) == Goal("A010_00600")); // (as in the running game)
    assert(Standing({{"S020_00300", U"1"}, {"A010_00400", U"2"}}) == Goal("S020_00300") && Standing({{"A010_00400", U"f"}, {"A010_00500", U"0"}}) == -1);
    std::vector<Mark> marks(std::size(kPickups), Mark::kHere);
    assert(OpenQuests(marks) == 61 && OpenQuests({}) == 0);
    std::puts("dq11 goal: ok");
}
