// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The field page's Items section: the brothers' panels with their live stats, the game's item box with its four
// category tabs, the owned items of the picked tab as cells (a tap picks one and its effect shows on the bar), the
// slider, and the picked item used on a brother by a tap on him or by dragging it onto him. With an item picked the
// brothers who can take it are lit and the others shaded; items no brother can take are greyed, as the game greys them.
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_assets.h"
#include "mlb_game.h"
#include "mlb_item_art.h"

namespace MlbItemPage {

// the manifest's cell slots (tools/gen_manifest.py ITEM_SLOTS)
constexpr int Slots = 80;

// an item to use: its row label, the brother (0 Mario, 1 Luigi), its sound
struct Use {
    std::string label, sound;
    int brother{};
};

class Page {
public:
    Page() { std::fill_n(pushed, Slots, ~0ull); }
    // the Items tab tapped: its first category, nothing picked, the list at its top
    void Open();
    // touches: a category tab; a cell (its item picked); a brother (the picked item used on him); a cell's item dragged onto
    // a brother; a finger moving on the slider (dx << 32 | dy, 32 bits each). False when refused.
    bool Tab(int tab);
    bool Cell(int cell);
    bool Brother(int brother);
    bool Drop(int brother, int cell);
    bool Pan(std::int64_t moved);
    // a tap on empty space: the picked item is let go
    bool Cancel();
    void Sample(const EdenDsmodHostApi& host, const MlbGame::Items& state, bool on, const std::string& lang, MlbAssets::Store& store);
    // the use asked for since the last call
    std::optional<Use> TakeUse();

private:
    struct Shown {
        const MlbAssets::Store::ItemEntry* item{};
        std::int32_t count{};
        bool takes[2]{}; // a brother can take it now
    };
    bool UseOn(int brother, std::size_t at);
    // the light a use set off on a brother (from the stats the game reported after it): since when, the photo's colour,
    // the HP and BP gauges lit, the stat row a bean raised (-1: none)
    struct Effect {
        bool on{};
        std::chrono::steady_clock::time_point start;
        MlbItemArt::Fx photo{};
        bool hp{}, bp{};
        int up_row{-1};
    };
    void Light(const EdenDsmodHostApi& host, int brother);
    Effect effects[2];
    std::array<std::array<std::int32_t, 8>, 2> last_stats{};
    bool stats_known{};
    std::uint32_t last_used{};
    std::mutex mutex;
    int tab{};
    std::string picked;
    float offset{}, max_offset{}, slide{};
    std::vector<Shown> shown;
    std::optional<Use> use;
    std::uint64_t tick{};
    std::uint64_t pushed[Slots];
};

} // namespace MlbItemPage
