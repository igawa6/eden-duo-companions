// Host test for dq11_items: made-up bags in made-up memory, and the table.
#include "dq11_items.h"

#include <cassert>
#include <cstdio>
#include <cstring>

#include "dq11_ui.h"

using namespace dq11;

namespace {
constexpr u64 kMain = 0x7a00000000;

struct Game {
    std::map<u64, std::vector<u8>> at; // start -> contents
    u64 next = 0x4000000000, table, chunk, manager;
    std::uint32_t count = 0;
    std::map<std::string, std::uint32_t> known;
    Game() : table(Room(0x100)), chunk(Room(0x1000)) {
        const u64 engine = Room(0x1000), instance = Room(0x1000);
        manager = Room(0x600);
        Set(Room(8, kMain + kGNames), table), Set(table, chunk), Set(Room(8, kMain + kGEngine), engine), Set(engine + 0xC90, instance), Set(instance + 0x130, manager);
    }
    u64 Room(std::size_t size, u64 where = 0) {
        if (!where) where = next += 0x100000;
        at[where].resize(size);
        return where;
    }
    void Write(u64 a, const void* p, std::size_t n) {
        auto it = std::prev(at.upper_bound(a));
        assert(a + n <= it->first + it->second.size());
        std::memcpy(it->second.data() + (a - it->first), p, n);
    }
    template <class T> void Set(u64 a, T v) { Write(a, &v, sizeof v); }
    void List(u64 a, u64 data, int n) { Set(a, data), Set(a + 8, n), Set(a + 12, n); }
    std::uint32_t Name(const std::string& text) {
        auto& i = known[text];
        if (i) return i;
        i = ++count;
        const u64 entry = Room(0x10 + 64);
        Set(entry, std::int32_t(i << 1)), Write(entry + 0x10, text.data(), text.size()), Set(chunk + 8 * i, entry);
        return i;
    }
    struct Thing { const char* name; std::uint32_t number; int count, slot, category; };
    void Bag(int bag, const std::vector<Thing>& things) {
        const u64 list = Room(16 * things.size() + 16);
        for (std::size_t i = 0; i < things.size(); ++i) {
            const auto& t = things[i];
            if (!t.name) continue; // a null one
            const u64 o = Room(0x40);
            Set(list + 16 * i, o), Set(o + 0x10, Name(t.name)), Set(o + 0x14, t.number), Set(o + 0x18, t.count), Set(o + 0x1C, 99), Set(o + 0x20, t.slot);
            Set(o + 0x24, 0x55AA1100 + t.category); // (only the first byte counts)
        }
        List(manager + 0x128 + 0x30 * u64(bag), list, int(things.size()));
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

bool Is(const Held& h, const char* id, int count, int owner, bool worn) {
    return h.item >= 0 && std::strcmp(kItems[h.item].id, id) == 0 && h.count == count && h.owner == owner && h.worn == worn;
}

void Reads() {
    Game g;
    std::map<std::uint32_t, std::string> names;
    const int both[]{0, 3};
    auto bags = ReadBags(g.Reader(), kMain, names, both);
    assert(bags && (*bags)[kUsable].empty() && (*bags)[kEquipment].empty()); // nothing at all is fine too
    g.Bag(8, {{"I_USE_001", 0, 21, 0, 26}, {"I_MIN_001", 0, 4, 0, 28}, {nullptr, 0, 0, 0, 0}, {"I_NEW_001", 0, 2, 0, 26}, {"None", 0, 1, 0, 26}, {"I_USE_002", 0, 0, 0, 26}});
    g.Bag(9, {{"E_CLO", 1002 + 1, 2, 0, 13}});
    g.Bag(10, {{"I_S_017", 0, 1, 0, 27}});
    g.Bag(11, {{"I_R_019", 0, 1, 0, 27}});
    g.Bag(0, {{"W_TSW_0023", 0, 1, 1, 6}, {"I_USE_001", 0, 3, 0, 26}});
    g.Bag(1, {{"I_USE_005", 0, 9, 0, 26}}); // not one of the members
    g.Bag(3, {{"W_STK_0001", 0, 1, 0, 8}});
    bags = ReadBags(g.Reader(), kMain, names, both);
    assert(bags);
    const auto& usable = (*bags)[kUsable];
    assert(usable.size() == 3 && Is(usable[0], "I_USE_001", 21, -1, false) && usable[1].item == kUnknownItem && usable[1].count == 2 && Is(usable[2], "I_USE_001", 3, 0, false));
    assert(usable[1].bag == 8 && usable[1].index == 3 && usable[2].bag == 0 && usable[2].index == 1); // (as the game counts, gaps too)
    const auto& gear = (*bags)[kEquipment];
    assert(gear.size() == 3 && Is(gear[0], "E_CLO_1002", 2, -1, false) && Is(gear[1], "W_TSW_0023", 1, 0, true) && Is(gear[2], "W_STK_0001", 1, 3, false));
    assert((*bags)[kMaterial].size() == 1 && Is((*bags)[kKeyItem].at(0), "I_S_017", 1, -1, false) && Is((*bags)[kRecipeBook].at(0), "I_R_019", 1, -1, false));
    g.List(g.manager + 0x128 + 0x30 * 9, 0x4000000008, 3000);
    assert(!ReadBags(g.Reader(), kMain, names, both));
    assert(!ReadBags([](u64, void*, std::size_t) { return false; }, kMain, names, both));
}

void Values() {
    Game g;
    ItemRows rows;
    const u64 table = g.Room(0x80), list = g.Room(24 * 2), sword = g.Room(0x1E8);
    g.Set(g.manager + 0x38, table), g.List(table + 0x40, list, 2);
    const GameName name{g.Name("W_SWD"), 1046}, bad{g.Name("E_HAT_0001"), 0};
    g.Set(list, name), g.Set(list + 8, sword), g.Set(list + 24, bad), g.Set(list + 32, u64(0));
    const std::int32_t own[2]{12, 3}, adds[9]{1, 2, 3, 4, 5, 6, 7, 8, 9};
    g.Write(sword + 0x98, own, sizeof own), g.Write(sword + 0xB8, adds, sizeof adds);
    const auto v = ReadItemValues(g.Reader(), kMain, rows, name);
    assert(v && (*v)[kAttack] == 12 && (*v)[kDefence] == 3 && (*v)[kStrength] == 1 && (*v)[kResilience] == 2 && (*v)[kDeftness] == 3 && (*v)[kAgility] == 4);
    assert((*v)[kMight] == 5 && (*v)[kMending] == 6 && (*v)[kMaxHp] == 7 && (*v)[kMaxMp] == 8 && (*v)[kCharm] == 9);
    assert(!ReadItemValues(g.Reader(), kMain, rows, bad) && !ReadItemValues(g.Reader(), kMain, rows, {77, 0}));
    g.Set(sword + 0x98, 5000);
    assert(!ReadItemValues(g.Reader(), kMain, rows, name));
}

void Tables() {
    for (std::size_t i = 0; i < std::size(kItems); ++i) {
        assert(i == 0 || std::strcmp(kItems[i - 1].id, kItems[i].id) < 0);
        assert(kItems[i].ui < std::size(kUi) && FindItem(kItems[i].id) == int(i));
    }
    assert(FindItem("") == kUnknownItem && FindItem("Z") == kUnknownItem && FindUi("key") >= 0 && FindUi("bag") >= 0);
}
} // namespace

int main() {
    Reads(), Values(), Tables();
    std::puts("dq11_items ok");
}
