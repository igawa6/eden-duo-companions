// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: what the map shows for a hub, Geralt and the map's view. No game data.
#include "w3_plan.h"
#include <cassert>
#include <cmath>
#include <cstdio>

namespace {
bool Near(double a, double b) {
    return std::fabs(a - b) < 1e-9;
}

w3::HubArt WhiteOrchard() {
    w3::HubArt a;
    a.hub = w3::HubForWorld("prolog_village.w2w");
    a.size = 2000;
    a.base_level = 1;
    a.detail_levels = {3};
    for (int l = 0; l <= w3::MaxLevel; ++l)
        a.present.emplace_back(std::size_t{1} << (2 * l), false);
    a.present[3][3 * 8 + 4] = a.present[3][3 * 8 + 5] = a.present[3][4 * 8 + 4] = true;
    a.pins = {{"RoadSign", 100, -500}, {"NoticeBoard", -250, 750}, {"NoIconForThis", 0, 0}};
    return a;
}
w3::Pose Geralt(double x, double y, double yaw) {
    w3::Pose p;
    p.world = "prolog_village.w2w";
    p.x = x, p.y = y, p.yaw = yaw;
    return p;
}

void WithoutAViewOnlyGeraltAndTheHomeView() {
    const auto out = w3::Plan(WhiteOrchard(), Geralt(100, -500, 270), std::nullopt);
    assert(out.area == "White Orchard" && out.base == "module:w3:base/prolog_village");
    assert(Near(out.me_x, 0.05) && Near(out.me_y, -0.25) && Near(out.yaw, 270));
    // the home view: 300 m around Geralt, in the map's units (the hub is 1 across)
    assert(Near(out.home[0], -0.1) && Near(out.home[1], -0.4) && Near(out.home[2], 0.2) && Near(out.home[3], -0.1));
    assert(out.overlays.empty() && out.pins.empty());
}

void FarOutTheBasePictureIsEnough() {
    const w3::View v{0, 0, 1000, 1180, 809};
    const auto out = w3::Plan(WhiteOrchard(), Geralt(0, 0, 0), v);
    assert(out.overlays.empty());
    // pins in view with a picture; one with no picture is left out
    assert(out.pins.size() == 2);
    assert(Near(out.pins[0].x, 0.05) && Near(out.pins[0].y, -0.25) && out.pins[0].icon == "module:w3:icon/RoadSign");
    assert(out.pins[1].icon == "module:w3:icon/NoticeBoard");
}

void CloserTheVisibleTilesOfOneLevel() {
    // 4000 px per hub width: the 2048 base would be stretched, level 3 (8 x 512) is enough
    const w3::View v{0.05, -0.05, 4000, 1180, 809};
    const auto out = w3::Plan(WhiteOrchard(), Geralt(0, 0, 0), v);
    // in view: x 3..5, y 2..4 at level 3; of those the game has (4,3), (5,3), (4,4)
    assert(out.overlays.size() == 3);
    assert(out.overlays[0].name == "w3.ov.3.4.3" && out.overlays[0].key == "module:w3:tile/prolog_village/3/4/3");
    assert(out.overlays[1].name == "w3.ov.3.5.3" && out.overlays[2].name == "w3.ov.3.4.4");
    assert(out.pins.empty()); // both pins are outside this view
}

void TheCoarserLevelStaysUnderneath() {
    w3::HubArt a = WhiteOrchard();
    a.detail_levels = {3, 4};
    a.present[4][7 * 16 + 9] = true;
    // 8000 px per width: level 4 (16 x 512 = 8192); level 3 stays under it while 4 loads
    const w3::View v{0.05, -0.06, 8000, 1180, 809};
    const auto out = w3::Plan(a, Geralt(0, 0, 0), v);
    assert(out.overlays.size() == 2);
    assert(out.overlays[0].name == "w3.ov.3.4.3" && out.overlays[1].name == "w3.ov.4.9.7");
    // past the finest level: still the finest
    const auto deep = w3::Plan(a, Geralt(0, 0, 0), w3::View{0.1, -0.03, 1e6, 1180, 809});
    assert(deep.overlays.size() == 2 && deep.overlays[1].name == "w3.ov.4.9.7");
}

void TheHomeViewHoldsStillWhileGeraltIsInItsMiddle() {
    // a still view redraws only Geralt's arrow; the home view moves when he walks out of its middle half
    const auto first = w3::Plan(WhiteOrchard(), Geralt(0, 0, 0), std::nullopt);
    assert(Near(first.home[0], -0.15) && Near(first.home[2], 0.15));
    const auto near = w3::Plan(WhiteOrchard(), Geralt(140, -140, 0), std::nullopt, first.home); // 0.07 of 0.075
    assert(near.home == first.home);
    const auto out = w3::Plan(WhiteOrchard(), Geralt(160, 0, 0), std::nullopt, first.home); // 0.08: re-centred on him
    assert(Near(out.home[0], 0.08 - 0.15) && Near(out.home[2], 0.08 + 0.15) && Near(out.home[1], -0.15));
    // a home view of another size (another hub's) is not kept
    const std::array<double, 4> other{-0.01, -0.01, 0.01, 0.01};
    const auto fresh = w3::Plan(WhiteOrchard(), Geralt(0, 0, 0), std::nullopt, other);
    assert(fresh.home == first.home);
}

void TheArrowMovesInSteps() {
    // each change of the bottom screen is a whole-screen copy and upload: the arrow keeps its last
    // place until Geralt has moved MarkerStepPx on the map or turned MarkerStepDeg, and changes at
    // most once every MarkerMinMs however fast he goes or however close the map is
    const w3::Marker last{0.1, 0.2, 90, 1000};
    const double ppw = 3000; // map px per hub width: 2 px = 0.000667
    auto m = w3::SteadyMarker(last, {0.1005, 0.2003, 92, 2000}, ppw);
    assert(m.x == 0.1 && m.y == 0.2 && m.yaw == 90 && m.at_ms == 1000);
    m = w3::SteadyMarker(last, {0.1007, 0.2, 91, 2000}, ppw); // moved 2.1 px: the new place and facing
    assert(m.x == 0.1007 && m.yaw == 91 && m.at_ms == 2000);
    m = w3::SteadyMarker(last, {0.1, 0.2, 95, 2000}, ppw); // turned 5 degrees
    assert(m.x == 0.1 && m.yaw == 95);
    m = w3::SteadyMarker(w3::Marker{0, 0, 358, 1000}, {0, 0, 1, 2000}, ppw); // 3 degrees across north
    assert(m.yaw == 358);
    // a big step 100 ms after the last change waits; at MarkerMinMs it shows
    m = w3::SteadyMarker(last, {0.11, 0.2, 180, 1100}, ppw);
    assert(m.x == 0.1 && m.yaw == 90 && m.at_ms == 1000);
    m = w3::SteadyMarker(last, {0.11, 0.2, 180, 1000 + w3::MarkerMinMs}, ppw);
    assert(m.x == 0.11 && m.yaw == 180 && m.at_ms == 1000 + w3::MarkerMinMs);
    // no view drawn yet, or no last arrow: as he is
    m = w3::SteadyMarker(last, {0.1001, 0.2, 90, 1001}, std::nullopt);
    assert(m.x == 0.1001);
    m = w3::SteadyMarker(std::nullopt, {0.3, 0.2, 10, 5}, ppw);
    assert(m.x == 0.3 && m.yaw == 10 && m.at_ms == 5);
}

void BadViewsAndTooManyPins() {
    for (const double ppw : {0.0, -5.0, std::nan("")}) {
        const auto out = w3::Plan(WhiteOrchard(), Geralt(0, 0, 0), w3::View{0, 0, ppw, 1180, 809});
        assert(out.overlays.empty() && out.pins.empty());
    }
    w3::HubArt a = WhiteOrchard();
    a.pins.assign(w3::PinSlots + 50, w3::Pin{"RoadSign", 1, 1});
    const auto out = w3::Plan(a, Geralt(0, 0, 0), w3::View{0, 0, 1000, 1180, 809});
    assert(out.pins.size() == w3::PinSlots);
    // a hub smaller than the home view: the home view is the whole hub
    a.size = 400;
    const auto small = w3::Plan(a, Geralt(0, 0, 0), std::nullopt);
    assert(Near(small.home[0], -0.5) && Near(small.home[2], 0.5));
}
} // namespace

int main() {
    WithoutAViewOnlyGeraltAndTheHomeView();
    FarOutTheBasePictureIsEnough();
    CloserTheVisibleTilesOfOneLevel();
    TheCoarserLevelStaysUnderneath();
    TheHomeViewHoldsStillWhileGeraltIsInItsMiddle();
    TheArrowMovesInSteps();
    BadViewsAndTooManyPins();
    std::puts("w3_plan: all passed");
    return 0;
}
