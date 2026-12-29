#include "x2/reader.h"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace {
using namespace spira;

// Only synthetic values. The mock also records any attempted access outside
// the exposed SDK ranges or use of the write callback.
struct Guest {
    static constexpr uint64_t base = 0x80000000;
    static constexpr size_t first_hp = 0x9000;
    static constexpr size_t purse = first_hp - 0x9f4;
    uint8_t data[0xe200]{};
    EdenDsmodHostApi api{};
    unsigned reads = 0, writes = 0, outside = 0;
    size_t transferred = 0;
    uint64_t unavailable = 0, change_after_read = 0;

    static void put(uint8_t* p, uint32_t n) {
        for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(n >> (i * 8));
    }

    uint8_t* actor(int i) { return data + first_hp + i * 0x80; }
    uint8_t& quantity(int id) { return data[purse + 0x34 + id]; }

    Guest() {
        api.main_base = base;
        api.main_size = sizeof(data);
        api.userdata = this;
        api.read_memory = [](void* u, uint64_t a, void* dst, size_t n) -> EdenDsmodBool {
            auto& g = *static_cast<Guest*>(u);
            ++g.reads;
            if (!n || !dst || a < base || a-base > sizeof(g.data) || n > sizeof(g.data)-(a-base)) {
                ++g.outside;
                return 0;
            }
            if (g.unavailable >= a && g.unavailable-a < n) return 0;
            g.transferred += n;
            std::memcpy(dst, g.data+(a-base), n);
            if (g.change_after_read && g.change_after_read >= a && g.change_after_read < a + n) {
                g.data[g.change_after_read-base] ^= 1;
                g.change_after_read = 0;
            }
            return 1;
        };
        api.write_memory = [](void* u, uint64_t, const void*, size_t) -> EdenDsmodBool {
            ++static_cast<Guest*>(u)->writes;
            return 0;
        };
        const unsigned jobs[3] = {7, 28, 1};
        for (int i = 0; i < 3; ++i) {
            auto* p = actor(i);
            put(p, 400+i);
            put(p+4, 60+i);
            put(p+8, 1000+i);
            put(p+12, 120+i);
            p[16] = 1;
            std::memset(p+17, 10+i, 8);
            p[25] = 13+i;
            p[26] = jobs[i];
            p[27] = 0x50;
            data[purse + 16 + i] = i;
            quantity(jobs[i]) = 1;
        }
        put(data+purse, 123456);
        put(data+purse-4, 0x00123456);
        put(data+first_hp-0x81cc, 342);
        put(data+first_hp-0x81cc+0xbc, 7200);
        put(data+first_hp-0x81cc+0xbec, 105);
        data[first_hp-0x81cc+0x114c] = 2;
    }

    ~Guest() {
        assert(writes == 0 && outside == 0);
    }

    bool decode(Frame& f, uint64_t a = base+first_hp) {
        return x2::detail::party(api, {base, base+sizeof(data)}, a, f);
    }
};

void labels_and_vitals() {
    Guest g;
    Frame f{};
    assert(g.decode(f));
    assert(f.game == Game::X2 && f.count == 3 && f.gil == 123456);
    assert(f.primers == 0x00123456 && f.story == 105 && f.chapter == 2);
    assert(f.location == 342 && f.play_seconds == 7200);
    const char* names[] = {"Yuna", "Rikku", "Paine"};
    const char* jobs[] = {"Berserker", "Psychic", "Gunner"};
    for (unsigned i = 0; i < 3; ++i) {
        const auto& m = f.party[i];
        assert(std::strcmp(m.name, names[i]) == 0);
        assert(std::strcmp(m.status, jobs[i]) == 0);
        assert(m.hp == 400+i && m.mp == 60+i);
        assert(m.max_hp == 1000+i && m.max_mp == 120+i);
        assert(m.gauge == -1 && m.active);
        assert(m.level == 13+int(i));
    }
    assert(f.dresspheres == ((1LL<<6) | (1LL<<17) | 1));
    const auto* old = f.party[0].status;
    Guest::put(g.actor(0), 0);
    Guest::put(g.actor(1)+4, 0);
    assert(g.decode(f));
    assert(f.party[0].hp == 0 && std::strcmp(f.party[0].status, "KO") == 0);
    assert(f.party[0].level == 13);
    assert(f.party[1].mp == 0 && std::strcmp(old, "Berserker") == 0);
    Guest::put(g.data + Guest::purse-4, UINT32_MAX);
    assert(g.decode(f) && f.primers == -1);
}

