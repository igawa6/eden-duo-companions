#include "x/reader.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace {
using spira::Frame;
using spira::Game;
using spira::Mode;
using spira::x::Reader;

constexpr size_t actor = 0x55cc;
constexpr size_t stride = 0x94;
constexpr size_t roster = 0x3d58;
constexpr size_t minimum = actor + 8 * stride;

// Synthetic records generated from public field definitions. Never use a save
// file as a test fixture.
struct Guest {
    std::vector<uint8_t> bytes;
    explicit Guest(size_t n) : bytes(n) {}
    void put(size_t offset, uint32_t n) {
        for (unsigned i = 0; i < 4; ++i) bytes[offset + i] = uint8_t(n >> (8 * i));
    }
    void make_party(size_t at) {
        assert(at + minimum <= bytes.size());
        put(at, 106);
        put(at + 0xbc, 4500);
        put(at + 0xbec, 602);
        put(at + 0x3d10, 0x02000005);
        put(at + 0x3d48, 54321);
        std::fill_n(bytes.begin() + at + roster, 20, 0xff);
        bytes[at + roster] = 4;
        bytes[at + roster + 1] = 0;
        bytes[at + roster + 3] = 1;
        for (size_t i = 0; i < 8; ++i) {
            const size_t p = at + actor + i * stride;
            put(p + 4, 700 + unsigned(i));
            put(p + 8, 80);
            put(p + 0x1c, 500 + unsigned(i));
            put(p + 0x20, 40 + unsigned(i));
            put(p + 0x24, 700 + unsigned(i));
            put(p + 0x28, 80);
            bytes[p + 0x2c] = i == 4 || i < 2 ? 17 : 0;
            bytes[p + 0x39] = uint8_t(25 + i);
            bytes[p + 0x3a] = 100;
        }
    }
};

// Sparse virtual module. The mock advertises a large BSS but materializes
// only the NRO header and generated party fields needed by this test.
struct LoadedProgram {
    static constexpr uint64_t start = 0x704a320000ull;
    static constexpr uint64_t image = spira::x::image_size;
    static constexpr uint64_t bss = 0x39d5a000;
    static constexpr uint64_t data = start + 0x1107000;
    static constexpr uint64_t end = start + image + bss;
    uint64_t body = data + spira::x::live_offset;
    Guest sample{minimum};
    std::map<uint64_t, std::vector<uint8_t>> fields;
    void put(uint64_t at, uint64_t value, size_t n = 4) {
        assert(at >= data && at < end && n <= end - at && n <= 8);
        auto& target = fields[at];
        target.resize(n);
        for (size_t i = 0; i < n; ++i) target[i] = uint8_t(value >> (8 * i));
    }
    Guest metadata{0x60};
    bool active = true;
    unsigned mapped = 0, reads = 0;
    size_t amount = 0;
    uint64_t interrupt = 0, blocked = 0, change_after_read = 0;
    EdenDsmodHostApi host{};
    void select_x() {
        std::memcpy(metadata.bytes.data() + 0x40, spira::x::program_id, 32);
    }
    LoadedProgram() {
        sample.make_party(0);
        std::memcpy(metadata.bytes.data() + 0x10, "NRO0", 4);
        metadata.put(0x18, image);
        metadata.put(0x24, 0x100000);
        metadata.put(0x28, 0x100000);
        metadata.put(0x2c, 0x100000);
        metadata.put(0x30, 0x1107000);
        metadata.put(0x34, image - (data - start));
        metadata.put(0x38, bss);
        for (size_t i = 0; i < 32; ++i) metadata.bytes[0x40 + i] = uint8_t(i + 17);
        host.userdata = this;
        host.main_base = start + (2ull << 30) + 0x39000;
        host.main_size = 0;
        host.is_mapped = [](void* ptr, uint64_t at, uint64_t n) -> uint32_t {
            auto& p = *static_cast<LoadedProgram*>(ptr);
            ++p.mapped;
            return p.active && at >= start && at < end && n <= end - at;
        };
        host.write_memory = [](void*, uint64_t, const void*, size_t) -> uint32_t {
            assert(false && "read-only companion attempted a write");
            return 0;
        };
        host.read_memory = [](void* ptr, uint64_t at, void* out, size_t n) -> uint32_t {
            auto& p = *static_cast<LoadedProgram*>(ptr);
            ++p.reads;
            p.amount += n;
            if (!p.active || (at <= p.blocked && p.blocked - at < n)) return 0;
            if (at >= start && at < start + 0x60 && n <= start + 0x60 - at) {
                std::memcpy(out, p.metadata.bytes.data() + (at - start), n);
                return 1;
            }
            // The guest callback must never copy module instructions or RO.
            assert(at >= data && at < end && n <= end - at);
            std::memset(out, 0, n);
            const auto first = std::max(p.body, at);
            const auto last = std::min<uint64_t>(p.body + p.sample.bytes.size(), at + n);
            if (first < last)
                std::memcpy(static_cast<uint8_t*>(out) + (first - at),
                            p.sample.bytes.data() + (first - p.body), last - first);
            if (p.change_after_read && p.change_after_read >= at && p.change_after_read < at + n) {
                p.sample.bytes.at(p.change_after_read - p.body) ^= 1;
                p.change_after_read = 0;
            }
            if (p.interrupt && n == 0x84 && at >= data && at < p.body - 0x10000) {
                p.put(p.interrupt, 0, p.interrupt == p.body - 0x30 ? 4 : 8);
                p.interrupt = 0;
            }
            for (const auto& field : p.fields) {
                const auto begin = std::max(field.first, at);
                const auto stop = std::min<uint64_t>(field.first + field.second.size(), at + n);
                if (begin < stop)
                    std::memcpy(static_cast<uint8_t*>(out) + (begin - at),
                                field.second.data() + (begin - field.first), stop - begin);
            }
            return 1;
        };
    }
};

