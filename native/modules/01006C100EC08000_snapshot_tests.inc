// SPDX-License-Identifier: GPL-3.0-or-later
//
// the module against a host that behaves like the real one in the one way that hid the earlier defects: it clears its snapshot of
// published values before every tick (mod_runtime.cpp), so a value counts only if it was published in THAT call pair (sample, then tick).
// The Capture used by the other module tests keeps every value ever published, which is why they passed while the device showed no icons,
// no names and no art diagnostics. Included by 01006C100EC08000_test.cpp.
#include "01006C100EC08000_art_fixtures.h"
#include "core/mods/dsmod_module_extensions.h"

extern "C" const EdenDsmodModuleExtensions* eden_dsmod_get_extensions(std::uint32_t, std::uint64_t);

static fx::Files* g_romfs_files = nullptr;
static size_t CbRomfs(void*, const char* path, uint64_t off, void* out, size_t n) {
    if (!g_romfs_files)
        return 0;
    auto fn = g_romfs_files->Fn();
    return fn(path, off, out, n);
}

static void TestModuleSnapshotPublishing() {
    const EdenDsmodModuleApi* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const EdenDsmodModuleExtensions* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    CHECK(api && ext && ext->load_image);
    auto gradient = [](std::uint32_t x, std::uint32_t y) { return std::array<std::uint8_t, 4>{static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y), 9, 255}; };
    fx::Files files;
    files.f["Dungeons/Content/Paks/pakchunk0-Switch.pak"] = fx::MakePak({
        {"Dungeons/Content/UI/Materials/HotBar/heart_frame.uexp", fx::BgraTexture(8, 8, gradient)},
        {"Dungeons/Content/Actors/Items/SoulHealer/T_SoulHealer_Icon.uexp", fx::BgraTexture(16, 16, gradient)},
        {"Dungeons/Content/Actors/Items/HealthPotion/T_HealthPotion_Icon.uexp", fx::BgraTexture(16, 16, gradient)},
        {"Dungeons/Content/Actors/Items/FireworksArrow/T_FireworksArrow_Icon.uexp", fx::BgraTexture(16, 16, gradient)},
        {"Dungeons/Content/Fonts/MinecraftTen.ufont", fx::Bytes(600, 0)},
    });
    g_romfs_files = &files;
    Ctx ctx;
    World w;
    ctx.mem = &w.mem;
    EdenDsmodHostApi host = w.Host(ctx);
    host.read_romfs = CbRomfs;
    void* inst = api->create(&host, nullptr);
    CHECK(inst != nullptr);
    // what the host does before every tick: the snapshot of published values starts empty
    auto call_pair = [&]() {
        ctx.cap.text.clear();
        ctx.cap.i64.clear();
        ctx.cap.f64.clear();
        ctx.cap.addr.clear();
        api->sample(inst, &host);
        api->tick(inst, &host);
    };
    // before the art index exists: the page gets words, not silence, and not an icon yet
    for (int i = 0; i < 300; ++i)
        call_pair();
    CHECK(ctx.cap.text.count("mcd.art2.icon.diag") == 1 && ctx.cap.text.at("mcd.art2.icon.diag") == "waiting for the art index");
    CHECK(ctx.cap.text.count("mcd.art2.icon") == 0);
    CHECK(ctx.cap.text.count("mcd.art.index") == 1 && ctx.cap.text.at("mcd.art.index") == "index not built yet");
    // the first image request (the page's HUD art) builds the index on the asset worker's thread
    struct Sink {
        int n = 0, w = 0, h = 0;
    } sink;
    const auto take = [](void* r, std::uint32_t w2, std::uint32_t h2, const std::uint8_t*, std::size_t) {
        auto* s = static_cast<Sink*>(r);
        ++s->n;
        s->w = static_cast<int>(w2);
        s->h = static_cast<int>(h2);
    };
    CHECK(ext->load_image(inst, &host, "module:mcd:tex:UI/Materials/HotBar/heart_frame", &sink, take) && sink.n == 1);
    CHECK(ext->load_image(inst, &host, "module:mcd:icon:soulhealer:74", &sink, take) && sink.n == 2 && sink.w == 74);
    // from now on EVERY call pair, with the snapshot cleared before each, carries the icon, its greyed twin, the gate and the words
    for (int i = 0; i < 4; ++i) {
        call_pair();
        const Capture& c = ctx.cap;
        CHECK(c.text.count("mcd.art2.icon") == 1 && c.text.at("mcd.art2.icon") == "module:mcd:icon:soulhealer:74");
        CHECK(c.text.count("mcd.art2.icon_g") == 1 && c.text.at("mcd.art2.icon_g").find("module:mcd:icon:soulhealer:74:g") == 0);
        CHECK(c.i64.count("mcd.art2.icon_ok") == 1 && c.i64.at("mcd.art2.icon_ok") == 1);
        CHECK(c.text.count("mcd.art2.icon.diag") == 1 && c.text.at("mcd.art2.icon.diag").find("icon soulhealer") != std::string::npos);
        CHECK(c.text.count("mcd.potion.icon") == 1 && c.text.at("mcd.potion.icon") == "module:mcd:icon:healthpotion:74");
        // the names are republished on every sample too
        CHECK(c.text.count("mcd.art2.name") == 1 && c.text.at("mcd.art2.name") == "Soul Healer" && c.text.count("mcd.potion.name") == 1);
        // the art numbers: the paks, the entries and the time to ready are in the text (and in its .diag twin, which the host logs)
        CHECK(c.text.count("mcd.art.index") == 1 && c.text.at("mcd.art.index").find("paks 1 ok") == 0 && c.text.at("mcd.art.index").find("entries 5") != std::string::npos &&
              c.text.at("mcd.art.index").find("ready at") != std::string::npos);
        CHECK(c.text.count("mcd.art.index.diag") == 1 && c.text.at("mcd.art.index.diag") == c.text.at("mcd.art.index"));
        CHECK(c.text.count("mcd.art.font") == 1 && c.text.count("mcd.art.font.diag") == 1);
        CHECK(c.i64.count("mcd.art.ready") == 1 && c.i64.at("mcd.art.ready") == 1 && c.i64.count("mcd.art.entries") == 1 && c.i64.at("mcd.art.entries") == 5);
        CHECK(c.i64.count("mcd.art.served") == 1 && c.i64.at("mcd.art.served") == 2 && c.i64.count("mcd.art.failed") == 1 && c.i64.at("mcd.art.failed") == 0 && c.text.count("mcd.art.served.diag") == 1);
        CHECK(AllDiagSafe(c));
    }
    // an item change republishes the new icon (the generation changes) and an item without art says so, on every call pair
    api->destroy(inst);
    g_romfs_files = nullptr;
}