void party_membership() {
    Guest g;
    Frame f;
    auto* slots = g.data + Guest::purse + 16;
    slots[0] = 2;
    slots[1] = 1;
    slots[2] = 0xff;
    g.actor(0)[16] = 0;
    assert(g.decode(f) && f.count == 2);
    assert(std::strcmp(f.party[0].name, "Paine") == 0);
    assert(std::strcmp(f.party[1].name, "Rikku") == 0);
    assert(f.party[0].active && f.party[1].active);
    assert(f.party[0].level == 15 && f.party[1].level == 14 && f.party[2].level == -1);
    g.actor(0)[16] = 0x11;
    assert(g.decode(f) && f.count == 3);
    assert(!f.party[2].active && std::strcmp(f.party[2].name, "Yuna") == 0);
    assert(f.party[2].level == 13);
    g.actor(0)[16] |= 2;
    assert(g.decode(f) && f.count == 2);
    slots[2] = 2;
    assert(!g.decode(f));
    slots[2] = 253;
    assert(!g.decode(f));
    slots[2] = 15;
    Guest::put(g.actor(15), 345);
    Guest::put(g.actor(15)+8, 812);
    assert(!g.decode(f)); // Stale slot for a creature that has not joined.
    g.actor(15)[16] = 1;
    g.actor(15)[25] = 42;
    assert(g.decode(f) && f.count == 3 && f.party[2].active);
    assert(f.party[2].hp == 345 && std::strcmp(f.party[2].name, "Creature 1") == 0);
    assert(f.party[2].level == -1);
    // A partner form can have plausible data in the same byte. Only the
    // three normal actor records supply validated character levels.
    slots[2] = 3;
    std::memcpy(g.actor(3), g.actor(0), 28);
    g.actor(3)[16] = 1;
    assert(g.decode(f) && f.party[2].level == -1);
    g.actor(1)[16] = 3;
    assert(!g.decode(f));
    g.actor(1)[16] = 1;
    slots[0] = slots[1] = slots[2] = 0xff;
    assert(!g.decode(f));
}

void creature_creator() {
    Guest g;
    Frame f;
    constexpr uint64_t origin = Guest::first_hp - 0x81cc;
    auto* d = g.data + origin;
    auto sample = [&]() {
        return x2::detail::party(g.api, {Guest::base, Guest::base + sizeof g.data},
                                 Guest::base + Guest::first_hp, f, nullptr, false, true);
    };
    const auto& data=f.creator;
    assert(g.decode(f) && data.count==-1 && data.pod_count==-1 && data.unlocked==-1);
    assert(sample() && !data.count && !data.pod_count && !data.unlocked);
    d[0x10fc]=5;
    const uint8_t pods[]={20,20,30,50,80};
    std::memcpy(d+0x10fd,pods,5);
    d[0x44d+0xef]=0x45;
    d[0x44d+0xf5]=3;
    d[0x44d+9]=4;
    d[0x11b1]=2;
    for(int i:{15,22}){
        auto* p=g.actor(i);
        Guest::put(p,345);Guest::put(p+4,23);
        Guest::put(p+8,812);Guest::put(p+12,44);
        p[16]=1;
        p[25]=42;
        p[0x7a-0x1c]=2;
    }
    d[0x77e8+2]=15;
    d[0xce84+40*15]='A'+15;
    d[0xce84+40*15+1]='b'+15;
    d[0xce84+40*22]=0x13; // Non-printing control. Use the slot label.
    assert(sample() && data.count==2 && data.pod_count==5 && data.pods[0]==2 &&
           data.pods[3]==1 && data.unlocked==0x345 && data.entries[9]==4);
    assert(data.roster[0].active && !data.roster[7].active && data.roster[7].hp==345 &&
           data.roster[7].level==42 && !data.roster[4].max_hp && data.roster[0].size==2);
    assert(!std::strcmp(data.roster[0].species.data(),"Ab") && !data.roster[7].species[0]);
    d[0x10fe]=4;
    assert(sample() && data.pod_count==-1 && data.count==2);
    d[0x10fc]=9;
    assert(sample() && data.pod_count==-1 && data.count==2);
    g.change_after_read=g.base+g.first_hp+22*0x80;
    assert(sample() && data.count==-1 && !data.roster[0].hp && f.count==4);
    g.actor(22)[16]=0;
    assert(sample() && data.count==-1 && f.count==4);
    d[0x11b1]=1;
    assert(sample() && data.count==1 && !data.roster[7].max_hp);
    g.unavailable=g.base+origin+0x44d;
    assert(sample() && data.unlocked==-1 && data.count==1);
    g.unavailable=0;
    assert(g.decode(f) && data.count==-1 && !data.roster[0].hp);
}

