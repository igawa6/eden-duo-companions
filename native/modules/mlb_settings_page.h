// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The field page's Settings section, over the bar raised to the top of the page: the game's own Rumble and the Luigi uses B
// switch side by side, each its name and OFF / ON in the bar's style (the value in force raised). A tap on the other value
// has it set: the rumble by the game as its own Settings row does, Luigi's battle button by the module (and remembered);
// the page shows it at once and keeps it while the game takes it. Under them, Hard Mode's panel: three columns (the
// damage the brothers take, the enemies' defence, extra BP for each Bros Attack) of six values in red, the one in force
// raised; a tap picks one (the module applies and remembers it).
#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_game.h"

namespace MlbSettingsPage {

// the switches, left to right
enum Switch { Rumble = 0, LuigiB = 1, Switches = 2 };
// Hard Mode's columns, left to right, of six values each: the first two pick a factor, the third the extra BP (its index);
// the three are kept packed, 3 bits each (damage | defence << 3 | BP << 6)
enum HardColumn { HardDamage = 0, HardDefense = 1, HardBp = 2, HardColumns = 3 };
constexpr int HardValues = 6;
constexpr float HardFactors[HardValues]{1.0f, 1.2f, 1.5f, 2.0f, 2.5f, 3.0f};
constexpr int HardValue(int packed, int column) { return packed >> (3 * column) & 7; }
// a packed value read from the flags, each column kept to its six values
constexpr int HardClamp(int packed) {
    int out = 0;
    for (int c = 0; c < HardColumns; ++c)
        out |= (HardValue(packed, c) < HardValues ? HardValue(packed, c) : 0) << (3 * c);
    return out;
}

class Page {
public:
    // a tap on a switch's OFF (0) or ON (1)
    bool Tap(Switch which, int value);
    void Sample(const EdenDsmodHostApi& host, const MlbGame::Settings& state, bool on, const std::string& lang);
    // a switch's value asked for since the last call
    std::optional<bool> TakeOrder(Switch which);
    // Hard Mode: a tap on a column's value; the values saved (packed); the values asked for since the last call (packed)
    bool TapHard(int column, int value);
    void SetHard(int packed);
    std::optional<int> TakeHardOrder();

private:
    using Clock = std::chrono::steady_clock;
    std::mutex mutex;
    struct State {
        std::optional<bool> order;
        // the value tapped, shown until the game has it (or gave up) since `asked_at`
        std::optional<bool> asked;
        Clock::time_point asked_at;
        bool value{};
        std::uint64_t pushed[2]{~0ull, ~0ull};
    };
    std::array<State, Switches> states;
    // Hard Mode's values in force (packed, -1 until the saved ones are known), the change waiting, each value's last tap
    int hard{-1};
    std::optional<int> hard_order;
    std::uint64_t hard_pushed[HardColumns][HardValues]{};
    std::uint64_t tick{};
};

} // namespace MlbSettingsPage
