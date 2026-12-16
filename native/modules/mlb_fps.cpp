// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_fps.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <string_view>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "mlb_pin.h"

namespace MlbFps {
namespace {
using namespace dsmod_sdk::int_types;

// rhi.SyncInterval, r.VSync, t.MaxFPS for each Mode: the game's config; 60 through its vsync; the engine's own defaults
// it registers them with (no vsync) and no cap (a t.MaxFPS of 0 leaves GetMaxTickRate at 0)
constexpr std::array<std::array<u32, 3>, 3> ModeValues{{
    {2, 1, 0x41F00000},
    {1, 1, 0x42700000},
    {1, 0, 0},
}};

// Where 1.0.1 registers the cvar: ADRP+ADD x1 (its UTF-16 name), then ADRP+ADD x19 (the TAutoConsoleVariable,
// whose value pointer sits at +0x10).
struct Cvar {
    std::u16string_view name;
    u64 name_at, object_at;
};
constexpr Cvar SyncInterval{u"rhi.SyncInterval", 0x1164014, 0x1164034};
constexpr Cvar VSync{u"r.VSync", 0xA805A0, 0xA805C0};
constexpr Cvar MaxFps{u"t.MaxFPS", 0x2C3B2EC, 0x2C3B308};

using MlbPin::AdrpAdd;
using MlbPin::Read;

// The cvar's value pointer, once its registration names it as expected.
u64 Values(const EdenDsmodHostApi& host, const Cvar& cvar) {
    const u64 name = AdrpAdd(host, cvar.name_at, 1), object = AdrpAdd(host, cvar.object_at, 19);
    std::u16string text(cvar.name.size() + 1, u'\0');
    if (!name || !object || !Read(host, name, text.data(), text.size() * 2) || text.back() != u'\0' ||
        std::u16string_view{text}.substr(0, cvar.name.size()) != cvar.name)
        return 0;
    u64 values{};
    return Read(host, object + 0x10, &values, 8) ? values : 0;
}

// Writes the mode's value over each copy that holds another mode's (the game's default included); returns how many it
// changed.
int Force(const EdenDsmodHostApi& host, u64 at, int mode, int cvar) {
    std::array<u32, 2> v{};
    if (!Read(host, at, v.data(), 8))
        return 0;
    const u32 to = ModeValues[mode][cvar];
    int n = 0;
    for (u64 i = 0; i < 2; ++i) {
        const bool known = std::any_of(ModeValues.begin(), ModeValues.end(), [&](const auto& m) { return m[cvar] == v[i]; });
        if (v[i] != to && known && host.write_memory(host.userdata, at + 4 * i, &to, 4))
            ++n;
    }
    return n;
}

} // namespace

bool FrameRate::Resolve(const EdenDsmodHostApi& host) {
    sync = Values(host, SyncInterval);
    vsync = Values(host, VSync);
    max_fps = Values(host, MaxFps);
    return sync && vsync && max_fps;
}

void FrameRate::Tick(const EdenDsmodHostApi& host) {
    if (failed || !host.write_memory || !host.log)
        return;
    if (!ready) {
        // the value pointers exist once the game's static constructors ran; try once a second for a minute
        if (wait++ % 60 != 0)
            return;
        ready = Resolve(host);
        if (!ready && wait > 3600) {
            failed = true;
            host.log(host.userdata, EDEN_DSMOD_LOG_WARNING, "MLB DSMod fps: cvars not found, staying at 30 fps");
        }
        if (!ready)
            return;
    }
    const int m = mode;
    const std::array<u64, 3> at{sync, vsync, max_fps};
    int changed = 0;
    for (int k = 0; k < 3; ++k)
        changed += Force(host, at[k], m, k);
    if (!changed)
        return;
    if (m != Free60) {
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, m == Game30 ? "MLB DSMod fps: the game's 30 fps" : "MLB DSMod fps: 60 fps through the game's vsync");
    } else if (!applied) {
        applied = true;
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, "MLB DSMod fps: 60 fps set (rhi.SyncInterval 1, r.VSync 0, t.MaxFPS 0)");
    } else {
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, "MLB DSMod fps: game values reset, set again");
    }
}

} // namespace MlbFps