void bag_and_accessories() {
    Guest g;
    Frame f;
    constexpr auto origin = Guest::first_hp - 0x81cc;
    auto* data = g.data + origin;
    auto half = [](uint8_t* p, unsigned v) {
        p[0] = uint8_t(v);
        p[1] = uint8_t(v >> 8);
    };
    const auto sample = [&]() {
        return x2::detail::party(g.api, {Guest::base, Guest::base + sizeof g.data},
                                 Guest::base + Guest::first_hp, f, nullptr, true);
    };
    const auto& pack = f.loadout;
    half(data + 0x7940 + 510, 0x2043);
    data[0x7b40 + 255] = 2;
    // Empty positions may retain counts but have no item/accessory tag.
    half(data + 0x7940 + 4, 0x00ff);
    data[0x7b40 + 2] = 3;
    half(data + 0x7c80, 0xffff);
    data[0x7d80] = 0xff;
    half(data + 0x7c80 + 254, 0x9000);
    data[0x7d80 + 127] = 7;
    half(g.actor(0) + 30, 0x9000);
    half(g.actor(0) + 32, 0x907f);
    half(g.actor(1) + 30, 0xff);
    half(g.actor(1) + 32, 0xffff);
    half(g.actor(2) + 30, 0x9000);
    data[0x77e8] = 2;
    data[0x77e9] = 0;
    data[0x77ea] = 0xff;
    assert(g.decode(f) && !pack.items_known && !pack.gear_known);
    g.transferred = 0;
    assert(sample() && g.transferred < 3600);
    assert(pack.items_known && pack.item_count == 1 && pack.items[0].id == 0x2043);
    assert(pack.items[0].quantity == 2 && pack.gear_known && pack.gear_count == 4);
    assert(pack.wearers == 7); // Includes a visible but unequipped reserve.
    assert(pack.gear[0].wearer == 0 && pack.gear[0].id == 0x9000);
    assert(pack.gear[1].wearer == 1 && pack.gear[1].id == 0x9000);
    assert(pack.gear[2].wearer == 1 && pack.gear[2].id == 0x907f && pack.gear[2].slot == 1);
    assert(pack.gear[3].wearer == -1 && pack.gear[3].quantity == 7 && pack.gear[3].slot == 127);
    assert(pack.gear[3].kind == loadout::Kind::Accessory && !pack.gear[3].slots);

    // The base party ends before the last pair of accessories. A mapping
    // that includes only that party must not trigger a longer guest read.
    for (unsigned tail = 28; tail <= 34; ++tail) {
        const auto hp = Guest::base + Guest::first_hp;
        assert(x2::detail::party(g.api, {Guest::base, hp + 2 * 0x80 + tail}, hp, f, nullptr, true));
        assert(pack.items_known && pack.gear_known == (tail == 34));
        assert(pack.gear_count == (tail == 34 ? 4 : 0));
    }
    assert(!g.outside && !g.writes);
    g.unavailable = Guest::base + Guest::first_hp + 2 * 0x80 + 33;
    assert(sample() && !pack.gear_known && pack.items_known);
    g.unavailable = 0;

    // An unjoined record has no visible equipment even with plausible IDs.
    half(g.actor(1) + 30, 0x9056);
    assert(sample() && pack.gear_count == 5 && pack.gear[3].wearer == 2);
    g.actor(1)[16] = 0;
    assert(sample() && pack.gear_count == 4 && pack.wearers == 3);
    half(g.actor(0) + 30, 0x9080);
    assert(sample() && !pack.gear_known && !pack.gear_count && pack.items_known && !pack.wearers);
    half(g.actor(0) + 30, 0x9000);
    g.unavailable = Guest::base + origin + 0x7d80;
    assert(sample() && !pack.gear_known && pack.items_known);
    g.unavailable = Guest::base + origin + 0x7b40;
    assert(sample() && !pack.items_known && pack.gear_known);
    g.unavailable = 0;
    half(data + 0x7940, 0x2044);
    data[0x7b40] = 1;
    assert(sample() && !pack.items_known && !pack.item_count);
    data[0x7b40] = 0;
    g.change_after_read = Guest::base + origin + 0x7d80 + 127;
    assert(sample() && pack.items_known && !pack.gear_known);
    assert(sample() && pack.gear_known && pack.gear[3].quantity == 6);
    g.change_after_read = Guest::base + origin + 0x77e8;
    assert(sample() && !pack.items_known && !pack.gear_known);
    data[0x77e8] = 2;
    g.actor(1)[16] = 1;
    for (unsigned i = 0; i < 3; ++i) {
        half(g.actor(i) + 30, 0x9000);
        half(g.actor(i) + 32, 0x907f);
    }
    for (unsigned i = 0; i < 128; ++i) {
        half(data + 0x7c80 + 2 * i, 0x9000 + i);
        data[0x7d80 + i] = 99;
    }
    assert(sample() && pack.gear_known && pack.gear_count == 134);
    assert(pack.gear[5].wearer == 2 && pack.gear[6].wearer == -1 && pack.gear[133].slot == 127);
    assert(g.decode(f) && !pack.gear_known && !pack.items_known);
}

