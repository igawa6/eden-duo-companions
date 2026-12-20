// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: pin lists, map settings, hubs and the icon atlas on made-up files.
// No game data.
#include "w3_map.h"
#include "za_sha256.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;
void Put16(Bytes& b, std::uint16_t v) {
    b.push_back(static_cast<std::uint8_t>(v));
    b.push_back(static_cast<std::uint8_t>(v >> 8));
}
void Put32(Bytes& b, std::uint32_t v) {
    for (int i = 0; i < 4; ++i)
        b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
void Set32(Bytes& b, std::size_t at, std::uint32_t v) {
    for (int i = 0; i < 4; ++i)
        b[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
}
void PutF(Bytes& b, float f) {
    std::uint32_t v;
    std::memcpy(&v, &f, 4);
    Put32(b, v);
}

// A minimal CR2W: names, one export, and the export's property stream.
struct Cr2wBuilder {
    std::vector<std::string> names{""};
    std::uint16_t N(const std::string& s) {
        for (std::size_t i = 0; i < names.size(); ++i)
            if (names[i] == s)
                return static_cast<std::uint16_t>(i);
        names.push_back(s);
        return static_cast<std::uint16_t>(names.size() - 1);
    }
    // a property: u16 name, u16 type, u32 size (counting itself), value
    void Prop(Bytes& b, const std::string& name, const std::string& type, const Bytes& value) {
        Put16(b, N(name));
        Put16(b, N(type));
        Put32(b, static_cast<std::uint32_t>(value.size() + 4));
        b.insert(b.end(), value.begin(), value.end());
    }
    Bytes Build(const std::string& cls, const Bytes& props) {
        const std::uint16_t cls_name = N(cls);
        Bytes strings;
        std::vector<std::uint32_t> at;
        for (const auto& n : names) {
            at.push_back(static_cast<std::uint32_t>(strings.size()));
            strings.insert(strings.end(), n.begin(), n.end());
            strings.push_back(0);
        }
        Bytes f(0x28 + 30 * 4, 0);
        std::memcpy(f.data(), "CR2W", 4);
        Set32(f, 4, 163);
        const std::size_t s_off = f.size();
        f.insert(f.end(), strings.begin(), strings.end());
        const std::size_t n_off = f.size();
        for (auto a : at) {
            Put32(f, a);
            Put32(f, 0);
        }
        const std::size_t e_off = f.size();
        const std::size_t data_off = e_off + 24;
        Put16(f, cls_name);
        Put16(f, 0);
        Put32(f, 0);
        Put32(f, static_cast<std::uint32_t>(props.size() + 1));
        Put32(f, static_cast<std::uint32_t>(data_off));
        Put32(f, 0);
        Put32(f, 0);
        f.push_back(0);
        f.insert(f.end(), props.begin(), props.end());
        Set32(f, 0x28 + 0, static_cast<std::uint32_t>(s_off));
        Set32(f, 0x28 + 4, static_cast<std::uint32_t>(strings.size()));
        Set32(f, 0x28 + 12, static_cast<std::uint32_t>(n_off));
        Set32(f, 0x28 + 16, static_cast<std::uint32_t>(names.size()));
        Set32(f, 0x28 + 48, static_cast<std::uint32_t>(e_off));
        Set32(f, 0x28 + 52, 1);
        return f;
    }
};

Bytes Pin(Cr2wBuilder& c, const std::string& type, float x, float y) {
    Bytes e{0};
    Bytes name;
    Put16(name, c.N("wo_sign"));
    c.Prop(e, "entityName", "CName", name);
    c.Prop(e, "entityTags", "TagList", Bytes{1, 2, 3, 4, 5});
    Bytes vec{0};
    Bytes fx, fy, fz;
    PutF(fx, x);
    PutF(fy, y);
    PutF(fz, 7.5f);
    c.Prop(vec, "X", "Float", fx);
    c.Prop(vec, "Y", "Float", fy);
    c.Prop(vec, "Z", "Float", fz);
    Put16(vec, 0);
    c.Prop(e, "entityPosition", "Vector", vec);
    Bytes radius;
    PutF(radius, 3.0f);
    c.Prop(e, "entityRadius", "Float", radius);
    Bytes t;
    Put16(t, c.N(type));
    c.Prop(e, "entityType", "CName", t);
    Put16(e, 0);
    return e;
}

void PinsReadTypeAndPosition() {
    Cr2wBuilder c;
    Bytes arr;
    Put32(arr, 2);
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
