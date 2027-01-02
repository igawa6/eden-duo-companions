// SPDX-License-Identifier: GPL-3.0-or-later
// Read-only view of Bayonetta 3 1.2.0 (build B47CC79B88B7091E...). All addresses are offsets from
// main, found in this build's own code; docs/MEMORY.md lists the instruction that proves each one.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>

namespace b3 {
struct Need { std::int32_t combo = 0; float time = 0; std::int32_t damage = 0; }; // one medal tier
struct Run { std::int32_t medal = -1, combo = 0; float time = 0; std::int32_t damage = 0; bool any = false; };

struct Verse {
    bool active = false;
    int index = -1;                 // 0-based
    std::int32_t combo = 0, damage = 0;
    float time = 0;
    std::array<Need, 4> need{};     // bronze, silver, gold, platinum
    std::int32_t chain = 0;         // running chain, multiplier applied
    float mult = 0;
};

struct Vitals {
    bool present = false;
    int who = 0;                    // 0 Bayonetta, 1 Viola, 2 Jeanne
    std::int32_t hp = 0, hp_max = 0;
    float mp = 0, mp_max = 0, red = 0, yellow = 0; // lollipop timers, frames
};

struct Chapter { int index = -1; int verses = 0, tears = 0, have = 0; }; // index: 0..40, have: tear bits

struct Book { // slow-changing save data
    std::int32_t halos = 0, seeds = 0, orbs = 0, difficulty = 1;
    std::array<std::int32_t, 3> demon{15, 15, 15};
    std::array<std::int32_t, 2> weapon{15, 15};
    std::array<std::int32_t, 3> charm{};
    std::uint32_t weapons = 0, demons = 0, charms = 0;       // bit n = id n owned
    std::array<std::int32_t, 10> items{};
    std::int32_t hearts = 0, pearls = 0, heart_bits = 0;
};

constexpr int kChapters = 41, kVerses = 16;

class Reader {
public:
    using Read = std::function<bool(std::uint64_t, void*, std::size_t)>;
    Reader(Read r, std::uint64_t main) : read_(std::move(r)), main_(main) {}

    static constexpr std::uint64_t kSave = 0x4E544F0, kVerse = 0x269F998, kCombo = 0x269F650, kDefs = 0x4379CA8,
        kPhase = 0x4D72F0C, kEntities = 0x24C1D80, kPlayers = 0x26894B0, kAltFlag = 0x26894D8, kAltPlayer = 0x26894DC;

    /// Slot of a chapter in the save and definition tables, as the game maps it (main+0x719C50).
    static int Slot(int id) {
        if (id >= 1 && id <= 0x13) return id;
        if (id >= 0x100 && id <= 0x10D) return id - 0x100 + 0x14;
        return -1;
    }
    /// Area number ("p130") to chapter id (main+0x7CE9B4). `remnant`: the area is being played as a Phenomenal Remnant.
    static int ChapterOf(int phase, bool remnant) {
        struct R { int phase, id, alt; };
        static constexpr R t[] = {
            {0x100,2,0x100},{0x120,2,0x100},{0x800,2,0x100},{0x810,2,0x100},{0x130,3,0x101},{0x140,3,0x101},{0x160,3,0x101},
            {0x180,4,0x102},{0x1A0,4,0x102},{0x1C0,4,0x102},{0x200,6,0x103},{0x820,6,0x103},{0x830,6,0x103},{0x220,7,0x104},
            {0x260,8,0x105},{0x2A0,8,0x105},{0x2C0,8,0x105},{0x300,0xA,0x106},{0x840,0xA,0x106},{0x850,0xA,0x106},{0x320,0xB,0x107},
            {0x360,0xC,0x108},{0x380,0xC,0x108},{0x3C0,0xC,0x108},{0x3E0,0xC,0x108},{0x400,0xE,0x109},{0x860,0xE,0x109},
            {0x420,0xF,0x10A},{0x440,0xF,0x10A},{0x460,0x10,0x10B},{0x500,0x12,0x10C},{0x880,0x12,0x10C},{0x890,0x12,0x10C},
            {0x700,0x13,0x10D},{0x900,5,5},{0x920,9,9},{0x930,0xD,0xD},{0x940,0x11,0x11},{0xA20,1,1}};
        for (const R& r : t) if (r.phase == phase) return remnant ? r.alt : r.id;
        return -1;
    }

