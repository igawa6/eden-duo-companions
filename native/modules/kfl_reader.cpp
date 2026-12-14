// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "kfl_reader.h"

#include <cstring>
#include <vector>

namespace KflReader {
namespace {
constexpr u64 MinHeap = 0x10000, MaxHeap = 0x1000000; // plausible VmSeq heap sizes
constexpr u64 MaxSceneHeap = 0x10000000;               // VmScn's Data heap (48 MiB in Waddle Dee Town)
constexpr std::size_t Chunk = 0x10000;                  // scan read size

bool Rd(const ReadFn& read, u64 at, u64& out) {
    out = 0;
    return at != 0 && read(at, &out, sizeof out);
}

std::uint32_t Lo32(u64 v) {
    return static_cast<std::uint32_t>(v);
}

/// Calls fn(address, u64 value) for every 8-aligned word of [lo, hi), read in chunks.
template <class Fn>
void Walk(const ReadFn& read, u64 lo, u64 hi, std::vector<unsigned char>& buf, Fn&& fn) {
    for (u64 at = lo; at < hi; at += Chunk) {
        const std::size_t n = static_cast<std::size_t>(hi - at < Chunk ? hi - at : Chunk);
        if (!read(at, buf.data(), n))
            continue;
        for (std::size_t i = 0; i + 8 <= n; i += 8) {
            u64 v;
            std::memcpy(&v, buf.data() + i, 8);
            fn(at + i, v);
        }
    }
}
} // namespace

bool Reader::FindHeaps(const ReadFn& read, u64 main_base, Heaps& h) const {
    u64 holder, app, seq, ss, sb, ds, db;
    if (!Rd(read, main_base + AppGlobal, holder) || !Rd(read, holder + 8, app) || !Rd(read, app + VmSeqSlot, seq) ||
        seq != app + VmSeqOffset || !Rd(read, seq + SysSize, ss) || !Rd(read, seq + SysBase, sb) ||
        !Rd(read, seq + DataSize, ds) || !Rd(read, seq + DataBase, db))
        return false;
    if (ss < MinHeap || ss > MaxHeap || ds < MinHeap || ds > MaxHeap || !sb || !db)
        return false;
    h = {sb, sb + ss, db, db + ds};
    u64 scn, ns, nb;
    if (Rd(read, app + VmScnSlot, scn) && scn && Rd(read, scn + DataSize, ns) && Rd(read, scn + DataBase, nb) &&
        ns >= MinHeap && ns <= MaxSceneHeap && nb) {
        h.scn_lo = nb;
        h.scn_hi = nb + ns;
        u64 qs, qb; // its System heap holds the class descriptors (KflScene)
        if (Rd(read, scn + SysSize, qs) && Rd(read, scn + SysBase, qb) && qs >= MinHeap && qs <= MaxSceneHeap && qb) {
            h.scn_sys_lo = qb;
            h.scn_sys_hi = qb + qs;
        }
    }
    return true;
}

// The scene's Root is a pool object: no size word, but its class descriptor at -8 is the one the
// Roots in VmSeq carry, and its Player lives in the scene heap.
bool Reader::IsLiveRoot(const ReadFn& read, u64 at, const Heaps& h) const {
    u64 cls, empty, prologue, difficulty, player;
    return root_class_ && h.scn_lo && at >= h.scn_lo + ClassAt && at + RootSize <= h.scn_hi &&
           Rd(read, at - ClassAt, cls) && cls == root_class_ && Rd(read, at + RootIsEmpty, empty) && empty <= 1 &&
           Rd(read, at + RootPrologue, prologue) && prologue < 16 && Rd(read, at + RootDifficulty, difficulty) &&
           difficulty < 8 && Rd(read, at + RootPlayer, player) && player >= h.scn_lo && player < h.scn_hi &&
           (player & 7) == 0;
}

u64 Reader::ScanScene(const ReadFn& read, const Heaps& h, u64 lo, u64 hi) const {
    std::vector<unsigned char> buf(Chunk);
    u64 found = 0;
    Walk(read, lo, hi, buf, [&](u64 at, u64 v) {
        if (!found && v == root_class_ && IsLiveRoot(read, at + ClassAt, h))
            found = at + ClassAt;
    });
    return found;
}

bool Reader::IsRoot(const ReadFn& read, u64 at, const Heaps& h) const {
    u64 size, empty, prologue, difficulty, player;
    return at >= h.data_lo + RootHeader && at + RootSize <= h.data_hi && Rd(read, at - RootHeader, size) &&
           size == RootSize && Rd(read, at + RootIsEmpty, empty) && empty <= 1 &&
           Rd(read, at + RootPrologue, prologue) && prologue < 16 &&
           Rd(read, at + RootDifficulty, difficulty) && difficulty < 8 && Rd(read, at + RootPlayer, player) &&
           player >= h.data_lo && player < h.data_hi && (player & 7) == 0;
}

bool Reader::IsCopy(const ReadFn& read, u64 at) const {
    u64 w[BSize / 8];
    if (!read(at, w, sizeof w))
        return false;
    // coins (u32, upper half zero), zeros, 0xFFFFFFFF at +0x10, zeros, Rare Stones at +0x28
    return w[0] != 0 && (w[0] >> 32) == 0 && w[1] == 0 && w[2] == 0xFFFFFFFFu && w[3] == 0 && w[4] == 0 &&
           w[5] < 1000;
}

void Reader::Scan(const ReadFn& read, const Heaps& h) {
    roots_ = {};
    copies_ = {};
    std::vector<unsigned char> buf(Chunk);
    int nr = 0, nc = 0;
    Walk(read, h.data_lo, h.data_hi, buf, [&](u64 at, u64 v) {
        if (nr < MaxRoots && v == RootSize && IsRoot(read, at + RootHeader, h))
            roots_[nr++].at = at + RootHeader;
    });
    u64 cls;
    if (nr > 0 && Rd(read, roots_[0].at - ClassAt, cls) && cls)
        root_class_ = cls;
    // references to each Root, and the B copies, from both heaps
    for (const auto& [lo, hi] : {std::pair{h.sys_lo, h.sys_hi}, std::pair{h.data_lo, h.data_hi}})
        Walk(read, lo, hi, buf, [&](u64 at, u64 v) {
            for (int i = 0; i < nr; ++i)
                if (v == roots_[i].at)
                    ++roots_[i].refs;
            if (nc < MaxCopies && lo == h.sys_lo && Lo32(v) == 0xFFFFFFFFu && (v >> 32) == 0 &&
                at >= lo + BMinusOne && IsCopy(read, at - BMinusOne))
                copies_[nc++].at = at - BMinusOne;
        });
}

State Reader::Sample(const ReadFn& read, u64 main_base) {
    State s;
    Heaps h;
    if (!FindHeaps(read, main_base, h)) {
        roots_ = {};
        copies_ = {};
        wait_ = 0;
        live_ = 0;
        return s;
    }
    bool stale = false;
    for (const auto& r : roots_)
        stale |= r.at && !IsRoot(read, r.at, h);
    if (stale || wait_ <= 0) {
        Scan(read, h);
        wait_ = live_ ? SeqRecheckWithScene : RescanInterval;
    } else {
        --wait_;
    }
    for (int i = 0; i < MaxRoots; ++i) {
        auto& r = roots_[i];
        u64 player, coins, stones;
        if (r.at && Rd(read, r.at + RootPlayer, player) && Rd(read, player + PlayerStarCoins, coins) &&
            Rd(read, player + PlayerRareStones, stones)) {
            r.coins = Lo32(coins);
            r.stones = Lo32(stones);
            if (s.chosen < 0 || r.refs > roots_[s.chosen].refs)
                s.chosen = i;
        }
    }
    for (auto& c : copies_) {
        u64 coins, stones;
        if (c.at && Rd(read, c.at, coins) && Rd(read, c.at + BRareStones, stones)) {
            c.coins = Lo32(coins);
            c.stones = Lo32(stones);
        }
    }
    // the scene's live Root: kept while it checks out; else searched SceneBudget bytes per sample,
    // a full pass at most every RescanInterval samples
    if (live_ && !IsLiveRoot(read, live_, h)) {
        live_ = 0;
        scene_wait_ = 0; // gone (scene change): look for the next one at once
        scan_at_ = 0;
    }
    if (!live_ && h.scn_lo && root_class_) {
        if (scene_wait_ > 0) {
            --scene_wait_;
        } else {
            if (scan_at_ < h.scn_lo || scan_at_ >= h.scn_hi)
                scan_at_ = h.scn_lo;
            const u64 end = h.scn_hi - scan_at_ < SceneBudget ? h.scn_hi : scan_at_ + SceneBudget;
            live_ = ScanScene(read, h, scan_at_, end);
            scan_at_ = live_ || end >= h.scn_hi ? 0 : end;
            if (!live_ && end >= h.scn_hi)
                scene_wait_ = RescanInterval;
        }
    }
    s.roots = roots_;
    s.copies = copies_;
    s.scene_lo = h.scn_lo;
    s.scene_hi = h.scn_hi;
    s.scene_sys_lo = h.scn_sys_lo;
    s.scene_sys_hi = h.scn_sys_hi;
    u64 player, coins, stones;
    if (live_ && Rd(read, live_ + RootPlayer, player) && Rd(read, player + PlayerStarCoins, coins) &&
        Rd(read, player + PlayerRareStones, stones)) {
        s.ready = true;
        s.live = live_;
        s.star_coins = Lo32(coins);
        s.rare_stones = Lo32(stones);
    } else if (s.chosen >= 0) {
        s.ready = true;
        s.star_coins = roots_[s.chosen].coins;
        s.rare_stones = roots_[s.chosen].stones;
    }
    return s;
}
void Keep(Kept& k, State& s) {
    if (!s.ready)
        return;
    if (s.live) {
        k = {true, false, s.star_coins, s.rare_stones, 0, 0};
        return;
    }
    if (!k.on)
        return;
    if (!k.armed)
        k.armed = true, k.base_coins = s.star_coins, k.base_stones = s.rare_stones;
    if (s.star_coins != k.base_coins || s.rare_stones != k.base_stones) {
        k.on = false; // the game wrote the save: its numbers again
        return;
    }
    s.star_coins = k.coins, s.rare_stones = k.stones;
}

} // namespace KflReader
