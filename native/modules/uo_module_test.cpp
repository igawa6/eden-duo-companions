// SPDX-FileCopyrightText: Copyright 2026 Unicorn Overlord Companion Contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "uo_cpk.h"

#include <cassert>
#include <cstdio>
#include <cstring>

static void test_fmsb_parser() {
    // Synthetic 3-entry FMSB blob: 0x20 header + 3*8 ptr slots + 3 NUL strings.
    uint8_t blob[0x20 + 24 + 32];
    std::memset(blob, 0, sizeof(blob));
    std::memcpy(blob, "FMSB", 4);
    blob[0x14] = 3; // entry_count = 3
    size_t p = 0x20 + 24;
    const char* s0 = "Zero";
    const char* s1 = "First\nLine";
    const char* s2 = "Second";
    std::memcpy(blob + p, s0, std::strlen(s0) + 1); p += std::strlen(s0) + 1;
    std::memcpy(blob + p, s1, std::strlen(s1) + 1); p += std::strlen(s1) + 1;
    std::memcpy(blob + p, s2, std::strlen(s2) + 1); p += std::strlen(s2) + 1;

    char out[2][16];
    std::memset(out, 0, sizeof(out));
    int n = uo_fmsb_extract(blob, p, 1, 2, &out[0][0], sizeof(out[0]));
    assert(n == 2);
    assert(std::strcmp(out[0], "First Line") == 0);
    assert(std::strcmp(out[1], "Second") == 0);

    // Malformed / truncated blobs must safely return 0.
    assert(uo_fmsb_extract(blob, 8, 0, 2, &out[0][0], sizeof(out[0])) == 0);
    blob[0] = 'X';
    assert(uo_fmsb_extract(blob, p, 0, 2, &out[0][0], sizeof(out[0])) == 0);
}

int main() {
    test_fmsb_parser();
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
    assert(ext->on_action(inst, "map_zoom", 1) == 1);
    assert(ext->on_action(inst, "map_zoom", 1) == 1);
    assert(ext->on_action(inst, "map_zoom", -1) == 1);
    assert(ext->on_action(inst, "map_zoom", -1) == 1);
    assert(ext->on_action(inst, "map_zoom", -1) == 1);
    assert(ext->on_action(inst, "battle_view", 1) == 1);
    assert(ext->on_action(inst, "battle_view", 0) == 1);
    assert(ext->on_action(inst, "quest_pin", -1) == 1);
    assert(ext->on_action(inst, "unknown_action", 0) == 0);

    // Tick smoke test: must not crash when __aux_present is active (1) or hidden (0).
    EdenDsmodHostApi dummy_host{};
    dummy_host.get_i64 = [](void*, const char* key, int64_t fb) -> int64_t {
        if (key && std::strcmp(key, "__aux_present") == 0) return 1;
        return fb;
    };
    for (int i = 0; i < 10; ++i) api->tick(inst, &dummy_host);
    dummy_host.get_i64 = [](void*, const char* key, int64_t fb) -> int64_t {
        if (key && std::strcmp(key, "__aux_present") == 0) return 0;
        return fb;
    };
    api->tick(inst, &dummy_host);
    api->destroy(inst);

    std::puts("[PASS] Unicorn Overlord companion ABI, build-ID gate, and action checks passed.");
    return 0;
}