void reads_party_and_refreshes() {
    LoadedProgram p;
    p.select_x();
    auto& g = p.sample;
    constexpr size_t at = 0;
    g.bytes[0x13] = 2; // Never infer active battle from this saved bit.
    Reader reader;
    Frame f;
    for (int n = 0; n < 12 && !f.count; ++n) reader.sample(p.host, f);
    assert(f.game == Game::X && f.mode == Mode::Unknown);
    assert(f.count == 3 && f.party[0].active && f.party[1].active && !f.party[2].active);
    assert(std::strcmp(f.party[0].name, "Wakka") == 0);
    assert(std::strcmp(f.party[1].name, "Tidus") == 0);
    assert(std::strcmp(f.party[2].name, "Yuna") == 0);
    assert(f.party[0].hp == 504 && f.party[0].mp == 44);
    assert(f.party[0].max_hp == 704 && f.party[0].max_mp == 80);
    assert(f.party[0].gauge == 29 && !f.party[0].status);
    assert(f.gil == 54321 && f.primers == 0x02000005 && f.location == 106);
    assert(f.story == 602 && f.play_seconds == 4500);
    std::swap(g.bytes[at + roster], g.bytes[at + roster + 3]);
    g.put(at + actor + stride + 0x1c, 0);
    g.put(at + actor + stride + 0x20, 0);
    g.put(at + 0x3d48, 0);
    g.put(at + 0xbc, 4501);
    g.put(at + 0x3d10, 0xffffffff);
    p.reads = p.amount = 0;
    assert(reader.sample(p.host, f));
    assert(p.reads == 7 && p.amount < 1600);
    assert(f.party[0].hp == 0 && f.party[0].mp == 0 && f.party[0].active);
    assert(std::strcmp(f.party[0].status, "KO") == 0);
    assert(f.gil == 0 && f.play_seconds == 4501 && f.primers == 0x03ffffff);
    assert(!f.party[2].active && f.party[2].hp == 504);
    for (unsigned bit = 0; bit < 26; ++bit) {
        g.put(at + 0x3d10, 1u << bit);
        assert(reader.sample(p.host, f) && f.primers == (1u << bit));
    }
    g.bytes[at + roster] = 255;
    assert(reader.sample(p.host, f) && f.count == 2 && f.party[0].active);
    g.bytes[at + roster + 1] = 255;
    assert(!reader.sample(p.host, f)); // A bench without a front line is incomplete.
}

