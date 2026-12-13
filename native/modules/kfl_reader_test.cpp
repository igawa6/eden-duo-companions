// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Kirby and the Forgotten Land reader: synthetic guest memory, no game data.
#include "kfl_reader.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace {
using KflReader::u64;

// Sparse fake guest memory: regions of bytes at fixed addresses.
struct Guest {
    std::map<u64, std::vector<unsigned char>> regions;
    void Map(u64 at, std::size_t size) { regions[at].assign(size, 0); }
    void Put(u64 at, u64 v) {
        for (auto& [base, bytes] : regions)
            if (at >= base && at + 8 <= base + bytes.size()) {
                std::memcpy(bytes.data() + (at - base), &v, 8);
                return;
            }
        assert(!"Put outside the mapped regions");
    }
    bool Read(u64 at, void* out, std::size_t n) const {
        for (const auto& [base, bytes] : regions)
            if (at >= base && at + n <= base + bytes.size()) {
                std::memcpy(out, bytes.data() + (at - base), n);
                return true;
            }
        return false;
    }
    KflReader::ReadFn Fn() const {
        return [this](u64 at, void* out, std::size_t n) { return Read(at, out, n); };
    }
};

constexpr u64 Main = 0x80000000, Holder = 0x21000000, App = 0x22000000, Sys = 0x24000000, SysLen = 0x100000,
              Data = 0x23000000, DataLen = 0x200000, ScnVm = 0x25000000, ScnData = 0x26000000, ScnLen = 0x400000,
              RootClass = 0x24080000; // the Storage.File.Root class descriptor (in VmSeq's System heap)

// A game in gameplay: App root, VmSeq with its System and Data heaps, no Root yet.
Guest Engine() {
    Guest g;
    g.Map(Main, 0xB00000);
    g.Map(Holder, 0x100);
    g.Map(App, 0xD0000);
    g.Map(Sys, SysLen);
    g.Map(Data, DataLen);
    g.Put(Main + KflReader::AppGlobal, Holder);
    g.Put(Holder + 8, App);
    const u64 seq = App + KflReader::VmSeqOffset;
    g.Put(App + KflReader::VmSeqSlot, seq);
    g.Put(seq + KflReader::SysSize, SysLen);
    g.Put(seq + KflReader::SysBase, Sys);
    g.Put(seq + KflReader::DataSize, DataLen);
    g.Put(seq + KflReader::DataBase, Data);
    return g;
}

// The same, plus the current scene's VM (VmScn) with its Data heap.
Guest SceneEngine() {
    Guest g = Engine();
    g.Map(ScnVm, 0x1000);
    g.Map(ScnData, ScnLen);
    g.Put(App + KflReader::VmScnSlot, ScnVm);
    g.Put(ScnVm + KflReader::DataSize, ScnLen);
    g.Put(ScnVm + KflReader::DataBase, ScnData);
    return g;
}

// The scene's live Root: a pool object, no size word, its class descriptor at -8.
void AddLiveRoot(Guest& g, u64 root, u64 player, u64 coins, u64 stones) {
    g.Put(root - 8, RootClass);
    g.Put(root + KflReader::RootPosixTime, 1795875448);
    g.Put(root + KflReader::RootPrologue, 6);
    g.Put(root + KflReader::RootDifficulty, 1);
    g.Put(root + KflReader::RootPlayer, player);
    g.Put(player + KflReader::PlayerStarCoins, coins);
    g.Put(player + KflReader::PlayerRareStones, stones);
}

// A Root at `root` with its Player at `player`, referenced `refs` times from the System heap.
void AddRoot(Guest& g, u64 root, u64 player, u64 coins, u64 stones, int refs, u64 ref_at) {
    g.Put(root - KflReader::RootHeader, KflReader::RootSize);
    g.Put(root - 8, RootClass);
    g.Put(root + KflReader::RootPosixTime, 1795875448);
    g.Put(root + KflReader::RootPrologue, 6);
    g.Put(root + KflReader::RootDifficulty, 1);
    g.Put(root + KflReader::RootPlayer, player);
    g.Put(player + KflReader::PlayerStarCoins, coins);
    g.Put(player + KflReader::PlayerRareStones, stones);
    for (int i = 0; i < refs; ++i)
        g.Put(ref_at + 8 * static_cast<u64>(i), root);
}

