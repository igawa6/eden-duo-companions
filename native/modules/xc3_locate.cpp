// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "xc3_locate.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string_view>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "xc3_layout.h"

namespace xc3 {
namespace {
using namespace dsmod_sdk::int_types;

constexpr u64 Page = 0x1000;
constexpr u64 Block = 0x200000;
constexpr u64 SpaceEnd = u64(1) << 39;
constexpr u64 MapBlocksPerTick = 16384;
constexpr u64 ScanPagesPerTick = 2048;
/// While the player is missing the map stands still, so a scan for it goes faster.
constexpr u64 HuntPagesPerTick = 6144;
constexpr u64 FullScanTicks = 3600;
constexpr u64 QuickScanTicks = 300;
constexpr u64 RetryTicks = 120;
/// A quick scan covers this much memory on each side of the last objective (the game keeps its
/// map points together).
constexpr u64 QuickWindow = 16 * Block;
/// A lost player is looked for first this far on each side of where it was: the game makes the
/// new movement component (after a menu, a warp, a change of leader) in the same heap.
constexpr u64 NearWindow = 64 * Block;

u64 Read64(const EdenDsmodHostApi& host, u64 a) {
    u64 v = 0;
    return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, a, &v, 8) ? v : 0;
}

void Log(const EdenDsmodHostApi& host, const char* message) {
    if (host.log)
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, message);
}
} // namespace

bool Locator::IsPlayer(const EdenDsmodHostApi& host, u64 c) {
    if (!c || Read64(host, c) != host.main_base + layout::MoverVtable)
        return false;
    const u64 owner = Read64(host, c + layout::MoverOwner);
    const u64 owner2 = owner ? Read64(host, owner + 0x10) : 0;
    return owner2 && Read64(host, owner2) == host.main_base + layout::PlayerOwnerVtable;
}

bool Locator::IsQuestPoint(const EdenDsmodHostApi& host, u64 p, u16 kind) {
    if (!p || Read64(host, p) != host.main_base + layout::PointVtable)
        return false;
    struct {
        float pos[4];
        u16 kind;
    } v{};
    if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, p + layout::PointPosition,
                                                                  &v, sizeof v))
        return false;
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(v.pos[i]) || std::fabs(v.pos[i]) > 20000.0f)
            return false;
    return v.pos[3] == 0.0f && v.kind == kind;
}

std::string Locator::NavmeshRegion(const EdenDsmodHostApi& host, u64 n) {
    if (!n || Read64(host, n) != host.main_base + layout::NavmeshVtable)
        return {};
    char path[32]{};
    if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, n + layout::NavmeshPath,
                                                                  path, sizeof path - 1))
        return {};
    // "map/ma01a.nvda"
    const std::string_view s(path);
    const size_t dot = s.find(".nvda");
    if (!s.starts_with("map/") || dot == std::string_view::npos || dot <= 4 || dot - 4 > 8)
        return {};
    return std::string(s.substr(4, dot - 4));
}

void Locator::Start(const EdenDsmodHostApi& host, u64 now) {
    found_player_ = found_objective_ = found_tracked_ = found_navmesh_ = found_party_ =
        found_quest_state_ = found_autosave_ = 0;
    ranges_.clear();
    near_ = !player_ && lost_player_;
    quick_ = near_ || (player_ && navmesh_ && party_ && quest_state_ && objective_area_ &&
                       now < next_full_scan_);
    if (!quick_) {
        phase_ = Phase::Map;
        map_cursor_ = Block;
        return;
    }
    const u64 centre = near_ ? lost_player_ & ~(Block - 1) : objective_area_;
    const u64 window = near_ ? NearWindow : QuickWindow;
    const u64 begin = centre > window ? centre - window : Block;
    for (u64 a = begin; a < centre + window; a += Block)
        if (!dsmod_sdk::InMain(host.main_base, host.main_size, a, 1) &&
            host.is_mapped(host.userdata, a, Page)) {
            if (!ranges_.empty() && ranges_.back().end == a)
                ranges_.back().end = a + Block;
            else
                ranges_.push_back({a, a + Block});
        }
    phase_ = Phase::Scan;
    range_index_ = 0;
    scan_cursor_ = ranges_.empty() ? 0 : ranges_[0].begin;
}

void Locator::MapStep(const EdenDsmodHostApi& host) {
    for (u64 n = 0; n < MapBlocksPerTick && map_cursor_ < SpaceEnd; ++n, map_cursor_ += Block) {
        const u64 a = map_cursor_;
        if (dsmod_sdk::InMain(host.main_base, host.main_size, a, 1) ||
            !host.is_mapped(host.userdata, a, Page))
            continue;
        if (!ranges_.empty() && ranges_.back().end == a)
            ranges_.back().end = a + Block;
        else
            ranges_.push_back({a, a + Block});
    }
    if (map_cursor_ >= SpaceEnd) {
        phase_ = Phase::Scan;
        range_index_ = 0;
        scan_cursor_ = ranges_.empty() ? 0 : ranges_[0].begin;
    }
}

