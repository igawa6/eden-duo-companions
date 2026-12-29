#pragma once
#include "dsmod_module_abi.h"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

namespace portrait_test {
using Bytes = std::vector<std::uint8_t>;
inline void put(Bytes& out, std::size_t at, std::uint32_t value) {
    for (int j = 0; j < 4; ++j) out[at + j] = (value >> (8 * j)) & 255;
}

// Build a miniature directory with only one usable entry and an asymmetric
// synthetic BC3 surface. All other records are empty.
struct Fixture {
    Bytes archive;
    EdenDsmodHostApi host{};
    bool sequel;
    unsigned requests = 0;
    std::size_t body = 0;
    static constexpr unsigned header = 512;
    Fixture(bool x2, const char* name, unsigned slot, unsigned w, unsigned h, unsigned mips = 0) : sequel(x2) {
        host.userdata = this;
        host.read_romfs = read;
        const unsigned count = slot + 1;
        const unsigned index = 16 + count * 64;
        const unsigned row = 16 + count * 32 + slot * 32;
        const unsigned span = 4 + std::strlen(name) + 1;
        const unsigned table = index + span;
        const unsigned size = header + w * h + mips;
        const unsigned blocks = (size + 65535) / 65536;
        body = table + 2 * blocks;
        archive.resize(body + size);
        std::memcpy(archive.data(), "SRYK", 4);
        put(archive, 4, body);
        put(archive, 8, count);
        put(archive, row + 8, size);
        put(archive, row + 16, body);
        put(archive, index, span);
        std::memcpy(&archive[index + 4], name, span - 4);
        const unsigned tail = size % 65536;
        archive[body - 2] = tail & 255;
        archive[body - 1] = tail >> 8;
        auto* p = &archive[body];
        std::memcpy(p, "RYHP", 4);
        put(archive, body + 80, w * h + mips);
        put(archive, body + header - 173, w);
        put(archive, body + header - 169, h);
        std::memcpy(p + header - 42, "DXT5", 4);
        // Each 4 KiB column covers 16 pixels across and all 256 rows.
        // A column's first half covers the bottom of the original image.
        // Bottom left/right are green/red. Top left/right are blue/yellow.
        constexpr unsigned colors[] = {0x07e0, 0xf800, 0x001f, 0xffe0};
        for (unsigned i = 0; i < w * h; i += 16) {
            const unsigned quadrant = (i >= 32768 ? 1 : 0) + (i % 4096 >= 2048 ? 2 : 0);
            p[header + i] = 255;
            p[header + i + 8] = colors[quadrant] & 255;
            p[header + i + 9] = colors[quadrant] >> 8;
        }
    }

    static std::size_t read(void* user, const char* path, std::uint64_t off,
                            void* dst, std::size_t n) {
        auto& f = *static_cast<Fixture*>(user);
        const char* wanted = f.sequel ? "aoc:data/FFX2_Data.vbf" : "data/FFX_Data.vbf";
        assert(std::strcmp(path, wanted) == 0);
        ++f.requests;
        if (!dst) return f.archive.size();
        assert(off < f.archive.size() && n <= f.archive.size() - off && n <= 65536);
        std::memcpy(dst, &f.archive[off], n);
        return n;
    }
};
}  // namespace portrait_test
