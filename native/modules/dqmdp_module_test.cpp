// SPDX-License-Identifier: GPL-3.0-or-later
// The whole module on the made-up game: what it publishes, tick by tick.
#define DQMDP_TEST
#include "dqmdp_fake_game.h"

#include "0100A77018EA0000.cpp"

namespace {
struct Host {
    World w;
    EdenDsmodHostApi api{};
    std::map<std::string, std::int64_t> ints;
    std::map<std::string, double> reals;
    std::map<std::string, std::string> texts;
    int reads = 0;
    void* it;
    Host() {
        api.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION; api.struct_size = sizeof api; api.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH; api.title_id = TitleId; api.main_base = kMain; api.userdata = this;
        api.read_memory = [](void* u, std::uint64_t a, void* o, std::size_t n) -> EdenDsmodBool { auto& h = *static_cast<Host*>(u); ++h.reads; return h.w.m.reader()(a, o, n); };
        api.publish_i64 = [](void* u, const char* k, std::int64_t v) { static_cast<Host*>(u)->ints[k] = v; };
        api.publish_f64 = [](void* u, const char* k, double v) { static_cast<Host*>(u)->reals[k] = v; };
        api.publish_text = [](void* u, const char* k, const char* v) { static_cast<Host*>(u)->texts[k] = v; };
        api.read_romfs = [](void*, const char*, std::uint64_t, void*, std::size_t) -> std::size_t { return 0; };
        it = Api.create(&api, "99C5DEFFA2A401BA0000");
    }
    ~Host() { Api.destroy(it); }
    void tick(u64 ms) { test_clock += ms; ints.clear(); reals.clear(); texts.clear(); reads = 0; Api.sample(it, &api); }
};
void ShowsThePlace() {
    Host h; CHECK(h.it); if (!h.it) return; h.tick(500);
    CHECK(h.ints["dqm.ready"] == 1 && h.texts["area.name"] == "Pl\xc3\xa4ins" && h.ints["season.is2"] == 1 && h.ints["season.is0"] == 0 && h.texts["season.clock"] == "4:50" && h.ints["season.runs"] == 1);
    CHECK(h.ints["map.on"] == 1 && h.texts["map.src"].starts_with("module:map/11/2/0/") && h.texts["map.src"].size() < 4000);
    CHECK(std::abs(h.reals["map.me_x"] - ((35.76 + 92) / 1.024 + 500)) < .2 && std::abs(h.reals["map.me_y"] - ((96.85 - 340) / 1.024 + 500)) < .2 && h.reals["map.me_dir"] == 257);
    CHECK(h.reals["map.x0"] >= 0 && h.reals["map.x0"] < h.reals["map.me_x"] && h.reals["map.me_x"] < h.reals["map.x1"] && h.reals["map.y0"] < h.reals["map.me_y"] && h.reals["map.me_y"] < h.reals["map.y1"]);
    CHECK(h.ints["party.n"] == 2 && h.texts["m0.name"] == "Test Turnip" && h.texts["m0.lv"] == "Lv 2" && h.texts["m0.hpt"] == "29 / 44" && h.texts["m1.lv"].empty() && h.ints["m1.mpm"] == 9);
    h.tick(16); CHECK(h.reads == 0 && h.ints["dqm.ready"] == 1 && h.ints["party.n"] == 2 && h.texts["map.src"].size() > 20); // between two readings everything stays up and nothing is read
}
void KeepsTheMapThroughLoading() {
    Host h; h.tick(500); const std::string map = h.texts["map.src"]; h.w.m.set<u64>(h.w.core + 0x10, 0); // the field closes
    h.tick(500); CHECK(h.ints["dqm.ready"] == 1 && h.texts["map.src"] == map); h.tick(5000); CHECK(h.ints["dqm.ready"] == 1); h.tick(9000); CHECK(h.ints["dqm.ready"] == 0 && !h.texts.contains("map.src")); // back on the title
    h.w.m.set<u64>(h.w.core + 0x10, 0x41000000); h.tick(500); CHECK(h.ints["dqm.ready"] == 1 && h.texts["map.src"] == map);
}
void ChangesAreaAndHasNoMapForSome() {
    Host h; h.tick(500); h.w.m.set<int>(h.w.env + 0x10, 0); h.tick(110); CHECK(h.texts["map.src"].starts_with("module:map/0/2/0/") && h.ints["map.on"] == 1);
    h.w.m.set<int>(h.w.env + 0x10, 5); h.tick(110); CHECK(h.ints["map.on"] == 0 && h.ints["map.off"] == 1 && !h.texts.contains("map.src") && h.ints["party.n"] == 2 && h.ints["dqm.ready"] == 1);
}
void OnlyTheTestedBuild() {
    CHECK(Api.supports_build("99C5DEFFA2A401BA0000000000000000")); CHECK(Api.supports_build("99c5deffa2a401ba")); CHECK(!Api.supports_build("99C5DEFFA2A401BB")); CHECK(!Api.supports_build("99C5")); CHECK(!Api.supports_build(nullptr));
    CHECK(Clock(300) == "5:00" && Clock(281) == "4:50" && Clock(61) == "1:10" && Clock(60) == "1:00" && Clock(9) == "0:09");
}
} // namespace
int main() {
    ShowsThePlace(); KeepsTheMapThroughLoading(); ChangesAreaAndHasNoMapForSome(); OnlyTheTestedBuild();
    std::printf(failures ? "module: %d FAILED\n" : "module: ok\n", failures);
    return failures != 0;
}
