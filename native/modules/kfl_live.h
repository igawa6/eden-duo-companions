// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The missions of the stage being played, live (the save is only written when the stage ends).
//
// Headless (1.1.0, save copy, Downtown Grassland), chain from the scene's Scn.Step.Modules object
// (the first field of Scn.Step.SceneChangeCtrl):
//   Modules: one slot holds Scn.Step.Mission.Manager (found by its class name, then kept)
//   Mission.Manager +0x08 __bf_CustomMissionCtrl (Scn.Step.Mission.CustomMissionCtrl)
//   CustomMissionCtrl +0x08 _missions: Array<CustomMission> (count u32 +0x10, data +0x18)
//   CustomMission +0x08 __bf_CurrentState (Scn.Step.Mission.CustomMissionState)
//   CustomMissionState +0x08 __bf_Phase (Secret 0, Disclosed 1, Successed 2),
//                      +0x10 __bf_IsScceededWithoutDisplayNoticeInfo (bool): done in this run
//                            while __bf_Phase waits for the stage end (hidden missions),
//                      +0x18 __bf_Count (how far: burgers eaten, ...),
//                      +0x20 __bf_IsRescuedArray: Array<bool> (4 bytes per element)
// The missions come in the save's slot order (Downtown: RescueWaddleDee 3, tulips 5, ...).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>

#include "kfl_progress.h"

namespace KflLive {

using u64 = std::uint64_t;
using ReadFn = std::function<bool(u64, void*, std::size_t)>;

inline constexpr char ManagerName[] = "Scn.Step.Mission.Manager";
inline constexpr char CtrlName[] = "Scn.Step.Mission.CustomMissionCtrl";
inline constexpr u64 ClassAt = 0x08, ClassNameAt = 0x08, ClassSizeAt = 0x18;
inline constexpr u64 CtrlAt = 0x08, MissionsAt = 0x08, StateAt = 0x08, PhaseAt = 0x08, QuietDoneAt = 0x10, CountAt = 0x18,
                       RescuedAt = 0x20;
inline constexpr int MaxCount = 9999; ///< a larger __bf_Count is not a count: read as 0
inline constexpr u64 ArrayCount = 0x10, ArrayData = 0x18;
inline constexpr u64 MaxModulesSize = 0x1000;
inline constexpr u64 ManagerSlot = 0x210; ///< where a stage's Modules holds the Mission.Manager (this build)
inline constexpr std::uint32_t MaxElements = 64; ///< a longer "array" is not one

struct Missions {
    std::array<std::uint8_t, KflProgress::MissionSlots> phase{};
    std::array<bool, KflProgress::RescueSlots> rescued{}; // the cages, from the RescueWaddleDee mission
    std::array<int, KflProgress::MissionSlots> count{};   // how far each mission is (0 when unreadable)
    bool operator==(const Missions&) const = default;
};

/// Whether the scene's Modules object holds a Scn.Step.Mission.Manager (a stage's own does).
bool HasManager(const ReadFn& read, u64 modules);

class Reader {
public:
    /// Reads the live missions from the scene's Modules object; false when they are not there
    /// (town, world map, loading) or the chain to them looks wrong. One odd mission value only drops
    /// that value.
    bool Read(const ReadFn& read, u64 modules, Missions& out);
    /// The same from a Mission.Manager found directly (ManagerFinder): failures 2 and 3 as above.
    bool ReadManager(const ReadFn& read, u64 manager, Missions& out);
    /// Where the last failed Read stopped: 1 no Mission.Manager, 2 no CustomMissionCtrl, 3 no
    /// missions array; 0 after a good read. Shown on NOW as "Live check: 3.<n>" for device reports.
    int Failure() const { return failure_; }

private:
    bool Fail(int why) {
        failure_ = why;
        return false;
    }

    u64 slot_{}; ///< the Modules offset that held the Mission.Manager last time (0 = search)
    int failure_{};
};

/// Finds the stage's Scn.Step.Mission.Manager in the scene's Data heap by its class name, without the
/// SceneChangeCtrl (device 0.14.6: the only control there had no manager). A manager counts when its
/// CustomMissionCtrl and missions array read well; a freed one from the stage before does not.
class ManagerFinder {
public:
    /// One sample over Budget bytes of [data_lo, data_hi); descriptors lie in [sys_lo, sys_hi).
    /// Returns the manager, or 0 while none is known.
    u64 Sample(const ReadFn& read, u64 sys_lo, u64 sys_hi, u64 data_lo, u64 data_hi);
    void Rescan() { obj_ = scan_at_ = 0; }
    /// The last whole pass that found none: managers seen, and how many of them read well.
    int Seen() const { return seen_; }
    int Valid() const { return valid_; }
    int BadPages() const { return bad_pages_; } ///< pages the host would not read in that pass

    static constexpr std::size_t Budget = 0x100000;

private:
    bool IsManagerClass(const ReadFn& read, u64 desc);

    u64 obj_{}, desc_{}, scan_at_{}, data_lo_{};
    std::unordered_map<u64, bool> checked_; ///< descriptor -> named Mission.Manager
    int pass_seen_{}, pass_valid_{}, seen_{}, valid_{}, pass_bad_{}, bad_pages_{};
};

} // namespace KflLive
