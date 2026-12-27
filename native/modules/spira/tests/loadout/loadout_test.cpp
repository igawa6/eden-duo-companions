#include "loadout/labels.h"
#include "loadout/names.h"
#include "loadout/read.h"

#include <cassert>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace {
using spira::Game;
using namespace spira::loadout;

void catalog() {
    for (unsigned i = 0; i < 112; ++i) {
        Item item{uint16_t(0x2000 + i), 1};
        assert(!name(Game::X, item).empty() && !detail(Game::X, item).empty());
        assert(name(Game::X2, item).empty() == (i >= 68));
        assert(detail(Game::X2, item).empty() == (i >= 68));
        if (i < 16) assert(name(Game::X, item) == name(Game::X2, item));
        if (i < 68) assert(detail(Game::X2, item).size() < 65);
        assert(detail(Game::X, item).size() < 65);
    }
    assert(name(Game::X, Item{0x2010, 2}) == "Power Distiller");
    assert(name(Game::X2, Item{0x2010, 2}) == "Budget Grenade");
    assert(name(Game::X, Item{0x2054, 1}) == "Lv. 4 Key Sphere");
    assert(name(Game::X, Item{0x2070, 1}).empty());
    assert(name(Game::X2, Item{0x1000, 1}).empty());
    assert(name(Game::Unknown, Item{0x2000, 1}).empty());
    assert(name(Game::X, Gear{}).empty());

    Gear g{};
    for (auto row : {14, 17, 18, 70, 71, 72, 73}) {
        g.id = uint16_t(0x5000 + row);
        assert(name(Game::X, g) == "Longsword");
    }
    g.character = 2;
    g.id = 0x5045;
    assert(name(Game::X, g) == "Katana");
    g.kind = Kind::Armor;
    g.id = 0x506e;
    assert(name(Game::X, g) == "Bracer");
    g.character = 0;
    g.kind = Kind::Accessory;
    for (unsigned i = 0; i < 128; ++i) {
        g.id = uint16_t(0x9000 + i);
        assert(!name(Game::X2, g).empty() && name(Game::X, g).empty());
        assert(!detail(Game::X2, g).empty() && detail(Game::X2, g).size() < 65);
    }
    g.id = 0x9000;
    assert(name(Game::X2, g) == "Iron Bangle" && detail(Game::X2, g) == "Max HP +20%");
    g.id = 0x9056;
    assert(name(Game::X2, g) == "Ribbon");
    g.id = 0x9080;
    assert(name(Game::X2, g).empty() && detail(Game::X2, g).empty());
    for (unsigned i = 0; i <= 128; ++i)
        assert(!ability(Game::X, uint16_t(0x8000 + i)).empty());
    assert(ability(Game::X, 0x8000) == "Sensor");
    assert(ability(Game::X, 0x801e) == "Firestrike");
    assert(ability(Game::X, 0x802f) == "Deathtouch");
    assert(ability(Game::X, 0x8062) == "Strength +3%");
    assert(ability(Game::X, 0x8079) == "MP +30%");
    assert(ability(Game::X, 0x8080) == "Ribbon");
    assert(ability(Game::X, 0x8081).empty() && ability(Game::X2, 0x8001).empty());
}

void snapshot_changes() {
    Snapshot a, b;
    assert(a == b);
    a.items_known = true;
    assert(a != b);
    a.item_count = 1;
    a.items[0] = {0x2000, 3};
    a.gear_known = true;
    a.gear_count = 1;
    a.gear[0].wearer = 2;
    b = a;
    b.items[0].quantity = 4;
    assert(a != b);
    b = a;
    b.gear[0].wearer = 1;
    assert(a != b);
    b = a;
    b.gear[0].abilities[3] = 0x8000;
    assert(a != b);
    b = a;
    b.wearers = 4;
    assert(a != b);
    b = a;
    b.gear[1].wearer = 1;
    assert(a == b);
}

