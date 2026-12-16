// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Tears of the Kingdom Purah Pad (dsmod-totk-purahpad): module table, build gate and create()
// without a running game. Links the built module and goes only through its exported getters.

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace {
int g_failures = 0;
void Check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++g_failures;
    }
}

int g_published = 0;
int g_writes = 0;
EdenDsmodBool NoMap(void*, uint64_t, uint64_t) { return EDEN_DSMOD_FALSE; }
EdenDsmodBool NoRead(void*, uint64_t, void*, size_t) { return EDEN_DSMOD_FALSE; }
EdenDsmodBool NoWrite(void*, uint64_t, const void*, size_t) { ++g_writes; return EDEN_DSMOD_FALSE; }
size_t NoRomfs(void*, const char*, uint64_t, void*, size_t) { return 0; }
void PubI(void*, const char*, int64_t) { ++g_published; }
void PubF(void*, const char*, double) { ++g_published; }
void PubT(void*, const char*, const char*) { ++g_published; }
void Log(void*, uint32_t, const char*) {}
int64_t GetI(void*, const char*, int64_t fallback) { return fallback; }
double GetF(void*, const char*, double fallback) { return fallback; }
const char* GetT(void*, const char*) { return nullptr; }
void NoOp(void*) {}

// A host with the right ABI and title but no game behind it: nothing is mapped or readable.
EdenDsmodHostApi EmptyHost() {
    EdenDsmodHostApi h{};
    h.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION;
    h.struct_size = sizeof(h);
    h.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
    h.title_id = UINT64_C(0x0100F2C0115B6000);
    h.is_mapped = NoMap;
    h.read_memory = NoRead;
    h.write_memory = NoWrite;
    h.read_romfs = NoRomfs;
    h.log = Log;
    h.begin_output = NoOp;
    h.end_output = NoOp;
    h.publish_i64 = PubI;
    h.publish_f64 = PubF;
    h.publish_text = PubT;
    h.get_i64 = GetI;
    h.get_f64 = GetF;
    h.get_text = GetT;
    return h;
}
} // namespace

int main() {
    const EdenDsmodModuleApi* api =
        eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    Check(api != nullptr, "module table for the current ABI");
    if (!api) {
        return 1;
    }
    Check(eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION + 1, EDEN_DSMOD_MODULE_ABI_HASH) == nullptr,
          "other ABI version refused");
    Check(eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH ^ 1) == nullptr,
          "other ABI hash refused");
    Check(api->title_id == UINT64_C(0x0100F2C0115B6000), "title id");
    Check(api->name && api->name[0], "module name");
    Check(api->supports_build && api->create && api->destroy && api->sample && api->tick, "callbacks");
    Check((api->capabilities & EDEN_DSMOD_CAP_WRITE_MEMORY) != 0, "declares write_memory");
    Check((api->capabilities & EDEN_DSMOD_CAP_ROMFS_READ) != 0, "declares romfs read");
    Check((api->capabilities & EDEN_DSMOD_CAP_GUEST_CALL) == 0, "no guest calls");
    Check(eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH) != nullptr, "extensions table");
    Check(eden_dsmod_get_font_extensions(EDEN_DSMOD_FONT_EXT_VERSION, EDEN_DSMOD_FONT_EXT_HASH) != nullptr,
          "font extensions table");

    // Build gate: game versions 1.2.0 and 1.4.3 only (16-digit prefix of the main build id,
    // either case, full 64-digit ids too). Older builds (1.0.0 - 1.1.2) have incomplete feature
    // parity and are refused.
    const char* const supported[] = {
        "6F32C68DD3BC7D77", // 1.2.0
        "6f32c68dd3bc7d77",
        "6F32C68DD3BC7D77AA714B80E92A096A737CDA77000000000000000000000000",
        "277178B7DBA1B6D4", // 1.4.3
        "277178b7dba1b6d4",
        "277178B7DBA1B6D4949A84778D4ABC58B31B34F5000000000000000000000000",
    };
    for (const char* id : supported) {
        Check(api->supports_build(id) == EDEN_DSMOD_TRUE, (std::string("accepts ") + id).c_str());
    }
    const char* const refused[] = {
        "082CE09B06E33A12", // 1.0.0: incomplete features on device
        "D5AD6AC71EF53E3E", // 1.1.0: incomplete features on device
        "B424BE150A8E7D78", // 1.1.1
        "9A10ED9435C06733", // 1.1.2
        "9B4E43650501A4D4", // 1.2.1
        "0123456789ABCDEF", // random
        "6F32C68DD3BC7D7",  // too short
        "",
    };
    for (const char* id : refused) {
        Check(api->supports_build(id) == EDEN_DSMOD_FALSE, (std::string("refuses '") + id + "'").c_str());
    }
    Check(api->supports_build(nullptr) == EDEN_DSMOD_FALSE, "refuses null");

    // create() without a usable host fails cleanly.
    Check(api->create(nullptr, "{}") == nullptr, "create without host");
    EdenDsmodHostApi bad = EmptyHost();
    bad.abi_hash ^= 1;
    Check(api->create(&bad, "{}") == nullptr, "create with other host ABI");
    bad = EmptyHost();
    bad.title_id = UINT64_C(0x0100F43008C44000);
    Check(api->create(&bad, "{}") == nullptr, "create for another title");

    // A host with no game behind it: create works, sample and tick find nothing to read and
    // return without writing to the game, and destroy cleans up.
    EdenDsmodHostApi host = EmptyHost();
    void* instance = api->create(&host, "{\"_build_id\":\"6F32C68DD3BC7D77\",\"_build_match\":true}");
    Check(instance != nullptr, "create on an empty host");
    if (instance) {
        api->sample(instance, &host);
        api->tick(instance, &host);
        Check(g_writes == 0, "no game writes on an empty host (1.2.0)");
        api->destroy(instance);
    }
    void* instance143 = api->create(&host, "{\"_build_id\":\"277178B7DBA1B6D4\",\"_build_match\":true}");
    Check(instance143 != nullptr, "create on an empty host (1.4.3)");
    if (instance143) {
        api->sample(instance143, &host);
        api->tick(instance143, &host);
        Check(g_writes == 0, "no game writes on an empty host (1.4.3)");
        api->destroy(instance143);
    }
    api->destroy(nullptr);

    if (g_failures) {
        std::fprintf(stderr, "%d check(s) failed\n", g_failures);
        return 1;
    }
    std::puts("totk-purahpad: all checks passed");
    return 0;
}
