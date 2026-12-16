// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The map's pins: 100 per save file, shared by every island. A pin is dragged out of the bar's pin button onto the map
// and planted where its "+" is; a first tap picks a pin, a second takes it back to the button. The pins live in the
// runtime's persisted flags (a module cannot write files): two to a flag, 50 flags per save file, written and read back
// through the manifest's actions.
#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_game.h"

namespace MlbMapPins {

constexpr int Capacity = 100, Slots = 6, Words = Capacity / 2;

class Pins {
public:
    // the manifest's pin actions (any thread). Its actions carry only constants, so values come a bit at a time:
    // pin_at <bit> for a dropped pin's "+" (page x * 2048 + y) until pin_drop, pin_rd <bit> for the flag asked for
    // through pin.s and pin.k, ended by pin_rd 64, and pin_nz (slot * Words + k) for each flag holding pins, listed
    // between pin_dir 0 and 1; pin_tap for a tap on the map (its place: @map_tap_x/y)
    bool Action(std::string_view action, std::int64_t argument);
    // the pins of the save being played on map `map` (MlbAssets::Store::MapNumber, 0: none), the pin button, a pin
    // flying back to it, and the flags to save or read
    void Sample(const EdenDsmodHostApi& host, const MlbGame::State& game, int map, bool on);
    // flags are being written or read: the manifest's enforce gate must open
    bool Busy() const { return busy; }

private:
    struct Pin {
        int map{}; // MapNumber, 0: an empty place
        float u{}, v{};
    };
    static std::uint64_t Encode(const Pin& p);
    static Pin Decode(std::uint64_t bits);
    void Plant(const EdenDsmodHostApi& host, int map, std::int64_t at);
    void Tap(const EdenDsmodHostApi& host, int map);
    // the page px of map point (u, v) as the map was last drawn (false while it was not)
    bool ToPage(const EdenDsmodHostApi& host, float u, float v, float& x, float& y) const;
    int Left() const;
    // the first of the save's flags from k on that holds pins (-1: none)
    int Next(int k) const;

    std::mutex queue_mutex;
    std::vector<std::pair<std::string, std::int64_t>> queue;

    std::array<Pin, Capacity> pins{};
    // the save slot shown (-1: none yet), its flags' words as saved, the words read back (the others hold no pins), where
    // the reading has got to and the flag asked for (-1: none)
    int slot{-1};
    bool loaded{}, load_seen{}, title_seen{};
    std::array<std::uint64_t, Words> saved{}, read{};
    int read_k{}, asked{-1};
    // the flags holding pins as the manifest last listed them (a bit per flag, per save), the one being listed, and
    // whether a list came; the autosave slot's flags when known
    std::array<std::uint64_t, Slots> listed{}, listing{};
    bool list_seen{}, auto_known{};
    std::array<std::uint64_t, Words> auto_words{};
    // the title's last choice (its menu item), whether the last sample was in the title's level, and the slot a new
    // game still reports (ignored until it changes)
    int title_pick{-1}, ignore_slot{-1};
    bool in_title{};
    // the autosave icon as last seen, and a copy into the autosave slot waiting for the pins to be read
    bool autosave_seen{}, copy_pending{};
    // writing: samples left and the slots written (bits); whether one of the pins' switches was on in the last sample
    // (one more opens the gate to turn them off); a drop being handed over
    int save_left{};
    unsigned save_to{};
    bool switched{}, clearing{};
    int picked{-1};
    std::uint64_t tick{};
    bool busy{};
    // a pin taken back: its flight from the map to the button (page px)
    int fly_tick{-1};
    float fly_from[2]{};
};

} // namespace MlbMapPins