Guest Game(u64 coins = 4288, u64 stones = 4) {
    Guest g = Engine();
    AddRoot(g, Data + 0x103600, Data + 0xEF360, coins, stones, 1, Sys + 0x3C000);
    return g;
}

void ReadsStarCoinsAndRareStones() {
    const Guest g = Game();
    KflReader::Reader r;
    const auto s = r.Sample(g.Fn(), Main);
    assert(s.ready);
    assert(s.star_coins == 4288);
    assert(s.rare_stones == 4);
    assert(s.roots[0].at == Data + 0x103600 && s.roots[0].refs == 1);
}

void FollowsLiveChanges() {
    Guest g = Game();
    KflReader::Reader r;
    r.Sample(g.Fn(), Main);
    g.Put(Data + 0xEF360, 4300);
    assert(r.Sample(g.Fn(), Main).star_coins == 4300);
}

void NotReadyWithoutTheEngine() {
    Guest g = Game();
    g.Put(Holder + 8, 0); // title screen before the App exists
    KflReader::Reader r;
    assert(!r.Sample(g.Fn(), Main).ready);
}

void NotReadyWithoutARoot() {
    const Guest g = Engine();
    KflReader::Reader r;
    assert(!r.Sample(g.Fn(), Main).ready);
}

void IgnoresLookAlikesWithAForeignPlayer() {
    // the size word alone is not enough: the Player reference must stay inside the Data heap
    Guest g = Game();
    const u64 fake = Data + 0x1000;
    g.Put(fake - KflReader::RootHeader, KflReader::RootSize);
    g.Put(fake + KflReader::RootPlayer, 0x99000000);
    KflReader::Reader r;
    const auto s = r.Sample(g.Fn(), Main);
    assert(s.roots[0].at == Data + 0x103600 && s.roots[1].at == 0);
}

void ListsEveryRootAndPicksTheMostReferenced() {
    // 0.1.0 took the first Root in memory; the game may be working on another one
    Guest g = Engine();
    AddRoot(g, Data + 0x1000, Data + 0x9000, 0, 0, 0, 0);          // garbage: no references
    AddRoot(g, Data + 0x2000, Data + 0x9100, 4288, 4, 1, Sys + 0x100); // the saved file
    AddRoot(g, Data + 0x3000, Data + 0x9200, 4100, 3, 4, Sys + 0x200); // the scripts' working copy
    KflReader::Reader r;
    const auto s = r.Sample(g.Fn(), Main);
    assert(s.roots[0].at == Data + 0x1000 && s.roots[1].at == Data + 0x2000 && s.roots[2].at == Data + 0x3000);
    assert(s.roots[0].refs == 0 && s.roots[1].refs == 1 && s.roots[2].refs == 4);
    assert(s.chosen == 2 && s.star_coins == 4100 && s.rare_stones == 3);
}

void ListsStructCopiesWithRareStonesAt0x28() {
    Guest g = Game();
    const u64 b = Sys + 0x52000;
    g.Put(b, 7654321);
    g.Put(b + KflReader::BMinusOne, 0xFFFFFFFF);
    g.Put(b + KflReader::BRareStones, 119);
    KflReader::Reader r;
    const auto s = r.Sample(g.Fn(), Main);
    assert(s.copies[0].at == b && s.copies[0].coins == 7654321 && s.copies[0].stones == 119);
    assert(s.copies[1].at == 0);
}

void RescansWhenARootGoes() {
    Guest g = Game();
    KflReader::Reader r;
    assert(r.Sample(g.Fn(), Main).ready);
    g.Put(Data + 0x103600 - KflReader::RootHeader, 0); // freed
    AddRoot(g, Data + 0x40000, Data + 0x41000, 120, 7, 2, Sys + 0x500);
    const auto s = r.Sample(g.Fn(), Main); // a stale Root forces a scan at once
    assert(s.ready && s.star_coins == 120 && s.rare_stones == 7);
}