// Construct a single-member SRYK with invented Latin text and no game files.
struct File {
    static constexpr char path[] = "example/new_uspc/battle/kernel/w_name.bin";
    static constexpr unsigned index = 16 + 64, body = index + 4 + sizeof(path) + 2;
    static constexpr unsigned first = body + 20, strings = first + 170 * 72, length = strings + 64;
    std::vector<uint8_t> bytes = std::vector<uint8_t>(length);
    EdenDsmodHostApi host{};
    unsigned calls = 0;
    bool mounted = false, short_read = false, sequel = false;

    void put(unsigned pos, unsigned value, unsigned n = 2) {
        for (unsigned i = 0; i < n; ++i) bytes[pos + i] = uint8_t(value >> (8 * i));
    }
    void text(unsigned slot, unsigned who, unsigned offset, const char* latin) {
        put(first + 72 * slot + who * 4, offset);
        for (; *latin; ++latin) bytes[strings + offset++] = uint8_t(*latin + 15);
    }
    File() {
        std::memcpy(bytes.data(), "SRYK", 4);
        put(4, body, 4);
        put(8, 1, 4);
        put(16 + 32 + 8, length - body, 4);
        put(16 + 32 + 16, body, 4);
        put(index, 4 + sizeof(path), 4);
        std::memcpy(bytes.data() + index + 4, path, sizeof(path));
        put(body - 2, length - body);
        put(body + 10, 169);
        put(body + 12, 72);
        put(body + 14, 170 * 72);
        text(2, 0, 1, "Copper");
        text(2, 6, 10, "Silver");
        text(169, 6, 20, "Copperleaf");
        host.userdata = this;
        host.get_i64 = [](void* user, const char* key, int64_t) -> int64_t {
            auto& f = *static_cast<File*>(user);
            assert(!std::strcmp(key, f.sequel ? "__source:aoc" : "__source:romfs"));
            return f.mounted;
        };
        host.read_romfs = [](void* user, const char* file, uint64_t off, void* dst, size_t n) -> size_t {
            auto& f = *static_cast<File*>(user);
            assert(f.mounted && !std::strcmp(file, f.sequel ? "aoc:data/FFX2_Data.vbf" : "data/FFX_Data.vbf"));
            ++f.calls;
            if (!dst) return length;
            assert(n <= 65536 && off <= length && n <= length - off);
            if (f.short_read && off == body && n) --n;
            std::memcpy(dst, f.bytes.data() + off, n);
            return n;
        };
    }
};

void descriptions(bool sequel, bool accessory) {
    File f;
    f.sequel = sequel;
    const char* path = accessory ? "test/new_uspc/battle/kernel/accessory.bin" :
                                   "test/new_uspc/battle/kernel/item.bin";
    assert(std::strlen(path) < sizeof(File::path));
    std::memset(f.bytes.data() + File::index + 4, 0, sizeof(File::path));
    std::memcpy(f.bytes.data() + File::index + 4, path, std::strlen(path));
    std::memset(f.bytes.data() + File::body, 0, File::length - File::body);
    const unsigned count = accessory ? 128 : sequel ? 68 : 112;
    const unsigned stride = accessory ? 84 : sequel ? 160 : 96;
    const unsigned header = sequel ? 32 : 20, width = sequel ? 4 : 2;
    const unsigned fields = File::body + (sequel ? 16 : 10);
    f.put(fields, count - 1, width);
    f.put(fields + width, stride, width);
    f.put(fields + 2 * width, stride * count, width);
    if (sequel) f.put(fields + 3 * width, header, width);
    const auto pool = File::body + header + count * stride;
    const auto offset = pool - stride + (sequel ? 4 : 8);
    f.put(offset, 3);
    unsigned pos = pool + 3;
    for (const auto c : std::string("Example")) f.bytes[pos++] = uint8_t(c + 15);
    const auto game = sequel ? Game::X2 : Game::X;
    Gear gear;
    gear.kind = Kind::Accessory;
    gear.id = uint16_t(0x9000 + count - 1);
    Item item{uint16_t(0x2000 + count - 1), 1};
    Names names;
    const auto read = [&] {
        return accessory ? names.detail(&f.host, game, gear) : names.detail(&f.host, game, item);
    };
    const auto fallback = accessory ? detail(game, gear) : detail(game, item);
    assert(!fallback.empty() && read() == fallback && !f.calls);
    f.mounted = true;
    assert(read() == "Example" && f.calls);
    const auto calls = f.calls;
    assert(read() == "Example" && f.calls == calls);
    for (unsigned i = 0; i < (sequel ? 4u : 3u); ++i) {
        names.clear();
        auto& b = f.bytes[fields + i * width + width - 1];
        b ^= 0x80;
        assert(read() == fallback);
        b ^= 0x80;
    }
    names.clear();
    f.put(offset, 65535);
    assert(read() == fallback);
    names.clear();
    f.put(offset, 3);
    f.short_read = true;
    assert(read() == fallback);
    names.clear();
    f.short_read = false;
    ++item.id;
    ++gear.id;
    const auto before = f.calls;
    assert(read().empty() && f.calls == before);
}