void character_progress() {
    LoadedProgram p;
    p.select_x();
    auto& game = p.sample;
    auto& b = game.bytes;
    // An out-of-order front line, a reserve and a guest. Growth is tied
    // to the player table, never to the slot that renders the portrait.
    b[roster + 4] = 7;
    b[actor + 7 * stride + 0x2c] = 1;
    constexpr auto wakka = actor + 4 * stride;
    for (unsigned id : {0, 1, 4, 7}) {
        const auto base = actor + id * stride;
        game.put(base + 0x14, 800000 + id);
        game.put(base + 0x18, 97 + id);
        b[base + 0x3b] = 9 + id;
        b[base + 0x3c] = 20 + id;
        for (int i = 0; i < 8; ++i) b[base + 0x2f + i] = uint8_t(100 + i + id);
        b[base + 0x38] = 16;
        game.put(base + 0x88, (1u << 16) | 4);
        for (unsigned i = 0; i < 17; ++i) {
            const auto count = i == 2 || i == 16 ? 0 : 300 + i + id;
            b[base + 0x60 + 2 * i] = uint8_t(count);
            b[base + 0x61 + 2 * i] = uint8_t(count >> 8);
        }
    }
    Reader reader;
    Frame f;
    for (int i = 0; i < 12 && !f.count; ++i) reader.sample(p.host, f);
    assert(f.count == 4 && !f.party[3].growth.present());
    assert(f.party[0].growth.hero == 4 && f.party[1].growth.hero == 0);
    assert(f.party[2].growth.hero == 1 && !f.party[2].active);
    const auto& a = f.party[0].growth;
    assert(a.levels == 13 && a.spent == 24 && a.total == 800004 && a.carried == 101);
    for (unsigned i = 0; i < 8; ++i) assert(a.stats[i] == 104 + i);
    assert(a.drive == 16 && a.has_mode(16) && a.has_mode(2) && !a.has_mode(17));
    assert(a.remaining[0] == 304 && a.remaining[15] == 319 && a.remaining[16] == 0);
    p.reads = p.amount = 0;
    game.put(wakka + 0x60, 0xffff0000); // pending, then unavailable
    assert(reader.sample(p.host, f) && p.reads == 7 && p.amount == 1574);
    assert(a.remaining[0] == 0 && !a.has_mode(0) && a.remaining[1] == 65535);
    game.put(wakka + 0x88, a.learned | 1);
    assert(reader.sample(p.host, f) && a.has_mode(0));
    for (auto invalid : {0u, 1u, 0xffffffffu}) {
        game.put(wakka + 0x88, invalid);
        assert(reader.sample(p.host, f) && !a.equipped() && !a.learned && a.levels == 13);
    }
    game.put(wakka + 0x88, (1u << 17) - 1);
    for (unsigned i = 0; i < 17; ++i) {
        b[wakka + 0x38] = uint8_t(i);
        assert(reader.sample(p.host, f) && a.equipped() && a.drive == int(i));
    }
    b[wakka + 0x38] = 255;
    assert(reader.sample(p.host, f) && !a.equipped());
    b[wakka + 0x38] = 0;
    game.put(wakka + 0x14, 999999999);
    b[wakka + 0x3b] = 99;
    b[wakka + 0x3c] = 101;
    assert(reader.sample(p.host, f) && a.levels == 99 && a.spent == 101);
    for (int i = 0; i < 4; ++i) {
        game.put(wakka + 0x14, i == 2 ? 1000000000 : 1000);
        game.put(wakka + 0x18, i == 3 ? 1001 : 1);
        b[wakka + 0x3b] = i == 0 ? 100 : 0;
        b[wakka + 0x3c] = i == 1 ? 102 : 0;
        assert(reader.sample(p.host, f) && a.levels < 0 && !a.total && !a.carried);
        assert(a.equipped() && a.stats[7] == 111 && f.party[0].hp == 504);
    }
    std::swap(b[roster], b[roster + 3]);
    assert(reader.sample(p.host, f) && a.hero == 1 && a.levels == 10);
    assert(f.party[2].growth.hero == 4 && !f.party[2].active);
}

