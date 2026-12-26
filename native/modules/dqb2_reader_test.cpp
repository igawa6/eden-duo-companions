// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the real module, through its exported C ABI, against a made-up game in memory.
#include "dqb2_fake_game.h"
static int checks, failed;
struct Shot { int w{}, h{}; std::vector<u8> px; u32 at(int x, int y) const { const u8* p = &px[(size_t(y) * w + x) * 4]; return p[0] << 16 | p[1] << 8 | p[2]; } };
static bool Load(Run& r, const std::string& key, Shot& s) {
    return r.x->load_image(r.p, &r.g.api, key.c_str(), &s, [](void* o, uint32_t w, uint32_t h, const uint8_t* p, size_t n) { auto& s = *(Shot*)o; s.w = w; s.h = h; s.px.assign(p, p + n); });
}
#define CHECK(x) do { ++checks; if (!(x)) { ++failed; std::printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

int main() {
    const auto* m = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    CHECK(m && !eden_dsmod_get_module(2, EDEN_DSMOD_MODULE_ABI_HASH));
    CHECK(m->supports_build("4F3D7E03666AF9B8000000000000000000000000000000000000000000000000"));
    CHECK(m->supports_build("4f3d7e03666af9b8"));
    CHECK(!m->supports_build("687753C332CFFF53") && // an earlier build, never tried
          !m->supports_build("4F3D7E03666AF9B9") && !m->supports_build("4F3D") && !m->supports_build(nullptr));

    { // Found wherever this build keeps it, including an address shifted by the Android CPU mode.
        for (const u64 g : {0x13E1F88ull, 0x13DC3F8ull, 0x13E5550ull, 0x1400008ull, 0x14A0010ull}) {
            Game game(g); Run r(game);
            const int n = r.Until(4000);
            std::printf("main+0x%llX found after %d frames (%.1f s)\n", (unsigned long long)g, n, n / 60.0);
            CHECK(n > 0 && ((Reader*)r.p)->SlotOffset() == g);
            CHECK(game.writes == 0);
        }
    }
    { // HP can stand above the base maximum (31 of 28 on a Thor, from a bonus): still the player.
        Game t(0x13E1F88); t.Set<u16>(Game::Base + 0x954C4, 31); t.Set<u16>(Game::Base + 0x954C6, 28);
        Run q(t); CHECK(q.Until(600) > 0); q.Step();
        CHECK(t.ints["dq.ready"] == 1 && t.ints["you.hp"] == 31 && t.ints["you.maxhp"] == 31);
    }
    { // No health at all is still not taken for the player.
        Game t(0x13E1F88); t.Set<u16>(Game::Base + 0x954C4, 0);
        Run q(t); CHECK(q.Until(600) <= 0);
    }
    Game g(0x13E5550);
    Run r(g);
    CHECK(r.Until(600) > 0);
    CHECK(g.texts["gear.weapon"] == "Item 312" && g.texts["row.name0"] == "Item 2"); // until the names are found
    { const int n = r.Named(600); std::printf("names found after %d samples\n", n); CHECK(n > 0); }
    r.Step();
    CHECK(g.ints["you.hp"] == 123 && g.ints["you.maxhp"] == 150 && g.ints["you.hunger"] == 88);
    // The game rounds hunger up: seen on a Thor as 65% where the nearest whole number is 64.
    for (const auto& [raw, shown] : {std::pair{6420, 65}, {6400, 64}, {6401, 65}, {1, 1}, {0, 0}, {10000, 100}}) {
        g.Set<u16>(Game::Base + 0x954CC, (u16)raw); r.Step(); CHECK(g.ints["you.hunger"] == shown);
    }
    g.Set<u16>(Game::Base + 0x954CC, 8730);
    CHECK(g.ints["you.attack"] == 142 && g.ints["you.defense"] == 87 && g.ints["you.exp"] == 45210);
    CHECK(g.texts["you.name"] == "Tilly" && g.ints["you.level"] == 23 && g.ints["you.levelled"] == 1);
    CHECK(g.texts["gear.weapon"] == "Captain's Paddle" && g.texts["gear.shield"] == "Nothing");
    CHECK(g.ints["isle.hearts"] == 2345 && g.ints["isle.day"] == 45 && g.ints["isle.z"] == -88);
    CHECK(g.ints["carry.used"] == 2 && g.ints["bag.used"] == 4 && g.ints["bag.free"] == 416);

    // Two stacks in the bag add up; the carried one stays its own line.
    CHECK(g.ints["list.count"] == 5);
    CHECK(g.texts["row.name0"] == "Blue Testberry" && g.ints["row.count0"] == 12 && g.ints["row.here0"] == 1);
    CHECK(g.texts["row.name2"] == "Blue Testberry" && g.ints["row.count2"] == 1034 && g.ints["row.here2"] == 0);
    CHECK(g.texts["row.name3"] == "Ant Farm of the Builder" && g.texts["row.name4"] == "Crate of Odds");

    // Live level: gained after the save, read from the byte the save identified.
    g.Set<u16>(Game::Base + 0x9560C, 24); g.Set<u16>(Game::Base + 0xB8E100, 350); // a new level, and a shield put on
    r.Step(2); CHECK(g.ints["you.level"] == 24 && g.texts["gear.shield"] == "Saucepan Lid");

    // Search, types, sort, scope.
    for (const char c : std::string("BERRY")) CHECK(r.Do("key", c));
    r.Step(); CHECK(g.ints["list.count"] == 2 && g.texts["q.text"] == "BERRY" && g.texts["list.found"] == "2 matches");
    g.page = "search"; r.Step(); CHECK(g.texts.count("row.name0")); g.page = "bag";
    CHECK(r.Do("key", 8) && r.Do("key", 0)); CHECK(!r.Do("key", 8)); CHECK(!r.Do("key", ' ')); CHECK(!r.Do("key", '<'));
    for (const char c : std::string("CAPTAINS P")) r.Do("key", c);
    r.Step(); CHECK(g.ints["list.count"] == 1 && g.texts["row.name0"] == "Captain's Paddle");
    r.Do("key", 0);
    const s64 epoch = g.ints["list.epoch"];
    CHECK(r.Do("sort")); r.Step(); CHECK(g.texts["row.name0"] == "Ant Farm of the Builder" && g.ints["list.epoch"] != epoch);
    CHECK(r.Do("sort")); r.Step(); CHECK(g.ints["row.count0"] == 1034);
    CHECK(r.Do("sort")); CHECK(r.Do("scope", 1)); r.Step(); CHECK(g.ints["list.count"] == 2);
    CHECK(r.Do("scope", 2)); r.Step(); CHECK(g.ints["list.count"] == 3); CHECK(r.Do("scope", 0)); CHECK(!r.Do("scope", 3));
    CHECK(r.Do("group", 9)); r.Step(); CHECK(g.ints["list.count"] == 1 && g.texts["row.name0"] == "Captain's Paddle");
    CHECK(g.ints["types.close"] == 1); r.Step(30); CHECK(g.ints["types.close"] == 0); // the type page closes itself once
    CHECK(!r.Do("group", 99)); r.Do("group", 0); CHECK(!r.Do("give_item", 1));

    // Nothing matching a filter and owning nothing at all are told apart.
    CHECK(g.ints["list.none"] == 0 && g.ints["list.bare"] == 0);
    for (const char c : std::string("ZZZ")) r.Do("key", c);
    r.Step(); CHECK(g.ints["list.none"] == 1 && g.ints["list.bare"] == 0); r.Do("key", 0);
    for (const int i : {0, 1, 16, 17, 400, 434}) g.Item(i, 0, 0);
    r.Step(12); r.Step(); CHECK(g.ints["list.none"] == 0 && g.ints["list.bare"] == 1 && g.ints["bag.used"] == 0);
    g.Item(0, 2, 12); g.Item(1, 312, 1); g.Item(16, 2, 999); g.Item(17, 2, 35); g.Item(400, 1654, 1); g.Item(434, 121, 4); r.Step(12);

    // A full bag: only rows near the scroll position are sent.
    for (int i = 15; i < 435; ++i) g.Item(i, (u16)(400 + i), 5);
    g.scroll = 200; r.Step(12); r.Step();
    CHECK(g.ints["bag.used"] == 420 && g.ints["bag.full"] == 1 && g.ints["list.count"] == 422);
    CHECK(g.texts.count("row.name200") && g.texts.count("row.name239") && !g.texts.count("row.name0"));
    g.scroll = 0;

    // Nonsense while a screen loads is not shown as data, and recovery is automatic.
    g.Set<float>(Game::Base + 0x7E57C8, NAN); r.Step(30); CHECK(g.ints["dq.ready"] == 1 && g.ints["you.hp"] == 123);
    r.Step(80); CHECK(g.ints["dq.ready"] == 0 && !g.ints.count("you.hp") && g.texts.count("dq.diag"));
    g.Set<float>(Game::Base + 0x7E57C8, 10.f); CHECK(r.Until(600) > 0);
    // The game frees everything (back to the title).
    for (auto it = g.pages.begin(); it != g.pages.end();) it = it->first >= Game::Base && it->first < Game::Battle ? g.pages.erase(it) : std::next(it);
    r.Step(200); CHECK(g.ints["dq.ready"] == 0);
    CHECK(g.writes == 0);

    { Game t(0x13E5550); // at the title: zeroed data must not look like a builder
      for (auto& [a, b] : t.pages) if (a >= Game::Base && a < Game::Battle) std::fill(b.begin(), b.end(), 0);
      Run q(t); CHECK(q.Until(3000) == -1); }
    { Game t(0x13E5550); Run q(t); q.Until(600); CHECK(t.texts["you.name"] == "Tilly" && t.ints["you.attack"] == 142); t.Set<u8>(Game::Base + 0xA5, 0); q.Step(); CHECK(t.texts["you.name"] == "Builder"); }
    { Game t(0x13E5550); for (int i : {0, 1, 16, 17, 400, 434}) t.Item(i, 0, 0); // an empty bag: what is worn, kept just after it, is not taken for its contents
      Run q(t); CHECK(q.Until(600) > 0); q.Step(12); CHECK(t.ints["list.bare"] == 1); t.Item(0, 2, 3); q.Step(12); CHECK(t.ints["carry.used"] == 1); }
    { std::array<Slot, AllSlots> slots{}; slots[3] = {365, 1}; slots[4] = {13, 1}; Filter f; const Names& names = ((Reader*)r.p)->ItemNames();
      for (const char* q : {"QUILTED ARMOR", "ARMOR", "ARMOUR", "QUILT", "CREME"}) { f.query = q; CHECK(BuildRows(slots, f, names).size() == 1); }
      f.query = "ARMORS"; CHECK(BuildRows(slots, f, names).empty()); }
    // -- the names ------------------------------------------------------------------------------
    { const Names& names = ((Reader*)r.p)->ItemNames();
      CHECK(names.Of(13) == "Cr\xC3\xA8me Pebble" && names.Of(14) == "Made-up " + std::to_string(ItemText[14]));
      CHECK(names.Of(16) == "Item 16");                                       // letters the font does not have
      CHECK(names.Of(0) == "Item 0" && names.Of(60000) == "Item 60000"); }
    { Game t(0x13E5550); t.Set<u32>(Game::Words + 0x40 + 4 * 1234, 5); // damaged: the rows are out of order
      Run q(t); CHECK(q.Until(600) > 0 && q.Named(2000) == -1 && t.texts["gear.weapon"] == "Item 312" && t.ints["you.hp"] == 123);
      t.Set<u32>(Game::Words + 0x40 + 4 * 1234, 1234); CHECK(q.Named(3000) > 0); q.Step(); CHECK(t.texts["gear.weapon"] == "Captain's Paddle"); }
    for (const u32 wild : {0u, 0x1FFFFFu, 0x7FFFFFFFu, 0xFFFFFFFFu}) { // an offset to nowhere, in an otherwise good table
      Game t(0x13E5550); t.Set<u32>(Game::Words + 0x40 + 3001 * 4 + 52 * 77 + 48, wild);
      Run q(t); CHECK(q.Until(600) > 0 && q.Named(1500) == -1 && t.ints["dq.ready"] == 1); }
    { Game t(0x13E5550); t.pages.erase((Game::Words + 0x60000) & ~0xFFFull); // part of the text not readable
      Run q(t); CHECK(q.Until(600) > 0 && q.Named(1500) == -1 && t.writes == 0); }
    // -- the map ---------------------------------------------------------------------------------
    { const Tile a = Decode(0), b = Decode((5 * 11 + 1 + 1) | 0x8000), c = Decode((9 * 11 + 1) | 0x4000), d = Decode(200 * 11 + 1), e = Decode(0x3FFF);
      CHECK(!a.seen && a.kind == 0 && a.deco == Deco::None); CHECK(b.seen && b.kind == 5 && b.deco == Deco::Trees);
      CHECK(!c.seen && c.kind == 9 && c.deco == Deco::Hill); CHECK(IsWater(d.kind) && !IsWater(b.kind)); CHECK(IsWater(e.kind)); }
    { const Tiles isle = Game::Isle(), none{}; const MapView v = FitView(isle);
      CHECK(v.x <= 94 && v.x + v.side >= 166 && v.y <= 60 && v.y + v.side >= 136 && v.side < 110); // the whole island and what was seen of the sea, with a margin
      CHECK(LooksLikeMap(isle) && !LooksLikeMap(none) && FitView(none).side == MapSide);
      Tiles junk; std::mt19937 q(3); for (u16& t : junk) t = (u16)q(); CHECK(!LooksLikeMap(junk));
      const Picture p = PaintMap(isle, v); CHECK(p.side % v.side == 0 && p.side <= 1600 && p.rgba.size() == size_t(p.side) * p.side * 4);
      bool opaque = true; for (size_t i = 3; i < p.rgba.size(); i += 4) opaque &= p.rgba[i] == 255; CHECK(opaque); }
    { Game t(0x13E5550); t.page = "map"; const float at[3]{-100, 20, -300}; t.Put(Game::Base + 0x954B0, at, 12); // square 115.5, 90.5
      t.Isle(0, 1, Game::Isle()); Run q(t); CHECK(q.Until(600) > 0); q.Step(70);
      CHECK(t.ints["map.on"] == 1 && t.ints["map.off"] == 0);
      const std::string first = t.texts["map.next"]; CHECK(first.starts_with("module:dqb2:map/") && t.texts["map.src"].empty()); // shown only once drawn
      Shot s; CHECK(Load(q, first, s) && s.w == s.h && s.w > 500); q.Step(60); CHECK(t.texts["map.src"] == first);
      CHECK(!Load(q, "module:dqb2:other", s));
      const MapView v = FitView(Game::Isle()); const double k = 1000.0 / v.side;
      CHECK(std::abs(t.floats["map.me_x"] - (115.5 - v.x) * k) < 0.01 && std::abs(t.floats["map.me_y"] - (1000 - (90.5 - v.y) * k)) < 0.01);
      CHECK(t.ints["map.x0"] >= 0 && t.ints["map.x1"] <= 1000 && t.ints["map.x0"] < t.floats["map.me_x"] && t.floats["map.me_x"] < t.ints["map.x1"]);
      CHECK(t.ints["map.y0"] < t.floats["map.me_y"] && t.floats["map.me_y"] < t.ints["map.y1"]);
      // More of the island seen: a new picture, and the old one stays up until it is drawn.
      t.Isle(0, 1, Game::Isle(60)); q.Step(70); const std::string second = t.texts["map.next"]; CHECK(second != first && t.texts["map.src"] == first);
      q.Step(200); CHECK(t.texts["map.src"] == first && t.texts["map.next"] == second); CHECK(Load(q, second, s)); q.Step(60); CHECK(t.texts["map.src"] == second);
      q.Step(200); CHECK(t.texts["map.next"] == second); // nothing changed, nothing redrawn
      // Another island, and one the number is wrong for.
      t.Isle(1, 2, Game::Isle(50)); q.Step(70); CHECK(t.texts["map.next"] != second);
      Tiles blank{}; t.Isle(1, 2, blank); q.Step(70); CHECK(t.ints["map.on"] == 1); // number says 2, but only map 1 knows this spot
      t.Isle(0, 77, blank); q.Step(70); CHECK(t.ints["map.on"] == 0 && t.ints["map.off"] == 1 && t.ints["dq.ready"] == 1); // a place with no map
      CHECK(t.writes == 0); }
    for (u32 i = 0; i < ItemCount; ++i) if (ItemGroup[i] >= GroupCount) { CHECK(false); break; }
    std::printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
