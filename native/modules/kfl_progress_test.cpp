// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Kirby and the Forgotten Land progress reader: a synthetic save tree in fake guest memory, laid
// out as docs/recon.md describes. No game data.
#include "kfl_progress.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
using KflProgress::u64;

// One mapped region with a bump allocator for Basil objects.
struct Heap {
    static constexpr u64 Base = 0x30000000;
    std::vector<unsigned char> bytes = std::vector<unsigned char>(0x200000);
    u64 next = Base + 0x100;
    u64 Alloc(std::size_t n) {
        const u64 at = next + 8; // room for the class descriptor
        next = at + ((n + 15) & ~std::size_t{15});
        return at;
    }
    void Put(u64 at, u64 v) {
        assert(at >= Base && at + 8 <= Base + bytes.size());
        std::memcpy(bytes.data() + (at - Base), &v, 8);
    }
    void Put32(u64 at, std::uint32_t v) {
        assert(at >= Base && at + 4 <= Base + bytes.size());
        std::memcpy(bytes.data() + (at - Base), &v, 4);
    }
    KflProgress::ReadFn Fn() const {
        return [this](u64 at, void* out, std::size_t n) {
            if (at < Base || at + n > Base + bytes.size())
                return false;
            std::memcpy(out, bytes.data() + (at - Base), n);
            return true;
        };
    }
    // A table: count at +0x20, data at +0x28.
    // `values`: enum entries, whose upper half is garbage in the game
    u64 Table(const std::vector<u64>& entries, bool values = false) {
        const u64 t = Alloc(0x30), d = Alloc(entries.size() * 8);
        Put(t + 0x20, entries.size());
        Put(t + 0x28, d);
        for (std::size_t i = 0; i < entries.size(); ++i)
            Put(d + i * 8, values ? entries[i] | 0x2100000000ull : entries[i]);
        return t;
    }
    // An array: count (u32) at +0x10, data at +0x18; element size 8 (enums) or 4 (bools).
    u64 Array(const std::vector<std::uint32_t>& v, int stride) {
        const u64 a = Alloc(0x20), d = Alloc(v.size() * 8);
        Put(a + 0x10, (u64{static_cast<std::uint32_t>(v.size())} << 32) | v.size());
        Put(a + 0x18, d);
        for (std::size_t i = 0; i < v.size(); ++i)
            Put32(d + i * stride, v[i]);
        return a;
    }
    u64 Object(const std::vector<u64>& fields) {
        const u64 o = Alloc(fields.size() * 8);
        for (std::size_t i = 0; i < fields.size(); ++i)
            Put(o + i * 8, fields[i]);
        return o;
    }
};

struct Save {
    Heap h;
    u64 root{};
};

// A Root shaped like the owner's save: Level1Stage1 cleared with all missions done and 3 of 5
// Waddle Dees rescued, Level2Stage1 with one mission Disclosed, the rest locked.
Save MakeSave() {
    Save s;
    auto& h = s.h;
    std::vector<u64> stages;
    for (int i = 0; i < KflProgress::StageCount; ++i) {
        std::vector<std::uint32_t> phases{0, 0, 0, 0}, rescued{0, 0, 0, 0, 0};
        u64 unlocked = 0, cleared = 0, best = 0;
        if (i == 2) { // Level1Stage1
            unlocked = cleared = 1, best = 328;
            phases = {2, 2, 2, 2};
            rescued = {1, 1, 1, 0, 0};
        } else if (i == 7) { // Level2Stage1
            unlocked = cleared = 1, best = 345;
            phases = {2, 1, 2, 0};
        }
        const u64 mission = h.Object({h.Array(phases, 8), h.Array(rescued, 4)});
        stages.push_back(h.Object({unlocked, cleared, best, mission, 0, 0}));
    }
    // Player: coins, stones, 5 fields, then the inline StageKey (Story, Level2, -, -, index 0)
    const u64 player = h.Object({4288, 4, 0, 0, 0, 0, 0, 1, 3, 0, 0, 0});
    std::vector<u64> unlock(56, 0);
    unlock[14] = 3; // AbilityRoom: WatchedUnlockEvent
    unlock[15] = 1; // FoodStore: Unlocked
    std::vector<u64> town(30, 0);
    town[3] = 2;     // TownLevel2
    town[4] = h.Table(unlock, true);
    town[16] = 1;    // StreetLiveLv
    town[19] = 1500; // FoodShopTotalSpend
    // Figures: Invalid + 4, two of them gotten
    std::vector<u64> figures{h.Object({0, 0}), h.Object({0, 2}), h.Object({1, 0}), h.Object({0, 1}), h.Object({0, 0})};
    // CopyAbilitys: Invalid, Normal, BandanaWaddleDee, Bomb (gotten), Crash
    std::vector<u64> abilities{h.Object({0, 0, 0}), h.Object({0, 1, 0}), h.Object({0, 1, 0}), h.Object({0, 1, 0}),
                               h.Object({0, 0, 0})};
    // CopyAbilitySubKindDatas: Invalid, Bomb (blueprint), ChainBomb (blueprint, evolved)
    std::vector<u64> subkinds{h.Object({0, 0, 0, 0, 0, 0, 0, 0}), h.Object({1, 0, 0, 0, 0, 0, 0, 0}),
                              h.Object({1, 0, 0, 0, 0, 1, 2, 0})};
    // CstageStages: Invalid + 3, one cleared
    std::vector<u64> cstages{h.Object({0, 0, 0}), h.Object({1, 1, 30000}), h.Object({1, 0, 0}), h.Object({0, 0, 0})};
    std::vector<u64> root(45, 0);
    root[5] = player;
    root[7] = h.Table(stages);
    root[8] = h.Table(cstages);
    root[10] = h.Table(abilities);
    root[11] = h.Table(subkinds);
    root[13] = h.Table(figures);
    root[14] = h.Object(town);
    s.root = h.Object(root);
    return s;
}

