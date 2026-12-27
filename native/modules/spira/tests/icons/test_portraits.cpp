#include "icons/portraits.h"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;
using spira::icons::Portraits;
using Frame = std::array<std::uint32_t, 1024>;

void put(Bytes& out, std::size_t at, std::uint32_t value) {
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

void check(Fixture& f, const char* actor) {
    Frame color{};
    Portraits art;
    auto draw = [&](const char* n) {
        return art.draw(&f.host, f.sequel, n, color.data(), 32, 32, 16, 16, 14);
    };
    assert(!draw(nullptr) && !draw("unrecognised") && f.requests == 0);
    assert(draw(actor) && color[16 * 32 + 16] == 0xff0000ffu && color[0] == 0);
    assert(color[10 * 32 + 10] == 0xffff0000u);  // blue
    assert(color[10 * 32 + 22] == 0xff00ffffu);  // yellow
    assert(color[22 * 32 + 10] == 0xff00ff00u);  // green
    assert(color[22 * 32 + 22] == 0xff0000ffu);  // red
    const auto cached = f.requests;
    color.fill(0);
    assert(draw(actor) && color[16 * 32 + 16] == 0xff0000ffu && f.requests == cached);
    const auto original = color;
    for (unsigned at : {0u, 80u, Fixture::header - 173, Fixture::header - 169, Fixture::header - 42}) {
        f.archive[f.body + at] ^= 1;
        Portraits bad;
        assert(!bad.draw(&f.host, f.sequel, actor, color.data(), 32, 32, 16, 16, 14));
        assert(color == original);
        const auto failed = f.requests;
        assert(!bad.draw(&f.host, f.sequel, actor, color.data(), 32, 32, 16, 16, 14));
        assert(f.requests == failed);
        f.archive[f.body + at] ^= 1;
    }
}
}  // namespace

int main() {
    Fixture x(false, "ffx_data/gamedata/ps3data/menu/cloudsavetex/nvn/face01.dds.phyre",
              2704, 256, 256);
    check(x, "Tidus");
    Fixture y(true, "ffx-2_data/gamedata/ps3data/menu/cloudsavetex/nvn/1_1.dds.phyre", 4242, 256, 256, 24064);
    check(y, "Yuna");
    Fixture r(true, "ffx-2_data/gamedata/ps3data/menu/cloudsavetex/nvn/2_11.dds.phyre",
              4260, 256, 256, 24064);
    check(r, "Rikku");
    Fixture p(true, "ffx-2_data/gamedata/ps3data/menu/cloudsavetex/nvn/3_4.dds.phyre",
              4284, 256, 256, 24064);
    check(p, "Paine");

    // A dressphere change reloads only the requested person. If a KO hides
    // the current job, keep their previously observed costume.
    Fixture m(true, "ffx-2_data/gamedata/ps3data/menu/cloudsavetex/nvn/1_2.dds.phyre",
              4248, 256, 256, 24064);
    Portraits art;
    Frame pixels{};
    assert(art.draw(&y.host, true, "Yuna", pixels.data(), 32, 32, 16, 16, 14, "Gunner"));
    assert(art.draw(&m.host, true, "Yuna", pixels.data(), 32, 32, 16, 16, 14, "Gun Mage"));
    const auto n = m.requests;
    assert(!art.draw(&m.host, true, "Yuna", pixels.data(), 32, 32, 16, 16, 14, "Unknown"));
    Portraits fresh;
    assert(!fresh.draw(&m.host, true, "Yuna", pixels.data(), 32, 32, 16, 16, 14, "KO"));
    assert(m.requests == n);
    assert(n > 0);
    assert(art.draw(&m.host, true, "Yuna", pixels.data(), 32, 32, 16, 16, 14, "KO"));
    assert(m.requests == n);
    assert(!art.draw(&m.host, true, "Tidus", pixels.data(), 32, 32, 16, 16, 14));
    assert(m.requests == n);
    Fixture alt(true, "ffx-2_data/gamedata/ps3data/menu/face_data/nvn/paineface_004.dds.phyre",
                4193, 256, 256);
    check(alt, "Paine");

    // A costume with a transparent upper half should sit higher in the
    // medallion. The lower corners retain their original left/right order.
    for(unsigned i=0;i<65536;i+=16)
        if(i%4096>=2048)alt.archive[alt.body+Fixture::header+i]=0;
    Portraits padded;
    Frame framed{};
    assert(padded.draw(&alt.host,true,"Paine",framed.data(),32,32,16,16,14,"Warrior"));
    assert(framed[13*32+10]==0xff00ff00u && framed[13*32+22]==0xff0000ffu);
    assert(framed[6*32+16]==0);
}
