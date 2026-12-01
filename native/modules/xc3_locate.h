// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Finds the player's movement component, the quest points, the current region's navmesh, the
// party, the quest menu state and the autosave manager (xc3_layout.h) by scanning mapped guest
// memory a slice per tick, so a scan never stalls a frame. Found objects are re-validated every
// tick. A lost player is looked for first in the memory around where it was (a fraction of a
// second); a full scan (a few seconds) runs when that misses, when the navmesh goes away and once
// a minute; in between, quick scans of the memory around the last objective pick up a newly
// tracked one within a few seconds.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/mods/dsmod_module_abi.h"

namespace xc3 {

class Locator {
public:
    void Tick(const EdenDsmodHostApi& host);
    /// Looks for the quest points again on the next idle tick (the tracked quest changed).
    void Refresh() { next_scan_ = 0; }
    /// Addresses of the player's movement component, the main story's objective point and the
    /// tracked side quest's point (0 = not found).
    std::uint64_t player() const { return player_; }
    std::uint64_t objective() const { return objective_; }
    std::uint64_t tracked() const { return tracked_; }
    /// The current region ("ma01a"), "" until found; the last one found while its navmesh is
    /// looked for again.
    const std::string& region() const { return region_; }
    /// The party object (0 = not found).
    std::uint64_t party() const { return party_; }
    /// The quest menu state object (0 = not found).
    std::uint64_t quest_state() const { return quest_state_; }
    /// The field's autosave manager (0 = not found).
    std::uint64_t autosave() const { return autosave_; }

    static bool IsPlayer(const EdenDsmodHostApi& host, std::uint64_t component);
    static bool IsQuestPoint(const EdenDsmodHostApi& host, std::uint64_t point, std::uint16_t kind);
    /// The region named by a navmesh object's path, "" when `navmesh` is not one.
    static std::string NavmeshRegion(const EdenDsmodHostApi& host, std::uint64_t navmesh);

private:
    struct Range {
        std::uint64_t begin, end;
    };
    enum class Phase { Idle, Map, Scan };

    void Start(const EdenDsmodHostApi& host, std::uint64_t now);
    void MapStep(const EdenDsmodHostApi& host);
    void ScanStep(const EdenDsmodHostApi& host);
    void Finish(const EdenDsmodHostApi& host, std::uint64_t now);

    Phase phase_ = Phase::Idle;
    bool quick_ = false;
    bool near_ = false; ///< the scan under way looks for a lost player where it was
    /// Where the player was before it went away; 0 once looked for there.
    std::uint64_t lost_player_ = 0;
    std::vector<Range> ranges_;
    std::uint64_t map_cursor_ = 0, scan_cursor_ = 0;
    std::size_t range_index_ = 0;
    std::uint64_t found_player_ = 0, found_objective_ = 0, found_tracked_ = 0, found_navmesh_ = 0,
                  found_party_ = 0, found_quest_state_ = 0, found_autosave_ = 0;
    std::uint64_t player_ = 0, objective_ = 0, tracked_ = 0, navmesh_ = 0, party_ = 0,
                  quest_state_ = 0, autosave_ = 0;
    /// The 2 MiB block of the last quest point found (0 = none yet).
    std::uint64_t objective_area_ = 0;
    std::uint64_t next_scan_ = 0, next_full_scan_ = 0;
    std::string region_;
};

} // namespace xc3
