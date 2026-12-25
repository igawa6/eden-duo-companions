// SPDX-License-Identifier: GPL-3.0-or-later
#include "dkctf_indices.h"
#include "dkctf_stage_coords.h"

#include <cassert>
#include <cstddef>

int main() {
    using namespace dktf;

    // Total stage count and world distribution (Worlds 1-7).
    static_assert(kWorlds.size() == 7);
    assert(kStageCount == 63);
    assert(count_stages_in_world(1) == 8);
    assert(count_stages_in_world(2) == 10);
    assert(count_stages_in_world(3) == 10);
    assert(count_stages_in_world(4) == 10);
    assert(count_stages_in_world(5) == 10);
    assert(count_stages_in_world(6) == 12);
    assert(count_stages_in_world(7) == 3);
    assert(count_stages_in_world(0) == 0);
    assert(count_stages_in_world(8) == 0);

    // Lookup sanity checks including null and unknown inputs.
    assert(find_stage_index(nullptr) == -1);
    assert(find_stage_index("9-9") == -1);
    assert(find_stage_index("1-1") == 0);
    const int idx_2_2 = find_stage_index("2-2");
    assert(idx_2_2 >= 0);
    assert(kStages[idx_2_2].puzzle_pieces == 7);
    assert(kStages[idx_2_2].world == 2);

    const int idx_7_3 = find_stage_index("7-3");
    assert(idx_7_3 >= 0);
    assert(!kStages[idx_7_3].has_kong_letters);
    assert(kStages[idx_7_3].world == 7);

    // Total puzzle pieces across campaign should equal 343.
    int total_puzzles = 0;
    for (size_t i = 0; i < kStageCount; ++i) {
        total_puzzles += kStages[i].puzzle_pieces;
    }
    assert(total_puzzles == 343);

    return 0;
}
