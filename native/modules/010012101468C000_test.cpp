// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Metroid Prime Remastered module checks, no game files needed: the module table, the exact build
// gate (game version 1.0.0 is accepted, another build is refused), create() refusing a host that
// is not this game, and a module created with no game files and no memory that keeps running and
// shuts down cleanly. Linked against the built dsmod-mpr library, so the exported getters are the
// ones the host sees.

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

extern "C" const EdenDsmodModuleApi* eden_dsmod_get_module(uint32_t, uint64_t);
extern "C" const EdenDsmodModuleExtensions* eden_dsmod_get_extensions(uint32_t, uint64_t);

namespace {

constexpr uint64_t kTitle = 0x010012101468C000ULL;
constexpr char kBuild[] = "67C9CA1428222752F951021464A7B3597EB98FEC000000000000000000000000";

int g_publishes = 0;
int g_romfs_reads = 0;

EdenDsmodHostApi EmptyHost() {
    EdenDsmodHostApi h;
    std::memset(&h, 0, sizeof h);
    h.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION;
    h.struct_size = sizeof h;
    h.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
    h.title_id = kTitle;
    h.main_base = 0x80000000ULL;
    h.main_size = 0x05000000ULL;
    h.get_tick = [](void*) -> uint64_t { return 0; };
    h.get_heap_begin = [](void*) -> uint64_t { return 0; };
    h.get_heap_end = [](void*) -> uint64_t { return 0; };
    h.is_mapped = [](void*, uint64_t, uint64_t) -> EdenDsmodBool { return EDEN_DSMOD_FALSE; };
    h.read_memory = [](void*, uint64_t, void*, size_t) -> EdenDsmodBool { return EDEN_DSMOD_FALSE; };
    h.log = [](void*, uint32_t, const char*) {};
    h.publish_i64 = [](void*, const char*, int64_t) { ++g_publishes; };
    h.publish_text = [](void*, const char*, const char*) { ++g_publishes; };
    // No game files: every read is empty.
    h.read_romfs = [](void*, const char*, uint64_t, void*, size_t) -> size_t {
        ++g_romfs_reads;
        return 0;
    };
    h.get_i64 = [](void*, const char*, int64_t fallback) -> int64_t { return fallback; };
    return h;
}

} // namespace

int main() {
    // Module table.
    assert(!eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, 1));
    const EdenDsmodModuleApi* m =
        eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    assert(m);
    assert(m->abi_version == EDEN_DSMOD_MODULE_ABI_VERSION);
    assert(m->struct_size == sizeof(EdenDsmodModuleApi));
    assert(m->title_id == kTitle);
    assert(m->name && std::strcmp(m->name, "Metroid Prime Remastered companion") == 0);
    assert(m->capabilities & EDEN_DSMOD_CAP_ROMFS_READ);
    assert(!(m->capabilities & EDEN_DSMOD_CAP_WRITE_MEMORY));  // reads only
    assert(m->supports_build && m->create && m->destroy && m->sample);
    const EdenDsmodModuleExtensions* ext =
        eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    assert(ext && ext->on_action && ext->load_image);

    // Exact build gate: game version 1.0.0 only.
    assert(m->supports_build(kBuild));
    assert(!m->supports_build(nullptr));
    assert(!m->supports_build(""));
    assert(!m->supports_build("67C9CA1428222752"));  // a prefix is not the build
    assert(!m->supports_build("0000000000000000000000000000000000000000000000000000000000000000"));
    assert(!m->supports_build("67c9ca1428222752f951021464a7b3597eb98fec000000000000000000000000"));

    // create() refuses a host that is not this game or lacks what the module reads with.
    assert(!m->create(nullptr, "{}"));
    {
        EdenDsmodHostApi h = EmptyHost();
        h.title_id = 0x010093801237C000ULL;  // another game
        assert(!m->create(&h, "{}"));
    }
    {
        EdenDsmodHostApi h = EmptyHost();
        h.abi_hash = 1;  // another host ABI
        assert(!m->create(&h, "{}"));
    }
    {
        EdenDsmodHostApi h = EmptyHost();
        h.read_romfs = nullptr;  // no game files at all
        assert(!m->create(&h, "{}"));
    }

    // With no game files and no readable memory it starts, keeps running and shuts down.
    {
        EdenDsmodHostApi h = EmptyHost();
        void* inst = m->create(&h, "{}");
        assert(inst);
        for (int i = 0; i < 16; ++i)
            m->sample(inst, &h);
        assert(g_publishes > 0);
        // Out-of-range arguments are refused; unknown actions too.
        assert(!ext->on_action(inst, "inventory_category", 0));
        assert(!ext->on_action(inst, "inventory_category", 99));
        assert(ext->on_action(inst, "inventory_category", 1));
        assert(!ext->on_action(inst, "log_category", 6));
        assert(!ext->on_action(inst, "no_such_action", 0));
        assert(!ext->on_action(inst, nullptr, 0));
        m->destroy(inst);
    }
    m->destroy(nullptr);
    std::printf("metroid prime remastered module test: ok (%d romfs reads, all empty)\n", g_romfs_reads);
    return 0;
}
