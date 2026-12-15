// SPDX-FileCopyrightText: Copyright 2026 Sickops
// SPDX-License-Identifier: GPL-3.0-or-later

// Hades II companion module: ABI glue + Extensions (on_action, load_image) + Font (stb_truetype).
// Supported builds:
//   - 1.0.141667 (update v655360): main A862861FA2EEEDEA...
//       lua_State* @ main+0x54FDB20, lang_id (u32) @ main+0x4827CA0, string_pool @ main+0x3927900
//   - 1.0.131248 (base):           main 5219053E5EB156BE...
//       lua_State* @ main+0x5505290, lang_id (u32) @ main+0x482F4E8, string_pool @ main+0x392F148

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "hades2_art.h"
#include "hades2_reader.h"

#include <atomic>
#include <cctype>
#include <cstring>

namespace {
using namespace dsmod_sdk::int_types;

constexpr u64 TitleId = UINT64_C(0x0100A00019DE0000);

struct KnownBuild {
    u8 id[8];
    u64 lua_state_offset;
    u64 lang_id_offset;
    u64 string_pool_offset;
};

constexpr KnownBuild SupportedBuilds[]{
    {{0xA8, 0x62, 0x86, 0x1F, 0xA2, 0xEE, 0xED, 0xEA}, 0x54FDB20, 0x4827CA0, 0x3927900}, // update v655360
    {{0x52, 0x19, 0x05, 0x3E, 0x5E, 0xB1, 0x56, 0xBE}, 0x5505290, 0x482F4E8, 0x392F148}, // base
};

struct Module {
    Module(u64 lua_off, u64 lang_id_off, u64 pool_off)
        : reader(lua_off, lang_id_off, pool_off) {}
    Hades2::ArtProvider art;
    Hades2::Reader reader;
    std::int64_t font_epoch = 0;
};

const KnownBuild* FindBuild(const u8* id) {
    for (const auto& b : SupportedBuilds) {
        if (std::memcmp(id, b.id, 8) == 0)
            return &b;
    }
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
            !host->read_memory) {
            return nullptr;
        }
        const KnownBuild* build = FindBuild(host->build_id);
        if (!build)
            return nullptr;
        auto* m = new Module(build->lua_state_offset, build->lang_id_offset,
                             build->string_pool_offset);
        m->art.SetHost(host);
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
            if (m->art.SetLanguage(m->reader.ActiveLanguage()))
                ++m->font_epoch;
            if (host->publish_i64 && m->font_epoch > 0)
                host->publish_i64(host->userdata, "__font_epoch", m->font_epoch);
        }
    } catch (...) {
        if (!reported.test_and_set() && host && host->log)
            host->log(host->userdata, EDEN_DSMOD_LOG_ERROR, "Hades2 DSMod sample callback failed");
    }
}

void TickCallback(void*, const EdenDsmodHostApi*) {}
void ConfigureCallback(void* p, const EdenDsmodHostExtensions* ext) {
    if (p && ext)
        static_cast<Module*>(p)->art.SetHostExtensions(ext);
}

EdenDsmodBool ActionCallback(void* p, const char* action, std::int64_t argument) {
    try {
        if (!p)
            return EDEN_DSMOD_FALSE;
        return static_cast<Module*>(p)->reader.HandleAction(action, argument) ? EDEN_DSMOD_TRUE
                                                                              : EDEN_DSMOD_FALSE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

EdenDsmodBool LoadImageCallback(void* p, const EdenDsmodHostApi* host, const char* key,
                                void* receiver, EdenDsmodImageSink sink) {
    try {
        if (!p)
            return EDEN_DSMOD_FALSE;
        return static_cast<Module*>(p)->art.LoadImage(host, key, receiver, sink) ? EDEN_DSMOD_TRUE
                                                                                 : EDEN_DSMOD_FALSE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

EdenDsmodBool DecodeFontCallback(void* p, const uint8_t*, size_t, void* receiver,
                                 EdenDsmodFontSink sink) {
    try {
        if (!p)
            return EDEN_DSMOD_FALSE;
        return static_cast<Module*>(p)->art.DecodeFont(nullptr, receiver, sink) ? EDEN_DSMOD_TRUE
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
                                   "Hades II DSMod",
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
