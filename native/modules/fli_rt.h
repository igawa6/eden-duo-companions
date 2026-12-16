// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
// FANTASY LIFE i: read the HUD minimap's runtime-built 2048 x 2048 RGBA8 render target back from the GPU (runtime 24+
// texture readback). On the player-built island the game draws the terrain, ponds and houses into this render target
// and the HUD minimap material (mat_uimap_*, parameter Render_Target_Texture) samples it, so the authored map texture
// of the empty island does not show them.
#pragma once

#include <cstdint>
#include <mutex>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

namespace FliRt {

constexpr std::uint32_t kSide = 2048;

class Readback {
public:
    void Configure(const EdenDsmodHostTextureApi* api);
    // Called every sample. want = a picture is wanted now (in the field, minimap texture exists). Cheap when idle.
    void Step(const EdenDsmodHostApi& host, bool want, const char* log_dir);
    // The current picture's key number (0 = none yet); changes whenever the pixels changed.
    std::uint32_t Key() const;
    int State() const { return state; } // 0 idle, 1 waiting, 2 ok, 3 unsupported, 4 not found
    // Asset worker: hands the current picture to `sink` (flipped by `flip_rows` already). False when none.
    bool Serve(void* receiver, EdenDsmodImageSink sink);

private:
    EdenDsmodHostTextureApi api_{};
    bool configured_{};
    std::uint64_t ticket_{};
    std::int64_t next_ms_{};
    int state{};
    int logged_{};
    std::uint64_t hash_{};
    std::uint32_t key_{};
    bool dumped_{};
    mutable std::mutex mu_;
    std::vector<std::uint8_t> buf_, shown_;
};

} // namespace FliRt
