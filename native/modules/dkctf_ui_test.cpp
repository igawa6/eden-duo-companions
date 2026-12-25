// SPDX-License-Identifier: GPL-3.0-or-later
#include "dkctf_ui_renderer.h"

#include <cassert>
#include <cstdint>

int main() {
    using namespace dktf;
    using namespace dktf::ui;

    Canvas c;
    c.resize(1240, 1080);
    assert(c.rgba.size() == 1240u * 1080u * 4u);

    DktfLiveState state{};
    DktfUiState ui{};

    // Standby / title screen must render safely with null RomFS assets.
    render_full_screen(c, state, ui, nullptr);
    assert(c.rgba[3] == 255); // opaque canvas

    // Active stage rendering (Level tab, Tracker overlay, World tab, Settings, Cheats).
    state.in_save_slot = true;
    state.active_stage_idx = find_stage_index("2-2");
    assert(state.active_stage_idx >= 0);
    state.live_kong_mask = 0x03;
    state.live_puzzle_mask = 0x15;
    state.slot.banana_coins = 142;
    state.slot.red_balloons = 27;
    state.slot.normal_stages[state.active_stage_idx].unlocked = true;

    render_full_screen(c, state, ui, nullptr);

    ui.show_live_tracker_overlay = true;
    ui.tracker_view_mode = TrackerViewMode::Fit;
    render_full_screen(c, state, ui, nullptr);

    ui.tracker_view_mode = TrackerViewMode::Follow;
    state.has_live_dk_coord = true;
    render_full_screen(c, state, ui, nullptr);

    ui.show_live_tracker_overlay = false;
    ui.active_tab = UiTab::WorldMap;
    render_full_screen(c, state, ui, nullptr);

    ui.modal_open = true;
    ui.modal_tab = ModalTab::Settings;
    render_full_screen(c, state, ui, nullptr);

    ui.modal_tab = ModalTab::Cheats;
    render_full_screen(c, state, ui, nullptr);

    return 0;
}
