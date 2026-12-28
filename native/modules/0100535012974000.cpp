// SPDX-License-Identifier: GPL-3.0-or-later

// Hades (2020) companion module. Reads the game's Lua 5.2 globals (Hades1::LuaReader), its texts
// in the game's language from the player's RomFS (Hades1::SjsonCatalog), draws with the Nintendo
// system font (Hades 1 has no readable XNB font) and decodes the game's own GUI art (XNBw BC7
// atlases in Content/Win/Packages/720p/GUI.pkg) through Hades1::PkgArchive. The hades1_lua /
// sjson / pkg / art files started as copies of the Hades II companion's and are kept separate.
// Supported builds (lua_State* found from the inlined lua_newstate site, `str x0, [global]`):
//   - 1.0.38233 (update v589824): main D41357A3DA356B09..., lua_State* @ main+0x2C26A68
//   - base v0:                    main C7C02B758C0E1840..., lua_State* @ main+0x2531038

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "hades1_reader.h"
#include "hades1_art.h"

#include <atomic>
#include <utility>
#include <cctype>
#include <cstring>

namespace {
using namespace dsmod_sdk::int_types;

constexpr u64 TitleId = UINT64_C(0x0100535012974000);

struct KnownBuild {
    u8 id[8];
    u64 lua_state_offset;
    u64 lang_offset; // the engine's "Language" config option (std::string), found from its static init
    const char* label;
};

constexpr KnownBuild SupportedBuilds[]{
    {{0xD4, 0x13, 0x57, 0xA3, 0xDA, 0x35, 0x6B, 0x09}, 0x2C26A68, 0xEEF428, "D41357A3DA356B09 - 1.0.38233"},
    {{0xC7, 0xC0, 0x2B, 0x75, 0x8C, 0x0E, 0x18, 0x40}, 0x2531038, 0xF0ED08, "C7C02B758C0E1840 - base"},
};

struct Module {
    explicit Module(const KnownBuild& b) : reader(b.lua_state_offset, b.lang_offset, b.label) {}
    Hades1::ArtProvider art;
    Hades1::Reader reader;
};

const KnownBuild* FindBuild(const u8* id) {
    for (const auto& b : SupportedBuilds)
        if (std::memcmp(id, b.id, 8) == 0)
            return &b;
    return nullptr;
}

EdenDsmodBool SupportsBuild(const char* build_id) {
    if (!build_id || std::strlen(build_id) < 16)
        return EDEN_DSMOD_FALSE;
    u8 id[8]{};
    for (int i = 0; i < 16; ++i) {
        const int c = std::toupper(static_cast<unsigned char>(build_id[i]));
        const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (v < 0)
            return EDEN_DSMOD_FALSE;
        id[i / 2] = static_cast<u8>(id[i / 2] << 4 | v);
    }
    return FindBuild(id) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}

void* Create(const EdenDsmodHostApi* host, const char*) {
    try {
        if (!dsmod_sdk::HostAbiMatches(host) || host->title_id != TitleId || !host->is_mapped ||
            !host->read_memory)
            return nullptr;
        const KnownBuild* build = FindBuild(host->build_id);
        if (!build)
            return nullptr;
        auto* m = new Module(*build);
        m->art.SetHost(host);
        Hades1::PkgLayout layout; // Hades 1 keeps one GUI package and one animation table
        layout.dir = "Content/Win/Packages/720p/";
        layout.base_fallback = false;
        layout.packages = {"GUI"};
        layout.anim_files = {"Content/Game/Animations/GUIAnimations.sjson",
                             "Content/Game/Animations/PortraitAnimations.sjson"};
        m->art.SetPkgLayout(std::move(layout));
        return m;
    } catch (...) {
        return nullptr;
    }
}

void Destroy(void* p) {
    try {
        delete static_cast<Module*>(p);
    } catch (...) {
    }
}

void SampleCallback(void* p, const EdenDsmodHostApi* host) {
    static std::atomic_flag reported = ATOMIC_FLAG_INIT;
    try {
        if (p && host) {
            auto* m = static_cast<Module*>(p);
            m->art.SetHost(host);
            m->reader.Sample(*host);
        }
    } catch (...) {
        if (!reported.test_and_set() && host && host->log)
            host->log(host->userdata, EDEN_DSMOD_LOG_ERROR, "Hades1 DSMod sample callback failed");
    }
}

void TickCallback(void*, const EdenDsmodHostApi*) {}

void ConfigureCallback(void* p, const EdenDsmodHostExtensions* ext) {
    if (p && ext)
        static_cast<Module*>(p)->art.SetHostExtensions(ext);
}

EdenDsmodBool ActionCallback(void* p, const char* action, std::int64_t argument) {
    try { // taps only choose what the companion shows: nothing is written to the game
        return p && action && static_cast<Module*>(p)->reader.HandleAction(action, argument)
                   ? EDEN_DSMOD_TRUE
                   : EDEN_DSMOD_FALSE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

EdenDsmodBool LoadImageCallback(void* p, const EdenDsmodHostApi* host, const char* key,
                                void* receiver, EdenDsmodImageSink sink) {
    try {
        return p && static_cast<Module*>(p)->art.LoadImage(host, key, receiver, sink)
                   ? EDEN_DSMOD_TRUE
                   : EDEN_DSMOD_FALSE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

EdenDsmodBool DecodeFontCallback(void* p, const uint8_t*, size_t, void* receiver,
                                 EdenDsmodFontSink sink) {
    try {
        return p && static_cast<Module*>(p)->art.DecodeFont(nullptr, receiver, sink)
                   ? EDEN_DSMOD_TRUE
                   : EDEN_DSMOD_FALSE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

const EdenDsmodModuleApi ModuleApi{EDEN_DSMOD_MODULE_ABI_VERSION,
                                   sizeof(EdenDsmodModuleApi),
                                   0,
                                   EDEN_DSMOD_MODULE_ABI_HASH,
                                   TitleId,
                                   "Hades DSMod",
                                   EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ,
                                   &SupportsBuild,
                                   &Create,
                                   &Destroy,
                                   &SampleCallback,
                                   &TickCallback};

const EdenDsmodModuleExtensions ModuleExtensions{
    EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH,
    &ConfigureCallback,     &ActionCallback,                   &LoadImageCallback};

const EdenDsmodFontExtensions FontExtensions{
    EDEN_DSMOD_FONT_EXT_VERSION, sizeof(EdenDsmodFontExtensions), EDEN_DSMOD_FONT_EXT_HASH,
    &DecodeFontCallback};
} // namespace

DSMOD_SDK_EXPORT_MODULE(ModuleApi)
DSMOD_SDK_EXPORT_EXTENSIONS(ModuleExtensions)
DSMOD_SDK_EXPORT_FONT_EXTENSIONS(FontExtensions)
