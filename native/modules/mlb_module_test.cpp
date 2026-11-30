// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
// The Mario & Luigi: Brothership module's ABI table, its build gate, the actions it accepts and a sample, with a host
// that has no game: no memory, no game files. Built twice: the release module (MLB_DEV 0) refuses the research
// actions, the development one (MLB_DEV 1) accepts them.

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <map>
#include <string>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

#ifndef MLB_DEV
#define MLB_DEV 0
#endif

namespace {

int failures = 0;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);                                 \
            ++failures;                                                                                                \
        }                                                                                                              \
    } while (0)

constexpr std::uint64_t Title = 0x01006D0017F7A000ull;
// the game's 1.0.1 build (the manifest's build_ids, the load plan's file name)
constexpr const char* Build = "BF0607AC795B593A3F685934C249147C00000000000000000000000000000000";
constexpr std::uint8_t Build16[16]{0xBF, 0x06, 0x07, 0xAC, 0x79, 0x5B, 0x59, 0x3A,
                                   0x3F, 0x68, 0x59, 0x34, 0xC2, 0x49, 0x14, 0x7C};

std::map<std::string, std::int64_t> published;

EdenDsmodBool NotMapped(void*, std::uint64_t, std::uint64_t) { return EDEN_DSMOD_FALSE; }
EdenDsmodBool NoRead(void*, std::uint64_t, void*, std::size_t) { return EDEN_DSMOD_FALSE; }
std::size_t NoRomfs(void*, const char*, std::uint64_t, void*, std::size_t) { return 0; }
const std::uint8_t* NoPointer(void*, std::uint64_t, std::size_t) { return nullptr; }
EdenDsmodBool NoWrite(void*, std::uint64_t, const void*, std::size_t) { return EDEN_DSMOD_FALSE; }
std::uint64_t Zero(void*) { return 0; }
void Log(void*, std::uint32_t, const char*) {}
void PubI64(void*, const char* name, std::int64_t v) {
    if (name)
        published[name] = v;
}
void PubF64(void*, const char*, double) {}
void PubText(void*, const char*, const char*) {}
void PubAddress(void*, const char*, std::uint64_t) {}
std::int64_t GetI64(void*, const char*, std::int64_t fallback) { return fallback; }
double GetF64(void*, const char*, double fallback) { return fallback; }
const char* GetText(void*, const char*) { return ""; }
int sunk = 0;
void Sink(void*, std::uint32_t, std::uint32_t, const std::uint8_t*, std::size_t) { ++sunk; }

EdenDsmodHostApi MakeHost() {
    EdenDsmodHostApi h{};
    h.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION;
    h.struct_size = sizeof(EdenDsmodHostApi);
    h.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
    h.title_id = Title;
    std::memcpy(h.build_id, Build16, sizeof Build16);
    h.main_base = 0x80000000;
    h.main_size = 0x8000000;
    h.get_tick = Zero;
    h.get_heap_begin = Zero;
    h.get_heap_end = Zero;
    h.is_mapped = NotMapped;
    h.read_memory = NoRead;
    h.get_read_pointer = NoPointer;
    h.write_memory = NoWrite;
    h.read_romfs = NoRomfs;
    h.log = Log;
    h.publish_i64 = PubI64;
    h.publish_f64 = PubF64;
    h.publish_text = PubText;
    h.publish_address = PubAddress;
    h.get_i64 = GetI64;
    h.get_f64 = GetF64;
    h.get_text = GetText;
    return h;
}

} // namespace

