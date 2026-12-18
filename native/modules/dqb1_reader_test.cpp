// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the real module, through its exported C ABI, against a made-up game in memory.
#include "dqb1_fake_game.h"
static int checks, failed;
struct Shot { int w{}, h{}; std::vector<u8> px; u32 at(int x, int y) const { const u8* p = &px[(size_t(y) * w + x) * 4]; return p[0] << 16 | p[1] << 8 | p[2]; } };
static bool Load(Run& r, const std::string& key, Shot& s) {
    return r.x->load_image(r.p, &r.g.api, key.c_str(), &s, [](void* o, uint32_t w, uint32_t h, const uint8_t* p, size_t n) { auto& s = *(Shot*)o; s.w = w; s.h = h; s.px.assign(p, p + n); });
}
#define CHECK(x) do { ++checks; if (!(x)) { ++failed; std::printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

int main() {
    const auto* m = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    CHECK(m && !eden_dsmod_get_module(2, EDEN_DSMOD_MODULE_ABI_HASH));
    CHECK(m->supports_build("93A84D948C179001327E3312A9EF7C75") && m->supports_build("93a84d948c179001"));
    CHECK(!m->supports_build("4F3D7E03666AF9B8") && !m->supports_build("93A8") && !m->supports_build(nullptr));

    Game g; Run r(g);
    r.Step(); CHECK(g.ints["dq.ready"] == 1);
    CHECK(g.texts["worn.name0"] == "Item 310" && g.texts["row.name0"] == "Item 406"); // until the names are found
    { const int n = r.Named(100); std::printf("names found after %d samples\n", n); CHECK(n > 0); }
    r.Step();
    CHECK(g.texts["you.name"] == "Tilly" && g.ints["you.hp"] == 30 && g.ints["you.maxhp"] == 35 && g.ints["you.attack"] == 6 && g.ints["you.defense"] == 3);
    CHECK(g.texts["worn.name0"] == "Tin spoon" && g.texts["worn.name5"] == "Odd socks" && g.ints["worn.on1"] == 0 && g.ints["worn.on6"] == 0 && g.ints["worn.on8"] == 0);
    CHECK(g.ints["you.hunger"] == 88 && g.ints["you.hungry"] == 0 && g.ints["you.hplow"] == 0);
    for (const auto& [raw, shown] : {std::pair{6420, 65}, {6400, 64}, {1, 1}, {0, 0}, {10000, 100}}) { g.Set<u16>(Game::Base + 0x1E37C, (u16)raw); r.Step(); CHECK(g.ints["you.hunger"] == shown); }
    g.Set<u16>(Game::Base + 0x1E378, 8); r.Step(); CHECK(g.ints["you.hplow"] == 1); g.Set<u16>(Game::Base + 0x1E378, 30);
    CHECK(g.ints["isle.x"] == 513 && g.ints["isle.y"] == 8 && g.ints["isle.z"] == 90);
    // Gear changes show at once; a place that points at an empty slot is empty.
    g.Wear(6, 0xFFFF); g.Wear(1, 0); g.Wear(8, 9); r.Step(); CHECK(g.ints["worn.on5"] == 0 && g.texts["worn.name1"] == "Odd socks" && g.ints["worn.on7"] == 0);
    g.Wear(6, 0); g.Wear(1, 0xFFFF);

    CHECK(g.ints["carry.used"] == 2 && g.ints["gear.used"] == 2 && g.ints["coffer.used"] == 3 && g.ints["cgear.used"] == 1 && g.ints["coffer.full"] == 0);
    // Two stored stacks add up; the carried one stays its own line; gear counts as pieces, not as wear.
    CHECK(g.ints["list.count"] == 7);
    CHECK(g.texts["row.name0"] == "Paper petals" && g.ints["row.count0"] == 3 && g.ints["row.here0"] == 1);
    CHECK(g.texts["row.name3"] == "Tin spoon" && g.ints["row.count3"] == 1 && g.ints["row.many3"] == 0);
    CHECK(g.texts["row.name4"] == "Paper petals" && g.ints["row.count4"] == 140 && g.ints["row.here4"] == 0);
    CHECK(g.texts["row.name6"] == "Captain's paddle" && g.ints["row.count6"] == 1);

    for (const char c : std::string("PETAL")) CHECK(r.Do("key", c));
    r.Step(); CHECK(g.ints["list.count"] == 2 && g.texts["q.text"] == "PETAL" && g.texts["list.found"] == "2 matches");
    CHECK(r.Do("key", 8) && r.Do("key", 0)); CHECK(!r.Do("key", 8)); CHECK(!r.Do("key", ' ')); CHECK(!r.Do("key", '<'));
    for (const char c : std::string("CAPTAINS P")) r.Do("key", c);
    r.Step(); CHECK(g.ints["list.count"] == 1); r.Do("key", 0);
    const s64 epoch = g.ints["list.epoch"];
    CHECK(r.Do("sort")); r.Step(); CHECK(g.texts["row.name0"] == "Captain's paddle" && g.ints["list.epoch"] != epoch);
    CHECK(r.Do("sort")); r.Step(); CHECK(g.ints["row.count0"] == 140); CHECK(r.Do("sort"));
    CHECK(r.Do("scope", 1)); r.Step(); CHECK(g.ints["list.count"] == 4); CHECK(r.Do("scope", 2)); r.Step(); CHECK(g.ints["list.count"] == 3);
    CHECK(r.Do("scope", 0)); CHECK(!r.Do("scope", 3));
    CHECK(r.Do("group", 9)); r.Step(); CHECK(g.ints["list.count"] == 2 && g.ints["types.close"] == 1); r.Step(30); CHECK(g.ints["types.close"] == 0);
    CHECK(!r.Do("group", 99)); r.Do("group", 0); CHECK(!r.Do("give_item", 1));
    for (const char c : std::string("ZZZ")) r.Do("key", c);
    r.Step(); CHECK(g.ints["list.none"] == 1 && g.ints["list.bare"] == 0); r.Do("key", 0);

    // Everything full: only rows near the scroll position are sent.
    for (int i = 0; i < AllSlots; ++i) g.Item(i, (u16)(600 + i), 5);
    g.scroll = 200; r.Step(12); r.Step(); CHECK(g.ints["coffer.used"] == 192 && g.ints["coffer.full"] == 1 && g.ints["list.count"] == 287 && g.ints["carry.full"] == 1);
    CHECK(g.texts.count("row.name200") && g.texts.count("row.name239") && !g.texts.count("row.name0"));
    g.Item(40, 1999, 3); g.scroll = 30; r.Step(12); r.Step(); CHECK(g.texts["row.name40"] == "Item 1999"); g.scroll = 0; // an id the list does not know
    for (int i = 0; i < AllSlots; ++i) g.Item(i, 0, 0);
    r.Step(12); r.Step(); CHECK(g.ints["list.bare"] == 1 && g.ints["list.none"] == 0);

    // Nonsense while a screen loads is not shown as data, and recovery is automatic.
    g.Set<float>(Game::Base + 0x1E360, NAN); r.Step(30); CHECK(g.ints["dq.ready"] == 1 && g.ints["you.hp"] == 30);
    r.Step(80); CHECK(g.ints["dq.ready"] == 0 && !g.ints.count("you.hp") && g.texts.count("dq.diag"));
    g.Set<float>(Game::Base + 0x1E360, 10.f); r.Step(2); CHECK(g.ints["dq.ready"] == 1);
    g.Set<u64>(Game::Owner + 0x48, 0); r.Step(200); CHECK(g.ints["dq.ready"] == 0); // back at the title
    { Game t; t.Set<u8>(Game::Base + 0x31570, 0); Run q(t); q.Step(50); CHECK(t.ints["dq.ready"] == 0); }   // nobody yet
    { Game t; t.Set<u16>(Game::Base + 0x1E378, 0); Run q(t); q.Step(50); CHECK(t.ints["dq.ready"] == 0); t.Set<u16>(Game::Base + 0x1E378, 5); q.Step(); CHECK(t.ints["dq.ready"] == 1); }
    { Game t; for (auto it = t.pages.begin(); it != t.pages.end();) it = it->first >= (Game::Base & ~0xFFFull) ? t.pages.erase(it) : std::next(it); Run q(t); q.Step(50); CHECK(t.ints["dq.ready"] == 0 && t.writes == 0); }
    CHECK(g.writes == 0);
    for (u32 i = 0; i < ItemCount; ++i) if (ItemGroup[i] >= GroupCount) { CHECK(false); break; }

    // -- the map ---------------------------------------------------------------------------------
    { std::vector<u8> b(BlockBytes), w(WetBytes), p(PlacedBytes); const auto at = [&](int x, int y, int z) -> u8& { return b[y * 1024 + z * 32 + x]; };
      at(3, 0, 4) = 1; at(3, 1, 4) = 2; at(3, 2, 4) = 3; at(3, 3, 4) = 255;   // grass with a tree on it
      at(9, 1, 4) = 2; at(9, 8, 4) = 43; at(9, 12, 4) = 250;                  // a wooden wall under something unseen
      w[512 + (4 * 32 + 20) / 2] = 1; w[512 + (4 * 32 + 23) / 2] = 3 << 4; at(20, 1, 4) = 8; at(23, 1, 4) = 17;
      const u32 things[]{Game::Placed(29, 3, 3, 4), Game::Placed(90, 9, 2, 4)}; p[0] = 2; std::memcpy(&p[4], things, 8);
      const Top t = LookDown(b.data(), w.data(), p.data()); const int r4 = 4 * 32;
      CHECK(t.block[r4 + 3] == 3 && t.height[r4 + 3] == 2 && t.thing[r4 + 3] == Thing::Tree); CHECK(t.block[r4 + 9] == 43 && t.height[r4 + 9] == 8 && t.thing[r4 + 9] == Thing::None); // the table is indoors
      CHECK(t.block[r4 + 5] == 0 && t.wet[r4 + 20] == 1 && t.wet[r4 + 23] == 3 && t.wet[r4 + 21] == 0);
      p[0] = 0xFF; p[1] = 0xFF; CHECK(LookDown(b.data(), w.data(), p.data()).thing[r4 + 3] == Thing::None); }
    { std::vector<u8> head(HeadBytes, 0xFF); Grid q; CHECK(!ParseGrid(head.data(), q)); std::fill(head.begin(), head.end(), u8{0}); CHECK(!ParseGrid(head.data(), q)); }
    { Game t; t.page = "you"; t.Isle(); const float home[3]{448.75f, 3.f, 99.58f}; t.Put(Game::Base + 0x1E360, home, 12); Run q(t); q.Step(40); t.page = "map"; q.Step(60);
      CHECK(t.ints["map.on"] == 1 && t.ints["map.off"] == 0);
      const std::string first = t.texts["map.next"]; CHECK(first.starts_with("module:dqb1:map/") && t.texts["map.src"].empty()); // shown only once drawn
      Shot s; CHECK(Load(q, first, s) && s.w == s.h && s.w >= 600 && s.w <= 2048); q.Step(60); CHECK(t.texts["map.src"] == first); CHECK(!Load(q, "module:dqb1:other", s));
      bool opaque = true; for (size_t i = 3; i < s.px.size(); i += 4) opaque &= s.px[i] == 255; CHECK(opaque);
      // The builder is at 448.75, 99.58: square 1216.75, 867.58 of the world. The land runs from 1184 to 1247 and 832 to 895.
      const int side = 64 + 2 * 14 < 96 ? 96 : 92, x0 = 1216 - side / 2, z0 = 864 - side / 2, px = s.w / side; const double k = 1000.0 / side;
      CHECK(px * side == s.w); CHECK(std::abs(t.floats["map.me_x"] - (1216.75 - x0) * k) < 0.2 && std::abs(t.floats["map.me_y"] - (1000 - (867.58 - z0) * k)) < 0.2);
      CHECK(t.ints["map.x0"] >= 0 && t.ints["map.x1"] <= 1000 && t.ints["map.x0"] < t.floats["map.me_x"] && t.floats["map.me_x"] < t.ints["map.x1"]);
      const auto look = [&](int bx, int bz) { return s.at((bx - x0) * px + px / 2, (bz - z0) * px + px / 2); };
      const auto green = [](u32 c) { return (int)(c >> 8 & 255) > (int)(c >> 16) && (c >> 8 & 255) > (c & 255); }; const auto blue = [](u32 c) { return (c & 255) > (c >> 8 & 255) && (c & 255) > (c >> 16); };
      CHECK(green(look(1230, 870)) && green(look(1190, 840)) && blue(look(1185, 850)) && blue(look(1175, 850)) && blue(look(1260, 870)));
      // Nothing changed: nothing is redrawn. A new block: a new picture, and the old one stays up until it is drawn.
      q.Step(600); CHECK(t.texts["map.next"] == first);
      t.Block(1230, 3, 870, 94); t.Block(1230, 4, 870, 94); q.Step(200); const std::string second = t.texts["map.next"]; CHECK(second != first && t.texts["map.src"] == first);
      CHECK(Load(q, second, s)); q.Step(60); CHECK(t.texts["map.src"] == second); const u32 red = look(1230, 870); CHECK((red >> 16) > 2 * (red >> 8 & 255)); CHECK(green(look(1234, 874)));
      // Building on another island is no reason to redraw this one; going there is.
      t.Block(1350, 3, 840, 94); q.Step(400); CHECK(t.texts["map.next"] == second);
      const float there[3]{592.f, 3.f, 80.f}; t.Put(Game::Base + 0x1E360, there, 12); q.Step(200); const std::string third = t.texts["map.next"]; CHECK(third != second && Load(q, third, s)); q.Step(60); CHECK(t.texts["map.src"] == third && t.ints["map.on"] == 1);
      // Out at sea, the last island stays. A chapter being swapped: no map, and it comes back by itself.
      const float sea[3]{0.f, 3.f, 0.f}; t.Put(Game::Base + 0x1E360, sea, 12); q.Step(200); CHECK(t.texts["map.next"] == third && t.ints["map.on"] == 1);
      t.Set<u32>(Game::Data + 0x1204, 0); q.Step(60); CHECK(t.ints["map.on"] == 0 && t.ints["map.off"] == 1 && t.ints["dq.ready"] == 1);
      t.Set<u32>(Game::Data + 0x1204, 6); t.Put(Game::Base + 0x1E360, there, 12); q.Step(200); CHECK(t.ints["map.on"] == 1);
      t.Set<u64>(Game::WorldAt + 0x140, 0x7000000000ull); q.Step(60); CHECK(t.ints["map.on"] == 0); CHECK(t.writes == 0); }
    { Game t; t.page = "map"; Run q(t); q.Step(60); CHECK(t.ints["map.on"] == 0 && t.ints["map.off"] == 1); } // a world that cannot be found

    // -- the names ------------------------------------------------------------------------------
    { const Names& names = ((Reader*)r.p)->ItemNames();
      CHECK(names.Of(404) == "\xC3\x89" "clair crumbs" && names.Of(408) == "Made-up " + std::to_string(ItemText[408]));
      CHECK(names.Of(405) == "Item 405" && names.Of(407) == "Item 407");        // letters the font does not have, and no name
      CHECK(names.Of(0) == "Item 0" && names.Of(60000) == "Item 60000");
      std::array<Slot, AllSlots> slots{}; slots[3] = {404, 1}; Filter f; f.query = "ECLAIR"; CHECK(BuildRows(slots, f, names).size() == 1); }
    { Game t; t.Set<u32>(Game::Words + 0x40 + 4 * 1234, 5); // damaged: the rows are out of order
      Run q(t); CHECK(q.Named(2000) == -1 && t.texts["worn.name0"] == "Item 310" && t.ints["you.hp"] == 30);
      t.Set<u32>(Game::Words + 0x40 + 4 * 1234, 1234); CHECK(q.Named(3000) > 0); q.Step(); CHECK(t.texts["worn.name0"] == "Tin spoon"); }
    for (const u32 wild : {0u, 0x1FFFFFu, 0x7FFFFFFFu, 0xFFFFFFFFu}) { // an offset to nowhere, in an otherwise good table
      Game t; t.Set<u32>(Game::Words + 0x40 + 1912 * 4 + 36 * 77, wild);
      Run q(t); CHECK(q.Named(1500) == -1 && t.ints["dq.ready"] == 1); }
    { Game t; t.pages.erase((Game::Words + 0x20000) & ~0xFFFull); // part of the text not readable
      Run q(t); CHECK(q.Named(1500) == -1 && t.writes == 0); }
    std::printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
