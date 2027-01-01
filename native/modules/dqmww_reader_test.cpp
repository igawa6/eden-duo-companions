// SPDX-License-Identifier: GPL-3.0-or-later
#include "dqmww_fake_game.h"

namespace {
void KnowsWhereThePlayerIs() {
    World w; std::string why; Live l = FindField(w.game(), &why); CHECK(l.where == Where::Field && l.field == w.field && why.empty());
    w.level({"PL_x_C", "L_Battle_C"}); l = FindField(w.game()); CHECK(l.where == Where::Away && !l.field);
    w.level({"L_MainMenu_C"}); CHECK(FindField(w.game()).where == Where::Title); w.level({}); CHECK(FindField(w.game()).where == Where::Away);
    w.level({"L_Field_C"}); w.m.set<u64>(w.script + 0x2c8, w.player); CHECK(FindField(w.game()).where == Where::Away); // not the object it should be
    w.m.set<u64>(w.script + 0x2c8, 0); CHECK(FindField(w.game()).where == Where::Away);
    w.m.set<int>(w.world + 0x1f8, 100000); CHECK(FindField(w.game(), &why).where == Where::Nowhere && !why.empty());
    w.m.set<u64>(kMain + 0xa7ff870, 0); CHECK(FindField(w.game()).where == Where::Nowhere); w.m.set<u64>(kMain + 0xa7ff870, w.player); CHECK(FindField(w.game(), &why).where == Where::Nowhere && !why.empty());
    CHECK(FindField({[](u64, void*, std::size_t) { return false; }, kMain}).where == Where::Nowhere);
}
void ReadsThePlace() {
    World w; const auto p = ReadPlace(w.game(), w.field); CHECK(p && p->map == "moor" && p->row == 7 && p->widget == w.widget && p->x == 1200 && p->y == -3400 && std::abs(p->facing - 136.7) < 1e-9); if (!p) return;
    w.m.set(w.root + 0x160, -90.0); CHECK(std::abs(ReadPlace(w.game(), w.field)->facing) < 1e-9); w.m.set(w.root + 0x160, -179.0); CHECK(std::abs(ReadPlace(w.game(), w.field)->facing - 271) < 1e-9);
    w.m.set<u8>(w.widget + 0x6bc, 0); CHECK(!ReadPlace(w.game(), w.field)); w.m.set<u8>(w.widget + 0x6bc, 1); w.m.set(w.widget + 0x6b8, 99); CHECK(!ReadPlace(w.game(), w.field)); w.m.set(w.widget + 0x6b8, 7);
    w.m.set(w.root + 0x140, std::nan("")); CHECK(!ReadPlace(w.game(), w.field)); w.m.set(w.root + 0x140, 1.0); w.m.set<u64>(w.field + 0xc8, 0); CHECK(!ReadPlace(w.game(), w.field)); w.m.set(w.field + 0xc8, w.player); w.m.set<u64>(w.minimap + 0x378, 0); CHECK(!ReadPlace(w.game(), w.field));
}
void ReadsTheArea() {
    World w; auto p = *ReadPlace(w.game(), w.field); auto a = ReadArea(w.game(), p); CHECK(a && a->x == 200 && a->y == -400 && a->size == 40000 && a->fog && std::abs(a->reach - 6.25f) < 1e-4f);
    w.show("keep", 8, w.map_texture, {}); p = *ReadPlace(w.game(), w.field); a = ReadArea(w.game(), p); CHECK(a && a->size == 20000 && !a->fog);
    w.show("nowhere", 8, w.map_texture, {}); CHECK(!ReadArea(w.game(), *ReadPlace(w.game(), w.field)));
    w.show("aa", 8, w.map_texture, {}); a = ReadArea(w.game(), *ReadPlace(w.game(), w.field)); CHECK(a && a->fog); // not in the game's table: better hide too much than too little
}
void ReadsExploredGround() {
    World w; const Cells c = ReadExplored(w.game(), 7); CHECK(c.size() == 10000 && std::count(c.begin(), c.end(), true) == 24 && c[4052] && !c[5240]);
    const Cells all = ReadExplored(w.game(), 3); CHECK(std::count(all.begin(), all.end(), true) == 10000);
    for (int row : {0, 4, 9, 50}) { const Cells none = ReadExplored(w.game(), row); CHECK(none.size() == 10000 && std::count(none.begin(), none.end(), true) == 0); } // no entry, or a damaged one
    w.m.set<u64>(w.instance + 0x5c8, 0); const Cells none = ReadExplored(w.game(), 7); CHECK(none.size() == 10000 && std::count(none.begin(), none.end(), true) == 0);
}
void ReadsPictures() {
    World w; const auto p = *ReadPlace(w.game(), w.field); const auto t = ReadPicture(w.game(), p); CHECK(t && t->object == w.map_texture && t->name == "moor_Scene" && t->width == 2048 && t->height == 2048 && t->bytes == 0x1ce400); if (!t) return;
    const auto px = CopyPixels(w.game(), *t); CHECK(px && px->size() == 0x1ce400 && (*px)[0] == 77);
    int n = 0; const Game changing{[&, read = w.m.reader()](u64 a, void* o, std::size_t z) { if (a >= t->pixels && a < t->pixels + t->bytes && !n++) w.m.set<int>(t->object + 0x18, w.name("Other")); return w.m.reader()(a, o, z); }, kMain}; CHECK(!CopyPixels(changing, *t)); // swapped while it was copied
    CHECK(!CopyPixels(w.game(), *t)); w.m.set<int>(t->object + 0x18, w.name("moor_Scene")); CHECK(CopyPixels(w.game(), *t).has_value());
    u64 data = 0; w.m.reader()(t->object + 0x148, &data, 8); w.m.set(data + 12, 7); CHECK(!ReadPicture(w.game(), p)); w.m.set(data + 12, 0x33); w.m.set(data, 90000); CHECK(!ReadPicture(w.game(), p));
}
void ReadsPicturesOfTheGraphicsDriver() {
    World w; w.driver = true; const u64 tex = w.texture("moor_Scene", 2048, 0x1ce400); w.show("moor", 7, tex, {w.pin(6, 1, 2, w.texture("Cave", 48, 0x400))}); const auto p = *ReadPlace(w.game(), w.field);
    const auto t = ReadPicture(w.game(), p); CHECK(t && t->bytes == 0x1ce400 && t->width == 2048); if (!t) return; const auto px = CopyPixels(w.game(), *t); CHECK(px && (*px)[0] == 77); const auto pins = ReadPins(w.game(), p); CHECK(pins.size() == 1 && pins[0].picture.bytes == 0x400);
    u64 a = tex + 0x118, v = 0; for (u64 o : {0x10, 0x68}) { w.m.reader()(a, &v, 8); a = v + o; } w.m.reader()(a, &a, 8); // the record
    u64 pool = 0; w.m.reader()(a + 0x18, &pool, 8); w.m.set<u64>(pool + 0x28, 0x5131f9200 + 100); CHECK(!ReadPicture(w.game(), p)); // does not fit into its pool
    w.m.set<u64>(a + 0x18, 0); CHECK(!ReadPicture(w.game(), p));
}
void ReadsPins() {
    World w; auto pins = ReadPins(w.game(), *ReadPlace(w.game(), w.field)); CHECK(pins.size() == 3); if (pins.size() != 3) return;
    CHECK(pins[0].kind == kExit && pins[0].x == 1000 && pins[0].y == -3000 && pins[1].picture.name == "Cave" && pins[1].picture.width == 48 && pins[2].kind == kGoal && pins[2].x == 5000 && pins[2].picture.bytes == 0x1000);
    w.m.set<int>(w.widget + 0x4a8, 1 << 30); CHECK(ReadPins(w.game(), *ReadPlace(w.game(), w.field)).empty());
}
void ReadsTheName() {
    World w; CHECK(ReadAreaName(w.game(), w.field) == "Br\xc3\xa4mble Moor"); w.string16(w.label + 0x20, u"A \U0001F332 B"); CHECK(ReadAreaName(w.game(), w.field) == "A \xf0\x9f\x8c\xb2 B");
    w.m.set<int>(w.label + 0x28, 1 << 20); CHECK(ReadAreaName(w.game(), w.field).empty()); w.m.set<u64>(w.screen + 0x380, 0); CHECK(ReadAreaName(w.game(), w.field).empty());
}
void ReadsTheParty() {
    World w; const Party p = ReadParty(w.game()); CHECK(p.front.size() == 3 && p.reserve.size() == 1); if (p.front.size() != 3 || p.reserve.size() != 1) return;
    CHECK((p.front[0] == Monster{"A name that is longer than usual \u2665", 99, 1480, 1622, 0, 304} && p.front[1] == Monster{"Test Turnip", 2, 29, 44, 11, 21} && p.front[2].name == "Pebble" && p.reserve[0].name == "Bench"));
    w.party({{1, w.monster("Huge", 5, 2000000, 10, 1, 1)}, {2, w.monster("", 5, 1, 10, 1, 1)}, {3, w.monster("Odd", 0, 1, 10, 1, 1)}}, {1, 2, 3, 0, 0, 0, 0, 0}); CHECK(ReadParty(w.game()).front.empty());
    w.m.set(w.team + 8, w.team); CHECK(ReadParty(w.game()).front.empty()); w.m.set<u64>(kMain + 0xa800150, 0); CHECK(ReadParty(w.game()).front.empty());
}
void KeepsTheArrowCalm() {
    const Arrow a{500, 500, 10, 1000}; CHECK(SteadyArrow(std::nullopt, a).at_ms == 1000); CHECK(SteadyArrow(a, {510, 500, 10, 1100}).x == 500); CHECK(SteadyArrow(a, {510, 500, 10, 1300}).x == 510); CHECK(SteadyArrow(a, {500.3, 500, 11, 3000}).at_ms == 1000); CHECK(SteadyArrow(a, {500, 500, 350, 3000}).heading == 350);
}
} // namespace
int main() {
    KnowsWhereThePlayerIs(); ReadsThePlace(); ReadsTheArea(); ReadsExploredGround(); ReadsPictures(); ReadsPicturesOfTheGraphicsDriver(); ReadsPins(); ReadsTheName(); ReadsTheParty(); KeepsTheArrowCalm();
    std::printf(failures ? "reader: %d FAILED\n" : "reader: ok\n", failures); return failures != 0;
}
