// SPDX-License-Identifier: GPL-3.0-or-later
// A made-up Dragon Quest Builders 2 in memory, and the companion module running against it through its
// exported C ABI. Every value and every name here is invented; nothing is copied from the game.
#pragma once
#include "dqb2_reader.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <random>
#include <set>
using namespace dqb2;
extern "C" {
const EdenDsmodModuleApi* eden_dsmod_get_module(uint32_t, uint64_t);
const EdenDsmodModuleExtensions* eden_dsmod_get_extensions(uint32_t, uint64_t);
}
struct Game {
    static constexpr u64 Main = 0x8000000000ull - 0x40000000ull, MainSize = 0x1A00000;
    static constexpr u64 Owner = 0x2100000000ull, Base = 0x2200000000ull, Battle = 0x2300000000ull,
                         Words = Base - 0x1950AA8;
    std::map<u64, std::vector<u8>> pages;
    std::map<std::string, s64> ints;
    std::map<std::string, double> floats;
    std::map<std::string, std::string> texts;
    std::string page = "bag";
    s64 scroll = 0;
    int writes = 0;
    EdenDsmodHostApi api{};
    u64 slot;

    void Map(u64 at, u64 n) { for (u64 p = at & ~0xFFFull; p < at + n; p += 0x1000) pages.try_emplace(p, std::vector<u8>(0x1000)); }
    void Put(u64 at, const void* d, u64 n) { for (u64 i = 0; i < n; ++i) pages.at((at + i) & ~0xFFFull)[(at + i) & 0xFFF] = ((const u8*)d)[i]; }
    template <class T> void Set(u64 at, T v) { Put(at, &v, sizeof v); }
    void Item(int i, u16 id, u16 count) {
        const u64 at = Base + 0xB88120 + (i < 15 ? i * 4 : 0x5924 + (i - 15) * 4);
        Set<u16>(at, id); Set<u16>(at + 2, count);
    }
    // The item text table: 3001 rows of 13 texts, the name last.
    static constexpr u32 TextRows = 3001, RowSize = 52;
    std::map<u32, std::string> words{{ItemText[2], "Blue Testberry"},      {ItemText[312], "Captain's Paddle"},
                                     {ItemText[1654], "Ant Farm of <pname>"}, {ItemText[121], "Crate of <3>Odds<9>"},
                                     {ItemText[365], "Quilted Armour"},    {ItemText[350], "Saucepan Lid"},
                                     {ItemText[13], "Cr\xC3\xA8me Pebble"},  {ItemText[16], "\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88"}};
    void WriteWords(u64 at) {
        const u32 text_at = 0x40 + TextRows * 4 + TextRows * RowSize;
        std::vector<u8> t(text_at);
        const auto put = [&](u32 to, u32 v) { std::memcpy(&t[to], &v, 4); };
        put(0, TextRows);
        for (u32 i = 0; i < TextRows; ++i) {
            put(0x40 + i * 4, i);
            for (u32 f = 0; f < 13; ++f) {
                const u32 field = 0x40 + TextRows * 4 + i * RowSize + f * 4;
                const auto w = words.find(i);
                const std::string s = f < 12 ? "other" : w != words.end() ? w->second : "Made-up " + std::to_string(i);
                put(field, (u32)t.size() - field);
                t.insert(t.end(), s.begin(), s.end());
                t.push_back(0);
            }
        }
        Map(at, t.size());
        Put(at, t.data(), t.size());
    }
    explicit Game(u64 g, const char* build = "4F3D7E03666AF9B8") : slot(Main + g) {
        Map(Main + 0x1300000, 0x200000);
        Map(Owner, 0x1000); Map(Battle, 0x2000);
        Map(Base + 0x95000, 0x1000); Map(Base + 0x7E5000, 0x1000); Map(Base + 0xB87000, 0x9000);
        Map(Base, 0x1000); Map(Base + 0x30A000, 0x304000);
        // Junk: plausible pointers, some into mapped memory, so that the checks have work to do.
        std::mt19937_64 r(7);
        for (u64 a = Main + 0x1300000; a < Main + 0x1500000; a += 8)
            if (r() % 5 == 0) Set<u64>(a, (r() % 3 ? Battle + (r() % 0x1000 & ~7ull) : (r() & 0x7FFFFFFFF8ull)));
        for (u64 a = Battle; a < Battle + 0x1000; a += 8) Set<u64>(a, Base + (r() % 0x100000 & ~7ull));
        // Two things that start like the text table, nearer than the real one: not all zero, then out of order.
        Map(Base - 0x10000, 0x8000);
        Set<u32>(Base - 0x10000, TextRows); Set<u32>(Base - 0x10000 + 0x3C, 7);
        Set<u32>(Base - 0xE000, TextRows); Set<u32>(Base - 0xE000 + 0x44, 1); Set<u32>(Base - 0xE000 + 0x48, 9);
        WriteWords(Words);
        Set<u64>(slot, Owner);
        Set<u64>(Owner + 0x60, Base); Set<u64>(Owner + 0x48, Battle);
        Set<u32>(Battle + 0x1010, 142); Set<u16>(Battle + 0x1016, 87);
        const float pos[3]{312.5f, 41.0f, -88.25f};
        Put(Base + 0x954B0, pos, 12);
        Set<u16>(Base + 0x954C4, 123); Set<u16>(Base + 0x954C6, 150); Set<u16>(Base + 0x954CC, 8730);
        Set<float>(Base + 0x954D4, 125.f);
        Set<u32>(Base + 0x95608, 45210); Set<u16>(Base + 0x9560C, 23);
        Put(Base + 0xA5, "Tilly", 6); Set<u8>(Base + 0xA0, 1);
        Set<u16>(Base + 0xB8E0D4, 312); Set<u16>(Base + 0xB8E0D8, 318); Set<u16>(Base + 0xB8E104, 365);
        Set<s32>(Base + 0x7E5744, 2345); Set<float>(Base + 0x7E57C8, 540.f);
        Item(0, 2, 12); Item(1, 312, 1); Item(16, 2, 999); Item(17, 2, 35); Item(400, 1654, 1); Item(434, 121, 4);

        api.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION; api.struct_size = sizeof api;
        api.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH; api.userdata = this; api.title_id = 0x010042000A986000;
        for (int i = 0; i < 8; ++i) { char b[3]{build[i * 2], build[i * 2 + 1], 0}; api.build_id[i] = (u8)std::strtoul(b, nullptr, 16); }
        api.main_base = Main; api.main_size = MainSize;
        api.is_mapped = [](void* u, u64 a, u64 n) -> EdenDsmodBool {
            auto& g = *(Game*)u; for (u64 p = a & ~0xFFFull; p < a + n; p += 0x1000) if (!g.pages.count(p)) return 0; return 1; };
        api.read_memory = [](void* u, u64 a, void* o, size_t n) -> EdenDsmodBool {
            auto& g = *(Game*)u;
            for (u64 i = 0; i < n;) { const auto it = g.pages.find((a + i) & ~0xFFFull); if (it == g.pages.end()) return 0;
                const u64 off = (a + i) & 0xFFF, k = std::min<u64>(n - i, 0x1000 - off); std::memcpy((u8*)o + i, &it->second[off], k); i += k; }
            return 1; };
        api.write_memory = [](void* u, u64, const void*, size_t) -> EdenDsmodBool { ++((Game*)u)->writes; return 1; };
        api.publish_i64 = [](void* u, const char* k, s64 v) { ((Game*)u)->ints[k] = v; };
        api.publish_f64 = [](void* u, const char* k, double v) { ((Game*)u)->floats[k] = v; };
        api.publish_text = [](void* u, const char* k, const char* v) { ((Game*)u)->texts[k] = v; };
        api.get_i64 = [](void* u, const char* k, s64 f) -> s64 { return !std::strcmp(k, "@scroll_first:items") ? ((Game*)u)->scroll : f; };
        api.get_text = [](void* u, const char* k) -> const char* { return !std::strcmp(k, "__page") ? ((Game*)u)->page.c_str() : nullptr; };
        api.log = [](void*, uint32_t, const char* m) { std::printf("  log: %s\n", m); };
    }
    // A made-up island: a square of grass with a wood, a room and a hill, half of it explored.
    static Tiles Isle(int seen_rows = 40) {
        Tiles t{};
        for (int y = 60; y < 140; ++y) for (int x = 90; x < 170; ++x) {
            const bool land = y >= 70 && y < 130 && x >= 100 && x < 160;
            const int deco = land && y < 80 ? 1 : land && x == 110 && y == 100 ? 6 : 0;
            u16 v = (u16)((land ? 5 : 1) * 11 + deco + 1);
            if (land && x >= 150) v |= 0x4000;
            if (y < 60 + seen_rows) v |= 0x8000;
            t[y * MapSide + x] = v;
        }
        return t;
    }
    void Isle(int index, u8 number, const Tiles& tiles) {
        Set<u8>(Base + 0xA0, number);
        Put(Base + 0x30A9E0 + index * 0x20004ull, tiles.data(), MapBytes);
    }
};
struct Run {
    const EdenDsmodModuleApi* m = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const EdenDsmodModuleExtensions* x = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    Game& g; void* p;
    explicit Run(Game& game) : g(game) {
        p = m->create(&g.api, "{}");
    }
    ~Run() { m->destroy(p); }
    void Step(int n = 1) { while (n--) { g.ints.clear(); g.floats.clear(); g.texts.clear(); m->sample(p, &g.api); } }
    int Until(int max) { for (int i = 1; i <= max; ++i) { Step(); if (g.ints["dq.ready"]) return i; } return -1; }
    int Named(int max) { for (int i = 1; i <= max; ++i) { Step(); if (((Reader*)p)->ItemNames().Found()) return i; } return -1; }
    bool Do(const char* a, s64 v = 0) { return x->on_action(p, a, v); }
};

