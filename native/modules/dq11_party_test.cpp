// Host test for dq11_party: a made-up party in made-up memory, and the tables.
#include "dq11_party.h"

#include <cassert>
#include <cstdio>
#include <cstring>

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

struct World : Game {
    u64 player, who[kMembers], order;
    World() {
        const u64 engine = Room(0x1000), instance = Room(0x1000), list = Room(64);
        player = Room(0x200), order = Room(8);
        Set(Room(8, kMain + kGEngine), engine), Set(engine + 0xC90, instance), Set(instance + 0x128, player);
        for (int i = 0; i < kMembers; ++i) {
            const u64 c = who[i] = Room(1744);
            Set(list + 8 * u64(i), c), Set(c + 0x75, u8(i)), Set(c + 0x78, 10 + i), Set(c + 0x7C, 50 + i), Set(c + 0x80, 20 + i), Set(c + 0xB0, 300 + i), Set(c + 0xB4, i);
            for (int v = 0; v < 9; ++v) Set(c + 0x84 + 4 * u64(v), 100 + v);
            for (int v = 0; v < 11; ++v) Set(c + 0x5EC + 4 * u64(v), 200 + v);
        }
        List(player + 0xF0, list, kMembers), List(player + 0x100, order, 3), Set(player + 0xC0, 1234);
        const u8 o[3]{0, 3, 1};
        Write(order, o, 3);
        for (const int i : {0, 1, 3, 4}) Set(who[i] + 0x651, u8(1));
    }
};

void Reads() {
    World w;
    const std::uint32_t name[]{'H', 0xE9, 0x4E00, 'o', 0};
    const u64 text = w.Room(sizeof name), gear = w.Room(5 * 16);
    w.Write(text, name, sizeof name), w.List(w.who[0] + 0x40, text, 5);
    struct { std::uint32_t name, number; u8 slot, junk[7]; } worn[5]{
        {w.Name("W_TSW_0023"), 0, 1, {}}, {w.Name("E_HAT"), 1001 + 1, 3, {}}, {w.Name("E_CLO_0072"), 0, 4, {0, 0x4A, 0x55, 0x40}}, {w.Name("X_NEW_0001"), 0, 5, {}}, {w.Name("None"), 0, 6, {}}};
    w.Write(gear, worn, sizeof worn), w.List(w.who[0] + 0x5D8, gear, 5);
    for (int v = 0; v < 9; ++v) w.Set(w.who[3] + 0x1A0 + 4 * u64(v), 5);
    for (int v = 0; v < 11; ++v) w.Set(w.who[3] + 0x5EC + 4 * u64(v), 0); // not worked out yet

    std::map<std::uint32_t, std::string> names;
    auto p = ReadParty(w.Reader(), kMain, names);
    assert(p && p->gold == 1234 && p->members.size() == 4); // the party in its order, then the one who joined; not the others
    assert(p->members[0].who == 0 && p->members[1].who == 3 && p->members[2].who == 1 && p->members[3].who == 4);
    const auto& hero = p->members[0];
    assert(hero.name == "H\xC3\xA9\xE4\xB8\x80o" && hero.level == 10 && hero.hp == 50 && hero.mp == 20 && hero.exp == 300);
    assert(hero.values[kStrength] == 200 && hero.values[kMaxHp] == 207 && hero.values[kAttack] == 209 && hero.values[kDefence] == 210);
    assert(std::strcmp(kGear[hero.worn[0]].id, "W_TSW_0023") == 0 && std::strcmp(kGear[hero.worn[2]].id, "E_HAT_1001") == 0);
    assert(hero.worn[1] == kSlotEmpty && std::strcmp(kGear[hero.worn[3]].id, "E_CLO_0072") == 0 && hero.worn[4] == kSlotUnknown && hero.worn[5] == kSlotEmpty);
    const auto& other = p->members[1];
    assert(other.skill_points == 3 && other.name.empty() && other.values[kStrength] == 105 && other.values[kMaxMp] == 113 && other.values[kAttack] == 105 && other.values[kDefence] == 106);

    w.Set(w.who[4] + 0x653, u8(1)); // has left
    p = ReadParty(w.Reader(), kMain, names);
    assert(p && p->members.size() == 3);
    w.Set(w.who[3] + 0x78, 0); // one that makes no sense is left out, the rest stay
    p = ReadParty(w.Reader(), kMain, names);
    assert(p && p->members.size() == 2 && p->members[1].who == 1);
    w.List(w.player + 0x100, w.order, 0); // the title screen
    assert(!ReadParty(w.Reader(), kMain, names));
    w.List(w.player + 0x100, w.order, 3), w.List(w.player + 0xF0, 0x4000000008, 7);
    assert(!ReadParty(w.Reader(), kMain, names));
    assert(!ReadParty([](u64, void*, std::size_t) { return false; }, kMain, names));
}

void Tables() {
    for (std::size_t i = 0; i < std::size(kGear); ++i) {
        assert(i == 0 || std::strcmp(kGear[i - 1].id, kGear[i].id) < 0);
        assert(kGear[i].ui < std::size(kUi) && FindGear(kGear[i].id) == int(i));
    }
    assert(FindGear("") == kSlotUnknown && FindGear("Z") == kSlotUnknown && std::size(kLevelTables) == kMembers);
    for (int i = 1; i <= kMembers; ++i) assert(FindUi("face" + std::to_string(i)) >= 0 && FindUi("bust" + std::to_string(i)) >= 0);
    for (const char* n : {"hp", "mp", "no-hand", "no-off", "no-head", "no-body", "no-extra"}) assert(FindUi(n) >= 0);
}

void Levels() {
    std::vector<u8> file(45 + 80 * 99 + 4);
    for (int i = 0; i < 99; ++i) {
        const std::int32_t exp = i * (i + 1) * 5;
        std::memcpy(file.data() + 45 + 80 * i + 12, &exp, 4);
    }
    const auto levels = ParseLevels(file);
    assert(levels.size() == 99 && levels[4] == 100);
    Member m;
    m.level = 4, m.exp = 70;
    assert(ToNext(m, levels) == 30);
    m.exp = 200;
    assert(ToNext(m, levels) == 0);
    m.level = 99;
    assert(ToNext(m, levels) == -1);
    m.level = 4;
    assert(ToNext(m, {}) == -1);
    file[45 + 80 * 50 + 12 + 3] = 0x80;
    assert(ParseLevels(file).empty());
    file.pop_back();
    assert(ParseLevels(file).empty() && ParseLevels({}).empty());
}
} // namespace

int main() {
    Reads(), Tables(), Levels();
    std::puts("dq11_party ok");
}
