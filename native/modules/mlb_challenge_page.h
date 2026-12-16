// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The field page's Challenges section: every battle challenge on the game's red board (its medal once cleared, the
// medal's recess while open, a padlock while locked), the selected one's info on the taller bar. A tap selects a
// challenge and presses its cell in; the section opens on the first challenge.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <string>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_game.h"

namespace MlbChallengePage {

// the manifest's cells, 8 to a row (tools/gen_manifest.py CHAL_SLOTS)
constexpr int Slots = 32;

class Page {
public:
    Page() { std::fill_n(pushed, Slots, ~0ull); }
    // the section opens, or its tab is tapped again: the first challenge selected
    void Open() { selected = 0; }
    // a cell tapped (any thread): its challenge selected, the cell pressed in; false for an empty cell
    bool Tap(int cell);
    // `on`: the board and its cells show; `info`: the bar has grown, the selected challenge's info shows on it
    void Sample(const EdenDsmodHostApi& host, const MlbGame::Challenges& state, bool on, bool info, const std::string& lang);

private:
    std::atomic<int> selected{}, cells{};
    std::atomic<unsigned> tapped{};
    std::uint64_t tick{};
    std::uint64_t pushed[Slots];
};

} // namespace MlbChallengePage
