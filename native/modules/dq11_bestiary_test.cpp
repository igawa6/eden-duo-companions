// Host test for dq11_bestiary: made-up tables, a made-up save in made-up memory, and the generated table.
#include "dq11_bestiary.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <set>

using namespace dq11;

namespace {
constexpr u64 kMain = 0x7a00000000;
constexpr int kCount = static_cast<int>(std::size(kMonsters));

struct Game {
    std::map<u64, std::vector<u8>> at; // start -> contents
    u64 next = 0x4000000000, table, chunk, save;
    std::uint32_t names = 0;
    Game() : table(Room(0x100)), chunk(Room(0x10000)), save(Room(0x400)) {
        const u64 engine = Room(0x1000), instance = Room(0x1000);
        Set(Room(8, kMain + kGNames), table), Set(table, chunk), Set(Room(8, kMain + kGEngine), engine), Set(engine + 0xC90, instance), Set(instance + 0x100, save);
    }
    u64 Room(std::size_t size, u64 where = 0) {
        if (!where) where = next += 0x100000;
        at[where].resize(size);
        return where;
    }
    void Write(u64 a, const void* p, std::size_t n) {
        const auto it = std::prev(at.upper_bound(a));
        assert(a + n <= it->first + it->second.size());
        std::memcpy(it->second.data() + (a - it->first), p, n);
    }
    template <class T> void Set(u64 a, T v) { Write(a, &v, sizeof v); }
    std::uint32_t Name(const std::string& text) {
        const std::uint32_t i = ++names;
        const u64 entry = Room(0x10 + 64);
        Set(entry, std::int32_t(i << 1)), Write(entry + 0x10, text.c_str(), text.size()), Set(chunk + 8 * i, entry);
        return i;
    }
    void Counts(u64 where, const std::vector<std::pair<std::string, int>>& all) {
        const u64 data = Room(24 * all.size() + 8);
        for (std::size_t i = 0; i < all.size(); ++i) Set(data + 24 * i, Name(all[i].first)), Set(data + 24 * i + 8, all[i].second);
        Set(where, data), Set(where + 8, static_cast<int>(all.size())), Set(where + 12, static_cast<int>(all.size()));
    }
    MemRead Reader() const {
        return [this](u64 a, void* out, std::size_t n) {
            auto it = at.upper_bound(a);
            if (it == at.begin()) return false;
            --it;
            if (a + n > it->first + it->second.size()) return false;
            std::memcpy(out, it->second.data() + (a - it->first), n);
            return true;
        };
    }
};

void Stats() {
    const auto& k = kMonsters[3];
    std::vector<u8> table(k.row_at + 400), drops(k.drop_at + 60);
    const auto put = [](std::vector<u8>& to, std::size_t at, auto v) { std::memcpy(to.data() + at, &v, sizeof v); };
    assert(!StatsOf(table, drops, 3)); // no family
    table[k.row_at + 92] = 2, put(table, k.row_at + 153, 42);
    for (const auto& [at, v] : {std::pair{93, 5}, {105, 41}, {109, 3}, {113, 12}, {125, 20}, {129, 18}}) put(table, k.row_at + std::size_t(at), v);
    for (int e = 0; e < kElements; ++e) put(table, k.row_at + 161 + 4 * std::size_t(e), e == 0 ? 125.f : 100.f);
    for (const auto& [at, v] : {std::pair{12, 7}, {20, 8}, {32, 16}, {44, 64}}) put(drops, k.drop_at + std::size_t(at), v);
    const auto s = StatsOf(table, drops, 3);
    assert(s && std::string(kFamilies[s->family]) == "Dragon" && s->level == 5 && s->hp == 41 && s->mp == 3 && s->agility == 12 && s->attack == 20 && s->defence == 18);
    assert(s->exp == 7 && s->gold == 8 && s->common_odds == 16 && s->rare_odds == 64 && s->takes[0] == 125 && s->takes[6] == 100);
    // files that are cut off or not as expected
    assert(!StatsOf(std::span(table).first(k.row_at + 100), drops, 3) && !StatsOf(table, std::span(drops).first(k.drop_at + 40), 3) && !StatsOf({}, {}, 3));
    assert(!StatsOf(table, drops, -1) && !StatsOf(table, drops, kCount));
    put(table, k.row_at + 153, 41);
    assert(!StatsOf(table, drops, 3));
}

void Beaten() {
    Game g;
    std::map<std::uint32_t, std::string> names;
    assert(ReadBeaten(g.Reader(), kMain, names)); // nothing beaten
    int variant = -1; // one that the book has under a variant's id
    for (int i = 0; i < kCount && variant < 0; ++i)
        if (std::strlen(kMonsters[i].id) > 9) variant = i;
    std::vector<std::pair<std::string, int>> kinds{{kMonsters[2].id, 3}, {kMonsters[5].id, 1}, {"M999_E999", 4}, {kMonsters[7].id, 0}}, variants{{std::string(kMonsters[2].id) + "_S01", 2}};
    if (variant >= 0) variants.push_back({kMonsters[variant].id, 6});
    g.Counts(g.save + 0x390, kinds), g.Counts(g.save + 0x340, variants);
    const auto b = ReadBeaten(g.Reader(), kMain, names);
    assert(b && static_cast<int>(b->size()) == kCount && (*b)[2] == 3 && (*b)[5] == 1 && (*b)[7] == 0 && (*b)[0] == 0);
    assert(variant < 0 || (*b)[static_cast<std::size_t>(variant)] == 6);
    g.Set(g.save + 0x398, 100000); // not a list
    assert(!ReadBeaten(g.Reader(), kMain, names));
    assert(!ReadBeaten([](u64, void*, std::size_t) { return false; }, kMain, names));
}

void Lists() {
    std::vector<int> beaten(kCount);
    beaten[1] = 5, beaten[4] = 9, beaten[8] = 5;
    std::vector<u8> families(kCount, 0);
    families[1] = 3, families[4] = 1, families[8] = 1;
    assert((ListBook(beaten, kInOrder, families) == std::vector<int>{1, 4, 8}));
    assert((ListBook(beaten, kByFamily, families) == std::vector<int>{4, 8, 1}));
    assert((ListBook(beaten, kByFamily, {}) == std::vector<int>{1, 4, 8}));
    assert((ListBook(beaten, kMostBeaten, families) == std::vector<int>{4, 1, 8}));
    const auto named = ListBook(beaten, kByName, families);
    assert(named.size() == 3 && std::is_sorted(named.begin(), named.end(), [](int a, int b) { return kMonsters[a].by_name < kMonsters[b].by_name; }));
    assert(ListBook(std::vector<int>(kCount), kInOrder, families).empty() && ListBook({}, kInOrder, families).empty());
}

void Elements() {
    assert(ElementValue(100) == "\xE2\x80\x93" && ElementValue(125) == "+25%" && ElementValue(50) == "-50%" && ElementValue(0) == "Immune" && ElementValue(1) == "-99%");
}

void Table() {
    std::set<std::string> ids;
    std::set<int> by_name;
    for (int i = 0; i < kCount; ++i) {
        const auto& k = kMonsters[i];
        assert(ids.insert(k.id).second && by_name.insert(k.by_name).second);
        assert(k.common == kNoItem || (k.common >= 0 && k.common < static_cast<int>(std::size(kItems))));
        assert(k.rare == kNoItem || (k.rare >= 0 && k.rare < static_cast<int>(std::size(kItems))));
        assert(k.first + std::size_t(k.lives[0]) + k.lives[1] + k.lives[2] <= std::size(kLivesIn));
        std::size_t before = 0;
        for (int acts = 0; acts <= 3; ++acts) {
            const auto p = PlacesOf(i, acts);
            assert(p.size() >= before && std::set<int>(p.begin(), p.end()).size() == p.size());
            for (const int at : p) assert(at >= 0 && at < static_cast<int>(std::size(kPlaceTitleAt)));
            before = p.size();
        }
        assert(PlacesOf(i, 0).empty());
    }
    assert(PlacesOf(-1, 3).empty() && PlacesOf(kCount, 3).empty());
}
} // namespace

int main() {
    Stats(), Beaten(), Lists(), Elements(), Table();
    std::puts("dq11_bestiary: ok");
}
