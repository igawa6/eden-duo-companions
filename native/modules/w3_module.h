// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: one tick of the module. Reads Geralt (w3_reader), plans the map
// (w3_plan) and publishes it for packages/TheWitcher3:
//   w3.ready (1 = the map page), w3.diag (why not: "map" = still reading the game's files,
//   "files" = they could not be read, "no map here", or the reader's missing link), w3.noart
//   (the files could not be read), w3.nomap (Geralt is somewhere with no map),
//   w3.area, w3.base, w3.x, w3.y, w3.yaw, w3.home.x0/y0/x1/y1, w3.ov.<L>.<x>.<y>,
//   w3.pin.<i>.x/y/icon.
// The host clears published values every tick, so everything is published every tick.
#pragma once
#include "core/mods/dsmod_module_abi.h"
#include "w3_art.h"
#include "w3_plan.h"
#include "w3_reader.h"

namespace w3 {

/// The game's files through the host's read_romfs ("aoc:/..." = the add-on).
Romfs HostRomfs(const EdenDsmodHostApi* host);

class Companion {
public:
    explicit Companion(Romfs romfs, Reader::Clock clock = {});
    void SetAstcDecoder(AstcDecoder decode) {
        art_.SetAstcDecoder(std::move(decode));
    }
    void Sample(const EdenDsmodHostApi& h);
    std::optional<Rgba> LoadImage(std::string_view key) {
        return art_.LoadImage(key);
    }

private:
    Art art_;
    Reader reader_;
    std::optional<Home> home_; // the home view and arrow published last tick, in home_hub_
    std::optional<Marker> arrow_;
    const Hub* home_hub_{};
};

} // namespace w3
