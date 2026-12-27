// Host tests for dq11_world: the engine chain to the hero, and the hero's place on the area picture.
// The fake memory holds the addresses and values read live from a save at Cobblestone Tor (Eden Duo, December 2026).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "dq11_maps.h"
#include "dq11_world.h"

using namespace dq11;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

namespace {
constexpr u64 kMain = 0x18bedde000;

struct FakeMemory {
    std::map<u64, std::string> bytes; // start → contents
    void put(u64 a, const void* p, std::size_t n) { bytes[a] = std::string(static_cast<const char*>(p), n); }
    void q(u64 a, u64 v) { put(a, &v, 8); }
    bool read(u64 a, void* out, std::size_t n) const {
        auto it = bytes.upper_bound(a);
        if (it == bytes.begin()) return false;
        --it;
        if (a < it->first || a + n > it->first + it->second.size()) return false;
        std::memcpy(out, it->second.data() + (a - it->first), n);
        return true;
    }
    MemRead reader() const { return [this](u64 a, void* out, std::size_t n) { return read(a, out, n); }; }
};

/// The live chain: GEngine → GameInstance → LocalPlayers[0] → PlayerController → Pawn → RootComponent, and
/// PlayerController → MyHUD → UMGManager → MapController → current DT_UIMapInfo row (FName 229012 "D01_3F_01").
FakeMemory LiveCobblestoneTor() {
    FakeMemory m;
    const u64 eng = 0x29dace10f0, gi = 0x29dfc60080, lps = 0x29e0000000, lp = 0x29ef709200, pc = 0x2a21a70dc0,
              pawn = 0x29df290040, root = 0x29f4b2d580, hud = 0x29f40dd850, umg = 0x2a255c9a00, mc = 0x29fba2c800,
              names = 0x29c02a0080, chunk13 = 0x29d4c70000, entry = 0x29f0000100;
    m.q(kMain + 0x8501D88, eng);
    m.q(eng + 0xC90, gi);
    m.q(gi + 0x48, lps);
    m.q(lps, lp);
    m.q(lp + 0x40, pc);
    m.q(pc + 0x3A0, pawn);
    m.q(pawn + 0x170, root);
    // yaw 175 as a quaternion, no scale read
    const float at[7] = {0.f, 0.f, 0.9990482f, 0.0436194f, -1131.94f, 30258.9f, 4326.88f};
    m.put(root + 0x1C0, at, sizeof at);
    m.q(pc + 0x420, hud);
    m.q(hud + 0x610, umg);
    m.q(umg + 0x218, mc);
    m.q(mc + 0x1D0, 229012); // {ComparisonIndex 229012, Number 0}
    m.q(kMain + 0x781A810, names);
    m.q(names + 8 * (229012 / 16384), chunk13);
    m.q(chunk13 + 8 * (229012 % 16384), entry);
    char e[32] = "\x28\xfd\x06\x00\0\0\0\0\0\0\0\0\0\0\0\0D01_3F_01"; // Index 229012 << 1 (narrow), HashNext,
    m.put(entry, e, sizeof e);                                                     // name, zero padding to 8 bytes
    return m;
}

int PictureNamed(const char* n) {
    for (std::size_t i = 0; i < std::size(kPictures); ++i)
        if (std::strcmp(kPictures[i].name, n) == 0) return static_cast<int>(i);
    return -1;
}
bool Near(double a, double b, double eps = 0.05) { return std::fabs(a - b) < eps; }
} // namespace

static void reads_hero_through_the_engine_chain() {
    const FakeMemory m = LiveCobblestoneTor();
    std::string why;
    const auto h = ReadHero(m.reader(), kMain, &why);
    CHECK(h.has_value());
    if (!h) { std::printf("  why: %s\n", why.c_str()); return; }
    CHECK(Near(h->x, -1131.94) && Near(h->y, 30258.9) && Near(h->z, 4326.88));
    CHECK(Near(h->yaw, 175));
    CHECK(h->row == "D01_3F_01" && h->area.empty()); // no area there: the hero all the same
    FakeMemory with = m;
    with.q(0x29fba2c800 + 0x1C8, 229012);
    CHECK(ReadHero(with.reader(), kMain)->area == "D01_3F_01");
}

