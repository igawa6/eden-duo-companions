// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The title / loading page: the seas and the island in motion, the logo, the title menu's buttons, whose taps move
// the game's own cursor and press A, and the autosave notice's OK.
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_game.h"

namespace MlbTitle {

class Page {
public:
    // `language`: the title logo suffix to draw with ("" = not known yet)
    void Sample(const EdenDsmodHostApi& host, const MlbGame::State& game, const std::string& language);
    // a touch of button 0 (Continue), 1 (New Game) or 2 (the notice's OK)
    void Tap(int button);
    // the pad button the runtime presses this tick: "up", "down", "a" or ""
    std::string_view Press() const { return press; }
    // the page is wanted (the title, a field loading screen or a movie)
    bool On() const { return on; }

private:
    bool on{};
    std::uint64_t tick{};
    std::uint64_t pushed[3]{~0ull, ~0ull, ~0ull};
    std::atomic<int> tapped{-1};
    int goal{-1}, wait{}, steps{};
    bool boost{};
    // the page has been asked for: until then it is up as the runtime's first page, with the game still booting
    bool asked{};
    // the page's backdrop: black from the boot's loading screen until a title menu shows
    bool dark{true};
    std::string press;
};

} // namespace MlbTitle