void capture_history() {
    LoadedProgram p;
    p.select_x();
    Reader reader;
    Frame f;
    for (int i=0;i<12&&!f.count;i++) reader.sample(p.host, f);
    assert(f.count && !f.arena.known);
    auto& b=p.sample.bytes;
    constexpr size_t first=0x420c;
    auto sample=[&](){return reader.sample(p.host,f,false,nullptr,true);};
    assert(sample() && f.arena.known && !f.arena.counts[0]);
    b[first+8]=1;
    b[first+77]=4;
    b[first+78]=7;
    b[first+103]=10;
    b[first+43]=b[first+59]=0xff;
    assert(sample() && f.arena.known && f.arena.counts[8]==1 &&
           f.arena.counts[77]==4 && f.arena.counts[78]==7 && f.arena.counts[103]==10);
    assert(!f.arena.counts[43] && !f.arena.counts[59]);
    b[first+103]=11;
    assert(sample() && !f.arena.known && !f.arena.counts[8] && f.count);
    b[first+103]=10;
    p.change_after_read=p.body+first+78;
    assert(sample() && !f.arena.known && f.count);
    assert(sample() && f.arena.known && f.arena.counts[78]==6);
    p.blocked=p.body+first;
    assert(sample() && !f.arena.known && f.count);
    p.blocked=0;
    assert(sample() && f.arena.known);
    assert(reader.sample(p.host,f) && !f.arena.known);
}

void current_bag_and_equipment() {
    LoadedProgram p;
    p.select_x();
    auto& b = p.sample.bytes;
    constexpr size_t ids = 0x3ecc, counts = 0x40cc, gear = 0x449c;
    auto half = [&](size_t pos, unsigned v) {
        b[pos] = uint8_t(v);
        b[pos + 1] = uint8_t(v >> 8);
    };
    half(ids, 0x2000);
    b[counts] = 9;
    half(ids + 6, 0x2001); // Zero count after the last copy was used.
    half(ids + 510, 0x206f);
    b[counts + 255] = 99;
    for (int who = 0; who < 7; ++who) {
        b[actor + who * stride + 0x2d] = 0xff;
        b[actor + who * stride + 0x2e] = 0xff;
    }
    auto piece = [&](unsigned slot, unsigned who, bool armor, bool worn) {
        const size_t at = gear + 22 * slot;
        half(at, armor ? 0x509d : 0x5046);
        b[at + 2] = 1;
        b[at + 4] = uint8_t(who);
        b[at + 5] = uint8_t(armor);
        b[at + 6] = worn ? uint8_t(who) : 0xff;
        b[at + 11] = 4;
        half(at + 14, 0x8000);
        half(at + 16, 0xff);
        half(at + 18, 0x8080);
        half(at + 20, 0xff);
        if (worn) b[actor + who * stride + 0x2d + unsigned(armor)] = uint8_t(slot);
    };
    piece(0, 0, false, false);
    piece(4, 0, true, true);
    piece(5, 2, true, false); // Still absent from the roster.
    piece(6, 1, true, false);
    b[gear + 6 * 22 + 3] = 2; // Hidden.
    piece(199, 4, false, true);
    Reader reader;
    Frame f;
    for (int i = 0; i < 12 && !f.count; ++i) reader.sample(p.host, f);
    assert(f.count == 3 && !f.loadout.items_known && !f.loadout.gear_known);
    p.reads = p.amount = 0;
    assert(reader.sample(p.host, f, true));
    assert(p.reads <= 22 && p.amount < 12000);
    const auto& pack = f.loadout;
    assert(pack.items_known && pack.item_count == 2);
    assert(pack.items[0].id == 0x2000 && pack.items[0].quantity == 9);
    assert(pack.items[1].id == 0x206f && pack.items[1].quantity == 99);
    assert(pack.gear_known && pack.gear_count == 3 && pack.wearers == 7);
    assert(pack.gear[0].slot == 199 && pack.gear[0].wearer == 0 && pack.gear[0].character == 4);
    assert(pack.gear[1].wearer == 1 && pack.gear[1].kind == spira::loadout::Kind::Armor);
    assert(pack.gear[2].wearer == -1 && pack.gear[2].owner == 1 && pack.gear[2].slots == 4);
    assert(pack.gear[2].abilities[0] == 0x8000 && !pack.gear[2].abilities[1]);
    assert(pack.gear[2].abilities[2] == 0x8080 && !pack.gear[2].abilities[3]);

    // A bad section does not suppress the independent channel or party.
    for (unsigned at : {0u, 2047u, 2048u, 4095u, 4096u, 4399u}) {
        p.blocked = p.body + gear + at;
        assert(reader.sample(p.host, f, true) && pack.items_known && !pack.gear_known && !pack.gear_count);
        assert(!pack.wearers);
    }
    p.blocked = p.body + counts;
    assert(reader.sample(p.host, f, true) && !pack.items_known && !pack.item_count && pack.gear_known);
    p.blocked = 0;
    p.change_after_read = p.body + counts;
    assert(reader.sample(p.host, f, true) && !pack.items_known && pack.gear_known);
    assert(reader.sample(p.host, f, true) && pack.items_known && pack.items[0].quantity == 8);
    p.change_after_read = p.body + gear + 14;
    assert(reader.sample(p.host, f, true) && !pack.gear_known);
    assert(reader.sample(p.host, f, true) && pack.gear_known && pack.gear[2].abilities[0] == 0x8001);
    b[actor + 0x2e] = 2;
    assert(reader.sample(p.host, f, true) && !pack.gear_known); // Cross-check wearer and slot.
    b[actor + 0x2e] = 4;
    b[gear + 11] = 5;
    assert(reader.sample(p.host, f, true) && !pack.gear_known);
    b[gear + 11] = 4;
    half(gear + 14, 0x8081);
    assert(reader.sample(p.host, f, true) && !pack.gear_known);
    half(gear + 14, 0xff);
    b[counts + 3] = 100;
    assert(reader.sample(p.host, f, true) && !pack.items_known && pack.gear_known);
    b[counts + 3] = 1;
    half(ids + 6, 0x2000);
    assert(reader.sample(p.host, f, true) && !pack.items_known); // Duplicate item.
    half(ids + 6, 0x2070);
    assert(reader.sample(p.host, f, true) && !pack.items_known);
    b[counts + 3] = b[counts + 255] = b[counts] = 0;
    assert(reader.sample(p.host, f, true) && pack.items_known && !pack.item_count);

    // Fill every slot and cross the two internal read boundaries.
    for (unsigned i = 0; i < 200; ++i) {
        piece(i, 4, false, i == 199);
        b[gear + 22 * i + 3] = 0;
    }
    for (unsigned i = 0; i < 112; ++i) {
        half(ids + i * 2, 0x2000 + i);
        b[counts + i] = 99;
    }
    assert(reader.sample(p.host, f, true) && pack.item_count == 112 && pack.gear_count == 200);
    assert(pack.gear[0].slot == 199 && pack.gear[199].slot == 198);
    assert(reader.sample(p.host, f) && !pack.items_known && !pack.gear_known);
}