static void broken_chain_reads_nothing() {
    FakeMemory m = LiveCobblestoneTor();
    m.q(0x2a21a70dc0 + 0x3A0, 0); // no pawn (title screen, loading)
    std::string why;
    CHECK(!ReadHero(m.reader(), kMain, &why).has_value());
    CHECK(!why.empty());
    FakeMemory w = LiveCobblestoneTor();
    const char wide[] = "\x29\xfd\x06\x00\0\0\0\0\0\0\0\0\0\0\0\0D\0" "0\0"; // a wide FName entry is not a row name
    w.put(0x29f0000100, wide, sizeof wide);
    CHECK(!ReadHero(w.reader(), kMain).has_value());
}

static void odd_rotation_reads_nothing() {
    FakeMemory m = LiveCobblestoneTor();
    const float none[7] = {0, 0, 0, 0, -1131.94f, 30258.9f, 4326.88f}; // still being set up
    m.put(0x29f4b2d580 + 0x1C0, none, sizeof none);
    CHECK(!ReadHero(m.reader(), kMain).has_value());
    const float back[7] = {0, 0, -0.8459f, 0.5333f, 1, 2, 3}; // a negative yaw
    m.put(0x29f4b2d580 + 0x1C0, back, sizeof back);
    const auto h = ReadHero(m.reader(), kMain);
    CHECK(h.has_value());
    if (h) CHECK(Near(h->yaw, -115.55, 0.1) && Near(h->x, 1) && Near(h->z, 3));
}

static void places_hero_on_cobblestone_tor_top() {
    const auto v = PlaceHero({-1131.94f, 30258.9f, 4326.88f, 175.f, "D01_3F_01"});
    CHECK(v.has_value());
    if (!v) return;
    CHECK(v->picture == PictureNamed("T_Hud_Map_D01_3F_01_Open"));
    CHECK(v->marker);
    // camera BP_minimap_camera3: centre (1900, 32600), width 12500; area 0..1000 with y up.
    CHECK(Near(v->x, 257.45, 0.1));
    CHECK(Near(v->y, 687.29, 0.1));
    CHECK(Near(v->heading, 265)); // yaw 175 (towards -X, a little +Y) → clockwise from up
}

static void row_without_camera_shows_picture_only() {
    const auto v = PlaceHero({0, 0, 0, 0, "D01_2F_02"});
    CHECK(v.has_value());
    if (v) { CHECK(v->picture == PictureNamed("T_Hud_Map_D01_3F_01_Open")); CHECK(!v->marker); }
    CHECK(!PlaceHero({0, 0, 0, 0, "NOT_A_ROW"}).has_value());
}

static void heading_wraps() {
    CHECK(Near(HeadingFromYaw(-90), 0));
    CHECK(Near(HeadingFromYaw(0), 90));
    CHECK(Near(HeadingFromYaw(350), 80));
    CHECK(Near(HeadingFromYaw(270), 0));
}

static void arrow_moves_at_most_four_times_a_second() {
    const Arrow a{500, 500, 90, 1000};
    CHECK(SteadyArrow(std::nullopt, a).at_ms == 1000);                          // first sample: where he is
    CHECK(SteadyArrow(a, {520, 500, 90, 1100}).at_ms == 1000);                  // 100 ms later: held
    CHECK(SteadyArrow(a, {520, 500, 90, 1250}).x == 520);                       // 250 ms and 20 units: moves
    CHECK(SteadyArrow(a, {501, 500, 92, 1600}).at_ms == 1000);                  // under 2 units and 4 degrees: held
    CHECK(SteadyArrow(a, {500, 500, 95, 1600}).heading == 95);                  // turned 5 degrees: moves
    CHECK(SteadyArrow({{500, 500, 358, 1000}}, {500, 500, 1, 1600}).at_ms == 1000); // 358 → 1 is 3 degrees
}

int main() {
    arrow_moves_at_most_four_times_a_second();
    reads_hero_through_the_engine_chain();
    broken_chain_reads_nothing();
    odd_rotation_reads_nothing();
    places_hero_on_cobblestone_tor_top();
    row_without_camera_shows_picture_only();
    heading_wraps();
    if (failures) { std::printf("%d failed\n", failures); return 1; }
    std::printf("world_test: all passed\n");
}
