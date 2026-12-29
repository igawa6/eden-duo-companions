// All addresses, scene metadata, characters and invalid reads are simulated.
#include "atlas/contacts.h"
#include <cassert>
#include <vector>

namespace {
using spira::atlas::Contacts;
using spira::atlas::contacts;

struct View {
    static constexpr uint64_t first = 0x7200000000;
    static constexpr uint64_t actors = first + 0x4000;
    bool sequel;
    int player = 0, count = 4;
    uint64_t state = first;
    int bad = -1, short_row = -1;
    uint64_t fault = 0;
    mutable uint64_t toggle = 0;
    mutable unsigned reads = 0;
    mutable std::vector<uint8_t> bytes = std::vector<uint8_t>(0x4000 + 320 * 0x200);

    uint64_t row(int i) const {
        assert(i >= 0 && i < count);
        return i == bad ? 0 : actors + i * 0x200;
    }
    unsigned stride(int i) const {
        assert(i >= 0 && i < count);
        return i == short_row ? 0x90 : 0x200;
    }
    uint64_t pointer(uint64_t at) const {
        uint8_t raw[8]{};
        if (!read(at, raw, sequel ? 8 : 4)) return 0;
        uint64_t value = 0;
        for (unsigned i = 0; i < sizeof raw; ++i) value |= uint64_t(raw[i]) << (8 * i);
        return !sequel && value ? value + first : value;
    }
    bool read(uint64_t at, void* out, size_t size) const {
        assert(at >= first && at - first < bytes.size() && size <= bytes.size() - (at - first));
        assert(out && size && size <= 186);
        ++reads;
        if (fault >= at && fault - at < size) return false;
        std::memcpy(out, bytes.data() + (at - first), size);
        if (toggle >= at && toggle - at < size) {
            bytes[toggle - first] ^= 1;
            toggle = 0;
        }
        return true;
    }
    void put(uint64_t at, uint64_t value, unsigned n = 1) {
        for (unsigned i = 0; i < n; ++i) bytes.at(at - first + i) = uint8_t(value >> (8*i));
    }
    uint64_t check() const { return state + (sequel ? 0x288 : 0x208); }
    uint64_t id(int i) const { return row(i) + (sequel ? 0xf8 : 0xc0); }
    uint64_t worker(int i) const { return row(i) + (sequel ? 0x5a : 0x2e); }
    void actor(int i, unsigned who) {
        put(worker(i), i, 2);
        put(worker(i)+6, 0x82);
        put(id(i), who, 2);
        put(id(i) + 2, 1);
        put(id(i) + 3, 1);
        put(id(i) - 24, first + 0x800 + 4*i, 8);
    }
    explicit View(bool second) : sequel(second) {
        put(state, 1);
        put(state + 2, 0x80);
        put(state + 10, player, 2);
        put(state + 12, count, 2);
        put(state + (sequel ? 0x20 : 0x1c), sequel ? actors : actors - first, sequel ? 8 : 4);
        put(check(), 1);
        put(check() + 2, 1);
        put(check() + 4, 2, 2);
        actor(0, 0x4000);
        actor(1, 0x4001);
        actor(2, 0x5001);
        actor(3, 0x50ab);
    }
};

void stable(bool sequel) {
    View v(sequel);
    Contacts c;
    contacts(v, c, false);
    assert(c.count == 1 && c.target == 2 && c.rows[0] == 2 && c.kinds[0] == 1);
    assert(v.reads <= 8);
    contacts(v, c);
    assert(c.count == 3 && c.target == 2 && c.rows[0] == 2 && c.kinds[0] == 1);
    assert(c.rows[1] == 1 && c.kinds[1] == 0 && c.rows[2] == 3 && c.kinds[2] == !sequel);
    v.short_row = 1;
    v.bad = 3;
    contacts(v, c);
    assert(c.count == 1 && c.target == 2);
    v.fault = v.id(2) + 27;
    contacts(v, c);
    assert(c.count == 0 && c.target == -1);
    v.fault = 0;
    v.put(v.check()+4, 0xffff, 2);
    contacts(v, c);
    assert(c.count == 1 && c.target == -1);
    contacts(v, c, false);
    assert(!c.count && c.target == -1);
}

void walking(bool sequel) {
    View v(sequel);
    Contacts all, next;
    v.put(v.worker(2)+6, (1u<<27)|0x8a, 4);
    v.put(v.worker(2)+18, UINT32_MAX, 4);
    v.put(v.check(), 0);
    assert(contacts(v, all) && all.count == 3 && all.target == -1);
    assert(all.rows[1] == 2 && all.kinds[1] == 1);
    // Selection can leave an old worker index even across a table change.
    v.put(v.check()+4, 500, 2);
    assert(contacts(v, next, false, &all) && next.target == -1 && next.count == 3);
    v.put(v.check(), 1);
    assert(!contacts(v, next, false, &all) && !next.count);
    v.put(v.check()+4, 2, 2);
    assert(contacts(v, next, false, &all) && next.target == 2 && next.count == 3);
    v.put(v.check()+4, 0xffff, 2);
    v.toggle = v.check();
    assert(!contacts(v, next) && !next.count);
    v.put(v.check(), 2);
    assert(!contacts(v, next) && !next.count);
}

void invalid(bool sequel) {
    View v(sequel);
    Contacts c;
    auto empty = [&] {
        contacts(v, c, false);
        assert(!c.count && c.target == -1);
    };
    auto reject = [&](uint64_t at, unsigned mask) {
        v.bytes[at - v.first] ^= mask;
        empty();
        v.bytes[at - v.first] ^= mask;
    };
    reject(v.state, 1);
    reject(v.state + 2, 128);
    reject(v.state + 10, 1);
    reject(v.state + 12, 1);
    reject(v.state + (sequel ? 0x20 : 0x1c), 1);
    reject(v.check(), 1);
    reject(v.check()+2, 2);
    reject(v.check()+4, 4);
    reject(v.check()+4, 2); // Player is never a contact.
    reject(v.worker(2), 1);
    reject(v.worker(2) + 6, 2);
    reject(v.worker(2) + 6, 128);
    reject(v.worker(2) + 6, 32);
    reject(v.worker(2) + 7, 2);
    reject(v.worker(2) + 8, 8);
    reject(v.worker(2) + 18, 8);
    reject(v.id(2) + 2, 1);
    reject(v.id(2) + 3, 1);
    reject(v.id(2) + 27, 128);
    reject(v.id(2) - 24, 1);
    v.put(v.id(2), 0xffff, 2);
    empty();
    v.put(v.id(2) - 24, 0, 8);
    v.put(v.id(2), 0x5001, 2);
    empty();
    v.actor(2, 0x5001);
    for (auto at : {v.check(), v.check()+4, v.state + 20, v.id(2), v.id(2)-24}) {
        v.toggle = at;
        empty();
        assert(!v.toggle);
        v.bytes[at - v.first] ^= 1;
    }
    v.state = 0;
    empty();
    v.state = UINT64_MAX;
    empty();
}

void limits(bool sequel) {
    View v(sequel);
    Contacts c;
    v.count=256;
    v.put(v.state + 12, v.count, 2);
    v.put(v.check()+4, 255, 2);
    v.actor(255, 0x5001);
    for (int i=100; i<200; ++i) v.actor(i, 0x4000+i);
    contacts(v, c);
    assert(c.count == 32 && c.target == 255 && c.rows[0] == 255 && v.reads <= 294);
    v.reads = 0;
    v.count=280;
    v.put(v.state + 12, v.count, 2);
    contacts(v, c);
    assert(c.count == 1 && c.target == 255 && v.reads <= 8);
}
} // namespace

int main() {
    for (bool sequel : {false, true}) {
        stable(sequel);
        walking(sequel);
        invalid(sequel);
        limits(sequel);
    }
}
