// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"

#include "dkctf_indices.h"
#include "dkctf_save_format.h"
#include "dkctf_stage_coords.h"
#include "dkctf_theme.h"
#include "dkctf_memory_reader.h"
#include "dkctf_romfs_assets.h"
#include "dkctf_ui_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>

namespace {

using namespace dsmod_sdk::int_types;

constexpr u64 kTitleId = UINT64_C(0x0100C1F0051B6000);

struct ModuleInstance {
    std::mutex mutex;
    dktf::MemoryReader reader;
    dktf::RomfsAssetBank assets;
    dktf::DktfLiveState live_state{};
    dktf::DktfUiState ui_state{};
    EdenDsmodHostExtensions host_ext{};
    bool has_host_ext = false;
    const EdenDsmodHostApi* last_host = nullptr;
    uint64_t last_non_coord_hash = 0;
    uint64_t last_coord_hash = 0;
    uint64_t canvas_rev = 0;
    uint64_t sample_tick = 0;
    uint64_t last_coord_rev_tick = 0;
    bool has_visual_hash = false;
};

template <typename T>
void hash_pod(uint64_t& h, const T& v) {
    uint8_t bytes[sizeof(T)];
    std::memcpy(bytes, &v, sizeof(T));
    h = dsmod_sdk::Fnv1a64(bytes, sizeof(T), h);
}

uint64_t compute_non_coord_hash(const dktf::DktfLiveState& s, const dktf::DktfUiState& u) {
    uint64_t h = dsmod_sdk::Fnv1a64Basis;
    hash_pod(h, s.in_save_slot);
    if (s.in_save_slot) {
        hash_pod(h, s.on_world_map);
        hash_pod(h, s.active_stage_idx);
        hash_pod(h, s.selected_world);
        hash_pod(h, s.live_kong_mask);
        hash_pod(h, s.live_puzzle_mask);
        hash_pod(h, s.live_bonus_cleared);
        hash_pod(h, s.live_bonus_mask);
        hash_pod(h, s.live_secret_exit_triggered);
        hash_pod(h, s.has_live_dk_coord);
        hash_pod(h, s.in_bonus_room);
        hash_pod(h, s.active_bonus_idx);
        hash_pod(h, s.buddy);
        hash_pod(h, s.bananas);
        hash_pod(h, s.hearts);
        hash_pod(h, s.max_hearts);
        hash_pod(h, s.equipped_item);
        hash_pod(h, s.item_charges);

        const auto& sl = s.slot;
        hash_pod(h, sl.slot_index);
        hash_pod(h, sl.populated);
        hash_pod(h, sl.hard_mode_unlocked);
        hash_pod(h, sl.hard_mode_active);
        hash_pod(h, sl.game_progress);
        hash_pod(h, sl.banana_coins);
        hash_pod(h, sl.red_balloons);
        hash_pod(h, sl.toy_capsules);
        auto hash_stage = [&](const dktf::StageSaveRecord& r) {
            hash_pod(h, r.unlocked);
            hash_pod(h, r.cleared);
            hash_pod(h, r.secret_exit_found);
            hash_pod(h, r.kong_mask);
            hash_pod(h, r.puzzle_mask);
            hash_pod(h, r.bonus_cleared);
            hash_pod(h, r.medal);
            hash_pod(h, r.best_time_cs);
        };
        for (const auto& r : sl.normal_stages) hash_stage(r);
        for (const auto& r : sl.hard_stages) hash_stage(r);
    }

    hash_pod(h, u.active_tab);
    hash_pod(h, u.modal_open);
    hash_pod(h, u.modal_tab);
    hash_pod(h, u.show_live_tracker_overlay);
    hash_pod(h, u.tracker_view_mode);
    hash_pod(h, u.world_map_scroll);
    hash_pod(h, u.settings.show_ta_targets_in_stage);
    hash_pod(h, u.settings.show_tracker_percentages);
    hash_pod(h, u.settings.direct_tracker_lines);
    hash_pod(h, u.settings.view_layer);
    hash_pod(h, u.settings.show_all_levels_in_world);
    hash_pod(h, u.cheats.infinite_hearts);
    hash_pod(h, u.cheats.infinite_balloons);
    hash_pod(h, u.cheats.infinite_banana_coins);
    hash_pod(h, u.cheats.infinite_banana_juice);
    hash_pod(h, u.cheats.infinite_underwater_air);
    hash_pod(h, u.cheats.infinite_vehicle_shield);
    return h;
}

uint64_t compute_coord_hash(const dktf::DktfLiveState& s, const dktf::DktfUiState& u) {
    // Only re-render for live DK movement when the Live Progress overlay is actually open.
    if (!s.in_save_slot || !u.show_live_tracker_overlay || !s.has_live_dk_coord)
        return 0;
    uint64_t h = dsmod_sdk::Fnv1a64Basis;
    int32_t q_coord = 0;
    if (s.active_stage_idx >= 0 && s.active_stage_idx < static_cast<int>(dktf::kStageCount)) {
        const auto& coords = dktf::kStageCoords[s.active_stage_idx];
        const float span = coords.goal_coord - coords.start_coord;
        if (std::abs(span) > 1.0f) {
            const float norm_t = std::clamp((s.dk_world_coord - coords.start_coord) / span, 0.0f, 1.0f);
            q_coord = static_cast<int32_t>(std::lround(norm_t * 250.0f));
        }
    }
    hash_pod(h, q_coord);
    if (u.tracker_view_mode == dktf::TrackerViewMode::Follow && u.has_tracker_cam_t) {
        const int32_t q_cam = static_cast<int32_t>(std::lround(u.tracker_cam_t * 250.0f));
        hash_pod(h, q_cam);
    }
    return h;
}

void publish_state(const EdenDsmodHostApi* host, ModuleInstance& inst, bool force_immediate = false) {
    if (!host || !host->publish_i64 || !host->publish_text)
        return;

    const auto& s = inst.live_state;
    const auto& u = inst.ui_state;

    const uint64_t non_coord_hash = compute_non_coord_hash(s, u);
    const uint64_t coord_hash = compute_coord_hash(s, u);
    const bool non_coord_changed = !inst.has_visual_hash || (non_coord_hash != inst.last_non_coord_hash);
    const bool coord_changed = inst.has_visual_hash && (coord_hash != inst.last_coord_hash);
    const bool coord_due = force_immediate || (inst.sample_tick - inst.last_coord_rev_tick >= 6ULL);
    if (non_coord_changed || (coord_changed && coord_due)) {
        inst.has_visual_hash = true;
        inst.last_non_coord_hash = non_coord_hash;
        inst.last_coord_hash = coord_hash;
        inst.last_coord_rev_tick = inst.sample_tick;
        ++inst.canvas_rev;
    }
    char canvas_key[64];
    std::snprintf(canvas_key, sizeof(canvas_key), "module:dktf:ui/canvas#%llu",
                  static_cast<unsigned long long>(inst.canvas_rev));

    host->publish_i64(host->userdata, "mod.ready", 1);
    host->publish_i64(host->userdata, "mod.canvas_rev", static_cast<int64_t>(inst.canvas_rev));
    host->publish_text(host->userdata, "mod.canvas_src", canvas_key);
    host->publish_i64(host->userdata, "mod.in_save_slot", s.in_save_slot ? 1 : 0);
    host->publish_i64(host->userdata, "mod.on_world_map", s.on_world_map ? 1 : 0);
    host->publish_i64(host->userdata, "mod.active_tab", static_cast<int64_t>(u.active_tab));
    host->publish_i64(host->userdata, "mod.modal_open", u.modal_open ? 1 : 0);
    host->publish_i64(host->userdata, "mod.show_live_tracker", u.show_live_tracker_overlay ? 1 : 0);
    host->publish_i64(host->userdata, "mod.modal_tab", static_cast<int64_t>(u.modal_tab));
    host->publish_i64(host->userdata, "mod.selected_world", s.selected_world);

    if (!s.in_save_slot) {
        host->publish_text(host->userdata, "mod.stage_code", "--");
        host->publish_text(host->userdata, "mod.stage_name", "Waiting for save slot");
        host->publish_i64(host->userdata, "mod.banana_coins", 0);
        host->publish_i64(host->userdata, "mod.red_balloons", 0);
        return;
    }

    if (s.active_stage_idx < 0 || s.active_stage_idx >= static_cast<int>(dktf::kStageCount)) {
        host->publish_text(host->userdata, "mod.stage_code", "MAP");
        host->publish_text(host->userdata, "mod.stage_name", "World Map");
    } else {
        const auto& meta = dktf::kStages[s.active_stage_idx];
        host->publish_text(host->userdata, "mod.stage_code", meta.code);
        host->publish_text(host->userdata, "mod.stage_name", meta.name);
    }

    host->publish_i64(host->userdata, "mod.banana_coins", s.slot.banana_coins);
    host->publish_i64(host->userdata, "mod.red_balloons", s.slot.red_balloons);
    host->publish_i64(host->userdata, "mod.toy_capsules", s.slot.toy_capsules);
    host->publish_i64(host->userdata, "mod.hearts", s.hearts);
    host->publish_i64(host->userdata, "mod.max_hearts", s.max_hearts);
    host->publish_i64(host->userdata, "mod.buddy", static_cast<int64_t>(s.buddy));
    host->publish_i64(host->userdata, "mod.hard_mode",
                      (s.slot.hard_mode_active || u.settings.view_layer == dktf::SaveModeLayer::HardMode) ? 1 : 0);
}

EdenDsmodBool SupportsBuild(const char* build_id) {
    (void)build_id;
    return EDEN_DSMOD_TRUE;
}

void* Create(const EdenDsmodHostApi* host, const char* config_json) {
    if (!dsmod_sdk::HostAbiMatches(host))
        return nullptr;
    if (host->title_id != 0 && host->title_id != kTitleId)
        return nullptr;

    auto* inst = new ModuleInstance();
    inst->last_host = host;
    inst->reader.set_mock_profile(dktf::MockProfile::None);

    // Optional QA / offline save_file override in config_json: {"save_file":"..."}
    if (config_json && *config_json) {
        const std::string_view cfg(config_json);
        const size_t key_pos = cfg.find("\"save_file\"");
        if (key_pos != std::string_view::npos) {
            const size_t colon = cfg.find(':', key_pos);
            const size_t q1 = (colon != std::string_view::npos) ? cfg.find('"', colon) : std::string_view::npos;
            const size_t q2 = (q1 != std::string_view::npos) ? cfg.find('"', q1 + 1) : std::string_view::npos;
            if (q1 != std::string_view::npos && q2 != std::string_view::npos && q2 > q1 + 1) {
                std::string path(cfg.substr(q1 + 1, q2 - q1 - 1));
                if (inst->reader.load_save_file(path.c_str())) {
                    inst->reader.poll(host, inst->live_state);
                    inst->ui_state.settings.view_layer =
                        inst->live_state.slot.hard_mode_active
                            ? dktf::SaveModeLayer::HardMode
                            : dktf::SaveModeLayer::NormalMode;
                }
            }
        }
    }
    return inst;
}

void Destroy(void* instance) {
    delete static_cast<ModuleInstance*>(instance);
}

void Sample(void* instance, const EdenDsmodHostApi* host) {
    if (!instance || !host)
        return;
    auto* inst = static_cast<ModuleInstance*>(instance);
    std::lock_guard<std::mutex> lock(inst->mutex);
    inst->last_host = host;
    ++inst->sample_tick;
    const uint8_t prev_world = inst->live_state.selected_world;
    const int prev_stage = inst->live_state.active_stage_idx;
    inst->reader.poll(host, inst->live_state);
    if ((inst->reader.mock_profile() != dktf::MockProfile::None ||
         inst->ui_state.active_tab == dktf::UiTab::WorldMap) &&
        prev_world >= 1 && prev_world <= 7) {
        inst->live_state.selected_world = prev_world;
    }
    if (inst->live_state.active_stage_idx != prev_stage) {
        // Default to FIT when loading/entering a new level and reset camera tracking
        inst->ui_state.tracker_view_mode = dktf::TrackerViewMode::Fit;
        inst->ui_state.has_tracker_cam_t = false;
        inst->ui_state.tracker_cam_t = 0.0f;
    } else if (inst->live_state.active_stage_idx >= 0 &&
               inst->live_state.active_stage_idx < static_cast<int>(dktf::kStageCount) &&
               inst->live_state.has_live_dk_coord) {
        const auto& coords = dktf::kStageCoords[inst->live_state.active_stage_idx];
        const float span = coords.goal_coord - coords.start_coord;
        if (std::abs(span) > 1.0f && std::abs(coords.start_coord) < 1e9f && std::abs(coords.goal_coord) < 1e9f) {
            const float raw_t = (inst->live_state.dk_world_coord - coords.start_coord) / span;
            const bool in_bonus = (raw_t < -0.15f || raw_t > 1.15f);
            if (!in_bonus) {
                const float dk_t = std::clamp(raw_t, 0.0f, 1.0f);
                if (!inst->ui_state.has_tracker_cam_t) {
                    inst->ui_state.tracker_cam_t = dk_t;
                    inst->ui_state.has_tracker_cam_t = true;
                } else if (std::abs(dk_t - inst->ui_state.tracker_cam_t) > 0.002f) {
                    inst->ui_state.tracker_cam_t += 0.25f * (dk_t - inst->ui_state.tracker_cam_t);
                }
            }
        }
    }
    inst->reader.apply_cheats(host, inst->ui_state.cheats, inst->live_state);
    publish_state(host, *inst);
}

void Tick(void* instance, const EdenDsmodHostApi* host) {
    Sample(instance, host);
}

void Configure(void* instance, const EdenDsmodHostExtensions* host) {
    if (!instance || !host)
        return;
    if (host->version != EDEN_DSMOD_EXT_VERSION || host->abi_hash != EDEN_DSMOD_EXT_HASH ||
        host->struct_size < sizeof(EdenDsmodHostExtensions)) {
        return;
    }
    auto* inst = static_cast<ModuleInstance*>(instance);
    std::lock_guard<std::mutex> lock(inst->mutex);
    inst->host_ext = *host;
    inst->has_host_ext = true;
}

EdenDsmodBool OnAction(void* instance, const char* action, int64_t argument) {
    if (!instance || !action)
        return EDEN_DSMOD_FALSE;
    auto* inst = static_cast<ModuleInstance*>(instance);
    std::lock_guard<std::mutex> lock(inst->mutex);

    const std::string_view act(action);
    auto handle_action = [&]() -> EdenDsmodBool {
    if (act == "noop") {
        return EDEN_DSMOD_FALSE;
    }
    if (act == "tab_stage") {
        if (inst->ui_state.modal_open)
            return EDEN_DSMOD_FALSE;
        if (inst->ui_state.active_tab == dktf::UiTab::Stage && inst->ui_state.show_live_tracker_overlay) {
            inst->ui_state.show_live_tracker_overlay = false;
        }
        inst->ui_state.active_tab = dktf::UiTab::Stage;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "tab_world_map") {
        if (inst->ui_state.modal_open)
            return EDEN_DSMOD_FALSE;
        inst->ui_state.active_tab = dktf::UiTab::WorldMap;
        inst->ui_state.show_live_tracker_overlay = false;
        const int total = dktf::count_stages_in_world(inst->live_state.selected_world);
        const int max_scroll = std::max(0, total - 4);
        inst->ui_state.world_map_scroll = std::clamp(inst->ui_state.world_map_scroll, 0, max_scroll);
        return EDEN_DSMOD_TRUE;
    }
    if (act == "open_live_tracker") {
        const bool has_stage = inst->live_state.in_save_slot &&
                               inst->live_state.active_stage_idx >= 0 &&
                               inst->live_state.active_stage_idx < static_cast<int>(dktf::kStageCount);
        if (has_stage && inst->ui_state.active_tab == dktf::UiTab::Stage && !inst->ui_state.modal_open &&
            !inst->ui_state.show_live_tracker_overlay) {
            inst->ui_state.show_live_tracker_overlay = true;
            inst->ui_state.has_tracker_cam_t = false;
            return EDEN_DSMOD_TRUE;
        }
        return EDEN_DSMOD_FALSE;
    }
    if (act == "close_live_tracker") {
        if (inst->ui_state.active_tab == dktf::UiTab::Stage && !inst->ui_state.modal_open &&
            inst->ui_state.show_live_tracker_overlay) {
            inst->ui_state.show_live_tracker_overlay = false;
            return EDEN_DSMOD_TRUE;
        }
        return EDEN_DSMOD_FALSE;
    }
    if (act == "tracker_mode_fit") {
        if (!inst->live_state.on_world_map && inst->live_state.has_live_dk_coord &&
            inst->ui_state.active_tab == dktf::UiTab::Stage && !inst->ui_state.modal_open &&
            inst->ui_state.show_live_tracker_overlay) {
            inst->ui_state.tracker_view_mode = dktf::TrackerViewMode::Fit;
            return EDEN_DSMOD_TRUE;
        }
        return EDEN_DSMOD_FALSE;
    }
    if (act == "tracker_mode_follow") {
        if (!inst->live_state.on_world_map && inst->live_state.has_live_dk_coord &&
            inst->ui_state.active_tab == dktf::UiTab::Stage && !inst->ui_state.modal_open &&
            inst->ui_state.show_live_tracker_overlay) {
            inst->ui_state.tracker_view_mode = dktf::TrackerViewMode::Follow;
            inst->ui_state.has_tracker_cam_t = false;
            return EDEN_DSMOD_TRUE;
        }
        return EDEN_DSMOD_FALSE;
    }
    auto is_world_visible = [&](uint8_t w) -> bool {
        if (inst->ui_state.settings.show_all_levels_in_world || w == 1)
            return true;
        const bool hard_data =
            inst->ui_state.settings.view_layer == dktf::SaveModeLayer::HardMode ||
            inst->live_state.slot.hard_mode_active;
        const auto& stages = hard_data ? inst->live_state.slot.hard_stages : inst->live_state.slot.normal_stages;
        for (size_t i = 0; i < dktf::kStageCount; ++i) {
            if (dktf::kStages[i].world == w && (stages[i].unlocked || stages[i].cleared))
                return true;
        }
        return false;
    };
    auto count_visible_stages = [&](uint8_t w) -> int {
        if (inst->ui_state.settings.show_all_levels_in_world)
            return dktf::count_stages_in_world(w);
        const bool hard_data =
            inst->ui_state.settings.view_layer == dktf::SaveModeLayer::HardMode ||
            inst->live_state.slot.hard_mode_active;
        const auto& stages = hard_data ? inst->live_state.slot.hard_stages : inst->live_state.slot.normal_stages;
        int cnt = 0;
        for (size_t i = 0; i < dktf::kStageCount; ++i) {
            if (dktf::kStages[i].world == w && (stages[i].unlocked || stages[i].cleared))
                ++cnt;
        }
        return cnt;
    };

    if (act == "select_world") {
        if (inst->ui_state.active_tab == dktf::UiTab::WorldMap && !inst->ui_state.modal_open &&
            argument >= 1 && argument <= 7) {
            const uint8_t new_world = static_cast<uint8_t>(argument);
            if (!is_world_visible(new_world))
                return EDEN_DSMOD_FALSE;
            if (inst->live_state.selected_world != new_world) {
                inst->live_state.selected_world = new_world;
                inst->ui_state.world_map_scroll = 0;
            }
            return EDEN_DSMOD_TRUE;
        }
        return EDEN_DSMOD_FALSE;
    }
    if (act.starts_with("select_world_") && act.size() == 14) {
        const char d = act[13];
        if (inst->ui_state.active_tab == dktf::UiTab::WorldMap && !inst->ui_state.modal_open &&
            d >= '1' && d <= '7') {
            const uint8_t new_world = static_cast<uint8_t>(d - '0');
            if (!is_world_visible(new_world))
                return EDEN_DSMOD_FALSE;
            if (inst->live_state.selected_world != new_world) {
                inst->live_state.selected_world = new_world;
                inst->ui_state.world_map_scroll = 0;
            }
            return EDEN_DSMOD_TRUE;
        }
        return EDEN_DSMOD_FALSE;
    }
    if (act == "world_map_scroll_up") {
        if (inst->ui_state.active_tab == dktf::UiTab::WorldMap && !inst->ui_state.modal_open &&
            inst->ui_state.world_map_scroll > 0) {
            --inst->ui_state.world_map_scroll;
            return EDEN_DSMOD_TRUE;
        }
        return EDEN_DSMOD_FALSE;
    }
    if (act == "world_map_scroll_down") {
        if (inst->ui_state.active_tab == dktf::UiTab::WorldMap && !inst->ui_state.modal_open) {
            const int total = count_visible_stages(inst->live_state.selected_world);
            const int max_scroll = std::max(0, total - 4);
            if (inst->ui_state.world_map_scroll < max_scroll) {
                ++inst->ui_state.world_map_scroll;
                return EDEN_DSMOD_TRUE;
            }
        }
        return EDEN_DSMOD_FALSE;
    }
    if (act == "open_modal") {
        if (inst->ui_state.modal_open)
            return EDEN_DSMOD_FALSE;
        inst->ui_state.modal_open = true;
        inst->ui_state.show_live_tracker_overlay = false;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "close_modal") {
        if (!inst->ui_state.modal_open)
            return EDEN_DSMOD_FALSE;
        inst->ui_state.modal_open = false;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "modal_tab_settings") {
        if (!inst->ui_state.modal_open)
            return EDEN_DSMOD_FALSE;
        inst->ui_state.modal_tab = dktf::ModalTab::Settings;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "modal_tab_cheats") {
        if (!inst->ui_state.modal_open)
            return EDEN_DSMOD_FALSE;
        inst->ui_state.modal_tab = dktf::ModalTab::Cheats;
        return EDEN_DSMOD_TRUE;
    }
    if (act.starts_with("modal_row_") && act.size() == 11) {
        if (!inst->ui_state.modal_open)
            return EDEN_DSMOD_FALSE;
        const int row = act[10] - '0';
        if (inst->ui_state.modal_tab == dktf::ModalTab::Settings) {
            switch (row) {
            case 0:
                inst->ui_state.settings.show_all_levels_in_world =
                    !inst->ui_state.settings.show_all_levels_in_world;
                inst->ui_state.world_map_scroll = 0;
                return EDEN_DSMOD_TRUE;
            case 1:
                inst->ui_state.settings.show_ta_targets_in_stage =
                    !inst->ui_state.settings.show_ta_targets_in_stage;
                return EDEN_DSMOD_TRUE;
            case 2:
                inst->ui_state.settings.show_tracker_percentages =
                    !inst->ui_state.settings.show_tracker_percentages;
                return EDEN_DSMOD_TRUE;
            case 3:
                inst->ui_state.settings.direct_tracker_lines =
                    !inst->ui_state.settings.direct_tracker_lines;
                return EDEN_DSMOD_TRUE;
            default:
                return EDEN_DSMOD_FALSE;
            }
        } else {
            switch (row) {
            case 0: inst->ui_state.cheats.infinite_hearts = !inst->ui_state.cheats.infinite_hearts; return EDEN_DSMOD_TRUE;
            case 1: inst->ui_state.cheats.infinite_balloons = !inst->ui_state.cheats.infinite_balloons; return EDEN_DSMOD_TRUE;
            case 2: inst->ui_state.cheats.infinite_banana_coins = !inst->ui_state.cheats.infinite_banana_coins; return EDEN_DSMOD_TRUE;
            case 3: inst->ui_state.cheats.infinite_underwater_air = !inst->ui_state.cheats.infinite_underwater_air; return EDEN_DSMOD_TRUE;
            case 4: inst->ui_state.cheats.infinite_vehicle_shield = !inst->ui_state.cheats.infinite_vehicle_shield; return EDEN_DSMOD_TRUE;
            case 5: inst->ui_state.cheats.infinite_banana_juice = !inst->ui_state.cheats.infinite_banana_juice; return EDEN_DSMOD_TRUE;
            default: return EDEN_DSMOD_FALSE;
            }
        }
    }
    if (act == "toggle_ta_targets") {
        inst->ui_state.settings.show_ta_targets_in_stage =
            !inst->ui_state.settings.show_ta_targets_in_stage;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "toggle_tracker_percentages") {
        inst->ui_state.settings.show_tracker_percentages =
            !inst->ui_state.settings.show_tracker_percentages;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "toggle_show_all_levels") {
        inst->ui_state.settings.show_all_levels_in_world =
            !inst->ui_state.settings.show_all_levels_in_world;
        inst->ui_state.world_map_scroll = 0;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "cheat_inf_hearts") {
        inst->ui_state.cheats.infinite_hearts = !inst->ui_state.cheats.infinite_hearts;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "cheat_inf_balloons") {
        inst->ui_state.cheats.infinite_balloons = !inst->ui_state.cheats.infinite_balloons;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "cheat_inf_coins") {
        inst->ui_state.cheats.infinite_banana_coins = !inst->ui_state.cheats.infinite_banana_coins;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "cheat_inf_juice") {
        inst->ui_state.cheats.infinite_banana_juice = !inst->ui_state.cheats.infinite_banana_juice;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "cheat_inf_air") {
        inst->ui_state.cheats.infinite_underwater_air = !inst->ui_state.cheats.infinite_underwater_air;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "cheat_inf_shield") {
        inst->ui_state.cheats.infinite_vehicle_shield = !inst->ui_state.cheats.infinite_vehicle_shield;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "qa_set_mock") {
        const auto prof = static_cast<dktf::MockProfile>(std::clamp<int64_t>(argument, 0, 3));
        inst->reader.set_mock_profile(prof);
        inst->reader.poll(nullptr, inst->live_state);
        inst->ui_state.modal_open = false;
        inst->ui_state.show_live_tracker_overlay = false;
        inst->ui_state.tracker_view_mode = dktf::TrackerViewMode::Fit;
        inst->ui_state.has_tracker_cam_t = false;
        inst->ui_state.world_map_scroll = 0;
        inst->ui_state.active_tab = dktf::UiTab::Stage;
        inst->ui_state.settings.view_layer =
            (prof == dktf::MockProfile::SaveB) ? dktf::SaveModeLayer::HardMode : dktf::SaveModeLayer::NormalMode;
        return EDEN_DSMOD_TRUE;
    }
    if (act == "qa_set_non_playable") {
        inst->reader.set_mock_non_playable_node(argument != 0);
        inst->reader.poll(nullptr, inst->live_state);
        inst->ui_state.modal_open = false;
        inst->ui_state.show_live_tracker_overlay = false;
        inst->ui_state.active_tab = dktf::UiTab::Stage;
        return EDEN_DSMOD_TRUE;
    }
    return EDEN_DSMOD_FALSE;
    };

    const EdenDsmodBool handled = handle_action();
    if (handled == EDEN_DSMOD_TRUE && inst->last_host) {
        publish_state(inst->last_host, *inst, true);
    }
    return handled;
}

EdenDsmodBool LoadImage(void* instance, const EdenDsmodHostApi* host, const char* key,
                        void* receiver, EdenDsmodImageSink sink) {
    if (!instance || !key || !sink)
        return EDEN_DSMOD_FALSE;

    const std::string_view k(key);
    dktf::ui::Canvas canvas;

    if (k == "module:dktf:ui/canvas" || k.starts_with("module:dktf:ui/canvas#")) {
        auto* inst = static_cast<ModuleInstance*>(instance);
        dktf::DktfLiveState state_copy;
        dktf::DktfUiState ui_copy;
        EdenDsmodHostExtensions ext_copy{};
        bool has_ext = false;
        {
            std::lock_guard<std::mutex> lock(inst->mutex);
            state_copy = inst->live_state;
            ui_copy = inst->ui_state;
            ext_copy = inst->host_ext;
            has_ext = inst->has_host_ext;
        }
        inst->assets.ensure_loaded(host, has_ext ? &ext_copy : nullptr);
        dktf::ui::render_full_screen(canvas, state_copy, ui_copy, &inst->assets);
        sink(receiver, static_cast<uint32_t>(canvas.width), static_cast<uint32_t>(canvas.height),
             canvas.rgba.data(), canvas.rgba.size());
        return EDEN_DSMOD_TRUE;
    }

    if (dktf::ui::render_module_image(k, canvas)) {
        sink(receiver, static_cast<uint32_t>(canvas.width), static_cast<uint32_t>(canvas.height),
             canvas.rgba.data(), canvas.rgba.size());
        return EDEN_DSMOD_TRUE;
    }
    return EDEN_DSMOD_FALSE;
}

const EdenDsmodModuleApi kModuleApi{
    EDEN_DSMOD_MODULE_ABI_VERSION,
    sizeof(EdenDsmodModuleApi),
    0,
    EDEN_DSMOD_MODULE_ABI_HASH,
    kTitleId,
    "TropicalFreeze DSMod",
    EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_WRITE_MEMORY,
    &SupportsBuild,
    &Create,
    &Destroy,
    &Sample,
    &Tick,
};

const EdenDsmodModuleExtensions kModuleExtensions{
    EDEN_DSMOD_EXT_VERSION,
    sizeof(EdenDsmodModuleExtensions),
    EDEN_DSMOD_EXT_HASH,
    &Configure,
    &OnAction,
    &LoadImage,
};

} // namespace

#ifdef _WIN32
#define DSMOD_EXPORT
#else
#define DSMOD_EXPORT __attribute__((visibility("default")))
#endif

extern "C" DSMOD_EXPORT const EdenDsmodModuleApi* eden_dsmod_get_module(std::uint32_t host_abi_version,
                                                                        std::uint64_t host_abi_hash) {
    return host_abi_version == EDEN_DSMOD_MODULE_ABI_VERSION &&
                   host_abi_hash == EDEN_DSMOD_MODULE_ABI_HASH
               ? &kModuleApi
               : nullptr;
}

extern "C" DSMOD_EXPORT const EdenDsmodModuleExtensions* eden_dsmod_get_extensions(
    std::uint32_t ext_version, std::uint64_t ext_hash) {
    return ext_version == EDEN_DSMOD_EXT_VERSION && ext_hash == EDEN_DSMOD_EXT_HASH
               ? &kModuleExtensions
               : nullptr;
}