void only_current_members() {
    LoadedProgram p;
    p.select_x();
    auto& g = p.sample;
    Reader reader;
    Frame f{};
    for (int n = 0; n < 12 && !f.count; ++n) reader.sample(p.host, f);
    // A bench slot can still point to someone who has left. The
    // historical bit and a populated record do not make them visible.
    g.bytes[actor + stride + 0x2c] = 0x10;
    assert(reader.sample(p.host, f) && f.count == 2 && !f.party[2].name);
    g.bytes[actor + stride + 0x2c] = 0;
    assert(reader.sample(p.host, f) && f.count == 2 && !f.party[2].name);
    // Conversely, a party flag alone does not put a person in the roster.
    g.bytes[actor + stride + 0x2c] = 0x11;
    g.bytes[roster + 3] = 255;
    assert(reader.sample(p.host, f) && f.count == 2 && !f.party[2].name);
    // An incomplete active line must not publish a stale person.
    g.bytes[actor + 0x2c] = 0x10;
    f = {};
    assert(!reader.sample(p.host, f) && f.count == 0 && !f.party[0].name);
}

void invalid_samples() {
    LoadedProgram p;
    p.select_x();
    Reader r;
    Frame f;
    for (int n = 0; n < 12 && !f.count; ++n) r.sample(p.host, f);
    assert(f.count == 3);
    // Any interrupted field read leaves a caller's existing frame intact.
    for (int offset : {-64, 0, 0xbec, 0x3d10, 0x55cc}) {
        p.blocked = p.body + offset;
        f = {};
        f.game = Game::X2;
        assert(!r.sample(p.host, f) && f.game == Game::X2 && !f.count);
        p.blocked = 0;
        assert(r.sample(p.host, f) && f.count == 3);
    }
    p.put(p.body - 0x40 + 5, 0xff0004, 3);
    p.put(p.body - 0x30, 4500);
    p.put(p.body - 0x2c, 54321);
    assert(!r.sample(p.host, f));
    p.fields.clear();
    assert(r.sample(p.host, f));
    for (unsigned damage = 0; damage < 7; ++damage) {
        auto& bad = p.sample;
        bad.make_party(0);
        switch (damage) {
        case 0: bad.bytes[roster + 3] = 4; break; // duplicate
        case 1: bad.bytes[roster] = 99; break;
        case 2: bad.put(actor + 0x1c, 9999999); break;
        case 3: bad.bytes[actor + 0x39] = 101; break;
        case 4: bad.bytes[actor + 0x3a] = 0; break;
        case 5: bad.bytes[actor + 0x2c] = 0; break;
        case 6: bad.put(0x3d48, UINT32_MAX); break;
        }
        assert(!r.sample(p.host, f));
    }
    p.sample.make_party(0);
    auto api = p.host;
    api.is_mapped = nullptr;
    assert(!r.sample(api, f));
    api = p.host;
    api.read_memory = nullptr;
    assert(!r.sample(api, f));
    api = p.host;
    api.main_base = UINT64_MAX - 4;
    api.main_size = 8;
    assert(!r.sample(api, f));
}