void PicksUpANewRootWithinTheInterval() {
    Guest g = Game();
    KflReader::Reader r;
    r.Sample(g.Fn(), Main);
    AddRoot(g, Data + 0x50000, Data + 0x51000, 99, 1, 3, Sys + 0x600);
    KflReader::State s;
    for (int i = 0; i <= KflReader::Reader::RescanInterval + 1 && s.star_coins != 99; ++i)
        s = r.Sample(g.Fn(), Main);
    assert(s.star_coins == 99);
}

void ReportsTheScenesHeaps() {
    // KflScene looks for class descriptors in the scene VM's System heap
    Guest g = SceneEngine();
    g.Put(ScnVm + KflReader::SysSize, 0x3400000);
    g.Put(ScnVm + KflReader::SysBase, 0x2164C00300);
    KflReader::Reader r;
    const auto s = r.Sample(g.Fn(), Main);
    assert(s.scene_lo == ScnData && s.scene_hi == ScnData + ScnLen);
    assert(s.scene_sys_lo == 0x2164C00300 && s.scene_sys_hi == 0x2164C00300 + 0x3400000);
}

void PrefersTheScenesLiveRoot() {
    // device test 0.2.0: in a shop or a level only the scene's own Root follows the game
    Guest g = SceneEngine();
    AddRoot(g, Data + 0x2000, Data + 0x9100, 4288, 4, 4, Sys + 0x100); // saved, stale
    AddLiveRoot(g, ScnData + 0x1A0830, ScnData + 0x200948, 3788, 2);
    KflReader::Reader r;
    KflReader::State s;
    for (int i = 0; i < 8 && !s.live; ++i) // the search covers SceneBudget bytes per sample
        s = r.Sample(g.Fn(), Main);
    assert(s.ready && s.live == ScnData + 0x1A0830);
    assert(s.star_coins == 3788 && s.rare_stones == 2);
    g.Put(ScnData + 0x200948, 3794); // a coin picked up in the level
    s = r.Sample(g.Fn(), Main);
    assert(s.star_coins == 3794);
}

void IgnoresSceneObjectsOfOtherClasses() {
    Guest g = SceneEngine();
    AddRoot(g, Data + 0x2000, Data + 0x9100, 4288, 4, 1, Sys + 0x100);
    AddLiveRoot(g, ScnData + 0x1000, ScnData + 0x2000, 1, 1);
    g.Put(ScnData + 0x1000 - 8, 0x24090000); // another class
    KflReader::Reader r;
    const auto s = r.Sample(g.Fn(), Main);
    assert(s.live == 0 && s.star_coins == 4288);
}

void FallsBackToTheSavedRootBetweenScenes() {
    Guest g = SceneEngine();
    AddRoot(g, Data + 0x2000, Data + 0x9100, 4288, 4, 1, Sys + 0x100);
    AddLiveRoot(g, ScnData + 0x1000, ScnData + 0x2000, 3788, 2);
    KflReader::Reader r;
    assert(r.Sample(g.Fn(), Main).star_coins == 3788);
    g.Put(App + KflReader::VmScnSlot, 0); // scene torn down
    const auto s = r.Sample(g.Fn(), Main);
    assert(s.ready && s.live == 0 && s.star_coins == 4288);
}

void FindsTheNextScenesRootWithoutRescanningEverySample() {
    Guest g = SceneEngine();
    AddRoot(g, Data + 0x2000, Data + 0x9100, 4288, 4, 1, Sys + 0x100);
    AddLiveRoot(g, ScnData + 0x1000, ScnData + 0x2000, 3788, 2);
    KflReader::Reader r;
    r.Sample(g.Fn(), Main);
    g.Put(ScnData + 0x1000 - 8, 0x7FBFFFFF7FBFFFFF); // freed on a scene change
    AddLiveRoot(g, ScnData + 0x3000, ScnData + 0x4000, 3794, 2);
    int reads = 0;
    const auto counting = [&](u64 at, void* out, std::size_t n) { ++reads; return g.Read(at, out, n); };
    KflReader::State s;
    int samples = 0;
    while (s.live != ScnData + 0x3000 && samples < 3 * KflReader::Reader::RescanInterval) {
        s = r.Sample(counting, Main);
        ++samples;
    }
    assert(s.live == ScnData + 0x3000 && s.star_coins == 3794);
    // the 4 MiB scene heap is read in 64 KiB chunks: at most a few full scans, not one per sample
    assert(reads < 3 * 64 + 64 * samples / 4);
}

