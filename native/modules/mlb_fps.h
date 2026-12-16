// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// 60 fps with the game's vsync off and no frame cap: rhi.SyncInterval 2 -> 1, r.VSync 1 -> 0, t.MaxFPS 30 -> 0. The game
// writes t.MaxFPS back to 30 on every scene change, so all three are checked every tick.
#pragma once

#include <atomic>
#include <cstdint>

#include "core/mods/dsmod_module_abi.h"

namespace MlbFps {

class FrameRate {
public:
    // the game's own 30 fps and 60 through its vsync are for research; Free60 is what players get
    enum Mode { Game30, Vsync60, Free60 };
    void Tick(const EdenDsmodHostApi& host);
    void SetMode(Mode m) { mode = m; }

private:
    bool Resolve(const EdenDsmodHostApi& host);

    // each cvar's value pair (game thread, render thread)
    std::uint64_t sync{}, vsync{}, max_fps{};
    bool ready{}, failed{}, applied{};
    int wait{};
    std::atomic<int> mode{Free60};
};

} // namespace MlbFps
