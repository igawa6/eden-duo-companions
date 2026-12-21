// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: the live reader on a made-up game in memory. No game data.
#include "w3_reader.h"
#include "w3_test_files.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace {
using namespace w3test::game;

bool Near(double a, double b) {
    return std::fabs(a - b) < 1e-3;
}

void ReadsWorldAndPose() {
    MakeGame();
    u64 now = 0;
    w3::Reader r([&] { return now; });
    w3::Pose p;
    assert(r.Read(Host(), p));
    assert(p.world == "novigrad.w2w" && Near(p.x, 100.5) && Near(p.y, -42.25) && Near(p.z, 3));
    assert(Near(p.yaw, 90));
    // facing north-west: forward (-1, 1)/sqrt2 -> 315 degrees
    const float s = std::sqrt(0.5f);
    PutMem(Player + w3::off::Matrix + 16, -s);
    PutMem(Player + w3::off::Matrix + 20, s);
    assert(r.Read(Host(), p) && Near(p.yaw, 315));
}

void RefusesOtherCode() {
    MakeGame();
    PutMem(Main + w3::off::GameSite + 8, std::uint32_t{0xf9400000});
    w3::Reader r([] { return u64{0}; });
    w3::Pose p;
    assert(!r.Read(Host(), p) && std::string(r.Why()) == "code");
}

void LoadingScreensAndTheSearchLimit() {
    MakeGame();
    u64 now = 5000;
    w3::Reader r([&] { return now; });
    w3::Pose p;
    assert(r.Read(Host(), p) && r.Searches() == 1);
    assert(r.Read(Host(), p) && r.Searches() == 1); // cached
    PutMem(Player, Main + 0x999990);                    // the player object is gone
    assert(!r.Read(Host(), p) && r.Searches() == 2);
    now += 500;
    assert(!r.Read(Host(), p) && r.Searches() == 2); // at most one search a second
    now += 600;
    assert(!r.Read(Host(), p) && r.Searches() == 3);
    PutMem(Game + w3::off::GameWorld, u64{0});           // no world: loading screen
    now += 2000;
    assert(!r.Read(Host(), p) && std::string(r.Why()) == "world");
}

void FindsThePlayerInTheEntityArray() {
    MakeGame();
    PutMem(Other + w3::off::NextSibling, u64{0}); // not in the layer's list
    w3::Reader r([] { return u64{0}; });
    w3::Pose p;
    assert(r.Read(Host(), p) && Near(p.x, 100.5));
}
void FindsThePlayerInTheLayerList() {
    MakeGame();
    PutMem(Array + 8, u64{0}); // not in the entity array
    w3::Reader r([] { return u64{0}; });
    w3::Pose p;
    assert(r.Read(Host(), p) && Near(p.y, -42.25));
}
} // namespace

int main() {
    ReadsWorldAndPose();
    RefusesOtherCode();
    LoadingScreensAndTheSearchLimit();
    FindsThePlayerInTheEntityArray();
    FindsThePlayerInTheLayerList();
    std::puts("w3_reader: all passed");
    return 0;
}
