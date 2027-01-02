// SPDX-FileCopyrightText: Copyright 2026 Shimirus
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

#include <cassert>
#include <cstdio>
#include <cstring>

extern "C" const EdenDsmodModuleApi *eden_dsmod_get_module(uint32_t, uint64_t);
extern "C" const EdenDsmodModuleExtensions *eden_dsmod_get_extensions(uint32_t, uint64_t);
extern "C" const EdenDsmodFontExtensions *eden_dsmod_get_font_extensions(uint32_t, uint64_t);

// The gates of the module, and its behaviour when nothing of the game can be read.
int main() {
    const auto *api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    assert(api && api->title_id == UINT64_C(0x0100751007ADA000));
    assert(!eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, 0));
    assert(eden_dsmod_get_font_extensions(EDEN_DSMOD_FONT_EXT_VERSION, EDEN_DSMOD_FONT_EXT_HASH));
    assert(api->supports_build("5649325AFA6F4F47ABF8DA03FF7BA67800000000000000000000000000000000"));
    assert(!api->supports_build("0000000000000000") && !api->supports_build(nullptr));
    assert(!api->create(nullptr, "{}"));

    static int live = -1;
    EdenDsmodHostApi host{};
    host.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
    host.title_id = api->title_id;
    host.read_memory = [](void *, uint64_t, void *, size_t) -> EdenDsmodBool { return 0; };
    host.publish_i64 = [](void *, const char *key, int64_t value) {
        if (!std::strcmp(key, "live")) live = static_cast<int>(value);
    };
    host.publish_f64 = [](void *, const char *, double) {};
    host.publish_text = [](void *, const char *, const char *) {};
    assert(!api->create(&host, "{}")); // another build
    const uint8_t build[8] = {0x56, 0x49, 0x32, 0x5a, 0xfa, 0x6f, 0x4f, 0x47};
    std::memcpy(host.build_id, build, sizeof build);
    void *module = api->create(&host, "{}");
    assert(module);
    for (int i = 0; i < 200; i++)
        api->sample(module, &host);
    assert(live == 0);
    const auto *ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    assert(ext && !ext->on_action(module, "mk", 0) && !ext->on_action(module, "dropall", 0));
    api->destroy(module);
    std::puts("dont-starve module: pass");
}
