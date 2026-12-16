// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// What the module costs and how the game runs, written to Eden's log every half minute: beta testers send that log
// (Eden's "Share debug logs") so the module can be measured on their devices.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_game.h"

namespace MlbStats {

// one sample's costs (microseconds): the game state read (and, in dev builds, the research probes within it, and the
// field map within it), the title page, the field page
struct Times {
    double game, probes, map, title, field;
};

class Log {
public:
    // `ocean`: the Ocean Map section is on screen; `hook`: the load plan hook's update count (-1: no hook)
    void Sample(const EdenDsmodHostApi& host, const MlbGame::State& game, const std::string& level, const Times& t, bool ocean,
                std::int64_t hook);
    // a picture made for the runtime (any thread); `chart`: the Ocean Map's chart
    void Image(double micros, bool chart);

private:
    void Write(const EdenDsmodHostApi& host, double seconds);

    std::chrono::steady_clock::time_point since{};
    bool started{};
    std::uint64_t samples{};
    double total{}, total_max{}, game{}, probes{}, map{}, title{}, field{};
    // the emulator's frame rate, speed and frame time (runtime 21, refreshed twice a second)
    std::uint64_t perf_samples{};
    double fps_sum{}, fps_min{}, speed_sum{}, frame_sum{}, frame_max{};
    // samples on the field, in battle, loading, on the title, elsewhere
    std::uint64_t where[5]{};
    std::string level;
    std::atomic<std::uint64_t> images{}, image_us{}, image_max_us{}, charts{}, chart_us{}, chart_max_us{};
    // samples with the Ocean Map on screen; the hook's update count at the start of the half minute
    std::uint64_t ocean_samples{};
    std::int64_t hook_start{-2}, hook_now{-1};
};

} // namespace MlbStats
