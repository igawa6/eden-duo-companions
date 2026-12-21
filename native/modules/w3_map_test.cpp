// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: pin lists, map settings, hubs and the icon atlas on made-up files.
// No game data.
#include "w3_map.h"
#include "w3_test_files.h"
#include "za_sha256.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
using namespace w3test;

void PinsReadTypeAndPosition() {
    Cr2wBuilder c;
    Bytes arr;
    Add32(arr, 2);
    const Bytes a = Pin(c, "RoadSign", 46.25f, -1.5f);
    const Bytes b = Pin(c, "NoticeBoard", -300.0f, 812.75f);
    arr.insert(arr.end(), a.begin(), a.end());
    arr.insert(arr.end(), b.begin(), b.end());
    Bytes props;
    c.Prop(props, "mappinsInfo", "array:2,0,SEntityMapPinInfo", arr);
    Put16(props, 0);
    const Bytes file = c.Build("CEntityMapPinsResource", props);
    const auto pins = w3::ParsePins(file);
    assert(pins.size() == 2);
    assert(pins[0].type == "RoadSign" && pins[0].x == 46.25f && pins[0].y == -1.5f);
    assert(pins[1].type == "NoticeBoard" && pins[1].x == -300.0f && pins[1].y == 812.75f);
    assert(w3::ParsePins(Bytes(10, 0)).empty());
    Bytes cut = file;
    cut.resize(cut.size() - 20);
    assert(w3::ParsePins(cut).size() <= 1); // a truncated file never reads past its end
}

void SettingsReadWorldSizeAndLevels() {
    const std::string csv =
        "map name;\t\t\tworld size;\t\ttile number;\tminimap texture size;\tinterior texture size;\t"
        "world map texture size;\t\tworldmap min lod;\tworldmap max lod;\tminimap texture extension\r\n"
        "none;\t\t\t\t0.0;\t\t\t0.0;\t\t\t0.0;\t\t\t\t\t0.0;\t\t\t\t\t0.0;\t\t\t\t\t\t0;\t\t\t\t\t0;\t<x>\r\n"
        "testhub;\t\t\t1234.5;\t\t\t16.0;\t\t\t512.0;\t\t\t\t\t2048.0;                 1024.0;\t\t\t\t\t\t1;\t\t\t\t\t3;\t<jpg>\r\n";
    const auto rows = w3::ParseMinimapSettings(csv);
    assert(rows.size() == 1);
    assert(rows[0].key == "testhub" && rows[0].size == 1234.5 && rows[0].min_lod == 1 && rows[0].max_lod == 3);
    assert(w3::ParseMinimapSettings("garbage").empty());
}

void HubsFollowTheWorldFile() {
    const auto* wo = w3::HubForWorld("prolog_village.w2w");
    assert(wo && std::string(wo->name) == "White Orchard" && std::string(wo->settings) == "prolog_village");
    const auto* sp = w3::HubForWorld("spiral.w2w");
    assert(sp && std::string(sp->settings) == "the_spiral" && std::string(sp->tiles) == "spiral");
    const auto* to = w3::HubForWorld("bob.w2w");
    assert(to && std::string(to->name) == "Toussaint" && to->fixed_size == 8000.0);
    assert(std::string(w3::TileName(*to, 4, 7, 3)) == "dlc\\bob\\data\\gameplay\\gui_new\\maps\\bob\\level4\\tile7x3.jpg");
    assert(std::string(w3::TileName(*wo, 2, 0, 1)) == "gameplay\\gui_new\\maps\\prolog_village\\level2\\tile0x1.jpg");
    assert(!w3::HubForWorld("bob_tutorial.w2w") && !w3::HubForWorld(""));
}

void IconsArePinnedPerPinType() {
    const auto road = w3::IconFor("RoadSign");
    assert(road && road->atlas == 1 && road->x0 == 64 && road->y0 == 528 && road->x1 == 116 && road->y1 == 592);
    const auto player = w3::IconFor("Player");
    assert(player && player->atlas == 1);
    assert(!w3::IconFor("Nothing"));
}

void AtlasNeedsTheExactFile() {
    // a 12x6 ASTC 6x6 atlas (2x1 blocks, block height 1 -> one 512-byte GOB) at offset 8
    Bytes file(8 + 512 + 8, 0x11);
    for (int i = 0; i < 16; ++i)
        file[8 + 32 + i] = 0xB0; // the second block
    w3::SwfPin pin{};
    za::crypto::Sha256 h;
    h.Update(file.data(), file.size());
    h.Final(pin.sha256.data());
    pin.atlases[0] = {8, 12, 6, 512};
    std::uint32_t w = 0, hh = 0;
    const auto blocks = w3::SwfAtlas(file, pin, 0, w, hh);
    assert(blocks && w == 12 && hh == 6 && blocks->size() == 32 && (*blocks)[16] == 0xB0);
    file[0] ^= 1;
    assert(!w3::SwfAtlas(file, pin, 0, w, hh));
    file[0] ^= 1;
    assert(!w3::SwfAtlas(file, pin, 2, w, hh));
}
} // namespace

int main() {
    PinsReadTypeAndPosition();
    SettingsReadWorldSizeAndLevels();
    HubsFollowTheWorldFile();
    IconsArePinnedPerPinType();
    AtlasNeedsTheExactFile();
    std::puts("w3_map: all passed");
    return 0;
}