int main() {
    const auto* m = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    if (!m) {
        std::fprintf(stderr, "no module table\n");
        return 1;
    }
    CHECK(m->title_id == Title);
    CHECK(m->struct_size == sizeof(EdenDsmodModuleApi));
    CHECK(m->supports_build && m->create && m->destroy && m->sample && m->tick);
    CHECK(eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION + 1, EDEN_DSMOD_MODULE_ABI_HASH) == nullptr);

    // the build gate: the one 1.0.1 build id, whole and upper case
    CHECK(m->supports_build(Build) != 0);
    CHECK(m->supports_build(nullptr) == 0);
    CHECK(m->supports_build("BF0607AC795B593A") == 0);
    CHECK(m->supports_build("bf0607ac795b593a3f685934c249147c00000000000000000000000000000000") == 0);
    CHECK(m->supports_build("0000000000000000000000000000000000000000000000000000000000000000") == 0);

    // create: another title, another ABI, another build, no romfs reader or no host is refused
    auto host = MakeHost();
    host.title_id ^= 1;
    CHECK(m->create(&host, "{}") == nullptr);
    host = MakeHost();
    host.abi_hash ^= 1;
    CHECK(m->create(&host, "{}") == nullptr);
    host = MakeHost();
    host.build_id[0] ^= 1;
    CHECK(m->create(&host, "{}") == nullptr);
    host = MakeHost();
    host.build_id[16] = 1;
    CHECK(m->create(&host, "{}") == nullptr);
    host = MakeHost();
    host.read_romfs = nullptr;
    CHECK(m->create(&host, "{}") == nullptr);
    CHECK(m->create(nullptr, "{}") == nullptr);

    const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    CHECK(ext && ext->on_action && ext->load_image);
    host = MakeHost();
    void* inst = m->create(&host, "{}");
    CHECK(inst != nullptr);
    if (inst && ext && ext->on_action) {
        // no game: a sample reads nothing, writes nothing and publishes the page to show
        published.clear();
        m->sample(inst, &host);
        m->tick(inst, &host);
        CHECK(published.count("build_match") && published["build_match"] == 1);
        CHECK(published.count("page.show") && published["page.show"] >= 0 && published["page.show"] <= 2);
        CHECK(published.count("mlb.press"));
        // the companion's own actions that need no game state
        CHECK(ext->on_action(inst, "title_tap", 0) != 0);
        CHECK(ext->on_action(inst, "title_tap", 3) == 0);
        CHECK(ext->on_action(inst, "lang", 0) != 0);
        CHECK(ext->on_action(inst, "lang_bit", 1) != 0);
        CHECK(ext->on_action(inst, "lang_bit", 4) == 0);
        CHECK(ext->on_action(inst, "hard", 0) != 0);
        CHECK(ext->on_action(inst, "hard_bit", 2) != 0);
        CHECK(ext->on_action(inst, "hard_bit", 9) == 0);
        CHECK(ext->on_action(inst, "chart_tap", 0) != 0);
        CHECK(ext->on_action(inst, "nothing", 0) == 0);
        CHECK(ext->on_action(nullptr, "title_tap", 0) == 0);
        CHECK(ext->on_action(inst, nullptr, 0) == 0);
        // the research actions (gen_manifest.py --dev): only in the development module
        for (const char* a : {"ue_scan", "ue_query", "ue_fps30", "ue_fps60", "ue_fps60v", "ue_shift_far", "ue_shift_2",
                              "ue_framelock_on", "ue_framelock_off", "ue_warp_unlock", "ue_hurt", "ue_one", "ue_give",
                              "ue_gear", "ue_ail"}) {
            const bool accepted = ext->on_action(inst, a, 0) != 0;
            if (accepted != (MLB_DEV != 0)) {
                std::fprintf(stderr, "research action %s %s\n", a, accepted ? "accepted" : "refused");
                ++failures;
            }
        }
        // the frame rate back to the module's own, then another sample (the research asked for runs in dev builds)
        ext->on_action(inst, "ue_fps60", 0);
        m->sample(inst, &host);
        m->tick(inst, &host);
        // an unknown picture key, or one without the module's prefix, is refused
        CHECK(ext->load_image(inst, &host, "module:mlb:nothing", nullptr, Sink) == 0);
        CHECK(ext->load_image(inst, &host, "module:other:nothing", nullptr, Sink) == 0);
        CHECK(ext->load_image(inst, &host, nullptr, nullptr, Sink) == 0);
        CHECK(sunk == 0);
    }
    if (inst)
        m->destroy(inst);

    if (failures)
        std::fprintf(stderr, "%d check(s) failed\n", failures);
    else
        std::printf("mlb module (MLB_DEV %d): ok\n", MLB_DEV);
    return failures ? 1 : 0;
}
