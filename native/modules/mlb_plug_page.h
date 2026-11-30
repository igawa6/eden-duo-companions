// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The field page's Battle Plugs section: the plug box with the owned plugs as cells (a copy each: its charges, the game's
// set mark, greyed while it recharges) and the slider, and the Snoutlet's strip upright beside it with as many outlets as
// the game has opened, the plugs set in them. A picked plug goes into an outlet by a tap on it or by dragging it there, as
// the game's own menu sets it: it comes in from the right, plugs in with the game's burst and is no longer picked. A set
// plug tapped turns red, a second tap takes it out to the right, a tap anywhere else lets it be. A plug already set, or
// recharging, is refused with the game's words.
#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_assets.h"
#include "mlb_game.h"

namespace MlbPlugPage {

// the manifest's cell slots (tools/gen_manifest.py PLUG_SLOTS)
constexpr int Slots = 80;

class Page {
public:
    Page() { std::fill_n(pushed, Slots, ~0ull); }
    // the Battle Plugs tab tapped: nothing picked or armed, the list at its top
    void Open();
    // touches: a cell (its plug picked, or let go when tapped again); an outlet (the picked plug set in it, else its plug
    // armed for removal, taken out when armed already); a cell dropped on an outlet; a finger on the slider (dx << 32 |
    // dy); a tap on empty space (the pick and an armed outlet let go). False when refused.
    bool Cell(int cell);
    bool Outlet(int outlet);
    bool Drop(int outlet, int cell);
    bool Pan(std::int64_t moved);
    bool Cancel();
    void Sample(const EdenDsmodHostApi& host, const MlbGame::Items& items, const MlbGame::Plugs& plugs, bool on, const std::string& lang,
                MlbAssets::Store& store);
    // the plug set or taken out since the last call, and the sounds due (refusals, a plug landing or going out)
    std::optional<MlbGame::PlugOrder> TakeOrder();
    std::vector<std::string> TakeSounds();

private:
    using Clock = std::chrono::steady_clock;
    // a copy of an owned plug as a cell shows it: its row, which copy, the outlet it is set in (-1: none), its charges left
    // and recharge turns, whether it recharges
    struct Shown {
        const MlbTables::PlugRow* row{};
        int copy{}, outlet{-1};
        std::int32_t remain{}, turns{};
        bool recharging{};
    };
    // the picked or dropped plug for an outlet, or a refusal's word and sound
    bool SetIn(int outlet, std::size_t at);
    void Toast(const std::string& kind);
    void Disarm();
    int Picked() const;
    std::mutex mutex;
    // the picked cell's plug and copy ("": none)
    std::string picked;
    int picked_copy{};
    float offset{}, max_offset{}, slide{};
    std::vector<Shown> shown;
    MlbGame::Plugs plugs;
    std::shared_ptr<const std::vector<MlbTables::PlugRow>> table;
    // an outlet armed for removal (-1: none)
    int armed{-1};
    // a word over the box: its picture's kind, since when (the removal's stays while armed)
    std::string toast;
    Clock::time_point toast_since;
    // the order asked for, the one sent and the game's counts when it was sent
    std::optional<MlbGame::PlugOrder> order, sent;
    std::uint32_t sent_taken{}, sent_refused{};
    Clock::time_point sent_at;
    // a plug coming in (from in_since, after the one it replaces went out) and one going out, at their outlets
    int in_outlet{-1}, out_outlet{-1};
    std::string in_label, out_label;
    Clock::time_point in_since, out_since;
    bool landed{true};
    std::vector<std::string> sounds;
    std::uint64_t tick{};
    std::uint64_t pushed[Slots];
};

} // namespace MlbPlugPage