void dressphere_order() {
    Guest g;
    Frame f{};
    constexpr unsigned ids[] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,18,21,28,29};
    for (unsigned i = 0; i < 19; ++i) {
        std::memset(&g.quantity(1), 0, 29);
        g.quantity(ids[i]) = 2;
        assert(g.decode(f));
        assert(f.dresspheres == (1LL<<i));
    }
    std::memset(&g.quantity(1), 0, 29);
    g.quantity(16) = g.quantity(17) = g.quantity(26) = 1;
    assert(g.decode(f) && f.dresspheres == -1);
    g.quantity(29) = 255;
    assert(g.decode(f) && f.dresspheres == -1);
}

void bad_health_invalidates_the_whole_sample() {
    Guest g;
    Frame f{};
    f.game = Game::X;
    f.gil = 77;
    auto* p = g.actor(2);
    for (auto v : {0u, 1u, 100000u, 0xffffffffu}) {
        Guest::put(p+8, v);
        assert(!g.decode(f));
        assert(f.game == Game::X && f.gil == 77 && !f.count);
    }
    Guest::put(p+8, 99999);
    Guest::put(p+12, 9999);
    assert(g.decode(f));
    Guest::put(p+12, 10000);
    assert(!g.decode(f));
    Guest::put(p+12, 1);
    assert(!g.decode(f));
    Guest::put(p+12, 200);
    p[25] = 0;
    assert(!g.decode(f));
    p[25] = 100;
    assert(!g.decode(f));
    p[25] = 1;
    assert(g.decode(f) && f.party[2].level == 1);
    p[25] = 99;
    assert(g.decode(f) && f.party[2].level == 99);
    p[26] = 255;
    assert(!g.decode(f));
}

// A sparse synthetic module with a header and a small populated data
// range. No RAM allocation is needed for the rest of the BSS.
struct Module {
    Guest g;
    EdenDsmodHostApi api{};
    uint8_t header[0x60]{};
    uint8_t combat[0x5200]{};
    uint8_t display[0x140]{}, event[32]{};
    bool close_during_copy = false;
    bool change_event_during_copy = false;
    uint64_t base = 0x100000000ULL;
    unsigned data_reads = 0, page_reads = 0;
    size_t transferred = 0;
    bool loaded = true;
    uint64_t writable() const { return base + 0x1246000; }
    uint64_t end() const { return writable() + 0x395d3000; }
    uint64_t fixture() const { return writable() + 0x38732c3c - Guest::first_hp; }
    int shift = 0;
    bool release_during_read = false;
    uint64_t encounter() const { return writable() + uint64_t(0x4000000 + shift); }

    void select_page(uint64_t address) {
        std::memset(display, 0, sizeof display);
        std::memset(event, 0, sizeof event);
        display[0] = 1;
        display[0x48] = event[28] = 2;
        display[0x4c] = 0x20;
        display[0x88] = display[0x8c] = 1;
        event[1] = event[3] = 1;
        for (unsigned at : {0u, 8u, 0x28u, 0x30u, 0x58u, 0x60u})
            std::memcpy(display + 0xd8 + at, &address, 8);
        std::memcpy(event + 8, &address, 8);
        std::memcpy(event+16, &address, 8);
    }
    uint64_t subtitle(size_t pos, uint8_t speaker = 0xff) {
        assert(pos + 512 <= sizeof g.data);
        auto* p = g.data + pos;
        if (speaker != 0xff) {
            *p++ = 0x13; *p++ = uint8_t(0x30 + speaker); *p++ = 3;
        }
        for (auto line : {"A sample sentence.", "Future information."}) {
            for (auto s = line; *s; ++s)
                *p++ = uint8_t((*s == ' ' || *s == '.') ? *s+0x1a : *s+0x0f);
            *p++ = 1;
        }
        return fixture() + pos;
    }
    void owner(uint64_t ptr) {
        auto* dst = g.data + Guest::first_hp - 0x81cc - 0x750;
        Guest::put(dst, uint32_t(ptr));
        Guest::put(dst+4, uint32_t(ptr >> 32));
    }
    void phase(uint32_t n) { Guest::put(g.data + Guest::first_hp - 0x81cc - 0x30, n); }
    uint8_t* row(unsigned id) {
        assert(id < 3);
        return combat + 0x3b8 + id*0x1868;
    }
    void player(unsigned id, unsigned hp, unsigned mp) {
        auto* p = row(id);
        Guest::put(p-4, 13+id);
        Guest::put(p, 1000+id);
        Guest::put(p+4, 120+id);
        Guest::put(p+8, 900+id);
        Guest::put(p+12, 100+id);
        std::memset(p+0x12, 11, 8);
        Guest::put(p+0x30, hp);
        Guest::put(p+0x34, mp);
    }

