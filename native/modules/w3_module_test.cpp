// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: one tick of the module on a made-up game and made-up files -- what it
// publishes for the package's pages and map. No game data.
#include "w3_module.h"
#include "w3_test_files.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

namespace {
using namespace w3test;
using namespace w3test::game;

std::map<std::string, std::int64_t> ints;
std::map<std::string, double> nums;
std::map<std::string, std::string> texts;
std::map<std::string, double> host_values; // what the host answers for "@map_view_*"

void PubI(void*, const char* n, std::int64_t v) {
    ints[n] = v;
}
void PubF(void*, const char* n, double v) {
    nums[n] = v;
}
void PubT(void*, const char* n, const char* v) {
    texts[n] = v;
}
double GetF(void*, const char* n, double fallback) {
    const auto it = host_values.find(n);
    return it == host_values.end() ? fallback : it->second;
}
bool Near(double a, double b) {
    return std::fabs(a - b) < 1e-6;
}

// One tick: the host clears what was published before calling sample.
void Tick(w3::Companion& c) {
    ints.clear(), nums.clear(), texts.clear();
    EdenDsmodHostApi h = Host();
    h.publish_i64 = PubI;
    h.publish_f64 = PubF;
    h.publish_text = PubT;
    h.get_f64 = GetF;
    c.Sample(h);
}

Files WhiteOrchard() {
    Files f;
    const std::string csv = "name;\tsize;\ta;\tb;\tc;\td;\tminLod;\tmaxLod;\r\n"
                            "none;\t0;\t0;\t0;\t0;\t0;\t0;\t0;\r\n"
                            "prolog_village;\t2000;\t0;\t0;\t0;\t0;\t1;\t3;\r\n";
    const Bytes pins = PinsFile({{"RoadSign", 100.0f, -500.0f}});
    f.files["content/content0/bundles/startup.bundle"] =
        MakeBundle({{"gameplay\\globals\\minimap_settings.csv", {Bytes(csv.begin(), csv.end()), 0}},
                    {"game\\hub_pins\\prolog_village.w2em", {pins, 0}}},
                   {static_cast<std::uint32_t>(csv.size()), static_cast<std::uint32_t>(pins.size())});
    f.files["content/content0/texture.cache"] =
        MakeCache({{"gameplay\\gui_new\\maps\\prolog_village\\level1\\tile0x0.jpg", Bytes(512, 0)},
                   {"gameplay\\gui_new\\maps\\prolog_village\\level3\\tile4x3.jpg", Bytes(512, 0)}},
                  12, 12, 512);
    return f;
}

void WaitsForTheMapThenPublishesIt() {
    MakeGame("prolog_village.w2w"); // Geralt at (100.5, -42.25), facing east
    host_values.clear();
    Files f = WhiteOrchard();
    std::uint64_t ms = 0;
    w3::Companion c(f.Romfs(), [&ms] { return ms; });
    Tick(c);
    assert(ints["w3.ready"] == 0 && texts["w3.diag"] == "map"); // the index is not built yet
    assert(c.LoadImage("module:w3:ready"));
    Tick(c);
    assert(ints["w3.ready"] == 1 && texts["w3.diag"] == "ok" && ints["w3.noart"] == 0);
    assert(texts["w3.area"] == "White Orchard" && texts["w3.base"] == "module:w3:base/prolog_village");
    assert(Near(nums["w3.x"], 100.5 / 2000) && Near(nums["w3.y"], -42.25 / 2000) && Near(nums["w3.yaw"], 90));
    assert(Near(nums["w3.home.x0"], 100.5 / 2000 - 0.15) && Near(nums["w3.home.y1"], -42.25 / 2000 + 0.15));
    assert(!nums.count("w3.pin.0.x") && !texts.count("w3.ov.3.4.3")); // no view drawn yet
    // a step: the arrow moves, the home view holds still
    const double home_x0 = nums["w3.home.x0"];
    PutMem(Player + w3::off::Matrix + 0x30, 110.5f);
    Tick(c);
    assert(Near(nums["w3.x"], 110.5 / 2000) && nums["w3.home.x0"] == home_x0);

    // the whole hub in view: the pin, and the base picture is enough
    host_values = {{"@map_view_cx:hub", 0}, {"@map_view_cy:hub", 0}, {"@map_view_ppw:hub", 800},
                   {"@map_view_w:hub", 1180}, {"@map_view_h:hub", 809}};
    Tick(c);
    assert(Near(nums["w3.pin.0.x"], 0.05) && Near(nums["w3.pin.0.y"], -0.25));
    assert(texts["w3.pin.0.icon"] == "module:w3:icon/RoadSign" && !nums.count("w3.pin.1.x"));
    assert(!texts.count("w3.ov.3.4.3"));
    // with a view: a small step (0.5 m = 0.2 px at 800 px per hub width) leaves the arrow where it was
    const double shown_x = nums["w3.x"];
    PutMem(Player + w3::off::Matrix + 0x30, 111.0f);
    Tick(c);
    assert(nums["w3.x"] == shown_x);
    PutMem(Player + w3::off::Matrix + 0x30, 116.0f); // 5.5 m = 2.2 px, a second later
    ms += 1000;
    Tick(c);
    assert(Near(nums["w3.x"], 116.0 / 2000));
    // the arrow changes at most once every MarkerMinMs: the next step waits for the clock
    PutMem(Player + w3::off::Matrix + 0x30, 126.0f);
    ms += 100;
    Tick(c);
    assert(Near(nums["w3.x"], 116.0 / 2000));
    ms += w3::MarkerMinMs;
    Tick(c);
    assert(Near(nums["w3.x"], 126.0 / 2000));
    // closer: the level 3 tile in view
    host_values["@map_view_cx:hub"] = 0.05;
    host_values["@map_view_cy:hub"] = -0.05;
    host_values["@map_view_ppw:hub"] = 4000;
    Tick(c);
    assert(texts["w3.ov.3.4.3"] == "module:w3:tile/prolog_village/3/4/3");
    assert(!nums.count("w3.pin.0.x"));
}

void NoMapNoPlayerNoFiles() {
    host_values.clear();
    Files f = WhiteOrchard();
    w3::Companion c(f.Romfs(), [] { return std::uint64_t{0}; });
    c.LoadImage("module:w3:ready");
    MakeGame("bob_tutorial.w2w"); // a world with no map
    Tick(c);
    assert(ints["w3.ready"] == 0 && texts["w3.diag"] == "no map here" && ints["w3.nomap"] == 1);
    MakeGame("prolog_village.w2w");
    PutMem(Game + w3::off::GameWorld, u64{0}); // a loading screen
    Tick(c);
    assert(ints["w3.ready"] == 0 && texts["w3.diag"] == "world" && ints["w3.nomap"] == 0);
    Files none;
    w3::Companion empty(none.Romfs(), [] { return std::uint64_t{0}; });
    empty.LoadImage("module:w3:ready");
    MakeGame("prolog_village.w2w");
    Tick(empty);
    assert(ints["w3.ready"] == 0 && ints["w3.noart"] == 1 && ints["w3.nomap"] == 0);
    assert(texts["w3.diag"] == "files");
}
} // namespace

int main() {
    WaitsForTheMapThenPublishesIt();
    NoMapNoPlayerNoFiles();
    std::puts("w3_module: all passed");
    return 0;
}
