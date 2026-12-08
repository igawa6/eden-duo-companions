// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Hades II companion module: ABI glue + Extensions (on_action, load_image) + Font (stb_truetype).
// Supported builds:
//   - 1.0.141667 (update v655360): main A862861FA2EEEDEA... -> lua_State* @ main+0x54FDB20
//   - 1.0.131248 (base):           main 5219053E5EB156BE... -> lua_State* @ main+0x5505290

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
};

constexpr KnownBuild SupportedBuilds[]{
    {{0xA8, 0x62, 0x86, 0x1F, 0xA2, 0xEE, 0xED, 0xEA}, 0x54FDB20}, // update v655360
    {{0x52, 0x19, 0x05, 0x3E, 0x5E, 0xB1, 0x56, 0xBE}, 0x5505290}, // base
};

struct Module {
    explicit Module(u64 offset) : reader(offset) {}
    Hades2::ArtProvider art;
    Hades2::Reader reader;
    std::int64_t font_epoch = 0;
};

u64 FindLuaStateOffset(const u8* id) {
    for (const auto& b : SupportedBuilds) {
        if (std::memcmp(id, b.id, 8) == 0)
            return b.lua_state_offset;
    }
    return 0;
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
    return FindLuaStateOffset(id) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}

void* Create(const EdenDsmodHostApi* host, const char*) {
    try {
        if (!dsmod_sdk::HostAbiMatches(host) || host->title_id != TitleId || !host->is_mapped ||
            !host->read_memory) {
            return nullptr;
        }
        const u64 offset = FindLuaStateOffset(host->build_id);
        if (!offset)
            return nullptr;
        auto* m = new Module(offset);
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
    if (!p)
        return EDEN_DSMOD_FALSE;
    return static_cast<Module*>(p)->reader.HandleAction(action, argument) ? EDEN_DSMOD_TRUE
                                                                          : EDEN_DSMOD_FALSE;
}

EdenDsmodBool LoadImageCallback(void* p, const EdenDsmodHostApi* host, const char* key,
                                void* receiver, EdenDsmodImageSink sink) {
    if (!p)
        return EDEN_DSMOD_FALSE;
    return static_cast<Module*>(p)->art.LoadImage(host, key, receiver, sink) ? EDEN_DSMOD_TRUE
                                                                             : EDEN_DSMOD_FALSE;
}

EdenDsmodBool DecodeFontCallback(void* p, const uint8_t*, size_t, void* receiver,
                                 EdenDsmodFontSink sink) {
    if (!p)
        return EDEN_DSMOD_FALSE;
    return static_cast<Module*>(p)->art.DecodeFont(nullptr, receiver, sink) ? EDEN_DSMOD_TRUE
                                                                            : EDEN_DSMOD_FALSE;
}

const EdenDsmodModuleApi ModuleApi{EDEN_DSMOD_MODULE_ABI_VERSION,
                                   sizeof(EdenDsmodModuleApi),
                                   0,
                                   EDEN_DSMOD_MODULE_ABI_HASH,
                                   TitleId,
                                   "Hades II DSMod",
                                   EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ |
                                       EDEN_DSMOD_CAP_WRITE_MEMORY,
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