    bool mapped(uint64_t a, uint64_t n) const {
        return loaded && a >= base && a < end() && n && n <= end() - a;
    }

    bool read(uint64_t a, void* dst, size_t n) {
        if (!mapped(a, n)) return false;
        transferred += n;
        const auto delta = a - base;
        if (delta < sizeof header && n <= sizeof(header) - delta) {
            std::memcpy(dst, header + delta, n);
            return true;
        }
        assert(a >= writable());
        ++data_reads;
        if (a == writable() + 0x39390de8 - 0xd8 && n == sizeof display) {
            std::memcpy(dst, display, n);
            return true;
        }
        if (a == writable() + 0x38db76a0 - 16 && n == sizeof event) {
            std::memcpy(dst, event, n);
            return true;
        }
        if (n == 512) {
            ++page_reads;
            if (close_during_copy) display[0] = 0;
            if (change_event_during_copy) event[8] ^= 8;
        }
        std::memset(dst, 0, n);
        const auto left = std::max(a, encounter());
        const auto right = std::min(a + n, encounter() + sizeof(combat));
        if (left < right)
            std::memcpy(static_cast<uint8_t*>(dst) + (left-a), combat + (left-encounter()), right-left);
        if (left < right && n == 60 && release_during_read) owner(0);
        const auto first = std::max(a, fixture());
        const auto last = std::min(a + n, fixture() + sizeof(g.data));
        if (last <= first) return true;
        const auto address = Guest::base + (first - fixture());
        return g.api.read_memory(&g, address, static_cast<uint8_t*>(dst) + (first-a), last-first);
    }

    Module() {
        Guest::put(header+0x10, 0x304f524e);
        Guest::put(header+0x18, 0x138b000);
        Guest::put(header+0x24, 0x100000);
        Guest::put(header+0x28, 0x100000);
        Guest::put(header+0x2c, 0x1146000);
        Guest::put(header+0x30, 0x1246000);
        Guest::put(header+0x34, 0x145000);
        Guest::put(header+0x38, 0x3948e000);
        std::memcpy(header + 0x40, x2::detail::kModuleBuild, 32);
        api.userdata = this;
        api.main_base = base + 0x50000000;
        api.is_mapped = [](void* u, uint64_t a, uint64_t n) -> EdenDsmodBool {
            return static_cast<Module*>(u)->mapped(a, n);
        };
        api.read_memory = [](void* u, uint64_t a, void* dst, size_t n) -> EdenDsmodBool {
            return static_cast<Module*>(u)->read(a, dst, n);
        };
        api.write_memory = [](void* u, uint64_t, const void*, size_t) -> EdenDsmodBool {
            ++static_cast<Module*>(u)->g.writes;
            return 0;
        };
    }
    void attach(x2::Reader& reader, Frame& f) {
        for (int i = 0; i < 128 && !reader.sample(api, f); ++i) {}
        assert(f.game == Game::X2 && f.count == 3 && f.party[1].hp == 401);
    }
};

void read_only_live_sample() {
    Module m;
    Frame f;
    x2::Reader reader;
    m.attach(reader, f);
    Guest::put(m.g.actor(1), 47);
    m.data_reads = 0;
    m.transferred = 0;
    assert(reader.sample(m.api, f));
    assert(f.party[1].hp == 47);
    assert(m.data_reads == 8 && m.transferred < 1024);
    // A level-up with unchanged vitals is visible in the same field read.
    m.g.actor(1)[25] = 15;
    m.data_reads = 0;
    m.transferred = 0;
    assert(reader.sample(m.api, f) && f.party[1].hp == 47 && f.party[1].level == 15);
    assert(m.data_reads == 8 && m.transferred < 1024);
    m.g.unavailable = Guest::base + Guest::first_hp + 6;
    assert(!reader.sample(m.api, f));
    assert(f.party[1].hp == 47);
    m.g.unavailable = 0;
    assert(reader.sample(m.api, f));
}

