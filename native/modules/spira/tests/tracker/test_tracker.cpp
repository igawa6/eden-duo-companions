#include "tracker/tracker.h"

#include <cassert>
#include <climits>
#include <cstring>
#include <iterator>

namespace {
using namespace spira::tracker;

void check_text(const char* value, std::size_t limit) {
    assert(value && *value && std::strlen(value) <= limit);
    for (; *value; ++value) assert(*value >= ' ' && *value <= '~');
}

void check_catalog(bool x2, const int (&sizes)[max_groups]) {
    assert(groups(x2) == max_groups);
    for (int index = 0; index < groups(x2); ++index) {
        const auto& g = group(x2, index);
        check_text(g.name, 21);
        assert(g.items && g.size == sizes[index] && g.size <= max_items);
        const Flags all = mask(g);
        assert(all == (Flags{1} << g.size) - 1);
        assert(count(g, ~Flags{0}) == g.size);
        assert(count(g, ~all) == 0);
        assert(!checked(g, all, -1) && !checked(g, all, g.size));
        assert(next(g, -1, 1) == 0 && next(g, -1, -1) == g.size - 1);
        assert(next(g, 0, -1) == g.size - 1 && next(g, g.size - 1, 1) == 0);
        assert(next(g, 0, 1, all, true) == -1);
        assert(next(g, -1, -1, all, true) == -1);
        for (int i = 0; i < g.size; ++i) {
            check_text(g.items[i].name, 29);
            check_text(g.items[i].hint, 75);
            for (int j = 0; j < i; ++j) {
                assert(std::strcmp(g.items[j].name, g.items[i].name) != 0);
            }
            const auto bit = Flags{1} << i;
            assert(checked(g, bit, i) && !checked(g, ~bit, i));
            assert(count(g, bit) == 1 && count(g, ~bit) == g.size - 1);
            assert(next(g, i, 1, all) == (i + 1) % g.size);
            assert(next(g, i, -1, all) == (i + g.size - 1) % g.size);
            for (int start = -1; start < g.size; ++start) {
                assert(next(g, start, 1, ~bit, true) == i);
                assert(next(g, start, -1, ~bit, true) == i);
            }
        }
    }
}

void check_live_layout() {
    constexpr const char* roman[] = {
        "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X",
        "XI", "XII", "XIII", "XIV", "XV", "XVI", "XVII", "XVIII", "XIX", "XX",
        "XXI", "XXII", "XXIII", "XXIV", "XXV", "XXVI",
    };
    const auto& primers = group(false, primer_group);
    assert(primer_group == 1 && primers.size == static_cast<int>(std::size(roman)));
    for (int i = 0; i < primers.size; ++i) {
        const auto n = std::strlen(roman[i]);
        assert(std::strncmp(primers.items[i].name, roman[i], n) == 0);
        assert(primers.items[i].name[n] == ' ');
    }
    constexpr const char* order[] = {
        "Gunner", "Gun Mage", "Alchemist", "Warrior", "Samurai", "Dark Knight",
        "Berserker", "Songstress", "Black Mage", "White Mage", "Thief", "Trainer",
        "Lady Luck", "Mascot", "Floral Fallal", "Machina Maw", "Full Throttle",
        "Psychic", "Festivalist",
    };
    const auto& jobs = group(true, dressphere_group);
    assert(dressphere_group == 1 && jobs.size == static_cast<int>(std::size(order)));
    for (int i = 0; i < jobs.size; ++i) {
        assert(std::strcmp(jobs.items[i].name, order[i]) == 0);
    }
}

void check_milestones() {
    const auto& route = group(false, 0);
    constexpr int starts[] = {
        42, 114, 228, 294, 372, 425, 734, 802, 961, 1040, 1104, 1300,
        1400, 1485, 1700, 1800, 1950, 2120, 2220, 2275, 2505, 2585,
        2635, 2900, 2970, 3205, 3300,
    };
    assert(route.size == int(std::size(starts)) + 1);
    for (int i = 0; i < route.size - 1; ++i) {
        const auto before = milestones(false, starts[i] - 1, 5);
        const auto after = milestones(false, starts[i], -1);
        assert(count(route, before) == i && !checked(route, before, i));
        assert(after == (before | (Flags{1} << i)));
    }
    assert(!milestones(false, INT_MIN, 5) && !milestones(false, 0, 5));
    assert(!milestones(false, 3401, 5) && !milestones(false, INT_MAX, 5));
    assert(!checked(route, milestones(false, 3400, 1), 27));
    assert(milestones(false, 2610, -1) == milestones(false, 2585, -1));
    assert(milestones(false, 42, -1) == 1);  // Reloading an earlier save removes later evidence.

    const auto& chapters = group(true, 0);
    constexpr int finished[] = {
        1,1,1,1,0,0,0,0,1,1, 2,2,2,2, 0,3,0,0,3, 0,4,4, 0,0,0,
    };
    assert(chapters.size == int(std::size(finished)));
    for (int ch = 1; ch <= 5; ++ch) {
        const auto observed = milestones(true, -1, ch);
        assert(observed == milestones(true, 3400, ch) && !(observed & ~mask(chapters)));
        for (int i = 0; i < chapters.size; ++i) {
            const bool expected = finished[i] != 0 && finished[i] < ch;
            assert(checked(chapters, observed, i) == expected);
        }
    }
    assert(!milestones(true, 3300, 0) && !milestones(true, 3300, -1));
    assert(!milestones(true, 3300, 6) && !milestones(true, 3300, INT_MAX));
    assert(!milestones(true, 3300, 1));  // A fresh playthrough starts in chapter one.
}

void check_boundaries() {
    constexpr Item items[max_items] = {};
    const auto bad = [](const Group& g) {
        assert(!mask(g) && !count(g, ~Flags{0}) && !checked(g, ~Flags{0}, 0));
        assert(next(g, -1, 1) == -1 && next(g, -1, -1) == -1);
    };
    bad(group(false, INT_MIN));
    bad(group(true, groups(true)));
    bad(group(false, INT_MAX));
    bad({"", items, -1});
    bad({"", nullptr, 1});
    bad({"", items, max_items + 1});
    bad({"", items, INT_MAX});

    const Group one = {"", items, 1};
    assert(next(one, 0, -1) == 0 && next(one, 0, 1) == 0);
    assert(next(one, -1, 1, 1, true) == -1);
    const Group full = {"", items, max_items};
    const auto high = Flags{1} << (max_items - 1);
    assert(checked(full, high, max_items - 1) && count(full, high) == 1);
    assert(count(full, ~Flags{0}) == max_items);
    assert(!checked(full, ~Flags{0}, INT_MIN) && !checked(full, ~Flags{0}, INT_MAX));
    assert(next(full, 0, -1, high, true) == max_items - 2);
    assert(next(full, max_items - 1, 1, 3, true) == 2);
    assert(next(full, INT_MIN, -1) == -1 && next(full, INT_MAX, 1) == -1);
    assert(next(full, max_items, 1) == -1);
    assert(next(full, 0, 0) == -1 && next(full, 0, -2) == -1);
}
}  // namespace

int main() {
    check_catalog(false, {28, 26, 24, 16, 10, 13, 10, 12});
    check_catalog(true, {25, 19, 11, 10, 15, 8, 16, 7});
    check_live_layout();
    check_milestones();
    check_boundaries();
}
