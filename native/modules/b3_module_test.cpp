// SPDX-License-Identifier: GPL-3.0-or-later
// Bayonetta 3 companion: reads made-up game memory through the module's public interface. No game files.
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

namespace {
constexpr std::uint64_t kMain = 0x8000000, kHeap = 0x40000000;
constexpr std::uint64_t kSave = 0x4E544F0, kDefs = 0x4379CA8, kVerse = 0x269F998, kPhase = 0x4D72F0C;
std::vector<unsigned char> g_main(0x59E2000), g_heap(0x20000);
std::map<std::string, std::int64_t> g_num;
std::map<std::string, std::string> g_text;

unsigned char* At(std::uint64_t a, std::size_t n) {
    if (a >= kMain && a - kMain + n <= g_main.size()) return &g_main[a - kMain];
    if (a >= kHeap && a - kHeap + n <= g_heap.size()) return &g_heap[a - kHeap];
    return nullptr;
}
template <class T> void Put(std::uint64_t a, T v) { unsigned char* p = At(a, sizeof v); assert(p); std::memcpy(p, &v, sizeof v); }
template <class T> void Main(std::uint64_t o, T v) { Put(kMain + o, v); }

EdenDsmodBool Read(void*, std::uint64_t a, void* out, std::size_t n) {
    const unsigned char* p = At(a, n);
    if (!p) return 0;
    std::memcpy(out, p, n);
    return 1;
}
std::size_t NoRomfs(void*, const char*, std::uint64_t, void*, std::size_t) { return 0; }
void Num(void*, const char* k, std::int64_t v) { g_num[k] = v; }
void Text(void*, const char* k, const char* v) { g_text[k] = v; }

void Record(std::uint64_t at, int medal, int combo, float time, int damage) {
    Main<std::int32_t>(at, medal); Main<std::int32_t>(at + 0x20, combo);
    Main<float>(at + 0x24, time); Main<std::int32_t>(at + 0x28, damage);
}
std::uint64_t Slot(int difficulty, int slot) { return kSave + std::uint64_t(0x8354) * difficulty + std::uint64_t(0x334) * slot; }
} // namespace

int main() {
    const EdenDsmodModuleApi* m = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const EdenDsmodModuleExtensions* x = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    assert(m && x && !eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, 1));
    assert(m->title_id == 0x01004A4010FEA000ull && m->capabilities == (EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_EXTENSIONS));
    assert(m->supports_build("B47CC79B88B7091EA514B2B725C50AE01C6F00DF000000000000000000000000"));
    assert(!m->supports_build("0000000000000000000000000000000000000000000000000000000000000000") && !m->supports_build(nullptr));

    EdenDsmodHostApi h{};
    h.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION; h.struct_size = sizeof h; h.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
    h.title_id = 0x01004A4010FEA000ull; h.main_base = kMain;
    h.read_memory = Read; h.read_romfs = NoRomfs; h.publish_i64 = Num; h.publish_text = Text; // write_memory stays null: never used
    void* i = m->create(&h, "");
    assert(i);
    x->configure(i, nullptr);
    auto run = [&] { g_num.clear(); g_text.clear(); for (int k = 0; k < 40; ++k) m->sample(i, &h); };

    run(); // nothing loaded: a blank save must not look like cleared chapters
    assert(!g_num["b3.seen"] && !g_num["b3.live"] && !g_num["vs.on"] && !g_num["ch.hasaward"]);

    // Chapter 1 on Standard, mid-chapter: 9 verses, Bayonetta in verse 3.
    Main<std::int32_t>(kPhase, 0x120); std::memcpy(At(kMain + kPhase + 0x11, 11), "p120_Start", 11);
    for (int s = 1; s < 20; ++s) Main<std::int32_t>(kDefs + 0x244 * s + 0x58, 9);
    Main<std::int32_t>(kSave + 0x20E0, 1); Main<std::uint32_t>(kSave + 0x195C, 0x80000000u);
    for (int d = 0; d < 4; ++d) for (int s = 0; s < 41; ++s) Main<std::int32_t>(Slot(d, s) + 0x240C, 7);
    Main<std::uint32_t>(0x24C1D80, 8); Main<std::uint64_t>(0x24C1D90, kHeap);
    Main<std::uint32_t>(0x26894B0, 0x01000102);
    Put<std::uint32_t>(kHeap + 16, 0x01000102); Put<std::uint64_t>(kHeap + 24, kHeap + 0x1000); Put<std::uint64_t>(kHeap + 0x1060, kHeap + 0x2000);
    Put<std::uint32_t>(kHeap + 0x32D0, 0x10000); Put<std::int32_t>(kHeap + 0x36B0, 1500); Put<std::int32_t>(kHeap + 0x36B4, 2000);
    Main<std::int32_t>(kVerse, 2);
    for (int t = 0; t < 4; ++t) {
        Main<std::int32_t>(kVerse + 0x29004 + 16 * t, 1000 * (t + 1)); Main<float>(kVerse + 0x29008 + 16 * t, 80.f - 15 * t);
        Main<std::int32_t>(kVerse + 0x2900C + 16 * t, 900 - 300 * t);
    }
    Main<std::int32_t>(kVerse + 0x29044, 4200); Main<float>(kVerse + 0x29048, 20.f);
    Record(kSave + 0x29890, 6, 5000, 31.5f, 0); // verse 1 of this run
    run();
    assert(g_num["b3.seen"] && g_num["b3.live"] && g_num["bt.hp"] == 1500 && g_num["bt.hpmax"] == 2000);
    assert(g_num["vs.on"] && g_num["vs.pure"] && g_text["vs.msg"] == "Pure Platinum pace");
    std::printf("chapter: %s\n", g_text["ch.title"].c_str());
    const bool known = g_num["ch.now"] != 0;
    assert(known);
    assert(g_num["vr.h0"] && g_num["vr.r0"] && g_text["vr.t0"] == "0:31.50"); // shown before the game saves it
    assert(g_num["vr.e1"] && !g_num["ch.hasaward"]);

    // Chapter finished: bests saved, award Gold next to the best time, run records cleared.
    Record(kSave + 0x29890, 7, 0, 0, 0);
    Record(Slot(1, 2) + 0x20F4, 6, 5000, 31.5f, 0);
    Main<std::int32_t>(Slot(1, 2) + 0x240C, 4); Main<std::int32_t>(Slot(1, 2) + 0x2414, 905000);
    run();
    assert(g_num["vr.h0"] && !g_num["vr.r0"] && g_num["ch.hasaward"] && g_text["ch.awardt"] == "Gold");

    Main<std::uint64_t>(0x24C1D90, 0xDEAD0000); // unmapped entity table
    run();
    assert(!g_num["b3.live"]);
    assert(!x->on_action(i, "sel", 100000) && !x->on_action(i, "nothing", 0));
    m->destroy(i);
    std::puts("ok");
}