    bool Alive() const { std::uint32_t v; return Get(kEntities, v); }
    int Phase() const { return I(kPhase); }

    Vitals SampleVitals() const {
        Vitals v;
        std::uint32_t h = I(kAltFlag) ? I(kAltPlayer) : I(kPlayers);
        const std::uint64_t p = Resolve(h);
        if (!p) return v;
        const std::uint32_t kind = At<std::uint32_t>(p + 0x12D0);
        if ((kind >> 16) != 1) return v; // pl....: 0x1pppp
        v.who = kind == 0x13100 ? 1 : kind == 0x13000 ? 2 : 0;
        v.hp = At<std::int32_t>(p + 0x16B0); v.hp_max = At<std::int32_t>(p + 0x16B4);
        v.mp = At<float>(p + 0x17B64); v.mp_max = At<float>(p + 0x17B68);
        v.red = At<float>(p + 0x19C1C); v.yellow = At<float>(p + 0x2A48);
        auto sane = [](float& f, float hi) { if (!(f >= 0 && f <= hi)) f = 0; };
        sane(v.mp, 1e5f); sane(v.mp_max, 1e5f); sane(v.red, 1e6f); sane(v.yellow, 1e6f);
        v.hp = std::clamp(v.hp, 0, 999999);
        v.present = v.hp_max > 0 && v.hp_max <= 999999;
        return v;
    }

    Verse SampleVerse() const {
        Verse v;
        v.index = I(kVerse);
        v.active = v.index >= 0 && v.index < kVerses;
        struct Live { std::int32_t combo; float time; std::int32_t damage, crc; } l{};
        if (!Get(kVerse + 0x29044, l)) { v.active = false; return v; }
        v.combo = std::clamp(l.combo, 0, 99999999); v.damage = std::clamp(l.damage, 0, 99999);
        v.time = l.time >= 0 && l.time < 216000 ? l.time : 0;
        struct T { std::int32_t combo; float time; std::int32_t damage, pad; } t[4]{};
        Get(kVerse + 0x29004, t);
        for (int i = 0; i < 4; ++i) v.need[i] = {t[i].combo, t[i].time >= 0 && t[i].time < 36000 ? t[i].time : 0, t[i].damage};
        std::int32_t pts = 0; float mul = 0; bool on = false;
        for (int i = 0; i < 6; ++i) on |= I(kCombo + 0x78 * i) != 0; // any hit still in its window
        if (on && Get(kCombo + 0x2D0, pts) && Get(kCombo + 0x2D4, mul) && pts > 0 && pts < 100000000 && mul >= 0 && mul < 1000) {
            v.mult = mul + 1; v.chain = std::int32_t(std::min(double(pts) * v.mult, 99999999.0));
        }
        return v;
    }

    Chapter SampleChapter() const {
        const int ph = Phase();
        struct Ura { std::int32_t phase, hash, lo, hi, on; } u{};
        Get(kDefs + 0x5AA4, u);
        Chapter c;
        c.index = Slot(ChapterOf(ph, u.phase == ph && u.on == 1));
        Define(c);
        return c;
    }
    Chapter At_(int slot) const { Chapter c; c.index = slot; Define(c); return c; }

    /// Best result of a verse (run == false) or this attempt's (run == true).
    Run Best(int diff, int slot, int verse) const {
        return Record(kSave + std::uint64_t(0x20F4) + 0x8354ull * diff + 0x334ull * slot + 0x30ull * verse);
    }
    /// Written when a verse's result appears; the game copies it into Best only when the chapter is finished.
    Run ThisRun(int verse) const { return Record(kSave + 0x29890ull + 0x30ull * verse); }
    /// Chapter award, 0 clear, 1 stone .. 6 pure platinum; -1 not cleared (the game stores 7). +0x2414 is the best time.
    int Award(int diff, int slot) const {
        const int m = I(kSave + 0x240Cull + 0x8354ull * diff + 0x334ull * slot);
        return m >= 0 && m <= 6 ? m : -1;
    }

