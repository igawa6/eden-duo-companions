// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The field page's Gear section: the brothers' panels with the gear they wear in their five slots, the game's gear box
// with its four tabs (boots, hammers, wear, gloves and accessories), the owned gear of the picked tab as cells with the
// game's M and L marks (who wears it), and the slider. A picked gear goes on a brother by a tap on him or by dragging it
// onto him (an accessory into the slot under the finger), as the game's own menu puts it on; his slot hops and lands on
// puffs of air, and the gear is no longer picked. While a gear is picked or dragged, badges round the heads of the brothers who can take it show the stats
// it changes. A worn slot tapped turns red, a second tap takes its gear off, a tap anywhere else lets it be. Gear no
// brother can take now is greyed by the game's rules; one whose copies the other brother wears is refused with a word.
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_assets.h"
#include "mlb_game.h"

namespace MlbGearPage {

// the manifest's cell slots (tools/gen_manifest.py GEAR_SLOTS)
constexpr int Slots = 80;

class Page {
public:
    Page() { std::fill_n(pushed, Slots, ~0ull); }
    // the Gear tab tapped: its first tab, nothing picked or armed, the list at its top
    void Open();
    // touches: a tab; a cell (its gear picked, or let go when tapped again); a brother (the picked gear put on him); a slot
    // (the picked gear into it when it fits there, else its gear armed for removal, taken off when armed already); a cell
    // dropped on a brother or on one of his slots; a finger on the slider (dx << 32 | dy); a tap on empty space (the pick
    // and an armed slot let go). False when refused.
    bool Tab(int tab);
    bool Cell(int cell);
    bool Brother(int brother);
    bool Slot(int brother, int slot);
    bool Drop(int brother, int slot, int cell);
    bool Pan(std::int64_t moved);
    bool Cancel();
    void Sample(const EdenDsmodHostApi& host, const MlbGame::Items& items, const MlbGame::Gear& gear, bool on, const std::string& lang,
                MlbAssets::Store& store);
    // the change of gear asked for since the last call, the game's sounds for refusals, the comparisons the page shows
    std::optional<MlbGame::GearOrder> TakeOrder();
    std::vector<std::string> TakeSounds();
    std::vector<MlbGame::GearAsk> Asks();

private:
    using Clock = std::chrono::steady_clock;
    // why a brother cannot take a gear into a slot
    enum class Refusal { None, Away, Locked, Current, Partner, Gloves, Accessory, Misfit };
    struct Shown {
        const MlbTables::EquipRow* row{};
        std::int32_t count{};
        int marks{};          // who wears it: 1 Mario, 2 Luigi
        int target[2]{};      // the slot a tap on each brother puts it in
        Refusal refusal[2]{}; // why he cannot take it there (None: he can)
    };
    int TypeOf(const std::string& label) const;
    int Target(int brother, const MlbTables::EquipRow& row) const;
    Refusal Check(int brother, const Shown& s, int slot) const;
    // the picked or dropped gear put on a brother in a slot, or a refusal's word and sound
    bool PutOn(int brother, std::size_t at, int slot);
    void Toast(const std::string& kind, int brother = -1);
    void Disarm();
    std::mutex mutex;
    int tab{};
    std::string picked;
    float offset{}, max_offset{}, slide{};
    std::vector<Shown> shown;
    // the game's state as last sampled, the gear table and its rows by label
    MlbGame::Gear gear;
    std::shared_ptr<const std::vector<MlbTables::EquipRow>> table;
    std::unordered_map<std::string, const MlbTables::EquipRow*> by_label;
    // a slot armed for removal (-1: none) and since when
    int armed_bro{-1}, armed_slot{-1};
    // a word over the box: its picture's kind and the brother it names, since when (the removal's stays while armed)
    std::string toast;
    int toast_bro{-1};
    Clock::time_point toast_since;
    // the order asked for, the one sent (its slot hops once the game took it) and the game's counts when it was sent; the hop
    std::optional<MlbGame::GearOrder> order, sent;
    std::uint32_t sent_taken{}, sent_refused{};
    Clock::time_point sent_at;
    int hop_bro{-1}, hop_slot{-1};
    Clock::time_point hop_since;
    std::vector<std::string> sounds;
    std::vector<MlbGame::GearAsk> asks;
    std::uint64_t tick{};
    std::uint64_t pushed[Slots];
};

} // namespace MlbGearPage
