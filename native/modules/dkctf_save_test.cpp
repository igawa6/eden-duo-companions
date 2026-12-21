// SPDX-License-Identifier: GPL-3.0-or-later
#include "dkctf_save_format.h"

#include <cassert>
#include <cstdint>

int main() {
    using namespace dktf;

    // Verify key binary save.bin constants match documented RUDE layout.
    static_assert(SaveBinOffsets::kFileSize == 0x40000);
    static_assert(SaveBinOffsets::kBananaCoinsBe == SaveBinOffsets::kGmstTag + 0x0C);
    static_assert(SaveBinOffsets::kRedBalloonsBe == SaveBinOffsets::kGmstTag + 0x10);
    static_assert(SaveBinOffsets::kCompletionBaseBe == SaveBinOffsets::kGmstTag + 0x14);
    static_assert(SaveBinOffsets::kStageRecordsStart > SaveBinOffsets::kOptnTag);
    static_assert(SaveBinOffsets::kGmndTag > SaveBinOffsets::kStageRecordsStart);

    // Default state must gate live memory reads and leave all cheats disabled.
    DktfLiveState live{};
    assert(!live.in_save_slot);
    assert(!live.on_world_map);
    assert(live.active_stage_idx == -1);
    assert(live.slot.normal_stages.size() == kStageCount);
    assert(live.slot.hard_stages.size() == kStageCount);

    DktfUiState ui{};
    assert(!ui.cheats.infinite_hearts);
    assert(!ui.cheats.infinite_balloons);
    assert(!ui.cheats.infinite_banana_coins);
    assert(!ui.cheats.infinite_banana_juice);
    assert(!ui.cheats.infinite_underwater_air);
    assert(!ui.cheats.infinite_vehicle_shield);
    assert(!ui.settings.show_ta_targets_in_stage);
    assert(!ui.settings.show_tracker_percentages);
    assert(ui.settings.direct_tracker_lines);
    assert(ui.settings.show_all_levels_in_world);

    // Verify Normal/Hard stage record masks stay independent.
    live.slot.normal_stages[0].kong_mask = 0x0F;
    live.slot.normal_stages[0].puzzle_mask = 0x1FF;
    assert(live.slot.hard_stages[0].kong_mask == 0);
    assert(live.slot.hard_stages[0].puzzle_mask == 0);

    return 0;
}