void active_window() {
    LoadedProgram p;
    p.select_x();
    Reader r;
    Frame f;
    for (int n = 0; n < 12 && !f.count; ++n) r.sample(p.host, f);
    assert(f.count == 3 && !f.line.text[0]);
    const uint64_t table = p.data + 0x393acea0;
    const uint64_t base = p.data + 0x700000;
    const uint64_t page = p.data + 0x912300;
    for (unsigned i = 0; i < 8; ++i) p.put(table + 8 * i, base + 0x1e0 * i, 8);
    p.put(base + 0x2c, 1, 2);
    p.put(base + 0x90, page + 0x300, 8);
    p.put(base + 0x98, page, 8);
    p.fields[page] = {0x50,0x7d,0x7d,0x4a,3,0x57,0x78,0x3b,0};
    // The game setting is authoritative even with a populated window.
    assert(r.sample(p.host, f) && !f.line.text[0]);
    p.sample.put(0x3d0c, 0x220);
    assert(r.sample(p.host, f) && !std::strcmp(f.line.speaker, "Ann"));
    assert(!std::strcmp(f.line.text, "Hi!"));
    p.sample.put(0x3d0c, 0x200);
    assert(r.sample(p.host, f) && !f.line.speaker[0] && f.line.text[0]);
    p.put(base + 0x2c, 0, 2);
    assert(r.sample(p.host, f) && !f.line.text[0]);
    // An option prompt or a macro for an unjoined person stays hidden.
    p.put(base + 0x2c, 2, 2);
    p.fields[page][0] = 0x10;
    assert(r.sample(p.host, f) && !f.line.text[0]);
    p.fields[page] = {0x13,0x32,0x4a,3,0x57,0x78,0x3b,0};
    assert(r.sample(p.host, f) && !f.line.text[0]);
    p.sample.put(0x3d0c, 0x220);
    p.fields[page] = {0x13,0x32,3,0x57,0x78,0x3b,0};
    assert(r.sample(p.host, f) && !f.line.speaker[0] && !std::strcmp(f.line.text, "Hi!"));
    p.fields[p.body + 0x634c + 40] = {0x50,0x7d,0x7d,0};
    assert(r.sample(p.host, f) && !f.line.speaker[0]);
    p.sample.bytes[actor + 2 * stride + 0x2c] = 0x10;
    assert(r.sample(p.host, f) && !std::strcmp(f.line.speaker, "Ann") && f.count == 3);
    p.sample.put(0x3d0c, 0x200);
    assert(r.sample(p.host, f) && !f.line.speaker[0] && f.line.text[0]);
    p.sample.put(0x3d0c, 0x220);
    p.fields[page][1] = 0x30;
    assert(r.sample(p.host, f) && !std::strcmp(f.line.speaker, "Tidus"));
    p.fields[page] = {0x57,0x78,0x3b,0};
    assert(r.sample(p.host, f) && !f.line.text[0]);
}