    Book SampleBook(int who) const {
        Book b;
        b.halos = Money(0x340); b.seeds = Money(0x344); b.orbs = Money(0x348);
        b.difficulty = std::clamp(I(kSave + 0x20E0), 0, 3);
        for (int i = 0; i < 3; ++i) b.demon[i] = I(kSave + 0x3F8 + 4 * i);
        for (int i = 0; i < 2; ++i) b.weapon[i] = I(kSave + 0x350 + 0xC * who + 4 * i);
        for (int i = 0; i < 3; ++i) b.charm[i] = I(kSave + 0x458 + 0xC * who + 4 * i);
        b.weapons = Flip(I(kSave + 0x195C)); b.demons = Flip(I(kSave + 0x1960)); b.charms = Flip(I(kSave + 0x1978));
        static constexpr int id[10] = {4, 3, 6, 5, 7, 8, 9, 10, 11, 12}; // icon order, main+0x183FEE4
        for (int i = 0; i < 10; ++i) b.items[i] = std::clamp(I(kSave + 0x182C + 8 * id[i]), 0, 99);
        const int v = who == 1;
        b.hearts = std::clamp(I(kSave + 0x1A74 + 4 * v), 0, 12); b.pearls = std::clamp(I(kSave + 0x1A7C + 4 * v), 0, 10);
        b.heart_bits = std::clamp(I(kSave + 0x182C + 8 * 13), 0, 24);
        return b;
    }

private:
    Read read_;
    std::uint64_t main_;

    template <class T> bool Get(std::uint64_t off, T& v) const { return read_(main_ + off, &v, sizeof v); }
    std::int32_t I(std::uint64_t off) const { std::int32_t v = 0; return Get(off, v) ? v : 0; }
    template <class T> T At(std::uint64_t a) const { T v{}; return read_(a, &v, sizeof v) ? v : T{}; }
    std::int32_t Money(std::uint64_t o) const { return std::clamp(I(kSave + o), 0, 999999999); }
    static std::uint32_t Flip(std::uint32_t v) { std::uint32_t r = 0; for (int i = 0; i < 32; ++i) r |= (v >> (31 - i) & 1) << i; return r; }

    /// Entity handle to object: main+0x6414C8, then entity+0x60.
    std::uint64_t Resolve(std::uint32_t h) const {
        std::uint32_t n = 0; std::uint64_t t = 0;
        const std::uint32_t i = h >> 8 & 0xFFFF;
        if (!h || !Get(kEntities, n) || i >= n || !Get(kEntities + 0x10, t) || !t) return 0;
        struct { std::uint32_t h, pad; std::uint64_t e; } s{};
        if (!read_(t + 16ull * i, &s, sizeof s) || (s.h ^ h) > 0xFF || !s.e) return 0;
        return At<std::uint64_t>(s.e + 0x60);
    }
    void Define(Chapter& c) const {
        if (c.index < 0 || c.index >= kChapters) { c.index = -1; return; }
        const std::uint64_t d = kDefs + 0x244ull * c.index;
        c.verses = std::clamp(I(d + 0x58), 0, kVerses); c.tears = std::clamp(I(d + 0x5C), 0, 3);
        std::uint8_t id[3] = {};
        Get(d + 0x84, id);
        for (int i = 0; i < 3; ++i) if (id[i] && id[i] <= 64) {
            const int b = id[i] - 1;
            if (std::uint32_t(I(kSave + 0x874 + 4 * (b >> 5))) << (b & 31) >> 31) c.have |= 1 << i;
        }
    }
    Run Record(std::uint64_t at) const {
        struct { std::int32_t medal, x[7], combo; float time; std::int32_t damage, crc; } r{};
        Run o;
        if (!Get(at, r) || !(r.time > 0 && r.time < 216000)) return o;
        o.any = true; o.medal = r.medal >= 0 && r.medal <= 6 ? r.medal : -1;
        o.combo = std::clamp(r.combo, 0, 99999999); o.time = r.time; o.damage = std::clamp(r.damage, 0, 99999);
        return o;
    }
};
} // namespace b3