void ReadsTheStages() {
    const Save s = MakeSave();
    KflProgress::Progress p;
    assert(KflProgress::Read(s.h.Fn(), s.root, p));
    const auto& a = p.stages[2];
    assert(a.unlocked && a.cleared && a.best == 328);
    assert(a.phase[0] == 2 && a.phase[3] == 2);
    assert(a.rescued[0] && a.rescued[2] && !a.rescued[3]);
    const auto& b = p.stages[7];
    assert(b.phase[0] == 2 && b.phase[1] == 1 && b.phase[3] == 0 && b.best == 345);
    assert(!p.stages[3].unlocked && p.stages[3].phase[0] == 0);
}

void ReadsTheLastStageKey() {
    const Save s = MakeSave();
    KflProgress::Progress p;
    assert(KflProgress::Read(s.h.Fn(), s.root, p));
    assert(p.last_category == 1 && p.last_level == 3 && p.last_index == 0);
}

void ReadsTheTown() {
    const Save s = MakeSave();
    KflProgress::Progress p;
    assert(KflProgress::Read(s.h.Fn(), s.root, p));
    assert(p.town_level == 2 && p.street_live == 1 && p.food_spend == 1500);
    assert(p.unlock[14] == 3 && p.unlock[15] == 1 && p.unlock[16] == 0);
}

void CountsTheCollection() {
    const Save s = MakeSave();
    KflProgress::Progress p;
    assert(KflProgress::Read(s.h.Fn(), s.root, p));
    assert(p.figures_total == 4 && p.figures_got == 2);
    assert(!p.figure_got[0] && p.figure_got[1] && !p.figure_got[2] && p.figure_got[3] && !p.figure_got[4]);
    assert(p.ability_gotten[3] && !p.ability_gotten[4] && p.ability_count == 5);
    assert(p.blueprint[1] && p.blueprint[2] && !p.blueprint[3] && !p.evolved[1] && p.evolved[2]);
    assert(p.cstage_total == 3 && p.cstage_cleared == 1);
    assert(p.cstages[1].unlocked && p.cstages[1].cleared && p.cstages[1].best_ms == 30000);
    assert(p.cstages[2].unlocked && !p.cstages[2].cleared && !p.cstages[3].unlocked);
}

void RefusesARootItCannotRead() {
    Save s = MakeSave();
    KflProgress::Progress p;
    assert(!KflProgress::Read(s.h.Fn(), 0x10, p));
    s.h.Put(s.root + 7 * 8, 0x99999999); // StoryStages points nowhere
    assert(!KflProgress::Read(s.h.Fn(), s.root, p));
}

void RejectsAnAbsurdTableSize() {
    Save s = MakeSave();
    KflProgress::Progress p;
    u64 stages{};
    s.h.Fn()(s.root + 7 * 8, &stages, 8);
    s.h.Put(stages + 0x20, 100000);
    assert(!KflProgress::Read(s.h.Fn(), s.root, p));
}
} // namespace

int main() {
    ReadsTheStages();
    ReadsTheLastStageKey();
    ReadsTheTown();
    CountsTheCollection();
    RefusesARootItCannotRead();
    RejectsAnAbsurdTableSize();
    std::puts("kfl_progress_test: all passed");
    return 0;
}
