// SPDX-License-Identifier: GPL-3.0-or-later
// The whole module on the made-up game: what it publishes, tick by tick, and the pictures it hands out.
#define DQMWW_TEST
#include "dqmww_fake_game.h"

#include "01000F1021FB0000.cpp"

namespace {
struct Host {
    World w;
    EdenDsmodHostApi api{};
    EdenDsmodHostExtensions extra{};
    std::map<std::string, std::int64_t> ints;
    std::map<std::string, double> reals;
    std::map<std::string, std::string> texts;
    int reads = 0, decodes = 0;
    std::uint32_t margin = 0; ///< empty columns left and right of the area
    Image got;
    void* it;
    Host() {
        api.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION; api.struct_size = sizeof api; api.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH; api.title_id = TitleId; api.main_base = kMain; api.userdata = this;
        api.read_memory = [](void* u, std::uint64_t a, void* o, std::size_t n) -> EdenDsmodBool { auto& h = *static_cast<Host*>(u); ++h.reads; return h.w.m.reader()(a, o, n); };
        api.publish_i64 = [](void* u, const char* k, std::int64_t v) { static_cast<Host*>(u)->ints[k] = v; };
        api.publish_f64 = [](void* u, const char* k, double v) { static_cast<Host*>(u)->reals[k] = v; };
        api.publish_text = [](void* u, const char* k, const char* v) { static_cast<Host*>(u)->texts[k] = v; };
        extra.userdata = this;
        extra.decode_astc = [](void* u, std::uint32_t wide, std::uint32_t high, std::uint32_t, std::uint32_t, const std::uint8_t*, std::size_t, std::uint8_t* out, std::size_t n) -> EdenDsmodBool { ++static_cast<Host*>(u)->decodes; std::memset(out, 200, n); auto& h = *static_cast<Host*>(u); if (h.margin) for (std::size_t i = 0; i < n / 4; ++i) if (i % wide < h.margin || i % wide >= wide - h.margin) out[4 * i + 3] = 0; return n == std::size_t{wide} * high * 4; };
        it = Api.create(&api, "0AB1F8E1ADFA54161A7E"); if (it) Extensions.configure(it, &extra);
    }
    ~Host() { Api.destroy(it); }
    void tick(u64 ms) { test_clock += ms; ints.clear(); reals.clear(); texts.clear(); reads = 0; Api.sample(it, &api); }
    bool load(const std::string& key) { got = {}; return Extensions.load_image(it, &api, key.c_str(), this, [](void* u, std::uint32_t wide, std::uint32_t high, const std::uint8_t* p, std::size_t n) { static_cast<Host*>(u)->got = Image{wide, high, {p, p + n}}; }); }
    void settle() { for (int i = 0; i < 12; ++i) tick(110); }
};
const std::string None_ = "file:img/none.png";

void ShowsThePlace() {
    Host h; CHECK(h.it); if (!h.it) return; h.tick(500);
    CHECK(h.ints["ww.ready"] == 1 && h.texts["area.name"] == "Br\xc3\xa4mble Moor" && h.ints["map.on"] == 1 && h.ints["map.off"] == 0 && h.texts["t5"] == None_); // nothing of the last area may stay up while the new one loads
    h.settle(); int on = 0; for (int i = 0; i < 16; ++i) on += h.texts["t" + std::to_string(i)].starts_with("module:tile/"); CHECK(on >= 2 && on <= 4 && h.texts["t6"].starts_with("module:tile/") && h.texts["t15"] == None_); // squares 50..53 x 40..45, seen 5 squares around
    CHECK(std::abs(h.reals["map.me_x"] - 525) < .01 && std::abs(h.reals["map.me_y"] - 575) < .01 && h.reals["map.me_dir"] == 137); // x (1200 - 200) / 40000, y runs up on the page
    CHECK(h.reals["map.x0"] >= 0 && h.reals["map.x0"] < 480 && h.reals["map.x1"] > 560 && h.reals["map.y0"] < h.reals["map.y1"]);
    CHECK(h.ints["big.n"] == 0 && h.ints["front.n"] == 3 && h.ints["rest.n"] == 1 && h.texts["m1.name"] == "Test Turnip" && h.texts["m1.lv"] == "Lv 2" && h.texts["m1.hpt"] == "29 / 44" && h.texts["m1.hps"] == "29" && h.ints["m1.mpm"] == 21 && h.texts["r0.name"] == "Bench");
    h.tick(16); CHECK(h.reads == 0 && h.ints["ww.ready"] == 1 && h.texts["t6"].starts_with("module:tile/")); // between two readings everything stays up and nothing is read
}
void ShowsPinsOnlyOnUncoveredGround() {
    Host h; h.settle(); CHECK(h.ints["pins"] == 1 && h.texts["n0.pic"] == "file:img/exit.png" && std::abs(h.reals["n0.x"] - 520) < .01 && std::abs(h.reals["n0.y"] - 565) < .01); // the cave lies in the dark
    CHECK(h.ints["goals"] == 1 && h.texts["g0.pic"].starts_with("module:pin/") && h.texts["g0.pic"].ends_with("/Flag") && std::abs(h.reals["g0.x"] - 620) < .01); // the goal shows anyway, as on the game's own map
    CHECK(h.load(h.texts["g0.pic"]) && h.got.width == 96 && h.got.height == 96); CHECK(!h.load("module:pin/0/Nobody") && !h.load("module:pin/") && !h.load("module:other/1") && !h.load("module:tile/x"));
    h.w.show("moor", 7, h.w.map_texture, {h.w.pin(6, -9000, 100, h.w.texture("Cave", 48, 0x400))}); h.settle(); CHECK(h.ints["pins"] == 0 && h.ints["goals"] == 0);
    h.w.explore({{7, std::string(10000, '1')}}); h.settle(); CHECK(h.ints["pins"] == 1 && h.texts["n0.pic"].ends_with("/Cave"));
}
void HandsOutTiles() {
    Host h; h.settle(); const std::string key = h.texts["t6"]; CHECK(h.load(key) && h.got.width == 512 && h.got.height == 512 && h.decodes > 1); const int first = h.decodes; // tile 6: squares 50..74 x 25..49
    const auto alpha = [&](int x, int y) { return h.got.rgba[std::size_t(y * 512 + x) * 4 + 3]; }; CHECK(alpha(30, 400) == 200 && alpha(500, 10) == 0);
    CHECK(h.load(h.texts["t5"]) && h.decodes == first); // the area is decoded once
    h.w.spots[3070] = '1'; h.w.explore({{7, h.w.spots}}); h.settle(); CHECK(h.texts["t6"] != key && h.load(h.texts["t6"]) && alpha(480, 110) == 200 && h.decodes == first); // walked on: new tile, same area
    const std::string old = h.texts["t6"]; h.w.show("keep", 8, h.w.texture("keep_Scene", 2048, 0x1ce400), {}); h.tick(110); CHECK(h.texts["t6"] == None_); h.settle(); CHECK(h.texts["t0"].starts_with("module:tile/") && h.texts["t6"] != old && h.texts["t15"].starts_with("module:tile/")); // no fog here
    CHECK(h.load(h.texts["t15"]) && alpha(0, 0) == 200); CHECK(!h.load(old)); // the last area is gone
}
void FitsASmallPlaceWithoutFog() {
    Host h; h.margin = 768; h.w.show("keep", 8, h.w.map_texture, {}); h.settle(); CHECK(h.reals["map.x0"] == 0 && h.reals["map.x1"] == 1000); const auto views = h.ints["map.view"]; CHECK(views > 0); h.settle(); CHECK(h.ints["map.view"] == views); CHECK(h.load(h.texts["t5"])); h.settle(); // known once the picture is decoded
    CHECK(h.ints["map.view"] == views + 1); // the app redraws for this number, not for a new view
    CHECK(std::abs(h.reals["map.x0"] - 375) < 1 && std::abs(h.reals["map.x1"] - 625) < 1 && h.reals["map.y0"] == 0 && h.reals["map.y1"] == 1000);
}
void AsksAgainAfterAFailure() {
    Host h; h.settle(); const std::string key = h.texts["t6"]; h.w.m.set<int>(h.w.map_texture + 0x18, h.w.name("Gone")); CHECK(!h.load(key)); h.w.m.set<int>(h.w.map_texture + 0x18, h.w.name("moor_Scene")); h.settle(); h.settle(); CHECK(h.texts["t6"] != key && h.load(h.texts["t6"]));
}
void KeepsTheMapThroughABattle() {
    Host h; h.settle(); const std::string tile = h.texts["t6"]; h.w.level({"PL_x_C", "L_Battle_C"}); h.w.m.set<u64>(h.w.screen + 0x358, 0);
    for (int i = 0; i < 400; ++i) h.tick(110); CHECK(h.ints["ww.ready"] == 1 && h.texts["t6"] == tile && h.ints["front.n"] == 3 && h.reals["map.me_x"] == 525 && h.texts["area.name"] == "Br\xc3\xa4mble Moor");
    h.w.m.set(h.w.screen + 0x358, h.w.minimap); h.w.level({"L_Field_C"}); h.settle(); CHECK(h.texts["t6"] == tile); // back in the same place: the same pictures
    h.w.level({"L_MainMenu_C"}); h.tick(110); CHECK(h.ints["ww.ready"] == 1); h.settle(); CHECK(h.ints["ww.ready"] == 0 && !h.texts.contains("t6"));
    h.w.level({"L_Field_C"}); h.settle(); CHECK(h.ints["ww.ready"] == 1);
}
void WaitsWhenNothingCanBeRead() {
    Host h; h.w.level({"L_MainMenu_C"}); h.settle(); CHECK(h.ints["ww.ready"] == 0); h.w.level({"L_Field_C"}); h.settle(); CHECK(h.ints["ww.ready"] == 1);
    h.w.m.set<u64>(kMain + 0xa7ff870, 0); h.settle(); CHECK(h.ints["ww.ready"] == 1); for (int i = 0; i < 120; ++i) h.tick(110); CHECK(h.ints["ww.ready"] == 0 && !h.texts["ww.diag"].empty());
}
void SaysWhenThereIsNoMap() {
    Host h; h.w.show("nowhere", 8, h.w.map_texture, {}); h.settle(); CHECK(h.ints["map.off"] == 0); h.settle(); h.settle(); CHECK(h.ints["ww.ready"] == 1 && h.ints["map.on"] == 0 && h.ints["map.off"] == 1 && h.ints["front.n"] == 3 && !h.texts.contains("t6"));
}
void UsesBigCardsWithoutReserves() {
    Host h; h.w.party({{1, h.w.monster("Solo", 2, 1, 44, 0, 0)}}, {1, 0, 0, 0, 0, 0, 0, 0}); h.settle(); CHECK(h.ints["big.n"] == 1 && h.ints["front.n"] == 0 && h.ints["rest.n"] == 0 && h.texts["m0.name"] == "Solo" && h.ints["m0.mpm"] == 1);
}
void OnlyTheTestedBuild() {
    CHECK(Api.supports_build("0AB1F8E1ADFA54160000000000000000")); CHECK(Api.supports_build("0ab1f8e1adfa5416")); CHECK(!Api.supports_build("0AB1F8E1ADFA5417")); CHECK(!Api.supports_build("0AB1")); CHECK(!Api.supports_build(nullptr));
}
} // namespace
int main() {
    ShowsThePlace(); ShowsPinsOnlyOnUncoveredGround(); HandsOutTiles(); FitsASmallPlaceWithoutFog(); AsksAgainAfterAFailure(); KeepsTheMapThroughABattle(); WaitsWhenNothingCanBeRead(); SaysWhenThereIsNoMap(); UsesBigCardsWithoutReserves(); OnlyTheTestedBuild();
    std::printf(failures ? "module: %d FAILED\n" : "module: ok\n", failures); return failures != 0;
}
