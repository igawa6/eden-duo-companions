// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_save_settings.h"

#include <bit>
#include <string>

namespace MlbSaveSettings {
namespace {

// the save the game writes while its autosave icon is up (a new game's too); the title menu's items
constexpr int AutoSlot = 0, Continue = 0, Beginning = 1;
// a save's flags are handed to the manifest with its switch on for two samples, then the switch off for three (the
// manifest's rules see the module's values a sample late, so the gate stays open until they have turned it off)
constexpr int OnSamples = 2, OffSamples = 3;

void Int(const EdenDsmodHostApi& host, const std::string& name, std::int64_t v) {
    host.publish_i64(host.userdata, name.c_str(), v);
}

int Pack(Values v) {
    return 1 << OwnBit | (v.luigi_b ? 1 : 0) << LuigiBit | (v.hard & ((1 << HardBits) - 1)) << HardShift;
}

} // namespace

bool Settings::Action(std::string_view action, std::int64_t argument) {
    std::scoped_lock lock{mutex};
    if (action == "cfg") {
        if (argument == 0)
            incoming = {}, receiving = true;
        else if (receiving)
            received = true, receiving = false;
        return true;
    }
    if (action == "cfg_bit") {
        if (receiving && argument >= 0 && argument < Slots * 16 && argument % 16 < Bits)
            incoming[static_cast<std::size_t>(argument / 16)] |= 1 << (argument % 16);
        return true;
    }
    return false;
}

std::optional<Values> Settings::Of(int s, std::optional<Values> global) const {
    const int r = records[static_cast<std::size_t>(s)];
    if (r >> OwnBit & 1)
        return Values{(r >> LuigiBit & 1) != 0, r >> HardShift & ((1 << HardBits) - 1)};
    return global;
}

void Settings::Write(int s, Values v) {
    records[static_cast<std::size_t>(s)] = Pack(v);
    to_write |= 1u << s;
}

void Settings::Change(Values v) {
    current = v;
    if (slot >= 0 && slot < Slots)
        Write(slot, v);
}

void Settings::Sample(const EdenDsmodHostApi& host, const MlbGame::State& game, std::optional<Values> global) {
    // the flags as the manifest handed them over, once (a save written meanwhile keeps what was written)
    if (!known) {
        std::scoped_lock lock{mutex};
        if (received) {
            for (int s = 0; s < Slots; ++s)
                if (!(to_write >> s & 1) && writing != s)
                    records[static_cast<std::size_t>(s)] = incoming[static_cast<std::size_t>(s)];
            known = true;
        }
    }

    // the title: Beginning starts a new game in the autosave slot with the defaults (the slot the game still reports is
    // ignored until it changes); its load menu loads a save
    if (game.title_level) {
        ignore_slot = -1;
        if (game.title && game.cursor >= 0 && game.cursor < static_cast<int>(game.menu.size()))
            title_pick = game.menu[static_cast<std::size_t>(game.cursor)];
        if (game.load_menu)
            title_pick = Continue;
    } else if (in_title && title_pick == Beginning) {
        current = Values{}, slot = AutoSlot, pending = -1, ignore_slot = game.save_slot;
    }
    in_title = game.title_level;

    // the save being played: a load (through the title or a loading screen) brings its own settings; a new slot without
    // one means the game saved into another file, which the settings follow
    if (game.title || game.title_level || game.loading)
        load_seen = true;
    if (ignore_slot >= 0 && game.save_slot != ignore_slot)
        ignore_slot = -1;
    const int s = ignore_slot >= 0 ? slot : game.save_slot;
    if (s >= 0 && s < Slots && s != slot) {
        if (slot < 0 || load_seen || !current)
            pending = s;
        else
            Write(s, *current);
        slot = s;
    }
    if (pending >= 0 && known)
        if (const auto v = Of(pending, global))
            current = v, pending = -1;
    if (!game.field.map.empty() && !game.loading && !game.title)
        load_seen = false;
    // the game writes the autosave slot while its icon is up: the settings in force go there too
    if (game.autosave && !autosave_seen && current && known && Of(AutoSlot, std::nullopt) != current)
        Write(AutoSlot, *current);
    autosave_seen = game.autosave;

    // a save's flags: its bits behind its switch (mlb.cfg.sv.<save>), then the switch off, one save at a time
    if (write_left == 0 && to_write && known) {
        writing = std::countr_zero(to_write);
        to_write &= ~(1u << writing);
        write_left = OnSamples + OffSamples;
    }
    if (write_left > 0)
        for (int k = 0; k < Bits; ++k)
            Int(host, "mlb.cfg.set.b" + std::to_string(k), records[static_cast<std::size_t>(writing)] >> k & 1);
    for (int v = 0; v < Slots; ++v)
        Int(host, "mlb.cfg.sv." + std::to_string(v), write_left > OffSamples && v == writing);
    if (write_left > 0 && --write_left == 0)
        writing = -1;
}

} // namespace MlbSaveSettings