void on_demand_names() {
    File file;
    Names names;
    Gear g{};
    g.id = 0x5002;
    g.slot = 15;
    assert(names.name(&file.host, Game::X, g) == "Sword 16");
    file.mounted = true;
    assert(names.name(&file.host, Game::X2, g).empty() && !file.calls);
    assert(names.name(&file.host, Game::X, g) == "Copper");
    const auto first = file.calls;
    assert(first > 0);
    g.character = 6;
    assert(names.name(&file.host, Game::X, g) == "Silver");
    g.id = 0x50a9;
    g.kind = Kind::Armor;
    assert(names.name(&file.host, Game::X, g) == "Copperleaf");
    assert(file.calls == first);
    g.character = 7;
    assert(names.name(&file.host, Game::X, g).empty());
    g.id = 0x5002;
    g.kind = Kind::Weapon;
    g.character = 0;

    names.clear();
    file.put(File::first + 72 * 2, 65535);
    assert(names.name(&file.host, Game::X, g) == "Sword 16");
    file.put(File::first + 72 * 2, 1);
    for (unsigned at : {8u, 10u, 12u, 14u}) {
        file.bytes[File::body + at] ^= 1;
        names.clear();
        assert(names.name(&file.host, Game::X, g) == "Sword 16");
        file.bytes[File::body + at] ^= 1;
        const auto miss = file.calls;
        assert(names.name(&file.host, Game::X, g) == "Sword 16" && file.calls == miss);
    }
    names.clear();
    // A real member with a short header, no string pool or a truncated
    // name must safely fall back, as must a short ROMFS callback.
    constexpr auto pool = File::strings - File::body;
    for (unsigned bytes : {1u, 19u, 20u, pool - 1, pool, pool + 1, pool + 7}) {
        names.clear();
        file.put(16 + 32 + 8, bytes, 4);
        file.put(File::body - 2, bytes);
        assert(names.name(&file.host, Game::X, g) == "Sword 16");
    }
    file.put(16 + 32 + 8, File::length - File::body, 4);
    file.put(File::body - 2, File::length - File::body);
    file.short_read = true;
    names.clear();
    assert(names.name(&file.host, Game::X, g) == "Sword 16");
    file.short_read = false;
    names.clear();
    file.put(File::body + 8, 0x5000);
    file.put(File::body + 10, 0x50a9);
    assert(names.name(&file.host, Game::X, g) == "Copper");
}
} // namespace

int main() {
    catalog();
    snapshot_changes();
    on_demand_names();
    descriptions(false, false);
    descriptions(true, false);
    descriptions(true, true);
}
