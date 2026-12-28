// SPDX-FileCopyrightText: Copyright 2026 Unicorn Overlord Companion Contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

#include <cassert>
#include <cstdio>
#include <cstring>

int main() {
    const EdenDsmodModuleApi* api =
        eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    assert(api != nullptr);
    assert(api->abi_version == EDEN_DSMOD_MODULE_ABI_VERSION);
    assert(api->abi_hash == EDEN_DSMOD_MODULE_ABI_HASH);
    assert(api->title_id == UINT64_C(0x010069401ADB8000));
    assert(api->supports_build != nullptr);
    assert(api->create != nullptr);
    assert(api->destroy != nullptr);
    assert(api->sample != nullptr);

    // Build-ID gate: accept Western v1.05, reject other builds and nulls.
    assert(api->supports_build("C841FFE2717FF03A13990480C51DA73F091C04FA000000000000000000000000") == 1);
    assert(api->supports_build("C841FFE2717FF03A") == 1);
    assert(api->supports_build("0000000000000000") == 0);
    assert(api->supports_build(nullptr) == 0);

    // Wrong ABI version/hash must be rejected.
    assert(eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION + 1, EDEN_DSMOD_MODULE_ABI_HASH) == nullptr);
    assert(eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, 0) == nullptr);

    // Extensions ABI check.
    const EdenDsmodModuleExtensions* ext =
        eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    assert(ext != nullptr);
    assert(ext->version == EDEN_DSMOD_EXT_VERSION);
    assert(ext->abi_hash == EDEN_DSMOD_EXT_HASH);
    assert(ext->on_action != nullptr);
    assert(ext->load_image != nullptr);

    // Lifecycle & action dispatch smoke test with no live game memory.
    void* inst = api->create(nullptr, nullptr);
    assert(inst != nullptr);
    assert(ext->on_action(inst, "map_filter", 2) == 1);
    assert(ext->on_action(inst, "quest_pin", -1) == 1);
    assert(ext->on_action(inst, "unknown_action", 0) == 0);
    api->destroy(inst);

    std::puts("[PASS] Unicorn Overlord companion ABI, build-ID gate, and action checks passed.");
    return 0;
}