void Locator::ScanStep(const EdenDsmodHostApi& host) {
    const u64 mover_vt = host.main_base + layout::MoverVtable;
    const u64 point_vt = host.main_base + layout::PointVtable;
    const u64 navmesh_vt = host.main_base + layout::NavmeshVtable;
    const u64 party_vt = host.main_base + layout::PartyVtable;
    const u64 quest_state_vt = host.main_base + layout::QuestStateVtable;
    const u64 autosave_vt = host.main_base + layout::AutosaveVtable;
    const u64 pages = player_ ? ScanPagesPerTick : HuntPagesPerTick;
    for (u64 n = 0; n < pages && range_index_ < ranges_.size(); ++n) {
        const u64 a = scan_cursor_;
        if (const u8* p = host.get_read_pointer(host.userdata, a, Page)) {
            for (u64 o = 0; o < Page; o += 8) {
                u64 v;
                std::memcpy(&v, p + o, 8);
                if (v == mover_vt && !found_player_ && IsPlayer(host, a + o))
                    found_player_ = a + o;
                else if (v == point_vt && !found_objective_ &&
                         IsQuestPoint(host, a + o, layout::ObjectiveKind))
                    found_objective_ = a + o;
                else if (v == point_vt && !found_tracked_ &&
                         IsQuestPoint(host, a + o, layout::TrackedKind))
                    found_tracked_ = a + o;
                else if (v == navmesh_vt && !found_navmesh_ && !NavmeshRegion(host, a + o).empty())
                    found_navmesh_ = a + o;
                else if (v == party_vt && !found_party_)
                    found_party_ = a + o;
                else if (v == quest_state_vt && !found_quest_state_)
                    found_quest_state_ = a + o;
                else if (v == autosave_vt && !found_autosave_)
                    found_autosave_ = a + o;
            }
        }
        scan_cursor_ += Page;
        if (scan_cursor_ >= ranges_[range_index_].end && ++range_index_ < ranges_.size())
            scan_cursor_ = ranges_[range_index_].begin;
    }
    if (range_index_ >= ranges_.size())
        phase_ = Phase::Idle;
}

void Locator::Finish(const EdenDsmodHostApi& host, u64 now) {
    if (!player_ && found_player_) {
        player_ = found_player_;
        Log(host, near_ ? "XC3 map: player found near its last place"
                        : "XC3 map: player found by a full scan");
    }
    // Only one look nearby: a miss goes straight on to a full scan.
    const bool missed = near_ && !player_;
    if (near_)
        lost_player_ = 0;
    if (!navmesh_ && found_navmesh_) {
        navmesh_ = found_navmesh_;
        region_ = NavmeshRegion(host, navmesh_);
    }
    if (!party_)
        party_ = found_party_;
    if (!quest_state_)
        quest_state_ = found_quest_state_;
    if (!autosave_)
        autosave_ = found_autosave_;
    // A look for the player alone keeps the quest points it did not reach.
    if (!near_ || found_objective_)
        objective_ = found_objective_;
    if (!near_ || found_tracked_)
        tracked_ = found_tracked_;
    if (objective_ || tracked_)
        objective_area_ = (objective_ ? objective_ : tracked_) & ~(Block - 1);
    if (!quick_)
        next_full_scan_ = now + FullScanTicks;
    next_scan_ = missed ? now
                        : now + (player_ && navmesh_ && party_ && quest_state_ ? QuickScanTicks
                                                                                : RetryTicks);
}

void Locator::Tick(const EdenDsmodHostApi& host) {
    const u64 now = host.get_tick(host.userdata);
    if (player_ && !IsPlayer(host, player_)) {
        // Drop the scan under way (a quick one would not look for the player) and start over,
        // nearby first.
        lost_player_ = player_;
        player_ = 0;
        phase_ = Phase::Idle;
        next_scan_ = next_full_scan_ = now;
        Log(host, "XC3 map: player lost");
    }
    // The region stays the last one found while the navmesh is looked for again.
    if (navmesh_) {
        if (std::string r = NavmeshRegion(host, navmesh_); !r.empty()) {
            region_ = std::move(r);
        } else {
            navmesh_ = 0;
            next_scan_ = next_full_scan_ = now;
        }
    }
    if (party_ && Read64(host, party_) != host.main_base + layout::PartyVtable) {
        party_ = 0;
        next_scan_ = next_full_scan_ = now;
    }
    if (quest_state_ && Read64(host, quest_state_) != host.main_base + layout::QuestStateVtable) {
        quest_state_ = 0;
        next_scan_ = next_full_scan_ = now;
    }
    if (autosave_ && Read64(host, autosave_) != host.main_base + layout::AutosaveVtable) {
        autosave_ = 0;
        next_scan_ = next_full_scan_ = now;
    }
    if (objective_ && !IsQuestPoint(host, objective_, layout::ObjectiveKind)) {
        objective_ = 0;
        next_scan_ = std::min(next_scan_, now + RetryTicks);
    }
    if (tracked_ && !IsQuestPoint(host, tracked_, layout::TrackedKind)) {
        tracked_ = 0;
        next_scan_ = std::min(next_scan_, now + RetryTicks);
    }
    switch (phase_) {
    case Phase::Idle:
        if (now >= next_scan_)
            Start(host, now);
        break;
    case Phase::Map:
        MapStep(host);
        break;
    case Phase::Scan:
        ScanStep(host);
        if (phase_ == Phase::Idle)
            Finish(host, now);
        break;
    }
}

} // namespace xc3
