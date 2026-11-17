// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cassert>
#include <cstdio>

#include "xc3_fog.h"
#include "xc3_layout.h"

namespace {
using xc3::Fog;
using xc3::Floor;

/// A floor as Assets::Floors() reads it: the .mi box's minimum and maximum (x, z).
Floor Make(const char* name, const char* region, float x0, float z0, float x1, float z1) {
    Floor f;
    f.name = name;
    f.region = region;
    f.min_x = x0;
    f.min_z = z0;
    f.box_max_x = x1;
    f.box_max_z = z1;
    return f;
}

void TestAetia() {
    const auto g = Fog::Grid(Make("ma01a_01", "ma01a", -1785, -1610, 415, 2590));
    assert(g && g->offset == xc3::layout::GameFog);
    assert(g->w == 552 && g->h == 1050); // 550 cells, padded to whole bytes
    assert(g->x0 == -1785 && g->z0 == -1610);
}

void TestFornis() {
    const auto g1 = Fog::Grid(Make("ma04a_01", "ma04a", -1350, -1400, 1250, 2600));
    assert(g1 && g1->offset == xc3::layout::GameFog + 0x19000);
    assert(g1->w == 656 && g1->h == 1000);
    // The second floor follows the first's 0x15000 bytes.
    const auto g2 = Fog::Grid(Make("ma04a_02", "ma04a", -1211, -885, -759, -385));
    assert(g2 && g2->offset == xc3::layout::GameFog + 0x19000 + 0x15000);
}

void TestShared() {
    const auto a = Fog::Grid(Make("ma15a_01", "ma15a", -262.5f, -380, 517.5f, 240));
    const auto b = Fog::Grid(Make("ma21a_01", "ma21a", -262.5f, -380, 517.5f, 240));
    assert(a && b && a->offset == b->offset);
}

void TestRefused() {
    // No layer for a sixth Aetia floor, no fog for an unknown region, and a box too big for
    // its layer.
    assert(!Fog::Grid(Make("ma01a_06", "ma01a", 0, 0, 100, 100)));
    assert(!Fog::Grid(Make("ma40a_01", "ma40a", 0, 0, 100, 100)));
    assert(!Fog::Grid(Make("ma01a_03", "ma01a", 0, 0, 4000, 4000)));
}

void TestBuild() {
    xc3::FogGrid g{"t_01", 0, 16, 2, 100, 200};
    std::vector<std::uint8_t> bits(g.bytes());
    bits[2] = 0x01; // row 1, cell 0: x 100..104, z 204..208
    assert(!Fog::Build(g, std::vector<std::uint8_t>(3)));
    const auto fog = Fog::Build(g, bits);
    assert(fog && fog->floor() == "t_01");
    assert(fog->Near(102, 206, 1));
    assert(!fog->Near(130, 201, 10));
    assert(fog->At(102, 206) > 0 && fog->At(160, 201) == 0);
}
} // namespace

int main() {
    TestAetia();
    TestFornis();
    TestShared();
    TestRefused();
    TestBuild();
    std::puts("xc3 fog tests passed");
    return 0;
}
