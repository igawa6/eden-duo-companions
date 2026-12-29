// Host test for dq11_battle: a made-up fight in made-up memory, and the tables.
#include "dq11_battle.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>

#include "dq11_party.h"
#include "dq11_ui.h"

using namespace dq11;

namespace {
constexpr u64 kMain = 0x7a00000000;

struct Game {
    std::map<u64, std::vector<u8>> at; // start -> contents
    u64 next = 0x4000000000, table, chunk;
    std::uint32_t names = 0;
    Game() : table(Room(0x100)), chunk(Room(0x1000)) { Set(Room(8, kMain + kGNames), table), Set(table, chunk); }
    u64 Room(std::size_t size, u64 where = 0) {
        if (!where) where = next += 0x10000;
        at[where].resize(size);
        return where;
    }
    std::vector<u8>& Holder(u64 a, std::size_t n, u64* start) {
        auto it = std::prev(at.upper_bound(a));
        assert(a + n <= it->first + it->second.size());
        *start = it->first;
        return it->second;
    }
    void Write(u64 a, const void* p, std::size_t n) {
        u64 start = 0;
        auto& bytes = Holder(a, n, &start);
        std::memcpy(bytes.data() + (a - start), p, n);
    }
    template <class T> void Set(u64 a, T v) { Write(a, &v, sizeof v); }
    void List(u64 a, u64 data, int count) { Set(a, data), Set(a + 8, count), Set(a + 12, count); }
    std::uint32_t Name(const char* text) {
        const std::uint32_t i = ++names;
        const u64 entry = Room(0x10 + 64);
        Set(entry, std::int32_t(i << 1)), Write(entry + 0x10, text, std::strlen(text)), Set(chunk + 8 * i, entry);
        return i;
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

struct Fight : Game {
    u64 objects, status, result, fighters, turns, manager, save, actors, level, infos, order, beaten, pawn, controller;
    std::vector<u64> who, info;
    Fight() {
        const u64 engine = Room(0x1000), instance = Room(0x1000), players = Room(8), player = Room(0x100), ctl = Room(0x400);
        controller = ctl, pawn = Room(0x100);
        level = Room(0x100), actors = Room(8 * 8), manager = Room(0x600), status = Room(0x100), result = Room(0x100), fighters = Room(0x100), turns = Room(0x100), save = Room(0x400);
        objects = Room(24 * 64), infos = Room(8 * 16), order = Room(12 * 16), beaten = Room(24 * 8);
        Set(Room(8, kMain + kGEngine), engine), Set(Room(8, kMain + kObjects), objects);
        Set(engine + 0xC90, instance), Set(instance + 0x48, players), Set(players, player), Set(player + 0x40, controller), Set(controller + 0x3A0, pawn), Set(pawn + 0x20, level), Set(instance + 0x100, save);
        const u64 other = Room(0x40), cls = Room(0x40), rock = Room(0x40);
        Set(cls + 0x18, Name("BP_BattleManager_C")), Set(other + 0x18, Name("BP_Rock_C")), Set(rock + 0x10, other), Set(manager + 0x10, cls), Set(manager + 0x20, level), Listed(manager, 60);
        Set(actors + 8, rock), Set(actors + 16, manager), List(level + 0xB0, actors, 3); // (the first was removed)
        Set(manager + 0x4C0, status), Set(manager + 0x4C8, result), Set(manager + 0x4D0, fighters), Set(manager + 0x4F0, turns);
        List(fighters + 0x38, infos, 0), List(save + 0x390, beaten, 0);
    }
    /// In the game's list of objects, at `index`.
    void Listed(u64 object, int index) { Set(object + 0xC, index), Set(objects + 24 * u64(index), object); }
    void Text4(u64 at, const char* s) {
        std::vector<std::uint32_t> t(s, s + std::strlen(s) + 1);
        const u64 text = Room(t.size() * 4);
        Write(text, t.data(), t.size() * 4), List(at, text, static_cast<int>(t.size()));
    }
    /// Another fighter; its number.
    int Add(const char* name, bool foe, int hp, int most, const char* id = nullptr) {
        const int i = static_cast<int>(who.size());
        const u64 c = Room(0x670), in = Room(0x60);
        Set(c + 0x72, u8(foe ? 2 : 1)), Set(c + 0x75, u8(foe ? 51 : 0)), Set(c + 0x78, 5), Set(c + 0x7C, hp), Set(c + 0x80, 3), Set(c + 0xA0, most), Set(c + 0xA4, 4), Text4(c + 0x60, name);
        if (id) Set(c + 0x650, Name(id));
        Set(objects + 24 * u64(i + 1), c), Set(objects + 24 * u64(i + 1) + 16, 100 + i), Set(in + 0x38, i + 1), Set(in + 0x3C, 100 + i);
        who.push_back(c), info.push_back(in), Set(infos + 8 * u64(i), in), List(fighters + 0x38, infos, i + 1);
        return i;
    }
    void Status(int fighter, const std::vector<std::pair<const char*, int>>& all) {
        const u64 holder = Room(0x60), list = Room(8 * 16);
        for (std::size_t i = 0; i < all.size(); ++i) {
            const u64 s = Room(0x100);
            Set(s + 0x38, Name(all[i].first)), Set(s + 0xEC, all[i].second), Set(list + 8 * i, s);
        }
        Set(who[static_cast<std::size_t>(fighter)] + 0x360, holder), List(holder + 0x38, list, static_cast<int>(all.size()));
    }
    void Turns(int now, const std::vector<int>& next) {
        Set(turns + 0x34, now < 0 ? -1 : now + 1), Set(turns + 0x38, now < 0 ? 0 : 100 + now);
        for (std::size_t i = 0; i < next.size(); ++i) Set(order + 12 * i, next[i] + 1), Set(order + 12 * i + 4, 100 + next[i]);
        List(turns + 0x50, order, static_cast<int>(next.size()));
    }
    void Flags(std::array<u8, 6> f) { Write(status + 0x34, f.data(), f.size()); }
};

void Reads() {
    Fight w;
    std::map<std::uint32_t, std::string> names;
    BattlePlace place;
    assert(FindBattle(w.Reader(), kMain, names, place) && place.manager == w.manager);
    assert(!ReadBattle(w.Reader(), kMain, names, place)); // none is going on
    const int hero = w.Add("Hero", false, 16, 33), a = w.Add("Slime", true, 4, 15, "M005_E001_S01"), b = w.Add("Slime", true, 12, 12, "M005_E001"), c = w.Add("Imp", true, 9, 9, "M999_E001");
    w.Set(w.who[0] + 0x5EC + 4 * kMaxHp, 37), w.Set(w.who[0] + 0x5EC + 4 * kMaxMp, 19);
    w.Set(w.who[1] + 0xCC, 7), w.Set(w.who[1] + 0xD0, 10);
    const u64 takes = w.Room(42 * 4);
    for (int i = 0; i < 42; ++i) w.Set(takes + 4 * u64(i), i == 1 ? 125.0f : i == 5 ? 75.0f : 100.0f);
    w.List(w.who[1] + 0x1C8, takes, 42);
    w.Status(hero, {{"Doku", 21}, {"Nemuri", -1}, {"NoSuchStatus", 3}}), w.Status(a, {{"MitoreruHantei", -1}, {"Nemuri", 2}, {"Nemuri", 2}, {"Doku", -1}});
    const std::uint32_t kind = w.Name("M005_E001");
    w.Set(w.beaten, kind), w.Set(w.beaten + 8, 13), w.List(w.save + 0x390, w.beaten, 1);
    const u64 pep = w.Room(0x38);
    w.Set(pep + 0x34, 43.5f), w.Set(w.who[0] + 0x368, pep), w.Set(w.who[1] + 0x368, pep);
    w.Turns(hero, {b, a, 20}), w.Set(w.status + 0x64, 2);
    w.Flags({1, 1, 1, 0, 0, 0});
    assert(!ReadBattle(w.Reader(), kMain, names, place)); // the monsters are not there yet
    w.Flags({1, 1, 1, 1, 1, 0});
    auto f = ReadBattle(w.Reader(), kMain, names, place);
    assert(f && f->foes.size() == 3 && f->friends.size() == 1 && f->round == 2 && !f->over && !f->won);
    const auto& h = f->friends[0];
    assert(h.who == 0 && h.name == "Hero" && h.hp == 16 && h.max_hp == 37 && h.max_mp == 19 && h.signs.size() == 1 && std::strcmp(kUi[h.signs[0]].name, "oes-Doku") == 0);
    assert(h.pep == 43 && !h.pepped && f->foes[0].pep == -1);
    const auto& s = f->foes[0];
    assert(s.name == "Slime A" && f->foes[1].name == "Slime B" && f->foes[2].name == "Imp" && s.hp == 4 && s.max_hp == 15 && s.exp == 7 && s.gold == 10);
    assert(s.takes[0] == 125 && s.takes[1] == 100 && s.takes[4] == 75 && f->foes[1].takes[0] == 100 && s.signs.size() == 2 && s.beaten == 13 && f->foes[1].beaten == 13 && f->foes[2].beaten == 0);
    assert(f->acting && f->turns.size() == 3 && !f->turns[0].foe && f->turns[1].foe && f->turns[1].index == 1 && f->turns[2].index == 0); // (the unknown one left out)

    w.Set(pep + 0x34, 130.0f), w.Status(hero, {{"ZoneP001", -1}});
    f = ReadBattle(w.Reader(), kMain, names, place);
    assert(f && f->friends[0].pep == 100 && f->friends[0].pepped && f->friends[0].signs.empty());
    w.Set(pep + 0x34, -3.0f), w.Status(hero, {});
    f = ReadBattle(w.Reader(), kMain, names, place);
    assert(f && f->friends[0].pep == -1 && !f->friends[0].pepped);

    w.Set(w.who[1] + 0x7C, 0), w.Set(w.info[3] + 0x45, u8(1)), w.Turns(b, {a, c, hero}); // one is beaten, one fled: they have no turn
    f = ReadBattle(w.Reader(), kMain, names, place);
    assert(f && f->foes[0].hp == 0 && f->foes[2].fled && f->turns.size() == 2 && f->turns[0].foe && !f->turns[1].foe);
    w.Turns(-1, {a});
    f = ReadBattle(w.Reader(), kMain, names, place);
    assert(f && !f->acting && f->turns.empty());

    w.Flags({1, 1, 1, 1, 1, 1});
    const u64 drops = w.Room(0x38 * 2);
    w.Set(drops, w.Name("I_USE_001")), w.Set(drops + 0x38, w.Name("X_NEW")), w.List(w.result + 0x60, drops, 2);
    w.Set(w.result + 0x34, u8(1)), w.Set(w.result + 0x40, 13), w.Set(w.result + 0x5C, 15);
    f = ReadBattle(w.Reader(), kMain, names, place);
    assert(f && f->over && f->won && f->exp == 13 && f->gold == 15 && f->items.size() == 2 && f->items[0] == FindItem("I_USE_001") && f->items[1] == kUnknownItem);
    w.Flags({0, 0, 0, 0, 0, 0});
    assert(!ReadBattle(w.Reader(), kMain, names, place));

    // a fighter whose object is gone or makes no sense is left out; without either side there is no fight
    w.Flags({1, 1, 1, 1, 1, 0});
    w.Set(w.info[2] + 0x3C, 7), w.Set(w.who[3] + 0x7C, -5);
    f = ReadBattle(w.Reader(), kMain, names, place);
    assert(f && f->foes.size() == 1 && f->foes[0].name == "Slime");
    w.Set(w.info[1] + 0x3C, 7);
    assert(!ReadBattle(w.Reader(), kMain, names, place));
    w.List(w.fighters + 0x38, w.infos, 1000);
    assert(!ReadBattle(w.Reader(), kMain, names, place));

    // another level: searched for again, and not found where there is none
    w.Set(w.manager + 0x20, w.actors), w.List(w.level + 0xB0, w.actors, 2);
    assert(!FindBattle(w.Reader(), kMain, names, place) && place.manager == 0);
    assert(!ReadBattle(w.Reader(), kMain, names, place));
    assert(!FindBattle([](u64, void*, std::size_t) { return false; }, kMain, names, place));
}

/// The hero goes to another area, whose fights have a manager of their own.
void OtherArea() {
    Fight w;
    std::map<std::uint32_t, std::string> names;
    BattlePlace place;
    assert(BattleState(w.Reader(), place) == "not found");
    assert(FindBattle(w.Reader(), kMain, names, place) && place.manager == w.manager && BattleState(w.Reader(), place) == "000000, 0 fighters");
    u64 cls = 0;
    w.Reader()(w.manager + 0x10, &cls, 8);
    const u64 level = w.Room(0x100), actors = w.Room(8), manager = w.Room(0x600), status = w.Room(0x100);
    w.Set(manager + 0x10, cls), w.Set(manager + 0x20, level), w.Set(manager + 0x4C0, status), w.Set(actors, manager), w.Listed(manager, 61);

    // no hero while the area loads, and the old manager still there: kept
    w.Set(w.controller + 0x3A0, u64(0));
    assert(FindBattle(w.Reader(), kMain, names, place) && place.manager == w.manager);
    // the hero is in the new area, the new manager not yet: the old one is kept, but only as long as the game has it
    w.Set(w.controller + 0x3A0, w.pawn), w.Set(w.pawn + 0x20, level), w.List(level + 0xB0, actors, 0);
    assert(FindBattle(w.Reader(), kMain, names, place) && place.manager == w.manager);
    w.Set(w.objects + 24 * 60, u64(0));
    assert(!FindBattle(w.Reader(), kMain, names, place) && place.manager == 0);
    // its remains look as before, and the new one is found all the same
    w.Set(w.objects + 24 * 60, w.manager), w.Set(w.pawn + 0x20, w.level);
    assert(FindBattle(w.Reader(), kMain, names, place) && place.manager == w.manager);
    w.List(level + 0xB0, actors, 1), w.Set(w.pawn + 0x20, level);
    assert(FindBattle(w.Reader(), kMain, names, place) && place.manager == manager && place.level == level);
    w.Set(w.pawn + 0x20, w.level), assert(FindBattle(w.Reader(), kMain, names, place) && place.manager == w.manager);
    w.Set(w.objects + 24 * 60, manager), w.Set(w.pawn + 0x20, level); // (another object took its number)
    assert(FindBattle(w.Reader(), kMain, names, place) && place.manager == manager);
}

/// Someone who fights along without being one of the eight.
void Guest() {
    Fight w;
    std::map<std::uint32_t, std::string> names;
    BattlePlace place;
    const int hero = w.Add("Hero", false, 37, 0), guest = w.Add("Guest", false, 42, 42);
    w.Add("Guard", true, 19, 19, "M713_E001_S01");
    w.Set(w.who[guest] + 0x75, u8(10)), w.Set(w.who[guest] + 0x660, w.Name("GN00003")), w.Set(w.who[hero] + 0x660, w.Name("GN00009"));
    w.Flags({1, 1, 1, 1, 1, 0});
    assert(FindBattle(w.Reader(), kMain, names, place));
    const auto f = ReadBattle(w.Reader(), kMain, names, place);
    assert(f && f->friends.size() == 2 && f->friends[0].who == 0 && f->friends[0].id.empty() && f->friends[1].who == -1 && f->friends[1].id == "GN00003" && f->friends[1].max_hp == 42);
}

void Letters() {
    const auto of = [](std::vector<const char*> names, std::vector<int> letters) {
        std::vector<Fighter> foes(names.size());
        for (std::size_t i = 0; i < names.size(); ++i) foes[i].name = names[i];
        AddLetters(foes, letters);
        std::string all;
        for (const auto& f : foes) all += f.name + ",";
        return all;
    };
    assert(of({"Slime", "Imp"}, {0, 0}) == "Slime,Imp,");
    assert(of({"Slime", "Imp", "Slime"}, {0, 0, 0}) == "Slime A,Imp,Slime B,");
    assert(of({"Slime", "Slime"}, {2, 1}) == "Slime B,Slime A,"); // the game's own letters
    assert(of({"Slime", "Slime"}, {0, 1}) == "Slime A,Slime B,");
    assert(of({"Slime", "Slime"}, {}) == "Slime A,Slime B,");
    assert(of({"", ""}, {0, 0}) == ",,");
}

void Tables() {
    assert(std::is_sorted(std::begin(kSigns), std::end(kSigns), [](const auto& a, const auto& b) { return std::strcmp(a.id, b.id) < 0; }));
    assert(std::is_sorted(std::begin(kDrops), std::end(kDrops), [](const auto& a, const auto& b) { return std::strcmp(a.id, b.id) < 0; }));
    for (const auto& s : kSigns) assert(s.ui < std::size(kUi) && std::strncmp(kUi[s.ui].name, "oes-", 4) == 0);
    for (const auto& d : kDrops) assert(d.common < static_cast<int>(std::size(kItems)) && d.rare < static_cast<int>(std::size(kItems)));
    assert(SignOf("Doku") >= 0 && SignOf("MitoreruHantei") == -1 && SignOf("") == -1);
    const auto* slime = DropsOf("M005_E001");
    assert(slime && std::strcmp(kItems[slime->common].id, "I_USE_001") == 0 && DropsOf("M005_E001_S01") && !DropsOf("M999_E009") && !DropsOf(""));
}
} // namespace

int main() {
    Reads(), OtherArea(), Guest(), Letters(), Tables();
    std::puts("dq11_battle ok");
}
