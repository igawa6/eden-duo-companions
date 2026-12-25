#include "dialogue/window.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>

namespace {
using spira::dialogue::visible;
using spira::dialogue::Window;
using spira::Utterance;
using U = uint64_t;
constexpr U first = 0x4820000000ull, heap = 0x5700000000ull;
constexpr U panel = 0x1100, page = 0x700, bytes = 0x5000;
constexpr Window layout{0x200, 0x1e0, 0x90, 0};
struct Fixture {
    EdenDsmodHostApi h{};
    std::array<uint8_t,bytes> data{}, heap_data{};
    unsigned reads = 0;
    int change = 0;
    void put(U i, U val) {
        for (unsigned j = 0; j < 8; ++j) data.at(i+j) = uint8_t(val >> (j*8));
    }
    Fixture() {
        for (unsigned i = 0; i < 8; ++i) {
            put(layout.table+i*8, first+panel+i*layout.stride);
            data[panel+i*layout.stride+4] = uint8_t(i);
        }
        data[panel+0x2c] = 1;
        put(panel+layout.source, heap+page);
        // A new example followed by a second page that must stay hidden.
        constexpr uint8_t line[]{0x50,0x7d,0x7d,0x4a,3,0x57,0x78,0x3b,1,0x50,0x51,0};
        std::memcpy(heap_data.data()+page, line, sizeof line);
        h.userdata = this;
        h.get_heap_begin = [](void*) -> U { return heap; };
        h.get_heap_end = [](void*) -> U { return heap+bytes; };
        h.read_memory = [](void* u, U at, void* out, size_t n) -> uint32_t {
            auto& g = *static_cast<Fixture*>(u);
            ++g.reads;
            assert(n && n <= 512);
            if (at >= heap && at < heap+bytes && n <= heap+bytes-at) {
                if (g.change == 1) g.data[panel+0x2c] = 0;
                if (g.change == 2) g.put(panel+layout.source, at+8);
                if (g.change == 3) g.put(layout.table, first+panel+16);
                if (g.change == 4) return 0;
                std::memcpy(out,g.heap_data.data()+(at-heap),n);
            } else {
                assert(at >= first && at < first+bytes && n <= first+bytes-at);
                std::memcpy(out,g.data.data()+(at-first),n);
            }
            return 1;
        };
    }
    bool sample(Utterance& out, Window w = layout) {
        reads = 0;
        auto v = visible(h,first,first+bytes,w,out);
        assert(reads <= 5);
        return v;
    }
};
} // namespace
int main() {
    Utterance out;
    Fixture g;
    assert(g.sample(out));
    assert(!std::strcmp(out.speaker,"Ann") && !std::strcmp(out.text,"Hi!"));
    g.data[panel+0x2c] = 2;
    assert(g.sample(out));
    g.data[panel+0x11] = 0x40;
    assert(!g.sample(out) && !out.text[0]);
    g.data[panel+0x11] = 0;
    for (uint8_t inactive : {0,3,9}) {
        g.data[panel+0x2c] = inactive;
        assert(!g.sample(out) && !out.text[0]);
    }
    for (int race=1; race<=4; ++race) {
        Fixture f;
        f.change=race;
        assert(!f.sample(out) && !out.speaker[0] && !out.text[0]);
    }
    for (auto bad : {U(0),heap-1,heap+bytes-1,U(UINT64_MAX)}) {
        Fixture f;
        f.put(panel+layout.source,bad);
        assert(!f.sample(out));
        f.put(layout.table,bad);
        assert(!f.sample(out));
    }
    Fixture f;
    assert(!f.sample(out,{UINT64_MAX,layout.stride,layout.source,0}));
    assert(!f.sample(out,{layout.table,0,layout.source,0}));
    assert(!f.sample(out,{layout.table,layout.stride,0xffff,0}));
    assert(!f.sample(out,{layout.table,layout.stride,layout.source,8}));
    f.data[panel+4]=2;
    assert(!f.sample(out));
    f.data[panel+4]=0;
    f.heap_data[page]=0x10;
    assert(!f.sample(out)); // Choices are not dialogue.
    std::puts("Dialogue window tests passed");
}
