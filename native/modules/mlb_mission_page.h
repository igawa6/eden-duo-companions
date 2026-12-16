// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The field page's Missions section: the game's side quest list (its frame with the All / Started / Cleared tabs) in two
// columns of rows, in the game's groups and order (not started, started, cleared, expired), each row with its cloud by
// state (red while expiring), the clear stamp once cleared and the "new" mark; a slider; the picked quest's info on the
// lower bar. A tap picks a row (a new one is marked as seen in the game, as its own list does when its cursor lands on
// it); a tab shows its group.
#pragma once

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_assets.h"
#include "mlb_game.h"

namespace MlbMissionPage {

// the manifest's row slots (tools/gen_manifest.py MISSION_SLOTS)
constexpr int Slots = 80;

class Page {
public:
    Page() { std::fill_n(pushed, Slots, ~0ull); }
    // the Missions tab tapped: All, its first quest picked, the list at its top
    void Open();
    // touches: a tab (0 all, 1 started, 2 cleared); a row; a finger on the slider (dx << 32 | dy). False when refused.
    bool Tab(int tab);
    bool Row(int row);
    bool Pan(std::int64_t moved);
    void Sample(const EdenDsmodHostApi& host, const MlbGame::Missions& state, bool on, const std::string& lang, MlbAssets::Store& store);
    // a new quest picked since the last call: the game marks it as seen
    std::optional<std::string> TakeSeen();

private:
    // a quest as its row shows it: its quest and step, the game's status icon (0: cleared, the stamp), new, and what the
    // info shows (cleared, rewards known, expiring, expired)
    struct Shown {
        std::string category, step;
        int icon{};
        bool fresh{}, cleared{}, known{}, expiring{}, expired{};
    };
    std::mutex mutex;
    int tab{}, shown_tab{-1};
    std::string picked;
    float offset{}, max_offset{}, slide{};
    std::vector<Shown> shown;
    // the quests marked as seen from here, before the game's own data says so
    std::unordered_set<std::string> seen_here;
    std::optional<std::string> seen_order;
    std::uint64_t tick{};
    std::uint64_t pushed[Slots];
};

} // namespace MlbMissionPage