void SpreadsTheSceneSearchOverSamples() {
    // a 48 MiB scene heap read in one sample stalled ~60 ms on the PC: each sample may read at
    // most SceneBudget bytes of it
    Guest g = SceneEngine();
    AddRoot(g, Data + 0x2000, Data + 0x9100, 4288, 4, 1, Sys + 0x100);
    AddLiveRoot(g, ScnData + ScnLen - 0x10000, ScnData + 0x2000, 3788, 2); // near the end
    KflReader::Reader r;
    r.Sample(g.Fn(), Main); // learns the class from VmSeq
    std::size_t scene_bytes = 0;
    const auto counting = [&](u64 at, void* out, std::size_t n) {
        if (at >= ScnData && at < ScnData + ScnLen && n > 0x100)
            scene_bytes += n;
        return g.Read(at, out, n);
    };
    KflReader::State s;
    int samples = 0;
    while (!s.live && samples < 20) {
        scene_bytes = 0;
        s = r.Sample(counting, Main);
        ++samples;
        assert(scene_bytes <= KflReader::Reader::SceneBudget);
    }
    assert(s.live == ScnData + ScnLen - 0x10000 && samples > 1);
}

void RejectsAnImplausibleHeapSize() {
    Guest g = Game();
    g.Put(App + KflReader::VmSeqOffset + KflReader::DataSize, 0x40000000);
    KflReader::Reader r;
    assert(!r.Sample(g.Fn(), Main).ready);
}
} // namespace

void KeepsTheLiveNumbersThroughALoadingScreen() {
    // device 0.14.12: into a loading screen or out of a stage the Star Coins fell back to the saved
    // Root's older count, then counted up again
    KflReader::Kept k;
    KflReader::State s;
    s.ready = true, s.live = 0x2168000000, s.star_coins = 4968, s.rare_stones = 4;
    KflReader::Keep(k, s);
    assert(s.star_coins == 4968);
    KflReader::State load; // no live Root for a moment: the save's older numbers
    load.ready = true, load.star_coins = 4640, load.rare_stones = 3;
    for (int i = 0; i < 3; ++i) {
        auto l = load;
        KflReader::Keep(k, l);
        assert(l.star_coins == 4968 && l.rare_stones == 4);
    }
    auto saved = load; // the game wrote the save meanwhile: its numbers are the truth again
    saved.star_coins = 4990;
    KflReader::Keep(k, saved);
    assert(saved.star_coins == 4990 && saved.rare_stones == 3);
    auto again = load;
    KflReader::Keep(k, again);
    assert(again.star_coins == 4640);
    KflReader::State live = s; // a live Root wins at once
    live.star_coins = 5000;
    KflReader::Keep(k, live);
    assert(live.star_coins == 5000);
    KflReader::State none; // nothing ready: nothing to keep up
    KflReader::Keep(k, none);
    assert(!none.ready);
}

int main() {
    KeepsTheLiveNumbersThroughALoadingScreen();
    ReadsStarCoinsAndRareStones();
    FollowsLiveChanges();
    NotReadyWithoutTheEngine();
    NotReadyWithoutARoot();
    IgnoresLookAlikesWithAForeignPlayer();
    ListsEveryRootAndPicksTheMostReferenced();
    ListsStructCopiesWithRareStonesAt0x28();
    RescansWhenARootGoes();
    PicksUpANewRootWithinTheInterval();
    ReportsTheScenesHeaps();
    PrefersTheScenesLiveRoot();
    IgnoresSceneObjectsOfOtherClasses();
    FallsBackToTheSavedRootBetweenScenes();
    FindsTheNextScenesRootWithoutRescanningEverySample();
    SpreadsTheSceneSearchOverSamples();
    RejectsAnImplausibleHeapSize();
    std::puts("kfl reader: all tests passed");
    return 0;
}