void live_battle() {
    Module m;
    Frame f;
    x2::Reader reader;
    m.attach(reader, f);
    auto* slots = m.g.data + Guest::purse + 16;
    slots[0] = 1;
    slots[1] = 2;
    slots[2] = 0xff;
    m.g.actor(0)[16] = 0;
    m.player(0, 123, 0);
    m.player(1, 345, 25);
    m.player(2, 345, 11);
    assert(reader.sample(m.api, f) && f.mode != Mode::Battle);
    assert(f.count == 2 && f.party[0].hp == 401 && f.party[1].hp == 402);
    m.phase(5);
    assert(reader.sample(m.api, f) && f.mode != Mode::Battle);
    m.owner(m.encounter());
    assert(reader.sample(m.api, f) && f.mode == Mode::Battle);
    assert(f.count == 2 && f.party[0].hp == 345 && f.party[0].mp == 25);
    assert(!std::strcmp(f.party[0].name, "Rikku") && f.party[0].max_hp == 1001);
    assert(!std::strcmp(f.party[1].name, "Paine") && f.party[1].mp == 11);
    assert(f.party[0].level == 14 && f.party[1].level == 15);
    m.player(2, 0, 9);
    assert(reader.sample(m.api, f) && f.party[1].hp == 0 && !std::strcmp(f.party[1].status, "KO"));
    m.g.actor(0)[16] = 1;
    slots[0] = 2;
    slots[1] = 0;
    slots[2] = 1;
    assert(reader.sample(m.api, f) && f.count == 3 && f.party[1].hp == 123);
    assert(f.party[0].hp == 0 && f.party[1].mp == 0 && f.party[2].mp == 25);
    assert(f.party[0].level == 15 && f.party[1].level == 13 && f.party[2].level == 14);
    Guest::put(m.row(1), 800);
    Guest::put(m.row(1)+4, 200);
    assert(reader.sample(m.api, f) && f.party[2].hp == 345);
    assert(f.party[2].max_hp == 800 && f.party[2].max_mp == 200 && !f.party[2].status);
    // During a spherechange use the actor vitals right away. A label can
    // return once the equipped job and both field maximums catch up.
    m.g.actor(1)[26] = 8;
    m.g.quantity(8) = 1;
    Guest::put(m.g.actor(1)+8, 800);
    assert(reader.sample(m.api, f) && !f.party[2].status);
    Guest::put(m.g.actor(1)+12, 200);
    assert(reader.sample(m.api, f) && f.mode == Mode::Battle);
    assert(f.party[2].hp == 345 && f.party[2].mp == 25 && !std::strcmp(f.party[2].status, "Songstress"));
    assert(f.dresspheres & (1LL<<7));
    m.player(1, 5000, 1);
    assert(reader.sample(m.api, f) && f.mode != Mode::Battle && f.party[0].hp == 402);
    m.player(1, 340, 8);
    m.g.actor(1)[25] = 15;
    assert(reader.sample(m.api, f) && f.mode != Mode::Battle && f.party[2].hp == 401);
    assert(f.party[2].level == 15);
    m.g.actor(1)[25] = 14;
    m.release_during_read = true;
    assert(reader.sample(m.api, f) && f.mode != Mode::Battle);
    assert(f.party[0].hp == 402 && f.party[1].hp == 400 && f.party[2].hp == 401);
    m.release_during_read = false;
    for (auto bad : {uint64_t(0), m.writable() - 8, m.encounter() + 1, m.end() - 8, uint64_t(UINT64_MAX)}) {
        m.owner(bad);
        assert(reader.sample(m.api, f) && f.mode != Mode::Battle);
    }
}

void shifted_battle() {
    Module m;
    x2::Reader reader;
    Frame f;
    m.attach(reader, f);
    m.phase(2);
    for (int displacement : {0x8b000, -0x8b000, 0xd41000}) {
        m.shift = displacement;
        m.player(0, 234, 31);
        m.player(1, 345, 25);
        m.player(2, 100, 9);
        m.owner(m.encounter());
        assert(reader.sample(m.api, f));
        assert(f.mode == Mode::Battle && f.party[0].hp == 234 && f.party[1].mp == 25);
        m.player(2, 66, 9);
        m.transferred = 0;
        assert(reader.sample(m.api, f) && f.party[2].hp == 66);
        assert(m.transferred < 1250);
        m.owner(0);
        assert(reader.sample(m.api, f) && f.mode != Mode::Battle);
    }
}

