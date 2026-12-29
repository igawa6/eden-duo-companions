// Host test for dq11_live: a made-up world of two levels, and which marks it leaves on Cobblestone's map.
#include "dq11_live.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace dq11;

namespace {
constexpr u64 kMain = 0x7a00000000;

struct Game {
    std::map<u64, std::string> bytes; // start -> contents
    u64 next = 0x4000000000;
    std::uint32_t names = 0;
    void Put(u64 at, const void* p, std::size_t n) { bytes[at] = std::string(static_cast<const char*>(p), n); }
    template <class T> void Set(u64 at, T v) { Put(at, &v, sizeof v); }
    u64 New() { return next += 0x1000; }
    MemRead Reader() const {
        return [this](u64 at, void* out, std::size_t n) {
            auto it = bytes.upper_bound(at);
            if (it == bytes.begin()) return false;
            --it;
            if (at + n > it->first + it->second.size()) return false;
            std::memcpy(out, it->second.data() + (at - it->first), n);
            return true;
        };
    }
    u64 table = 0, chunk = 0;
    std::uint32_t Name(const char* text) {
        if (!table) {
            table = New(), chunk = New();
            Set(kMain + kGNames, table), Set(table, chunk);
        }
        const std::uint32_t i = ++names;
        const u64 entry = New();
        char e[0x10 + 64]{};
        const std::int32_t index = std::int32_t(i << 1);
        std::memcpy(e, &index, 4), std::strcpy(e + 0x10, text);
        Put(entry, e, sizeof e), Set(chunk + 8 * i, entry);
        return i;
    }
    u64 Object(u64 cls, std::uint32_t name, u64 outer, std::uint32_t number = 0) {
        const u64 at = New();
        struct { u64 cls; std::uint32_t name, number; u64 outer; } o{cls, name, number, outer};
        Put(at + 0x10, &o, sizeof o);
        return at;
    }
    void Array(u64 at, const std::vector<u64>& v) {
        const u64 data = New();
        if (!v.empty()) Put(data, v.data(), v.size() * 8);
        struct { u64 data; std::int32_t count, room; } a{data, int(v.size()), int(v.size()) + 3};
        Put(at, &a, sizeof a);
    }
    u64 Actor(u64 cls, float x, float y, float z, std::uint32_t id = 0) {
        const u64 at = Object(cls, names, 0), root = New();
        const float p[3]{x, y, z};
        Set(at + 0x170, root), Put(root + 0x198, p, sizeof p), Set(at + 0x4B8, id);
        return at;
    }
};

int Find(int kind, int x, int y) {
    for (std::size_t i = 0; i < std::size(kPickups); ++i)
        if (kPickups[i].kind == kind && kPickups[i].x == x && kPickups[i].y == y) return int(i);
    return -1;
}

void Kinds() {
    assert(KindOfClass("BP_TreasureBox_S166_E001_C") == kChest && KindOfClass("BP_TreasureBox_Kira_C") == kSparkle);
    assert(!KindOfClass("BP_TreasureBox_Kira_Quest_C") && KindOfClass("BP_ScheduledKira_C") == kSparkle && !KindOfClass("StaticMeshActor") && !KindOfClass(""));
    assert(KindOfClass("BP_Taru_C") == kPot && KindOfClass("BP_Closet_E003_C") == kPot && KindOfClass("BP_S102_E001_C") == kGather);
    assert(KindOfClass("BP_Bookshelf_M14_C") == kBook && KindOfClass("BP_HealSpotBed_C") == kService && !KindOfClass("BP_UN01012_C"));
}

void Cobblestone() {
    Game g;
    const u64 world_package = g.Object(0, g.Name("/Game/PL_M01"), 0), world = g.Object(0, g.Name("PL_M01"), world_package);
    const auto persistent = g.Name("PersistentLevel");
    const u64 home = g.Object(0, persistent, world);
    const u64 items = g.Object(0, persistent, g.Object(0, g.Name("M01_Gmk_Common"), 0));
    const u64 other = g.Object(0, persistent, g.Object(0, g.Name("M01_Gmk"), 0));
    const u64 unknown = g.Object(0, persistent, g.Object(0, g.Name("M01_Nav"), 0));
    g.Array(world + 0x128, {home, items, other, unknown});
    const u64 chest = g.Object(0, g.Name("BP_TreasureBox_S166_E001_C"), 0), sparkle = g.Object(0, g.Name("BP_TreasureBox_Kira_C"), 0);
    const u64 barrel = g.Object(0, g.Name("BP_Taru_C"), 0), door = g.Object(0, g.Name("BP_Door_930_C"), 0);
    g.Array(items + 0xB0, {g.Actor(chest, 12301, 1654, -115), 0, g.Actor(door, 0, 0, 0), g.Actor(sparkle, 5151, -2114, 1623),
                           g.Actor(barrel, 1633, -7272, 462, 77), g.Actor(barrel, 1692, -7252, 462, 0)});
    g.Array(other + 0xB0, {});
    const u64 engine = g.New(), instance = g.New(), players = g.New(), player = g.New(), controller = g.New();
    const u64 pawn = g.Object(0, persistent, home);
    g.Set(kMain + kGEngine, engine), g.Set(engine + 0xC90, instance), g.Set(instance + 0x48, players), g.Set(players, player);
    g.Set(player + 0x40, controller), g.Set(controller + 0x3A0, pawn);

    std::map<std::uint32_t, std::string> names;
    const auto live = ReadItems(g.Reader(), kMain, names);
    assert(live && live->world == "PL_M01" && live->items.size() == 3); // the barrel without an id is only for show
    const auto there = Present(*live);
    assert(there.size() == std::size(kPickups));
    const auto shown = [&](int kind, int x, int y) {
        const int i = Find(kind, x, y);
        assert(i >= 0);
        return bool(there[i]);
    };
    assert(shown(kChest, 12301, 1654) && !shown(kChest, -2772, -9216)); // one stands there, one does not
    assert(!shown(kChest, -4596, -2066) && !shown(kChest, -3150, -6230)); // later in the story
    assert(shown(kSparkle, 5153, -2114) && !shown(kSparkle, 5289, -2170)); // the two places of one sparkle
    assert(!shown(kSparkle, -3843, 12225));                              // its level is loaded, without it
    assert(shown(kPot, 1633, -7272) && !shown(kPot, 1814, -7207));
    for (std::size_t i = 0; i < std::size(kPickups); ++i)
        if (kPickups[i].kind >= kService) assert(!there[i]); // no level with shopkeepers is loaded

    // a level the world still has to load: what it holds cannot be told, so it stays marked; another world's does not
    g.Array(world + 0x128, {home, other});
    const auto early = Present(*ReadItems(g.Reader(), kMain, names));
    assert(early[Find(kChest, -2772, -9216)]);
    for (std::size_t i = 0; i < std::size(kPickups); ++i)
        if (kPickups[i].kind < kService && std::strcmp(kLevels[kPickups[i].level[0]].name, "C01_Gmk") == 0) assert(!early[i]);

    // a count that makes no sense, and no hero: nothing
    g.Set(home + 0, u64{0}), g.Array(world + 0x128, std::vector<u64>(600, home));
    assert(!ReadItems(g.Reader(), kMain, names));
    g.Set(controller + 0x3A0, u64{0});
    assert(!ReadItems(g.Reader(), kMain, names));
}

/// Four chests' and sparkles' flags in a made-up list, and the marks they make.
void Collected() {
    Game g;
    const u64 engine = g.New(), instance = g.New(), manager = g.New(), group = g.New(), other = g.New(), list = g.New();
    g.Set(kMain + kGEngine, engine), g.Set(engine + 0xC90, instance), g.Set(instance + 0x108, manager);
    g.Array(manager + 0x60, {other, group});
    g.Set(other + 0x34, 7), g.Set(group + 0x34, 8);
    const auto text = [&](const char* t) {
        std::vector<std::uint32_t> wide(t, t + std::strlen(t) + 1);
        const u64 at = g.New();
        g.Put(at, wide.data(), wide.size() * 4);
        return at;
    };
    struct Flag { std::uint32_t name, number; u64 text; std::int32_t length, room, next, slot; };
    const auto flags = [&](std::vector<std::pair<const char*, const char*>> v) {
        std::vector<Flag> f;
        for (const auto& [name, value] : v) f.push_back({g.Name(name), 0, text(value), int(std::strlen(value)) + 1, 12, -1, 0});
        g.Put(list, f.data(), f.size() * sizeof(Flag));
        struct { u64 data; std::int32_t count, room; } a{list, int(f.size()), int(f.size())};
        g.Put(group + 0x38, &a, sizeof a);
    };
    flags({{"/Treasure/M01_004", "15"}, {"/Treasure/M01_003", "0"}, {"/Treasure/M01_008", "15"}, {"/KiraSchedule/M01_006", "-2147483648"},
           {"/KiraSchedule/M01_008", "-2147483648"}, {"/KiraSchedule/M01_007", "12"}, {"/Treasure/D01_001", "15"}});
    std::map<std::uint32_t, std::string> names;
    FlagIndex index;
    const auto flagged = Flagged(g.Reader(), kMain, names, index);
    const int opened = Find(kChest, -2772, -9216), closed = Find(kChest, 12301, 1654), copy = Find(kChest, -3150, -6230);
    const int taken = Find(kSparkle, 5153, -2114), burned = Find(kSparkle, 5289, -2170), back = Find(kSparkle, 4188, -8859);
    const int regrown = Find(kSparkle, -2357, -8436);
    assert(flagged && (*flagged)[opened] && !(*flagged)[closed] && (*flagged)[copy] && (*flagged)[taken] && !(*flagged)[regrown]);

    LiveItems live{"PL_M01", std::vector<bool>(std::size(kLevels), false), {}};
    const int level = kPickups[opened].level[0];
    live.loaded[level] = true;
    const auto at = [&](int i, bool spot = false) {
        const auto& p = kPickups[i];
        live.items.push_back({level, Kind(p.kind), float(p.x + 3), float(p.y), float(p.z), spot});
    };
    at(opened), at(closed), at(taken, true), at(back, true), at(back), at(regrown, true);
    auto marks = Marks(live, *flagged);
    assert(marks[opened] == Mark::kTaken && marks[closed] == Mark::kHere);
    assert(marks[copy] == Mark::kNone); // its flag is up, but this copy is another part of the story's
    assert(marks[taken] == Mark::kTaken && marks[burned] == Mark::kNone);
    assert(marks[back] == Mark::kHere && marks[regrown] == Mark::kHere); // it lies there, whatever the flag says
    live.items.erase(live.items.begin()); // an emptied one the game no longer keeps: still known by its flag
    assert(Marks(live, *flagged)[opened] == Mark::kTaken);
    assert(Marks(live, {})[closed] == Mark::kHere && Marks(live, {})[taken] == Mark::kHere); // flags unreadable

    g.Set(group + 0x34, 9); // no such group
    assert(!Flagged(g.Reader(), kMain, names, index));
}

int Level(const char* name) {
    for (std::size_t i = 0; i < std::size(kLevels); ++i)
        if (std::strcmp(kLevels[i].name, name) == 0) return int(i);
    assert(false);
    return -1;
}

/// Shops and services follow the part of the story whose levels are loaded.
void Shops() {
    LiveItems live{"PL_M01", std::vector<bool>(std::size(kLevels), false), {}};
    const auto shown = [&](const char* name, const char* world) {
        const auto there = Present(live);
        int n = 0;
        for (std::size_t i = 0; i < std::size(kPickups); ++i) {
            const auto& p = kPickups[i];
            bool here = false;
            for (const int l : p.level)
                if (l >= 0)
                    for (const char* w : kLevels[l].worlds) here |= w && std::strcmp(w, world) == 0;
            n += here && p.place >= 0 && there[i] && std::strcmp(kPlaces[p.place].name, name) == 0;
        }
        return n;
    };
    assert(shown("Item shop", "PL_M01") == 0);
    live.loaded[Level("M01_Npc_A010_041t070")] = true; // before Cobblestone burns: seen in the running game
    assert(shown("Item shop", "PL_M01") == 1 && shown("Goddess statue", "PL_M01") + shown("Church", "PL_M01") == 1);
    assert(shown("Weapon shop", "PL_M01_H") == 0);

    // the one bed the story takes away: its level is loaded, and the bed is there or not
    const int bed = int(std::find_if(std::begin(kPickups), std::end(kPickups), [](const PickupPin& p) { return p.goes; }) - std::begin(kPickups));
    assert(bed < int(std::size(kPickups)) && kPickups[bed].kind == kService);
    const int level = kPickups[bed].level[0];
    live.loaded[level] = true;
    assert(kLevels[level].read && !Present(live)[bed]);
    live.items.push_back({level, kService, 24096, 14177, 7490});
    assert(Present(live)[bed] && Marks(live, {})[bed] == Mark::kHere);
}

void Table() {
    for (const auto& p : kPickups) {
        assert(p.level[0] >= 0);
        if (p.kind < kService || p.goes)
            for (const int l : p.level) assert(l < 0 || kLevels[l].read);
        for (const int l : p.level) assert(l >= -1 && l < int(std::size(kLevels)));
    }
    for (const auto& p : kPickups) assert((p.flag != nullptr) == (p.kind < kBook));
    for (const auto& l : kLevels) assert(l.worlds[0]);
}
} // namespace

int main() {
    Kinds();
    Cobblestone();
    Collected();
    Shops();
    Table();
    std::puts("dq11 live: ok");
}
