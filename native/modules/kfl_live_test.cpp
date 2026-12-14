// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The live missions, read from a synthetic stage scene laid out like the headless one.
#include "kfl_live.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
using KflLive::u64;

constexpr u64 Lo = 0x2168000000, Size = 0x10000;

struct Memory {
    std::vector<unsigned char> bytes = std::vector<unsigned char>(Size);
    u64 next = Lo + 0x100;
    std::vector<u64> bad_pages;

    unsigned char* At(u64 at, std::size_t n) {
        return at >= Lo && at + n <= Lo + Size ? &bytes[at - Lo] : nullptr;
    }
    void Put64(u64 at, u64 v) { std::memcpy(At(at, 8), &v, 8); }
    void Put32(u64 at, std::uint32_t v) { std::memcpy(At(at, 4), &v, 4); }
    u64 Get64(u64 at) {
        u64 v;
        std::memcpy(&v, At(at, 8), 8);
        return v;
    }
    u64 Alloc(u64 n) {
        const u64 at = next;
        next += (n + 0xF) & ~u64{0xF};
        return at;
    }
    /// A class descriptor named `name` for objects of `size` bytes.
    u64 Class(const char* name, u64 size) {
        const u64 text = Alloc(std::strlen(name) + 1);
        std::memcpy(At(text, std::strlen(name) + 1), name, std::strlen(name) + 1);
        const u64 desc = Alloc(0x40);
        Put64(desc + KflLive::ClassNameAt, text);
        Put64(desc + KflLive::ClassSizeAt, size);
        return desc;
    }
    /// An object of class `desc` (its first field; the descriptor sits 8 bytes before it).
    u64 Object(u64 desc, u64 size) {
        const u64 at = Alloc(size + 8) + 8;
        Put64(at - KflLive::ClassAt, desc);
        return at;
    }
    KflLive::ReadFn Read() {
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

struct Scene {
    Memory m;
    u64 modules{}, manager{}, ctrl{}, array{}, states[4]{}, cages{};

    /// Downtown Grassland: 3 cages, the rescue mission first; Modules holds other managers too.
    Scene(std::uint32_t mission_count = 4) {
        const u64 other = m.Class("Scn.Step.GamePause.Manager", 0x70);
        modules = m.Object(m.Class("Scn.Step.Modules", 0x300), 0x300);
        m.Put64(modules + 0x98, m.Object(other, 0x70));
        manager = m.Object(m.Class(KflLive::ManagerName, 0x20), 0x20);
        m.Put64(modules + 0x210, manager);
        ctrl = m.Object(m.Class(KflLive::CtrlName, 0x10), 0x10);
        m.Put64(manager + KflLive::CtrlAt, ctrl);
        array = m.Alloc(0x20);
        const u64 data = m.Alloc(8 * 4);
        m.Put32(array + KflLive::ArrayCount, mission_count);
        m.Put64(array + KflLive::ArrayData, data);
        m.Put64(ctrl + KflLive::MissionsAt, array);
        const u64 mission_cls = m.Class("Scn.Step.Mission.CustomMission", 0x20);
        const u64 state_cls = m.Class("Scn.Step.Mission.CustomMissionState", 0x28);
        cages = m.Alloc(0x20);
        const u64 cage_data = m.Alloc(4 * 3);
        m.Put32(cages + KflLive::ArrayCount, 3);
        m.Put64(cages + KflLive::ArrayData, cage_data);
        for (int i = 0; i < 4; ++i) {
            const u64 mission = m.Object(mission_cls, 0x20);
            states[i] = m.Object(state_cls, 0x28);
            m.Put64(mission + KflLive::StateAt, states[i]);
            m.Put64(data + 8 * i, mission);
            m.Put64(states[i] + KflLive::RescuedAt, i == 0 ? cages : 0);
        }
    }
    /// Device 0.14.10 (Peanuts Native): the manager reads, its class name does not.
    void HideNames() {
        m.Put64(m.Get64(manager - KflLive::ClassAt) + KflLive::ClassNameAt, 0x210BAA75BC);
        m.Put64(m.Get64(ctrl - KflLive::ClassAt) + KflLive::ClassNameAt, 0x210BAA49EC);
    }
    /// The same one step earlier: the class descriptors do not read.
    void HideDescriptors() {
        m.Put64(manager - KflLive::ClassAt, 0x2166234148);
        m.Put64(ctrl - KflLive::ClassAt, 0x2166233AC8);
    }
    void Phase(int i, u64 v) { m.Put64(states[i] + KflLive::PhaseAt, v); }
    void Count(int i, u64 v) { m.Put64(states[i] + KflLive::CountAt, v); }
    void Quiet(int i, bool v) { m.Put64(states[i] + KflLive::QuietDoneAt, v); }
    void Cage(int k, bool v) {
        u64 data;
        std::memcpy(&data, m.At(cages + KflLive::ArrayData, 8), 8);
        m.Put32(data + 4 * k, v);
    }
};

void ReadsPhasesAndCagesInSlotOrder() {
    Scene s;
    s.Phase(0, 1), s.Phase(1, 2), s.Phase(2, 0), s.Phase(3, 2);
    s.Cage(0, true), s.Cage(2, true);
    KflLive::Reader r;
    KflLive::Missions got;
    assert(r.Read(s.m.Read(), s.modules, got));
    assert((got.phase == std::array<std::uint8_t, 4>{1, 2, 0, 2}));
    assert((got.rescued == std::array<bool, 5>{true, false, true, false, false}));
}

void FollowsTheChangesWhilePlaying() {
    Scene s;
    s.Phase(0, 1);
    KflLive::Reader r;
    KflLive::Missions got;
    assert(r.Read(s.m.Read(), s.modules, got) && got.phase[0] == 1 && !got.rescued[1]);
    s.Cage(1, true), s.Phase(0, 2);
    assert(r.Read(s.m.Read(), s.modules, got) && got.phase[0] == 2 && got.rescued[1]);
}

void ReadsHowFarEachMissionIs() {
    // "Eat 3 cheeseburgers" with one eaten: CustomMissionState.__bf_Count
    Scene s;
    s.Phase(1, 1), s.Count(1, 1), s.Count(2, 4);
    KflLive::Reader r;
    KflLive::Missions got;
    assert(r.Read(s.m.Read(), s.modules, got));
    assert((got.count == std::array<int, 4>{0, 1, 4, 0}));
    s.Count(1, 0xFFFFFFFF); // not a count: shown as nothing rather than junk
    assert(r.Read(s.m.Read(), s.modules, got) && got.count[1] == 0);
}

void SeesAHiddenMissionDoneBeforeTheGameShowsIt() {
    // headless 2026-12-07: a hidden mission done in the run keeps __bf_Phase until the stage ends;
    // only __bf_IsScceededWithoutDisplayNoticeInfo says it is done
    Scene s;
    s.Phase(2, 0), s.Quiet(2, true);
    KflLive::Reader r;
    KflLive::Missions got;
    assert(r.Read(s.m.Read(), s.modules, got) && got.phase[2] == KflProgress::Successed);
}

void NothingOutsideAStage() {
    Scene s;
    s.m.Put64(s.modules + 0x210, 0); // the town's Modules: no Mission.Manager
    KflLive::Reader r;
    KflLive::Missions got;
    assert(!r.Read(s.m.Read(), s.modules, got));
    assert(!r.Read(s.m.Read(), 0, got));
}

void ToleratesOddLookingData() {
    // device 0.14.2: "Live check: 3" (Modules found, missions not read) in a stage where headless read
    // fine; one odd value no longer throws away the whole read
    {
        Scene s(9); // a longer missions array: the first four are the save's slots
        s.Phase(3, 2);
        KflLive::Missions got;
        assert(KflLive::Reader{}.Read(s.m.Read(), s.modules, got) && got.phase[3] == 2);
    }
    {
        Scene s;
        s.Phase(1, 2), s.Phase(2, 7); // no such phase: that one stays unknown, the others count
        KflLive::Missions got;
        assert(KflLive::Reader{}.Read(s.m.Read(), s.modules, got) && got.phase[1] == 2 && got.phase[2] == 0);
    }
    {
        Scene s;
        s.Phase(0, 2);
        s.m.Put64(s.states[1] + KflLive::RescuedAt, 0x10); // a broken cage array on another mission
        KflLive::Missions got;
        assert(KflLive::Reader{}.Read(s.m.Read(), s.modules, got) && got.phase[0] == 2);
    }
}

void SaysWhereItStopped() {
    Scene s;
    KflLive::Reader r;
    KflLive::Missions got;
    assert(r.Read(s.m.Read(), s.modules, got) && r.Failure() == 0);
    s.m.Put64(s.ctrl + KflLive::MissionsAt, 0); // no missions array
    assert(!r.Read(s.m.Read(), s.modules, got) && r.Failure() == 3);
    s.m.Put64(s.manager + KflLive::CtrlAt, 0); // no mission control
    assert(!r.Read(s.m.Read(), s.modules, got) && r.Failure() == 2);
    s.m.Put64(s.modules + 0x210, 0); // no manager
    assert(!r.Read(s.m.Read(), s.modules, got) && r.Failure() == 1);
}

void FindsTheManagerAgainWhenTheSceneChanges() {
    Scene a;
    KflLive::Reader r;
    KflLive::Missions got;
    assert(r.Read(a.m.Read(), a.modules, got));
    Scene b; // the next stage: the manager sits in another slot
    b.m.Put64(b.modules + 0x200, b.manager);
    b.m.Put64(b.modules + 0x210, 0);
    b.Phase(3, 2);
    assert(r.Read(b.m.Read(), b.modules, got) && got.phase[3] == 2);
}
void TellsWhetherModulesHoldAManager() {
    Scene s;
    assert(KflLive::HasManager(s.m.Read(), s.modules));
    s.m.Put64(s.modules + 0x210, 0);
    assert(!KflLive::HasManager(s.m.Read(), s.modules));
    assert(!KflLive::HasManager(s.m.Read(), 0));
}

u64 FindManager(KflLive::ManagerFinder& f, Scene& s, int samples = 4) {
    u64 at = 0;
    for (int i = 0; i < samples; ++i) // the test heap is both the System and the Data heap
        at = f.Sample(s.m.Read(), Lo, Lo + Size, Lo, Lo + Size);
    return at;
}

void FindsTheManagerWithoutTheSceneControl() {
    // device 0.14.6, "Live check: 1 (1/1)": the only SceneChangeCtrl there had no Mission.Manager;
    // the manager is searched in the heap directly, and read from there
    Scene s;
    s.Phase(1, 2);
    KflLive::ManagerFinder f;
    assert(FindManager(f, s) == s.manager);
    KflLive::Reader r;
    KflLive::Missions got;
    assert(r.ReadManager(s.m.Read(), s.manager, got) && got.phase[1] == 2);
}

void PassesOverAStaleManager() {
    // a freed manager from the stage before: its class word is still there, its control is gone
    Scene s;
    const u64 stale = s.m.Object(s.m.Get64(s.manager - KflLive::ClassAt), 0x20);
    s.m.Put64(stale + KflLive::CtrlAt, 0x7FBFFFFF7FBFFFFF);
    KflLive::ManagerFinder f;
    assert(FindManager(f, s) == s.manager);
    s.m.Put64(s.manager + KflLive::CtrlAt, 0); // and when the good one goes, nothing is found
    assert(FindManager(f, s) == 0 && f.Seen() == 2 && f.Valid() == 0);
}

void FindsTheManagerNextToABadPage() {
    Scene s; // the test heap is one 64 KiB slice
    s.m.bad_pages.push_back(Lo + 0xF000);
    KflLive::ManagerFinder f;
    assert(FindManager(f, s) == s.manager);
}

void ReadsTheMissionsWhenTheClassNamesDoNotRead() {
    // device 0.14.10 in Downtown Grassland: "@210 4095C8BB58 r -", the manager in its slot, unnamed
    for (const bool descriptors : {false, true}) {
        Scene s;
        descriptors ? s.HideDescriptors() : s.HideNames();
        s.Phase(1, 2), s.Cage(2, true);
        KflLive::Reader r;
        KflLive::Missions got;
        assert(r.Read(s.m.Read(), s.modules, got) && got.phase[1] == 2 && got.rescued[2]);
        s.Phase(1, 0); // and again from the slot it remembers
        assert(r.Read(s.m.Read(), s.modules, got) && got.phase[1] == 0);
    }
}

void TakesAnUnnamedObjectOnlyInTheManagersSlot() {
    Scene s;
    s.HideNames();
    s.m.Put64(s.modules + 0x218, s.manager); // another slot: not taken on its shape alone
    s.m.Put64(s.modules + 0x210, 0);
    KflLive::Missions got;
    KflLive::Reader r;
    assert(!r.Read(s.m.Read(), s.modules, got) && r.Failure() == 1);
}

void TakesAnUnnamedManagerOnlyWithMissions() {
    for (const std::uint32_t count : {0u, 65u}) { // no missions, or no array
        Scene s(count);
        s.HideNames();
        KflLive::Reader r;
        KflLive::Missions got;
        assert(!r.Read(s.m.Read(), s.modules, got) && r.Failure() == 1);
    }
    Scene s; // a readable other name in the slot is still not the manager
    s.m.Put64(s.modules + 0x210, s.m.Object(s.m.Class("Scn.Step.GamePause.Manager", 0x70), 0x70));
    KflLive::Reader r;
    KflLive::Missions got;
    assert(!r.Read(s.m.Read(), s.modules, got) && r.Failure() == 1);
}

} // namespace

int main() {
    ReadsTheMissionsWhenTheClassNamesDoNotRead();
    TakesAnUnnamedObjectOnlyInTheManagersSlot();
    TakesAnUnnamedManagerOnlyWithMissions();
    FindsTheManagerNextToABadPage();
    FindsTheManagerWithoutTheSceneControl();
    PassesOverAStaleManager();
    TellsWhetherModulesHoldAManager();
    ReadsPhasesAndCagesInSlotOrder();
    FollowsTheChangesWhilePlaying();
    ReadsHowFarEachMissionIs();
    SeesAHiddenMissionDoneBeforeTheGameShowsIt();
    NothingOutsideAStage();
    ToleratesOddLookingData();
    SaysWhereItStopped();
    FindsTheManagerAgainWhenTheSceneChanges();
    std::puts("kfl_live_test: all passed");
}
