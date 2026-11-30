// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_battle_page.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "mlb_battle_layout.h"
#include "mlb_field_art.h"

namespace MlbBattlePage {
namespace {

namespace B = MlbBattle;
// the bar's buttons press themselves every Period ticks, down for Press ticks
constexpr std::uint64_t Period = 84, Press = 21;

void Int(const EdenDsmodHostApi& host, const std::string& name, std::int64_t v) {
    host.publish_i64(host.userdata, name.c_str(), v);
}
void Text(const EdenDsmodHostApi& host, const std::string& name, const std::string& v) {
    host.publish_text(host.userdata, name.c_str(), v.c_str());
}

std::string Joined(const std::array<int, 4>& v) {
    std::string out;
    for (std::size_t k = 0; k < v.size(); ++k)
        out += (k ? "." : "") + std::to_string(v[k]);
    return out;
}

} // namespace

bool Page::TapPlugs() {
    std::scoped_lock lock{mutex};
    if (!live)
        return false;
    order = true, pushed = tick;
    return true;
}

bool Page::TakePlugOrder() {
    std::scoped_lock lock{mutex};
    return std::exchange(order, false);
}

void Page::Sample(const EdenDsmodHostApi& host, MlbAssets::Store& store, const MlbGame::State& state, bool luigi_b, const std::string& lang) {
    const MlbGame::Battle& battle = state.battle_info;
    on = state.battle && battle.known && !lang.empty();
    std::scoped_lock lock{mutex};
    ++tick;
    if (!on) {
        live = false;
        return;
    }
    // the brothers' logbooks; one alone in the middle
    const bool pair = battle.brothers[0].present && battle.brothers[1].present;
    for (int b = 0; b < 2; ++b) {
        const MlbGame::BattleBrother& bro = battle.brothers[static_cast<std::size_t>(b)];
        Int(host, "battle.card.on." + std::to_string(b), bro.present);
        if (!bro.present)
            continue;
        Int(host, "battle.card.dx." + std::to_string(b), pair ? 0 : B::SoloCardX - B::CardX[b]);
        Text(host, "battle.card." + std::to_string(b),
             "module:mlb:battle/card/" + std::to_string(b) + "/" + lang + "/" + std::to_string(bro.level) + "/" + std::to_string(bro.max_hp) + "/" +
                 Joined(bro.shown) + "/" + Joined(bro.changed) + "/" + std::to_string(bro.ailment) + "/" + std::to_string(bro.ticks) + "/" +
                 std::to_string(bro.hits));
    }
    // the buttons that work now and their words
    const std::string prompts = B::Prompts(battle.step, battle.turn, battle.plug_menu, luigi_b, battle.plug_guide);
    const std::string bar = "battle/bar/" + lang + "/" + prompts;
    Text(host, "battle.bar", "module:mlb:" + bar);
    const auto places = store.BarButtons(bar);
    MlbAssets::BarPlaces row;
    row.fill(-1);
    for (std::size_t at = 0, k = 0; at < prompts.size() && k < row.size(); ++k) {
        const std::size_t dot = std::min(prompts.find('.', at), prompts.size());
        row[k] = std::atoi(prompts.substr(at, dot - at).c_str());
        at = dot + 1;
    }
    const std::uint64_t phase = tick % Period;
    const double press = phase < Press ? std::sin(3.14159265 * static_cast<double>(phase) / Press) : 0;
    for (std::size_t k = 0; k < row.size(); ++k) {
        const std::string n = std::to_string(k);
        const bool shown = row[k] >= 0 && places && (*places)[k] >= 0;
        Int(host, "battle.btn.on." + n, shown);
        if (!shown)
            continue;
        Text(host, "battle.btn.src." + n, "module:mlb:battle/btn/" + std::to_string(row[k]));
        Int(host, "battle.btn.x." + n, (*places)[k]);
        Int(host, "battle.btn.y." + n, std::lround(6 * press));
        Int(host, "battle.btn.scale." + n, std::lround(1000 * (1 - 0.10 * press)));
    }
    // the Battle Plugs button: only once the brothers' rings have the block, live while a brother picks his block and the
    // plugs' menu is not up
    Int(host, "battle.plug.on", battle.plugs_open);
    live = battle.plugs_open && battle.step == 1 && battle.turn >= 0 && !battle.plug_menu;
    Text(host, "battle.plug", "module:mlb:battle/plug/" + std::string{live ? "1" : "0"} + "/" + lang);
    if (const double scale = MlbFieldArt::PushScale(tick, pushed); scale != 1)
        Int(host, "battle.plug.scale", std::lround(scale * 1000));
    else
        Int(host, "battle.plug.scale", 1000);
}

} // namespace MlbBattlePage
