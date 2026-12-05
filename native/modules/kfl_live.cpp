// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "kfl_live.h"

#include "kfl_scan.h"

#include <cstring>
#include <vector>

namespace KflLive {
namespace {

bool Rd(const ReadFn& read, u64 at, u64& out) {
    return at && read(at, &out, sizeof out);
}

bool Rd32(const ReadFn& read, u64 at, std::uint32_t& out) {
    return at && read(at, &out, sizeof out);
}

/// Whether `obj` (a first field) carries the class named `name`; Unknown when the object reads but
/// its class name does not (device 0.14.10, Peanuts Native: "@210 ... r -").
enum class Named { No, Yes, Unknown };
template <std::size_t N>
Named NameOf(const ReadFn& read, u64 obj, const char (&name)[N]) {
    u64 desc, text, first;
    char got[N];
    if (obj <= ClassAt || !Rd(read, obj - ClassAt, desc) || !Rd(read, obj, first))
        return Named::No;
    if (!Rd(read, desc + ClassNameAt, text) || !read(text, got, N))
        return Named::Unknown;
    return std::memcmp(got, name, N) == 0 ? Named::Yes : Named::No;
}

template <std::size_t N>
bool IsClass(const ReadFn& read, u64 obj, const char (&name)[N]) {
    return NameOf(read, obj, name) == Named::Yes;
}

/// An array's element count and data pointer; false past `max` elements (not an array).
bool Array(const ReadFn& read, u64 arr, std::uint32_t max, std::uint32_t& count, u64& data) {
    return Rd32(read, arr + ArrayCount, count) && count <= max && (count == 0 || Rd(read, arr + ArrayData, data));
}

/// A manager whose control and missions array read well.
bool GoodManager(const ReadFn& read, u64 manager) {
    u64 ctrl, arr, data = 0;
    std::uint32_t count;
    return Rd(read, manager + CtrlAt, ctrl) && IsClass(read, ctrl, CtrlName) && Rd(read, ctrl + MissionsAt, arr) &&
           Array(read, arr, MaxElements, count, data) && count > 0 && count <= KflProgress::MissionSlots;
}

/// An object in the manager's slot whose name does not read, taken by its shape: a control (named
/// so, or unnamed too) with 1..64 missions.
bool UnnamedManager(const ReadFn& read, u64 obj) {
    u64 ctrl, arr, data = 0;
    std::uint32_t count;
    return NameOf(read, obj, ManagerName) == Named::Unknown && Rd(read, obj + CtrlAt, ctrl) &&
           NameOf(read, ctrl, CtrlName) != Named::No && Rd(read, ctrl + MissionsAt, arr) &&
           Array(read, arr, MaxElements, count, data) && count > 0;
}

/// Whether Modules + `at` holds the Mission.Manager; it is put in `manager`.
bool ManagerAt(const ReadFn& read, u64 modules, u64 at, u64& manager) {
    u64 p;
    if (!Rd(read, modules + at, p) || (p & 7) != 0)
        return false;
    if (!IsClass(read, p, ManagerName) && !(at == ManagerSlot && UnnamedManager(read, p)))
        return false;
    manager = p;
    return true;
}

/// The Modules offset holding the Mission.Manager, or 0.
u64 FindManager(const ReadFn& read, u64 modules, u64& manager) {
    u64 desc, size;
    if (!modules || !Rd(read, modules - ClassAt, desc) || !Rd(read, desc + ClassSizeAt, size))
        return 0;
    size = size < MaxModulesSize ? size : MaxModulesSize;
    for (u64 at = 0; at + 8 <= size; at += 8) {
        u64 p;
        if (Rd(read, modules + at, p) && (p & 7) == 0 && IsClass(read, p, ManagerName)) {
            manager = p;
            return at;
        }
    }
    return ManagerSlot + 8 <= size && ManagerAt(read, modules, ManagerSlot, manager) ? ManagerSlot : 0;
}

} // namespace

bool HasManager(const ReadFn& read, u64 modules) {
    u64 manager;
    return FindManager(read, modules, manager) != 0;
}

bool Reader::Read(const ReadFn& read, u64 modules, Missions& out) {
    if (!modules)
        return false;
    u64 manager = 0;
    if (slot_ && !ManagerAt(read, modules, slot_, manager))
        slot_ = 0, manager = 0;
    if (!slot_ && !(slot_ = FindManager(read, modules, manager))) // searched once per scene
        return Fail(1);
    return ReadManager(read, manager, out);
}

bool Reader::ReadManager(const ReadFn& read, u64 manager, Missions& out) {
    u64 ctrl, arr, data = 0;
    std::uint32_t count;
    if (!Rd(read, manager + CtrlAt, ctrl) || NameOf(read, ctrl, CtrlName) == Named::No)
        return Fail(2);
    if (!Rd(read, ctrl + MissionsAt, arr) || !Array(read, arr, MaxElements, count, data))
        return Fail(3);
    // from here on one odd value only drops that value (device 0.14.2 stopped at "Live check: 3")
    Missions m;
    count = count < KflProgress::MissionSlots ? count : KflProgress::MissionSlots;
    for (std::uint32_t i = 0; i < count; ++i) {
        u64 mission, state, phase, cages, cage_data = 0;
        std::uint32_t cage_count;
        if (!Rd(read, data + 8 * i, mission) || !Rd(read, mission + StateAt, state) || !state)
            continue;
        if (Rd(read, state + PhaseAt, phase) && phase <= KflProgress::Successed)
            m.phase[i] = static_cast<std::uint8_t>(phase);
        if (std::uint8_t quiet; read(state + QuietDoneAt, &quiet, 1) && quiet == 1)
            m.phase[i] = KflProgress::Successed; // the game shows it only at the stage's end
        if (std::uint32_t n; Rd32(read, state + CountAt, n) && n <= MaxCount)
            m.count[i] = static_cast<int>(n);
        if (!Rd(read, state + RescuedAt, cages) || !cages ||
            !Array(read, cages, MaxElements, cage_count, cage_data))
            continue; // the RescueWaddleDee mission has the cages
        cage_count = cage_count < KflProgress::RescueSlots ? cage_count : KflProgress::RescueSlots;
        for (std::uint32_t k = 0; k < cage_count; ++k)
            if (std::uint32_t v; Rd32(read, cage_data + 4 * k, v))
                m.rescued[k] = m.rescued[k] || v != 0;
    }
    failure_ = 0;
    out = m;
    return true;
}

bool ManagerFinder::IsManagerClass(const ReadFn& read, u64 desc) {
    if (const auto it = checked_.find(desc); it != checked_.end())
        return it->second;
    u64 text;
    char got[sizeof ManagerName];
    const bool yes = Rd(read, desc + ClassNameAt, text) && read(text, got, sizeof got) &&
                     std::memcmp(got, ManagerName, sizeof got) == 0;
    if (checked_.size() > 4096)
        checked_.clear();
    checked_[desc] = yes;
    return yes;
}

u64 ManagerFinder::Sample(const ReadFn& read, u64 sys_lo, u64 sys_hi, u64 data_lo, u64 data_hi) {
    if (!sys_lo || sys_hi <= sys_lo || !data_lo || data_hi <= data_lo) {
        obj_ = scan_at_ = data_lo_ = 0;
        return 0;
    }
    if (data_lo != data_lo_) {
        data_lo_ = data_lo, obj_ = scan_at_ = 0;
        checked_.clear();
    }
    u64 w;
    if (obj_ && Rd(read, obj_ - ClassAt, w) && w == desc_ && GoodManager(read, obj_))
        return obj_;
    obj_ = 0;
    if (scan_at_ < data_lo || scan_at_ >= data_hi) {
        scan_at_ = (data_lo + 7) & ~u64{7};
        pass_seen_ = pass_valid_ = pass_bad_ = 0;
    }
    const u64 end = data_hi - scan_at_ < Budget ? data_hi : scan_at_ + Budget;
    std::vector<unsigned char> buf(KflScan::Chunk);
    bool stopped;
    pass_bad_ += KflScan::Sweep(read, scan_at_, end, buf, [&](u64 at, u64 v) {
        if (v < sys_lo || v >= sys_hi || (v & 7) != 0 || !IsManagerClass(read, v))
            return false;
        const u64 obj = at + ClassAt;
        ++pass_seen_;
        if (!GoodManager(read, obj))
            return false;
        ++pass_valid_;
        obj_ = obj, desc_ = v;
        return true;
    }, stopped);
    if (!obj_ && end >= data_hi)
        seen_ = pass_seen_, valid_ = pass_valid_, bad_pages_ = pass_bad_;
    scan_at_ = obj_ || end >= data_hi ? 0 : end;
    return obj_;
}

} // namespace KflLive
