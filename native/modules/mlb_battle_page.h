// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The battle page: at the top the bar with the buttons that work now, each the game's button
// pressing itself gently, and their words (empty while the enemies act); the brothers' logbooks with their stats, a sticky
// note over a stat a battle change has moved and the ailment each carries with its chance to end; under them, once the
// brothers' command rings have it, the Battle Plugs button, which picks the plug command block for the brother whose
// choice it is, grey whenever it would do nothing.
#pragma once

#include <cstdint>
#include <mutex>
#include <string>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_assets.h"
#include "mlb_game.h"

namespace MlbBattlePage {

class Page {
public:
    // a tap on the Battle Plugs button (any thread): taken while the button is live
    bool TapPlugs();
    // `luigi_b`: Luigi uses B (B confirms and ZL goes back on his choices)
    void Sample(const EdenDsmodHostApi& host, MlbAssets::Store& store, const MlbGame::State& state, bool luigi_b, const std::string& lang);
    // the Battle Plugs block asked for since the last call
    bool TakePlugOrder();
    // the page is wanted (a battle with its brothers known); read on the sampling thread
    bool On() const { return on; }

private:
    bool on{};
    std::mutex mutex;
    bool live{}, order{};
    std::uint64_t tick{}, pushed{~0ull};
};

} // namespace MlbBattlePage
