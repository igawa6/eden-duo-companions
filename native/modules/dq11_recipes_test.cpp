// Host test for dq11_recipes: made-up tables, packed and unpacked, in made-up memory.
#include "dq11_recipes.h"

#include <cassert>
#include <cstdio>
#include <cstring>

using namespace dq11;

namespace {
constexpr u64 kMain = 0x7a00000000;

struct Game {
    std::map<u64, std::vector<u8>> at; // start -> contents
    u64 next = 0x4000000000, table, chunk, manager, books, medals;
    std::uint32_t count = 0;
    std::map<std::string, std::uint32_t> known;
    Game() : table(Room(0x100)), chunk(Room(0x1000)) {
        const u64 engine = Room(0x1000), instance = Room(0x1000);
        manager = Room(0x600);
        Set(Room(8, kMain + kGNames), table), Set(table, chunk), Set(Room(8, kMain + kGEngine), engine), Set(engine + 0xC90, instance), Set(instance + 0x130, manager);
        books = Room(0x178), medals = Room(0x178), Set(instance + 0x140, books), Set(instance + 0x148, medals);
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

/// A table with room for `n` rows of either form, and its own list of names.
struct Table {
    Game& g;
    u64 at, unpacked, packed, names;
    int rows = 0, bytes = 0, words = 0;
    Table(Game& game, int n) : g(game), at(g.Room(0x100)), unpacked(g.Room(24 * n)), packed(g.Room(32 * n)), names(g.Room(8 * 64)) {}
    void Lists() { g.List(at + 0x40, rows ? unpacked : 0, rows), g.List(at + 0xA0, bytes ? packed : 0, bytes), g.List(at + 0xF0, names, words); }
    int Word(GameName name) { return g.Set(names + 8 * u64(words), name), words++; }
    void Unpacked(GameName name, u64 row) { g.Set(unpacked + 24 * u64(rows), name), g.Set(unpacked + 24 * u64(rows++) + 8, row), Lists(); }
    void Packed(GameName name, const std::vector<std::int32_t>& row) {
        const u64 data = g.Room(4 * row.size());
        g.Write(data, row.data(), 4 * row.size());
        g.Set(packed + 32 * u64(bytes), name), g.Set(packed + 32 * u64(bytes) + 8, data), g.Set(packed + 32 * u64(bytes++) + 16, std::int32_t(4 * row.size())), Lists();
    }
};

void Reads() {
    Game g;
    std::map<std::uint32_t, std::string> names;
    CraftTables tables;
    Table recipes(g, 8), rewards(g, 8);
    g.Set(g.books + 0x40, recipes.at), g.Set(g.medals + 0x38, rewards.at);
    const auto name = [&](const char* text, std::uint32_t number = 0) { return GameName{g.Name(text), number}; };
    // the reward for 10 is unpacked, those for 5 and 20 are not
    const int none = rewards.Word(name("None")), hat = rewards.Word(name("E_HAT_0010")), ring = rewards.Word(name("A_FIN_0001"));
    (void)none;
    rewards.Packed(name("R_3"), {hat, 0, 20, 4, 0}), rewards.Packed(name("R_1"), {ring, 0, 5, 4, 0});
    const u64 cap = g.Room(0x40);
    g.Set(cap + 8, name("E_CLO_0020")), g.Set(cap + 0x10, 10), rewards.Unpacked(name("R_2"), cap);
    auto c = ReadCrafts(g.Reader(), kMain, names, tables);
    assert(c && c->recipes.empty() && c->medals == 0 && c->handed_in == 0 && c->rewards.size() == 3);
    assert(c->rewards[0].medals == 5 && c->rewards[0].item == FindItem("A_FIN_0001") && c->rewards[1].medals == 10 && c->rewards[1].item == FindItem("E_CLO_0020") && c->rewards[2].medals == 20);

    // one recipe packed, its product a name with a number of its own; one unpacked; one that is not in the table
    const int sword = recipes.Word(name("None")) + 1;
    recipes.Word(name("W_SWD")), recipes.Word(name("I_MIN_001")), recipes.Word(name("I_STO", 0)), recipes.Word(name("-"));
    std::vector<std::int32_t> row(35);
    row[0] = sword, row[1] = 1001 + 1, row[11] = sword + 1, row[13] = 2, row[14] = sword + 2, row[16] = 3, row[17] = sword + 3, row[19] = 20; // (the last: an empty place)
    recipes.Packed(name("RCP_1"), row);
    recipes.Packed(name("RCP_SHORT"), {sword, 0});
    const u64 shield = g.Room(0x98);
    g.Set(shield + 8, name("E_SHI_0012")), g.Set(shield + 0x38, name("I_MIN_006")), g.Set(shield + 0x40, 1), g.Set(shield + 0x78, name("I_OTH_020")), g.Set(shield + 0x80, 4);
    recipes.Unpacked(name("RCP_2"), shield);
    const u64 known = g.Room(0x20 * 4);
    g.Set(known, name("RCP_1")), g.Set(known + 0x20, name("RCP_NONE")), g.Set(known + 0x40, name("RCP_2")), g.Set(known + 0x60, name("RCP_SHORT")), g.List(g.books + 0x58, known, 4);
    g.Set(g.medals + 0x48, 7);
    const u64 bag = g.Room(48), some = g.Room(0x40), other = g.Room(0x40);
    g.Set(bag, some), g.Set(bag + 32, other), g.List(g.manager + 0x128 + 0x30 * 12, bag, 3);
    g.Set(some + 0x10, name("I_USE_045")), g.Set(some + 0x18, 3), g.Set(other + 0x10, name("I_USE_001")), g.Set(other + 0x18, 9);
    c = ReadCrafts(g.Reader(), kMain, names, tables);
    assert(c && c->medals == 3 && c->handed_in == 7 && c->recipes.size() == 2);
    const auto &first = c->recipes[0], &second = c->recipes[1]; // (armour comes before weapons)
    assert(first.item == FindItem("E_SHI_0012") && first.needs.size() == 2 && first.needs[1].item == FindItem("I_OTH_020") && first.needs[1].count == 4);
    assert(second.item == FindItem("W_SWD_1001") && (second.name == GameName{g.Name("W_SWD"), 1002}) && second.needs.size() == 2);
    assert(second.needs[0].item == FindItem("I_MIN_001") && second.needs[0].count == 2 && second.needs[1].item == kUnknownItem && second.needs[1].count == 3);
    // what was read once is kept, however the table is changed about
    g.List(recipes.at + 0xA0, 0, 0), g.List(recipes.at + 0x40, 0, 0);
    c = ReadCrafts(g.Reader(), kMain, names, tables);
    assert(c && c->recipes.size() == 2);
    g.List(g.books + 0x58, known, 9999);
    assert(!ReadCrafts(g.Reader(), kMain, names, tables));
    assert(!ReadCrafts([](u64, void*, std::size_t) { return false; }, kMain, names, tables));
}
} // namespace

int main() {
    Reads();
    std::puts("dq11_recipes ok");
}
