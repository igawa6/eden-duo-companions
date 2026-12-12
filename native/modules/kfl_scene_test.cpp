// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The direct leave: finding Scn.Step.SceneChangeCtrl in synthetic scene heaps and ending the scene.
#include "kfl_scene.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {
using u64 = std::uint64_t;
using namespace KflScene;

constexpr u64 SysLo = 0x2164C00300, SysSize = 0x200000;
constexpr u64 DataLo = 0x2168000320, DataSize = 0x400000;

struct Memory {
    std::map<u64, std::vector<unsigned char>> regions;
    std::vector<u64> bad_pages;

    void Add(u64 lo, u64 size) { regions[lo] = std::vector<unsigned char>(size); }
    unsigned char* At(u64 at, std::size_t n) {
        for (auto& [lo, bytes] : regions)
            if (at >= lo && at + n <= lo + bytes.size())
                return &bytes[at - lo];
        return nullptr;
    }
    void Put64(u64 at, u64 v) { std::memcpy(At(at, 8), &v, 8); }
    void PutText(u64 at, const char* s) { std::memcpy(At(at, std::strlen(s) + 1), s, std::strlen(s) + 1); }
    u64 Get64(u64 at) {
        u64 v;
        std::memcpy(&v, At(at, 8), 8);
        return v;
    }
    ReadFn Read() {
        return [this](u64 at, void* out, std::size_t n) {
            const auto* p = At(at, n);
            for (const u64 bad : bad_pages) // a page the host will not read (device 0.14.8, NCE)
                if (at < bad + 0x1000 && at + n > bad)
                    return false;
            if (!p)
                return false;
            std::memcpy(out, p, n);
            return true;
        };
    }
};

/// A class descriptor in the System heap: +8 name pointer, +0x18 object size, +0x20 field count.
u64 AddClass(Memory& m, u64 at, const char* name, u64 size, u64 fields) {
    const u64 text = at + 0x100;
    m.PutText(text, name);
    m.Put64(at + ClassNameAt, text);
    m.Put64(at + ClassSizeAt, size);
    m.Put64(at + ClassFieldsAt, fields);
    return at;
}

struct Scene {
    Memory m;
    u64 ctrl_class{}, obj{};
    Scene() {
        m.Add(SysLo, SysSize);
        m.Add(DataLo, DataSize);
        ctrl_class = AddClass(m, SysLo + 0x91000, ClassName, ObjectSize, FieldCount);
        // other objects and pointers first, so the search has to skip them
        const u64 other = AddClass(m, SysLo + 0x92000, "Scn.Step.Modules", 0x200, 9);
        for (u64 i = 0; i < 64; ++i)
            m.Put64(DataLo + 0x1000 + i * 0x40, other);
        m.Put64(DataLo + 0x5000, SysLo + 0x1234); // a pointer into the heap that is no class
        obj = DataLo + 0x237F88;
        m.Put64(obj - ClassAt, ctrl_class);
    }
    u64 Find(Finder& f, int samples = 16) {
        u64 at = 0;
        for (int i = 0; i < samples; ++i)
            at = f.Sample(m.Read(), {SysLo, SysLo + SysSize, DataLo, DataLo + DataSize});
        return at;
    }
};

void FindsTheObjectByItsClass() {
    Scene s;
    Finder f;
    assert(s.Find(f) == s.obj);
    assert(f.Class() == s.ctrl_class);
}

void SearchesInSlices() {
    Scene s;
    Finder f;
    // 4 MiB heap, 1 MiB per sample: the object (at 2.2 MiB) cannot be found on the first sample
    assert(f.Sample(s.m.Read(), {SysLo, SysLo + SysSize, DataLo, DataLo + DataSize}) == 0);
    assert(s.Find(f) == s.obj);
}

void IgnoresALookalikeClass() {
    Scene s;
    // same size and field count, another name
    const u64 fake = AddClass(s.m, SysLo + 0x93000, "Scn.Step.SceneChangeDemoCtrl", ObjectSize, FieldCount);
    s.m.Put64(s.obj - ClassAt, fake);
    Finder f;
    assert(s.Find(f) == 0);
}

void FindsItAgainInTheNextScene() {
    Scene s;
    Finder f;
    assert(s.Find(f) == s.obj);
    // the scene ends: the object is freed (filled), a new one is made elsewhere
    s.m.Put64(s.obj - ClassAt, 0x7FBFFFFF7FBFFFFF);
    const u64 next = DataLo + 0x3804A0;
    s.m.Put64(next - ClassAt, s.ctrl_class);
    assert(s.Find(f) == next);
}

