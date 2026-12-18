// SPDX-License-Identifier: GPL-3.0-or-later
// A made-up Dragon Quest Builders in memory, and the companion module running against it through its
// exported C ABI. Every value and every name here is invented; nothing is copied from the game.
#pragma once
#include "dqb1_reader.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
using namespace dqb1;
extern "C" {
const EdenDsmodModuleApi* eden_dsmod_get_module(uint32_t, uint64_t);
const EdenDsmodModuleExtensions* eden_dsmod_get_extensions(uint32_t, uint64_t);
}
struct Game {
    static constexpr u64 Main = 0x1A00000000ull, MainSize = 0x1186000, Owner = 0x3A00000010ull, Base = 0x3B00000FB0ull,
                         Words = Base + 0x1240B8;
    std::map<u64, std::vector<u8>> pages;
    std::map<std::string, s64> ints;
    std::map<std::string, double> floats;
    std::map<std::string, std::string> texts;
    std::string page = "bag";
    s64 scroll = 0;
    int writes = 0;
    EdenDsmodHostApi api{};

    void Map(u64 at, u64 n) { for (u64 p = at & ~0xFFFull; p < at + n; p += 0x1000) pages.try_emplace(p, std::vector<u8>(0x1000)); }
    void Put(u64 at, const void* d, u64 n) { for (u64 i = 0; i < n; ++i) pages.at((at + i) & ~0xFFFull)[(at + i) & 0xFFF] = ((const u8*)d)[i]; }
    template <class T> void Set(u64 at, T v) { Put(at, &v, sizeof v); }
    // slot: 0-14 items, 15-30 gear on you, 31-222 stored items, 223-286 stored gear
    void Item(int slot, u16 id, u16 count) { Set<u16>(Base + 0x36B30 + slot * 4, id); Set<u16>(Base + 0x36B32 + slot * 4, count); }
    void Wear(int place, int gear) { Set<u16>(Base + 0x380AC + place * 2, (u16)gear); }
    // The item text table: 1912 rows of seven texts, the name first, and two numbers.
    static constexpr u32 TextRows = 1912, RowSize = 36;
    std::map<u32, std::string> words{{ItemText[406], "paper petals"}, {ItemText[310], "tin spoon"}, {ItemText[355], "odd socks"},
                                     {ItemText[312], "Captain's paddle"}, {ItemText[404], "\xC3\xA9" "clair crumbs"},
                                     {ItemText[405], "\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88"}, {ItemText[407], ""}};
    void WriteWords(u64 at) {
        const u32 rows_at = 0x40 + TextRows * 4;
        std::vector<u8> t(rows_at + TextRows * RowSize);
        const auto put = [&](u32 to, u32 v) { std::memcpy(&t[to], &v, 4); };
        put(0, TextRows);
        for (u32 i = 0; i < TextRows; ++i) {
            put(0x40 + i * 4, i);
            put(rows_at + i * RowSize + 28, 2);
            for (u32 f = 0; f < 7; ++f) {
                const u32 field = rows_at + i * RowSize + f * 4;
                const auto w = words.find(i);
                const std::string s = f ? "other" : w != words.end() ? w->second : "made-up " + std::to_string(i);
                put(field, (u32)t.size() - field);
                t.insert(t.end(), s.begin(), s.end());
                t.push_back(0);
            }
        }
        Map(at, t.size());
        Put(at, t.data(), t.size());
    }
    // A made-up world: a square island of grass with a strip of shallow water, and two more across the sea.
    static constexpr u64 WorldAt = 0x3C00000150ull, Data = 0x3D00000400ull;
    static u64 BlockAt(int k, int x, int y, int z) { return BlocksAt + k * BlockBytes + y * 1024 + z * 32 + x; }
    static u32 Placed(u32 id, int x, int y, int z) { return id | x << 9 | y << 14 | z << 19 | 1u << 28; }
    void Block(int bx, int y, int bz, u8 v) { // world squares, 0 to 1535
        const int k = Le(bz / 32 * 48 + bx / 32); if (k < 700) Put(Data + BlockAt(k, bx % 32, y, bz % 32), &v, 1); }
    int Le(int cell) { const u64 a = Data + cell * 2; const auto& p = pages.at(a & ~0xFFFull); return p[a & 0xFFF] | p[(a & 0xFFF) + 1] << 8; }
    void Isle() {
        Map(WorldAt, 0x1000); Map(Data, PlacedAt + MaxChunks * PlacedBytes);
        Set<u64>(Owner + 0x20, WorldAt); Set<u64>(WorldAt + 0x140, Data);
        for (int i = 0; i < 2304; ++i) Set<u16>(Data + i * 2, 0xFFFF);
        Set<u32>(Data + 0x1200, 2304); Set<u32>(Data + 0x1204, 6); Set<u16>(Data + 0x1208, 1536); Set<u16>(Data + 0x120A, 1536);
        const int at[6]{26 * 48 + 37, 26 * 48 + 38, 27 * 48 + 37, 27 * 48 + 38, 26 * 48 + 42, 5 * 48 + 5}; // the player stands in 38, 27
        for (int k = 0; k < 6; ++k) {
            Set<u16>(Data + at[k] * 2, (u16)k);
            for (int z = 0; z < 32; ++z) for (int x = 0; x < 32; ++x) {
                const u64 wet = Data + WetAt + k * WetBytes + 512 + (z * 32 + x) / 2; const bool shore = x < 3 && (k == 0 || k == 2);
                const u8 low = 1, mud = 2, grass = 3; Put(Data + BlockAt(k, x, 0, z), &low, 1); Put(Data + BlockAt(k, x, 1, z), &mud, 1);
                if (shore) { u8 v = 1 | 1 << 4; Put(wet, &v, 1); if (x == 2) { v = 1; Put(wet, &v, 1); } continue; }
                Put(Data + BlockAt(k, x, 2, z), &grass, 1);
            } }
    }
    explicit Game(const char* build = "93A84D948C179001") {
        Map(Main + 0x9EE000, 0x1000); Map(Owner, 0x1000); Map(Base, 0x40000);
        Set<u64>(Main + 0x9EE8D0, Owner); Set<u64>(Owner + 0x48, Base);
        const float pos[3]{512.75f, 8.f, 90.4f}; Put(Base + 0x1E360, pos, 12);
        Set<u16>(Base + 0x1E376, 35); Set<u16>(Base + 0x1E378, 30);
        Set<u16>(Base + 0x1E37A, 10000); Set<u16>(Base + 0x1E37C, 8730);
        Set<u16>(Base + 0x31A94, 6); Set<u16>(Base + 0x31A96, 3);
        Put(Base + 0x31570, "Tilly", 6);
        for (int i = 0; i < 10; ++i) Wear(i, 0xFFFF);
        Item(0, 406, 3); Item(1, 1001, 12);                 // on you
        Item(15, 355, 500); Item(16, 310, 4500);            // worn
        Item(31, 406, 99); Item(32, 406, 41); Item(222, 404, 7); Item(223, 312, 900);
        Wear(0, 1); Wear(6, 0);
        // Two things that start like the text table, nearer than the real one: not all zero, then out of order.
        Map(Base + 0x50000, 0x8000);
        Set<u32>(Base + 0x50000, TextRows); Set<u32>(Base + 0x50000 + 0x3C, 7);
        Set<u32>(Base + 0x52000, TextRows); Set<u32>(Base + 0x52000 + 0x44, 1); Set<u32>(Base + 0x52000 + 0x48, 9);
        WriteWords(Words);

        api.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION; api.struct_size = sizeof api;
        api.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH; api.userdata = this; api.title_id = 0x010008900705C000;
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

