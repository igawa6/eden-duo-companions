// SPDX-FileCopyrightText: Copyright 2026 bitesnake3
// SPDX-License-Identifier: GPL-3.0-or-later
//
// DRAGON BALL Z: KAKAROT companion (dsmod-kk): checks that need no game. The build gate refuses every build but update
// 1.70's (all 32 bytes), damaged paks and textures are refused, and the module survives memory that is unmapped, all
// zero, random or full of wild pointers, without a single write.

#include "010051C0134F8000.cpp"

#include <cassert>
#include <cstdio>
#include <random>

namespace {
std::map<std::string, int64_t> ints;
int mode = 0, writes = 0, page = 0;
std::mt19937_64 rng(7);

EdenDsmodBool Memory(void*, uint64_t, void* out, size_t n) {
    if (mode == 0) return EDEN_DSMOD_FALSE;
    auto* p = static_cast<uint8_t*>(out);
    for (size_t i = 0; i < n; ++i) p[i] = mode == 1 ? 0 : uint8_t(rng());
    if (mode == 3 && n == 8) {
        const uint64_t v = 0x200000000ull + (rng() % 0x1000000) * 8;
        std::memcpy(out, &v, 8);
    }
    return EDEN_DSMOD_TRUE;
}

void Put64(std::vector<uint8_t>& b, size_t at, uint64_t v) { std::memcpy(&b[at], &v, 8); }

// A pak footer whose index place or size points outside the file, also where the sum of both wraps around.
bool OpensPak(uint64_t offset, uint64_t size) {
    std::vector<uint8_t> file(8192, 0);
    const size_t k = file.size() - 44;
    const uint32_t magic = 0x5A6F12E1u, version = 8;
    std::memcpy(&file[k], &magic, 4);
    std::memcpy(&file[k + 4], &version, 4);
    Put64(file, k + 8, offset);
    Put64(file, k + 16, size);
    const kk::Reader read = [&](const std::string&, uint64_t at, void* out, size_t n) -> size_t {
        if (!out) return file.size();
        if (at >= file.size()) return 0;
        n = std::min<size_t>(n, file.size() - at);
        std::memcpy(out, &file[at], n);
        return n;
    };
    kk::Pak pak;
    return pak.Open(read, "x.pak", nullptr);
}
}  // namespace

int main() {
    assert(SupportsBuild("E99DFFA39354B6068F8E7C984C77BC8400000000000000000000000000000000") == EDEN_DSMOD_TRUE);
    assert(SupportsBuild("E99DFFA39354B606") == EDEN_DSMOD_FALSE);
    assert(SupportsBuild("E99DFFA39354B6068F8E7C984C77BC8500000000000000000000000000000000") == EDEN_DSMOD_FALSE);
    assert(SupportsBuild("") == EDEN_DSMOD_FALSE && SupportsBuild(nullptr) == EDEN_DSMOD_FALSE);

    assert(!OpensPak(0, 0) && !OpensPak(8000, 4096) && !OpensPak(~0ull - 100, 4096) && !OpensPak(64, ~0ull));
    for (int i = 0; i < 2000; ++i) {
        std::vector<uint8_t> b(64 + rng() % 4096);
        for (auto& x : b) x = uint8_t(rng());
        const size_t at = 16 + rng() % 16;
        std::memcpy(&b[at], "PF_DXT5", 8);
        const uint32_t w = uint32_t(rng() % 70), length = 8;
        std::memcpy(&b[at - 16], &w, 4);
        std::memcpy(&b[at - 12], &w, 4);
        std::memcpy(&b[at - 4], &length, 4);
        kk::Image img;
        kk::DecodeTexture(b, img, nullptr);
    }

    EdenDsmodHostApi h{};
    h.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION;
    h.struct_size = sizeof h;
    h.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
    h.capabilities = ~0ull;
    h.title_id = kTitle;
    h.main_base = 0x80000000;
    h.main_size = 0x8000000;
    h.get_tick = [](void*) -> uint64_t { static uint64_t t; return ++t; };
    h.get_heap_begin = [](void*) -> uint64_t { return 0x100000000; };
    h.get_heap_end = [](void*) -> uint64_t { return 0x300000000; };
    h.is_mapped = [](void*, uint64_t, uint64_t) -> EdenDsmodBool { return mode != 0; };
    h.read_memory = Memory;
    h.get_read_pointer = [](void*, uint64_t, size_t) -> const uint8_t* { return nullptr; };
    h.write_memory = [](void*, uint64_t, const void*, size_t) -> EdenDsmodBool { ++writes; return EDEN_DSMOD_TRUE; };
    h.log = [](void*, uint32_t, const char*) {};
    h.begin_output = [](void*) {};
    h.end_output = [](void*) {};
    h.publish_i64 = [](void*, const char* n, int64_t v) { ints[n] = v; };
    h.publish_f64 = [](void*, const char*, double) {};
    h.publish_text = [](void*, const char*, const char*) {};
    h.publish_address = [](void*, const char*, uint64_t) {};
    h.publish_map = [](void*, const EdenDsmodMapFrame*) {};
    h.read_romfs = [](void*, const char*, uint64_t, void*, size_t) -> size_t { return 0; };
    h.get_i64 = [](void*, const char* n, int64_t f) -> int64_t { const auto i = ints.find(n); return i == ints.end() ? f : i->second; };
    h.get_f64 = [](void*, const char*, double f) { return f; };
    h.get_text = [](void*, const char* n) -> const char* {
        static const char* const pages[] = {"live", "items", "character", "story", "community", "fight"};
        return std::strcmp(n, "__page") ? nullptr : pages[page];
    };
    assert(Create(&h, "{}") == nullptr);   // another build
    for (size_t i = 0; i < 32; ++i) h.build_id[i] = uint8_t(std::stoi(std::string(kBuild + 2 * i, 2), nullptr, 16));

    for (mode = 0; mode < 4; ++mode) {
        void* inst = Create(&h, "{}");
        assert(inst);
        for (int t = 0; t < 2400; ++t) {
            page = t / 400;
            kApi.sample(inst, &h);
            kApi.tick(inst, &h);
        }
        for (const char* key : {"kk:t:300:60:30:l:FFFFFF:-:Test", "kk:pause:840:300", "kk:x:", "kk:cn:-5:9:9", "junk", ""})
            kExt.load_image(inst, &h, key, nullptr, [](void*, uint32_t, uint32_t, const uint8_t*, size_t) {});
        for (const char* a : {"mod:none", "kk:zoom", ""}) kExt.on_action(inst, a, 3);
        kApi.destroy(inst);
        assert(writes == 0);
        ints.clear();
    }
    std::printf("dsmod-kk: build gate, damaged files and junk memory OK\n");
    return 0;
}
