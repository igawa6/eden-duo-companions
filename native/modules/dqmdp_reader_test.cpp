// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for dqmdp_reader: a made-up piece of game memory, laid out like the running game (update 1.0.6).
#include "dqmdp_fake_game.h"

namespace {
void FindsTheGame() {
    World w; std::string why; auto g = w.game(&why); CHECK(g && g->core == w.core && g->book == w.book); CHECK(why.empty());
    w.m.set<u64>(w.core + 0x10, 0); CHECK(!w.game(&why) && !why.empty()); // the field is gone: title screen
    World o; o.m.set(o.core_class + 0x10, o.m.chars("Cork")); CHECK(!o.game(&why) && !why.empty());
}
void ReadsThePlace() {
    World w; auto p = ReadPlace(*w.game()); CHECK(p && p->map == 11 && p->season == 2 && std::abs(p->x - 35.76f) < .01f && std::abs(p->z - 96.85f) < .01f && std::abs(p->facing - 256.76f) < .01f);
    w.m.set(w.player + 0x10, NAN); CHECK(!ReadPlace(*w.game())); w.m.set(w.player + 0x10, 1.f); w.m.set<int>(w.env + 0x18, 9); CHECK(!ReadPlace(*w.game()));
}
void ReadsTheExploredGrid() {
    World w; const Map* m = FindMap(11); CHECK(m); if (!m) return; PictureKey k; ReadExplored(*w.game(), *m, k);
    CHECK(k.seen && k.columns == 38 && k.rows == 45 && k.wide == 81 && k.high == 96); CHECK(Visible(k, 35.8f, 96.8f) == 1.f && Visible(k, -80.f, 96.8f) == 0.f);
    PictureKey town; ReadExplored(*w.game(), *FindMap(0), town); CHECK(!town.seen); // a town has no fog
    w.m.set<u64>(w.details + 0x10, 0); PictureKey lost; ReadExplored(*w.game(), *m, lost); CHECK(lost.seen && Visible(lost, 35.8f, 96.8f) == 0.f);
}
void HidesWhatTheStoryHides() {
    World w; const Map* t = FindMap(0); CHECK(t); if (!t) return; const auto part = [&](bool on) { const u64 p = w.m.make(0x30); w.m.set<u8>(p + 0x11, on); return p; };
    const auto name = [](std::int16_t n) { std::u16string s; for (const char* c = kNameTable[n]; *c; ++c) s += char16_t(*c); return s; };
    const Part& tower = kPartTable[t->part + t->parts - 1]; int tower_at = -1; for (int i = 0; i < t->parts; ++i) if (kPartTable[t->part + i].name >= 0) tower_at = i; (void)tower;
    CHECK(tower_at >= 0); if (tower_at < 0) return;
    w.m.set(w.image + 0x60, w.m.dict({{w.m.text(name(kPartTable[t->part + tower_at].name)), part(false)}, {w.m.text(name(kPointTable[t->point].name)), part(true)}, {w.m.text(name(kPointTable[t->point + 1].name)), part(false)}}));
    w.m.set<int>(w.image + 0x80, 0); const Hidden h = ReadHidden(*w.game(), *t);
    CHECK(int(h.parts.size()) == t->parts && h.parts[tower_at] && !h.parts[0]); CHECK(int(h.points.size()) == t->points && !h.points[0] && h.points[1] && !h.points[2]);
    w.m.set<int>(w.image + 0x80, 11); const Hidden other = ReadHidden(*w.game(), *t); CHECK(other.parts[tower_at] && other.points[1]); // the game's map still shows another area: hide every story part
}
void ReadsFloorNameAndClock() {
    World w; CHECK(ReadFloor(*w.game()) == 0); w.m.set<int>(w.image + 0xb8, 3); CHECK(ReadFloor(*w.game()) == 3); w.m.set<int>(w.image + 0xb8, 0); w.m.set<int>(w.image + 0xb4, 2); CHECK(ReadFloor(*w.game()) == 2);
    w.m.set<int>(w.image + 0xb8, 99); w.m.set<int>(w.image + 0xb4, -4); CHECK(ReadFloor(*w.game()) == 0);
    CHECK(ReadAreaName(*w.game()) == "Pl\xc3\xa4ins");
    const auto s = ReadSeasonSeconds(*w.game()); CHECK(s && *s == 282); w.m.set<int>(w.timer + 0x28, 0x200); CHECK(!ReadSeasonSeconds(*w.game())); w.m.set<int>(w.timer + 0x28, 0); w.m.set(w.timer + 0x14, 1e9f); CHECK(!ReadSeasonSeconds(*w.game()));
}
void ReadsTheParty() {
    World w; const auto p = ReadParty(*w.game()); CHECK(p.size() == 2); if (p.size() != 2) return;
    CHECK((p[0] == Monster{"Test Turnip", 2, 29, 44, 18, 21})); // level and most from the game's panel
    CHECK((p[1] == Monster{"Pebble", 0, 7, 20, 3, 9}));          // not in the panel: no level, the monster's own numbers
    w.m.set<u64>(w.array + 0x10, 0); CHECK(ReadParty(*w.game()).empty());
}
void ReadsTheStoryPin() {
    World w; CHECK(ReadStoryPins(*w.game()).empty()); const u64 hier = w.m.make(0x60), nodes = w.m.make(48 * 8); w.m.set(hier + 0x18, nodes); w.m.set(nodes + 48 * 5, -15.2f); w.m.set(nodes + 48 * 5 + 4, 85.2f);
    const auto pin = [&](bool on, int index) { const u64 o = w.m.make(0x20), go = w.m.make(0x60), list = w.m.make(0x20), tr = w.m.make(0x50); w.m.set(o + 0x10, go); w.m.set(go + 0x30, list); w.m.set<u8>(go + 0x56, on); w.m.set(list + 8, tr); w.m.set(tr + 0x38, hier); w.m.set(tr + 0x40, index); return o; };
    w.m.set(w.image + 0x18, w.m.array({pin(true, 5), pin(false, 6), 0, 0})); const auto p = ReadStoryPins(*w.game()); CHECK(p.size() == 1 && std::abs(p[0].x + 15.2f) < .01f && std::abs(p[0].z - 85.2f) < .01f);
}
void ArrowIsSteady() {
    const Arrow a = SteadyArrow(std::nullopt, {10, 20, 90, 1000}); CHECK(a.x == 10 && a.at_ms == 1000);
    CHECK(SteadyArrow(a, {50, 20, 90, 1100}).x == 10); CHECK(SteadyArrow(a, {50, 20, 90, 1300}).x == 50); CHECK(SteadyArrow(a, {10.5, 20, 91, 9000}).x == 10); CHECK(SteadyArrow(a, {10, 20, 120, 1300}).heading == 120);
    const Arrow n{10, 20, 359, 0}; CHECK(SteadyArrow(n, {10, 20, 1, 5000}).heading == 359); // two degrees apart, not 358
}
} // namespace

int main() {
    FindsTheGame(); ReadsThePlace(); ReadsTheExploredGrid(); HidesWhatTheStoryHides(); ReadsFloorNameAndClock(); ReadsTheParty(); ReadsTheStoryPin(); ArrowIsSteady();
    std::printf(failures ? "reader: %d FAILED\n" : "reader: ok\n", failures);
    return failures != 0;
}