void SkipsAStaleObject() {
    // device 0.14.3, "Live check: 3.1": in a stage the finder held an object whose Modules had no
    // Mission.Manager - the world map's, freed but with its class word still there
    Scene s;
    Finder f;
    const u64 next = DataLo + 0x3804A0; // the stage's own, further on in the heap
    s.m.Put64(next - ClassAt, s.ctrl_class);
    assert(s.Find(f) == s.obj);
    f.Skip(s.obj);
    assert(s.Find(f) == next);
    assert(s.Find(f, 64) == next); // and keeps it
}

void FindsTheStagesObjectWithItsOwnClassCopy() {
    // device 0.14.4, "Live check" 1 <-> 3.1: the stale control comes first in the heap and carries the
    // scene before's class descriptor (still intact); the stage's own control has a new descriptor
    // elsewhere in the System heap. Locking onto the first descriptor never let the second one in.
    Scene s;
    Finder f;
    const u64 fresh = AddClass(s.m, SysLo + 0x95000, ClassName, ObjectSize, FieldCount);
    const u64 next = DataLo + 0x3804A0;
    s.m.Put64(next - ClassAt, fresh);
    assert(s.Find(f) == s.obj);
    f.Skip(s.obj);
    assert(s.Find(f) == next && f.Class() == fresh);
}

void SearchesAgainWhenAskedTo() {
    Scene s;
    Finder f;
    assert(s.Find(f) == s.obj);
    f.Skip(s.obj);
    f.Rescan(); // a new place: what was skipped may be the right one now
    assert(s.Find(f) == s.obj);
}

void FindsItWhenTheClassMoves() {
    // headless 0.10.0: after a scene change the class descriptor sat 0x30 bytes further on in the
    // same System heap, and the old address held garbage
    Scene s;
    Finder f;
    assert(s.Find(f) == s.obj);
    s.m.Put64(s.obj - ClassAt, 0x7FBFFFFF7FBFFFFF);
    s.m.Put64(s.ctrl_class + ClassSizeAt, 0);
    const u64 moved = AddClass(s.m, s.ctrl_class + 0x30 + 0x200, ClassName, ObjectSize, FieldCount);
    const u64 next = DataLo + 0x1804A0;
    s.m.Put64(next - ClassAt, moved);
    assert(s.Find(f, 16) == next && f.Class() == moved);
}

void TurnsDownAStaleObjectAtOnce() {
    // device 0.14.5, "Live check" 1 <-> 3.1: the stale control comes first; the caller's check (its
    // Modules holds a Mission.Manager) turns it down during the search, and the stage's own is taken
    Scene s;
    Finder f;
    const u64 next = DataLo + 0x3804A0;
    s.m.Put64(next - ClassAt, s.ctrl_class);
    const Check good = [&](u64 obj) { return obj == next; };
    u64 at = 0;
    for (int i = 0; i < 16 && !at; ++i)
        at = f.Sample(s.m.Read(), {SysLo, SysLo + SysSize, DataLo, DataLo + DataSize}, good);
    assert(at == next);
}

void CountsWhatAPassSaw() {
    // for the device report: how many controls a whole pass found, and how many the check turned down
    Scene s;
    Finder f;
    s.m.Put64(DataLo + 0x3804A0 - ClassAt, s.ctrl_class);
    const Check none = [](u64) { return false; };
    for (int i = 0; i < 16; ++i)
        assert(f.Sample(s.m.Read(), {SysLo, SysLo + SysSize, DataLo, DataLo + DataSize}, none) == 0);
    assert(f.Seen() == 2 && f.TurnedDown() == 2);
}

void ReadsPageByPageAroundABadPage() {
    // device 0.14.8 ("1 (1/1) M 0/0"): one unreadable page made the whole 64 KiB read fail, and the
    // stage's control in that slice was never seen
    Scene s;
    s.m.bad_pages.push_back((s.obj & ~u64{0xFFFF}) + 0x3000);
    Finder f;
    assert(s.Find(f) == s.obj);
    Finder g;
    for (int i = 0; i < 16; ++i) // a whole pass that finds nothing counts the unreadable pages
        g.Sample(s.m.Read(), {SysLo, SysLo + SysSize, DataLo, DataLo + DataSize}, [](u64) { return false; });
    assert(g.BadPages() == 1);
}

} // namespace

int main() {
    FindsTheObjectByItsClass();
    SearchesInSlices();
    IgnoresALookalikeClass();
    FindsItAgainInTheNextScene();
    SkipsAStaleObject();
    FindsTheStagesObjectWithItsOwnClassCopy();
    SearchesAgainWhenAskedTo();
    FindsItWhenTheClassMoves();
    TurnsDownAStaleObjectAtOnce();
    CountsWhatAPassSaw();
    ReadsPageByPageAroundABadPage();
    std::puts("kfl_scene_test: all passed");
}