void battle_rows() {
    LoadedProgram p;
    p.select_x();
    Reader r;
    Frame f;
    for (int n = 0; n < 12 && !f.count; ++n) r.sample(p.host, f);
    assert(f.count == 3 && f.mode == Mode::Unknown);
    const auto owner = p.body - 0x1e20, phase = p.body - 0x30;
    uint64_t allocation = p.data + 0x500000;
    const auto row = [&](unsigned id) { return allocation + 0x554 + 0xfd0 * id; };
    const auto spawn = [&]() {
        p.put(owner, allocation, 8);
        for (unsigned id : {0, 1, 4}) {
            const auto ram = row(id);
            p.put(ram + 0x54, 700 + id);
            p.put(ram + 0x58, 80);
            p.put(ram + 0x7c, 60 + id, 1);
            p.put(ram + 0x7d, 100, 1);
            p.put(ram + 0x90, 405 + id);
            p.put(ram + 0x94, 38);
        }
    };
    spawn();
    assert(r.sample(p.host, f) && f.mode == Mode::Unknown);
    p.put(phase, 8);
    assert(r.sample(p.host, f) && f.mode == Mode::Battle && f.count == 3);
    assert(f.party[0].active && f.party[0].hp == 409 && f.party[0].mp == 38);
    assert(f.party[0].gauge == 64 && f.party[1].hp == 405);
    assert(f.party[0].growth.hero == 4 && f.party[2].growth.hero == 1);
    assert(!f.party[2].active && f.party[2].hp == 501 && f.party[2].mp == 41);
    p.put(row(0) + 0xd6, 1u << 11, 2);
    p.put(row(1) + 0xd6, 1u << 11, 2);
    assert(r.sample(p.host, f) && !std::strcmp(f.party[1].status, "Defend"));
    assert(!f.party[0].status && !f.party[2].status);
    p.put(row(0) + 0xd6, 0, 2);
    assert(r.sample(p.host, f) && !f.party[1].status);
    p.put(row(0) + 0xd6, 0x8800, 2);
    assert(r.sample(p.host, f) && !f.party[1].status);
    p.put(row(0) + 0xd6, 1u << 11, 2);
    p.put(row(0) + 0xc6, 1, 2);
    assert(r.sample(p.host, f) && !f.party[1].status);
    p.put(row(0) + 0x90, 0);
    assert(r.sample(p.host, f) && !f.party[1].hp && !std::strcmp(f.party[1].status, "KO"));
    // A mismatched actor invalidates the combat sample as a whole.
    p.put(row(4) + 0x54, 300);
    assert(r.sample(p.host, f) && f.mode == Mode::Unknown && f.party[0].hp == 504);
    assert(f.party[1].hp == 500 && !f.party[1].status);
    // Old rows remain populated as the next allocation moves.
    allocation += 0x94000;
    spawn();
    p.put(row(4) + 0x90, 345);
    assert(r.sample(p.host, f) && f.mode == Mode::Battle && f.party[0].hp == 345);
    for (auto bad : {uint64_t(0), allocation + 1, p.data - 8, p.end - 8, uint64_t(UINT64_MAX)}) {
        p.put(owner, bad, 8);
        assert(r.sample(p.host, f) && f.mode == Mode::Unknown && f.party[0].hp == 504);
    }
    // Either the owner or phase can change after we read the rows.
    for (auto interrupt : {owner, phase}) {
        p.put(owner, allocation, 8);
        p.put(phase, 8);
        p.interrupt = interrupt;
        assert(r.sample(p.host, f) && f.mode == Mode::Unknown && !p.interrupt);
    }
    p.put(owner, allocation, 8);
    p.put(phase, 0);
    p.sample.put(actor + 4 * stride + 0x1c, 309);
    assert(r.sample(p.host, f) && f.mode == Mode::Unknown && f.party[0].hp == 309);
}

