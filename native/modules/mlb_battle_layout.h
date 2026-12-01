// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The battle page's layout and rules shared by its pictures (mlb_assets_battle.cpp), its page (mlb_battle_page.cpp) and the
// manifest (tools/gen_manifest.py BATTLE_*): the bar of buttons over the brothers' logbooks, the Battle Plugs button under
// them, the ailments a brother can carry and the chance each ends at his next turn (BattleAilmentDB, checked in battle on
// 2026-11-29).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace MlbBattle {

// the logbooks (Mario left), their stat rows
constexpr int CardW = 572, CardH = 700, CardY = 146, RowsTop = 148, RowH = 62;
constexpr int CardX[2]{40, 628};
// a battle with one brother: his logbook alone, in the middle
constexpr int SoloCardX = (1240 - CardW) / 2;
// the bar, its buttons (the game's cream ones, UiTX_Common_InputGuideBtn rows) and their spacing
constexpr int BarX = 13, BarY = 16, BarW = 1214, BarH = 112, Btn = 78, BtnGap = 16, PromptGap = 72;
enum ButtonRow { RowA = 0, RowB = 1, RowX = 2, RowY = 3, RowZL = 6 };
// the bar's prompts for the buttons that work now, '.' between, each a button's row and its word: d the game's "Select",
// b "Back", c "Close", and the plugs' menu's own u "Select", s "Set", e "Swap Plugs", i "Details", r "Remove" (its guide's
// words). Step 1 a block to pick, 2 a block's list, the target's choice or the plugs' menu (BattleCharaUI's IsPushDecide /
// IsPushCancel): when Luigi uses B he confirms with B and both brothers go back with ZL; the plugs' menu shows its own
// guide (`plug_guide`, the list's A, X and B until it is read)
inline std::string Prompts(int step, int turn, bool plug_menu, bool luigi_b, std::string_view plug_guide = {}) {
    if (step < 1)
        return {};
    if (plug_menu)
        return plug_guide.empty() ? std::to_string(RowA) + "u." + std::to_string(RowX) + "i." + std::to_string(RowB) + "b" : std::string{plug_guide};
    std::string out = std::to_string(luigi_b && turn == 1 ? RowB : RowA) + "d";
    if (step == 2)
        out += "." + std::to_string(luigi_b ? RowZL : RowB) + "b";
    return out;
}
// the Battle Plugs button: its face, the lit top edge above it, the picture a little larger for its shadow
constexpr int PlugW = 640, PlugH = 150, PlugTop = 18, PlugX = (1240 - PlugW) / 2, PlugY = 880;
constexpr int PlugPicW = PlugW + 12, PlugPicH = PlugH + PlugTop + 14;

// the ailments shown (E_BATTLE_AILMENT_ID), one at a time
enum Ailment { None = 0, Tumble = 1, Vertigo = 3, Burn = 4, Freeze = 6, Isolated = 10 };
constexpr bool Shown(int id) { return id == Tumble || id == Vertigo || id == Burn || id == Freeze || id == Isolated; }

// the chance (percent) the ailment is over at the brother's next turn after `ticks` turn starts, and when he is hit after
// `hits` hits (-1: hits do not end it)
constexpr int DizzyRate(int n) { return n <= 0 ? 33 : n == 1 ? 66 : 100; }
constexpr std::pair<int, int> Recovery(int id, int ticks, int hits) {
    switch (id) {
    case Tumble:
        return {100, 100};
    case Vertigo:
        return {DizzyRate(ticks), DizzyRate(hits)};
    case Burn:
        return {ticks >= 2 ? 100 : 0, -1};
    case Freeze:
        return {ticks >= 1 ? 100 : 0, 100};
    default:
        return {0, -1};
    }
}

// the share of max HP a burn takes at each turn start
constexpr int BurnPercent = 15;

} // namespace MlbBattle