void selected_subtitle() {
    Module m;
    x2::Reader reader;
    Frame f;
    m.attach(reader, f);
    const auto a = m.subtitle(0x9400, 1);
    const auto b = m.subtitle(0x9600, 2);
    const auto unnamed = m.subtitle(0x9800);
    auto config = [&](unsigned bits){ Guest::put(m.g.data + Guest::purse - 8, bits); };
    auto sample = [&](){
        assert(reader.sample(m.api, f));
        return *f.line.text != 0;
    };
    config(0x220);
    m.select_page(a);
    assert(!sample() && sample());
    assert(!std::strcmp(f.line.text, "A sample sentence.") && !std::strcmp(f.line.speaker, "Rikku"));
    // The next ordinary page can have bit 14 set in display +0x4c.
    m.select_page(unnamed);
    m.display[0x4d] = 0x40;
    m.display[0x59] = 0x40;
    assert(!sample());
    m.display[0x8c] = 3;
    m.transferred = 0;
    assert(sample() && !*f.line.speaker && !std::strcmp(f.line.text, "A sample sentence."));
    assert(m.transferred < 1900);
    m.select_page(b);
    m.display[0x4d] = 0x40;
    assert(!sample() && sample() && !std::strcmp(f.line.speaker, "Paine"));
    // A fresh event can open one sample after its cursors change.
    m.select_page(a);
    m.display[0x59] = 0x40;
    m.event[28] = 1;
    const auto reads = m.page_reads;
    assert(!sample());
    m.event[28] = 2;
    assert(!sample() && m.page_reads == reads);
    assert(sample() && !std::strcmp(f.line.speaker, "Rikku"));
    m.select_page(b);
    m.event[28] = 1;
    assert(!sample() && !sample());
    m.event[28] = 2;
    assert(!sample() && !sample()); // The pending selection expires after one tick.
    m.select_page(a);
    m.event[28] = 1;
    assert(!sample());
    m.event[28] = 2;
    config(0);
    assert(!sample());
    config(0x220);
    assert(!sample() && !sample()); // No replay after a settings change.
    m.g.data[0x9800] = 4; // Unsupported control before the page text.
    m.select_page(unnamed);
    assert(!sample() && !sample());
    m.select_page(a);
    assert(!sample() && sample());
    m.owner(m.encounter());
    assert(!sample());
    m.owner(0);
    assert(!sample() && !sample()); // Stale pre-battle page still selected.
    m.select_page(b);
    assert(!sample() && sample() && !std::strcmp(f.line.speaker, "Paine"));
    config(0);
    assert(!sample());
    config(0x200);
    assert(!sample());
    m.select_page(a);
    assert(!sample() && sample() && !*f.line.speaker);
    config(0x220);
    m.select_page(b);
    assert(!sample());
    m.close_during_copy = true;
    assert(!sample());
    m.close_during_copy = false;
    m.select_page(a);
    assert(!sample());
    m.change_event_during_copy = true;
    assert(!sample());
    m.change_event_during_copy = false;
    m.select_page(a);
    assert(!sample() && !sample()); // Restoring a stale event cannot restart it.
    m.select_page(b);
    assert(!sample() && sample());

    // Present a fresh page for every denied control, then verify recovery.
    auto reject = [&](auto alter) {
        m.select_page(a);
        alter();
        const auto before = m.page_reads;
        assert(!sample() && !sample());
        assert(m.page_reads == before);
        m.select_page(b);
        assert(!sample() && sample());
    };
    reject([&]{ m.event[8] ^= 8; });
    for (unsigned at : {1u, 3u}) {
        reject([&]{ m.event[at] = 0; });
        reject([&]{ m.event[at] |= 0x40; });
    }
    reject([&]{ m.event[28] = 0; });
    reject([&]{ m.event[29] = 1; });
    reject([&]{ m.display[0x48] = 0; });
    reject([&]{ m.display[0x49] = 1; });
    reject([&]{ m.display[0x88] = 0xff; });
    reject([&]{ m.display[0x8c] = 0; });
    reject([&]{ m.display[0x8c] = 2; });
    reject([&]{ m.display[0] = 0; });
    m.select_page(a);
    m.event[3] = 0;
    assert(!sample() && !sample());
    m.event[3] = 1;
    assert(!sample() && !sample()); // A marker alone cannot select a page.
    m.select_page(b);
    assert(!sample() && sample());
    for (unsigned delta : {0u, 8u, 0x28u, 0x30u, 0x58u, 0x60u}) {
        m.select_page(a);
        m.display[0xd8+delta] ^= 8;
        assert(!sample() && !sample());
    }
    m.select_page(a);
    assert(!sample() && sample());
    m.g.data[Guest::purse + 18] = 0xff;
    m.g.actor(2)[16] = 0;
    m.select_page(b);
    assert(!sample() && sample() && !*f.line.speaker);
    m.select_page(UINT64_MAX - 16);
    assert(!sample() && !sample());
    m.select_page(a);
    Guest::put(m.g.data+Guest::first_hp-0x81cc+0xbc, 70);
    assert(!sample() && !sample());
}