void resolves_separate_program() {
    LoadedProgram p;
    spira::NroData module;
    uint8_t id[32];
    for (size_t i = 0; i < 32; ++i) id[i] = uint8_t(i + 17);
    for (int i = 0; !module.begin() && i < 12; ++i) {
        p.mapped = 0;
        module.sample(p.host, id);
        assert(p.mapped < 64);
    }
    assert(module.begin() == p.data && module.end() == p.end);
    assert(module.image_bytes() == p.image && module.bss_bytes() == p.bss);
    id[31] ^= 1;
    for (int i = 0; i < 80; ++i) assert(!module.sample(p.host, id)); // a matching prefix is insufficient
    id[31] ^= 1;
    p.active = false;
    assert(!module.sample(p.host, id) && !module.begin() && !module.end());
    p.active = true;
    p.metadata.put(0x30, 0xfffff000u);
    for (int i = 0; i < 80; ++i) assert(!module.sample(p.host, id));
    p.metadata.put(0x30, 0x1107000);

    // A different program with an identical section layout must be ignored.
    Reader wrong;
    Frame ignored;
    for (int i = 0; i < 80; ++i) assert(!wrong.sample(p.host, ignored));
    p.select_x();

    // Eden Duo can map the program anywhere in the 512 GiB above main. One
    // pass over that region is 59 samples, about 12 seconds in play.
    for (uint64_t gib : {1, 17, 33, 158, 239, 400, 440}) {
        LoadedProgram far;
        far.select_x();
        far.host.main_base = far.start - (gib << 30) - 0x1000;
        Reader reader;
        Frame f;
        for (int tries = 0; tries < 59 && !f.count; ++tries) {
            far.mapped = 0;
            reader.sample(far.host, f);
            assert(far.mapped < 64);
        }
        assert(f.count == 3 && f.party[0].hp == 504);
    }

    // Detect the selected title even before the guest has populated a party.
    LoadedProgram menu;
    menu.select_x();
    menu.sample.put(0, 23);
    Reader selected;
    assert(!selected.program_loaded());
    for (int tries = 0; tries < 59 && !selected.program_loaded(); ++tries)
        assert(!selected.sample(menu.host, ignored));
    assert(selected.program_loaded() && !ignored.count);
    menu.active = false;
    assert(!selected.sample(menu.host, ignored) && !selected.program_loaded());
    menu.active = true;
    menu.sample.put(0, 106);
    assert(selected.sample(menu.host, ignored) && selected.program_loaded());
    menu.metadata.bytes[0x5f] ^= 1;
    assert(!selected.sample(menu.host, ignored) && !selected.program_loaded());

    // Exercise both directions, an unload and the same program mapped on
    // either side of main. No direct memory pointer is available.
    for (int i = 0; i < 2; ++i) {
        Reader reader;
        Frame f;
        if (i) {
            p.host.main_base = p.start - (2ull << 30) - 0x1000;
            p.body = p.data + spira::x::live_offset;
        }
        p.active = true;
        p.amount = p.reads = 0;
        for (int tries = 0; tries < 12 && !f.count; ++tries) reader.sample(p.host, f);
        assert(f.count == 3 && f.party[0].hp == 504);
        assert(p.reads == 7 && p.amount < 1600);
        for (auto menu : {23u, 348u, 349u}) {
            p.sample.put(0, menu);
            Frame title{};
            assert(!reader.sample(p.host, title) && !title.count);
        }
        p.sample.put(0, 0);
        p.sample.put(0xbec, 0);
        assert(reader.sample(p.host, f) && f.location == 0 && f.story == 0);
        // A slightly different image layout or a shifted copy cannot
        // trigger a search across unrelated pages.
        p.body += 0x10000;
        f = {};
        assert(!reader.sample(p.host, f) && !f.count);
        p.body -= 0x10000;
        p.metadata.put(0x38, p.bss - 0x1000);
        assert(!reader.sample(p.host, f));
        p.metadata.put(0x38, p.bss);
        assert(reader.sample(p.host, f));
        p.metadata.bytes[0x5f] ^= 1;
        assert(!reader.sample(p.host, f));
        p.metadata.bytes[0x5f] ^= 1;
        p.active = false;
        assert(!reader.sample(p.host, f));
    }
}
} // namespace

int main() {
    reads_party_and_refreshes();
    character_progress();
    capture_history();
    current_bag_and_equipment();
    only_current_members();
    invalid_samples();
    resolves_separate_program();
    active_window();
    battle_rows();
    std::puts("FFX reader host tests passed");
    return 0;
}
