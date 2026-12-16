// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The settings each save file keeps: Luigi uses B and Hard Mode. The runtime's persisted flags hold them, eleven bit flags
// a save (whether it has its own, Luigi uses B, Hard Mode's nine bits), all read at start, a save's written when its
// settings change. They follow the save being played as the map's pins do: a save loaded brings its own (the earlier global
// settings for a save that has none yet), a new game starts from the defaults, a save into another file and the game's
// autosave take them along.
#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string_view>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_game.h"

namespace MlbSaveSettings {

constexpr int Slots = 6;
// a save's flags: whether it has its own settings, Luigi uses B, Hard Mode's values (MlbSettingsPage's packing)
constexpr int OwnBit = 0, LuigiBit = 1, HardShift = 2, HardBits = 9, Bits = HardShift + HardBits;

struct Values {
    bool luigi_b{};
    int hard{};
    bool operator==(const Values&) const = default;
};

class Settings {
public:
    // the manifest's hand-over on every open tick (any thread): cfg 0, cfg_bit (save * 16 + bit) for each flag set, cfg 1
    bool Action(std::string_view action, std::int64_t argument);
    // the save being played and its settings; a save's flags written when they change. `global`: the earlier global settings once read
    void Sample(const EdenDsmodHostApi& host, const MlbGame::State& game, std::optional<Values> global);
    // the settings in force (none until a save is played), and a change from the Settings section for the save being played
    std::optional<Values> Current() const { return current; }
    int Slot() const { return slot; }
    void Change(Values v);
    // the flags not read yet (the manifest's gate must open), a save being written (its save switch must be on)
    bool Reading() const { return !known; }
    bool Writing() const { return write_left > 0 || to_write; }

private:
    std::optional<Values> Of(int slot, std::optional<Values> global) const;
    void Write(int slot, Values v);

    std::mutex mutex;
    std::array<int, Slots> incoming{};
    bool receiving{}, received{};

    // each save's flags as known (from the hand-over, then as written), whether they are
    std::array<int, Slots> records{};
    bool known{};
    std::optional<Values> current;
    // the save shown (-1: none yet), one loaded whose settings wait for the flags, the slot a new game still reports
    // (ignored until it changes), the title's last choice, and what was seen of the title, a load and the autosave icon
    int slot{-1}, pending{-1}, ignore_slot{-1}, title_pick{-1};
    bool in_title{}, load_seen{}, autosave_seen{};
    // writing: the saves still to write (bits), the one on its way and the samples left (its flags, then its switch off)
    unsigned to_write{};
    int writing{-1}, write_left{};
};

} // namespace MlbSaveSettings