void separate_module() {
    Module m;
    auto& api = m.api;
    x2::Reader reader;
    Frame f{};
    m.attach(reader, f);
    const auto n = m.data_reads;
    m.header[0x5f] ^= 1;
    assert(!reader.sample(api, f) && m.data_reads == n);
    m.header[0x5f] ^= 1;
    m.header[0x38] ^= 1;
    assert(!reader.sample(api, f) && m.data_reads == n);
    m.header[0x38] ^= 1;
    assert(reader.sample(api, f));
    auto* block = m.g.data + (Guest::first_hp - 0x81cc);
    Guest::put(block, 0);
    Guest::put(block + 0xbec, 0);
    block[0x114c] = 0;
    assert(!reader.sample(api, f));
    // The title initializes again in a different room after a defeat.
    // Its retained play clock must not make the sample party appear live.
    Guest::put(block, 23);
    assert(!reader.sample(api, f) && reader.program_loaded());
    block[0x114c] = 1;
    assert(reader.sample(api, f) && f.count == 3);
    block[0x114c] = 0;
    Guest::put(block + 0xbec, 2);
    assert(reader.sample(api, f));
    Guest::put(block + 0xbec, 0);
    m.g.actor(0)[16] = 0;
    auto* slots = m.g.data + Guest::purse + 16;
    slots[0] = 1;
    slots[1] = 2;
    slots[2] = 0xff;
    assert(reader.sample(api, f) && f.count == 2);
    Guest::put(block, 286);
    assert(reader.sample(api, f) && f.count == 2 && f.party[0].hp == 401);
    Guest::put(block, 11);
    assert(reader.sample(api, f) && f.count == 2 && f.party[0].hp == 401);
    m.loaded = false;
    assert(!reader.sample(api, f) && f.party[0].hp == 401);
    m.loaded = true;
    api.main_size = UINT64_MAX;
    assert(!reader.sample(api, f));
    api.main_size = 0;
    api.is_mapped = nullptr;
    assert(!reader.sample(api, f));
}

void voice_completion() {
    Module m;
    auto& g = m.g;
    x2::Reader reader;
    Frame f;
    m.attach(reader, f);
    auto* block = g.data + (Guest::first_hp - 0x81cc);
    Guest::put(block + 0x138, 525);
    auto pending = [&](unsigned n) {
        std::memset(block+0x21ec, 0, 0x4000);
        for (unsigned i = 0; i < n; ++i) block[0x21ec + i/8] |= uint8_t(1u << (i%8));
        Guest::put(block + 0xbc, 8000+n*2);
        assert(reader.sample(m.api, f));
    };
    pending(525);
    assert(f.progress_percent == 0);
    pending(521);
    assert(f.progress_percent == 0);
    pending(520);
    assert(f.progress_percent == 1);
    pending(234);
    assert(f.progress_percent == 58);
    pending(25);
    assert(f.progress_percent == 100);
    pending(0);
    assert(f.progress_percent == 100);
    pending(526);
    assert(f.progress_percent == -1);
    g.unavailable = Guest::base + Guest::first_hp - 0x81cc + 0x21ec + 0x2001;
    pending(133);
    assert(f.progress_percent == -1);
    g.unavailable = 0;
    Guest::put(block + 0x138, 123);
    pending(100);
    assert(f.progress_percent == -1);
}

void unavailable_memory() {
    Guest g;
    Frame f{};
    g.unavailable = Guest::base + Guest::purse;
    assert(!g.decode(f));
    assert(f.gil == -1 && f.dresspheres == -1);
    g.unavailable = Guest::base + Guest::first_hp + 0x100;
    assert(!g.decode(f));
    const auto n = g.reads;
    assert(!g.decode(f, 0));
    assert(!g.decode(f, UINT64_MAX-10));
    assert(g.reads == n);
    g.api.read_memory = nullptr;
    assert(!g.decode(f));
    x2::Reader reader;
    assert(!reader.sample(g.api, f));
}
}  // namespace

int main() {
    labels_and_vitals();
    creature_creator();
    bag_and_accessories();
    party_membership();
    dressphere_order();
    bad_health_invalidates_the_whole_sample();
    unavailable_memory();
    voice_completion();
    read_only_live_sample();
    live_battle();
    shifted_battle();
    separate_module();
    selected_subtitle();
}
