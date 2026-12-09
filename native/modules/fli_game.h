// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
// FANTASY LIFE i: The Girl Who Steals Time (0100755017EE0000): Unreal Engine 4.27 reflection reader and research dump.
#pragma once

#include <atomic>
#include <memory>

#include "core/mods/dsmod_module_abi.h"

// Dumps classes, properties and chains to the host log (logcat) once per session. Default off (the shipping build); FLI_RESEARCH=1 build_module.sh makes the research build.
#ifndef FLI_RESEARCH
#define FLI_RESEARCH 0
#endif

namespace FliMap {
class Art;
}
namespace FliRt {
class Readback;
}

namespace Fli {

// 1 = game 1.5.0, 2 = game 2.2.0, 0 = not a supported build (hex of the main NSO build id, first 16 digits)
int BuildFromHex(const char* build_id);
int BuildFromBytes(const std::uint8_t* build_id);

class Game {
public:
    Game();
    ~Game();
    // One sample: advances the root scan / sweep / research in small slices and publishes every bind.
    void Sample(const EdenDsmodHostApi& host);
    void SetArt(FliMap::Art* art);
    void SetRt(FliRt::Readback* rt);
    // fli.font_ok: 0 none / not decoded yet, 1 FOT-Rodin (the game's UI face), 2 Roboto fallback (fli_font)
    void SetFontStatus(const std::atomic<int>* status);
    // Puts back any top-screen HUD card this module hid (fli.hide_pc / fli.hide_party); the destructor does it too. Safe to call twice.
    void Shutdown();

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace Fli
