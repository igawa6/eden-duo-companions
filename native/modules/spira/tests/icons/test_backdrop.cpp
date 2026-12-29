#include "icons/backdrop.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <climits>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace {
using spira::icons::backdrop;
using spira::icons::scenery;
using Byte = std::uint8_t;
using Pixel = std::uint32_t;
constexpr Pixel red = 0xff0000ffu, green = 0xff00ff00u, blue = 0xffff0000u;
constexpr Pixel white = 0xffffffffu, black = 0xff000000u;

struct Sheet {
    unsigned slot;
    const char* path;
    unsigned header, width, height;
    bool bc3 = false;
    unsigned payload() const { return width * height / (bc3 ? 1 : 2); }
};

// Synthetic, uncompressed archive. BC1 blocks default to solid black and
// BC3 blocks to transparent. Offsets in data point at each sheet's pixels.
struct File {
    EdenDsmodHostApi host{};
    std::vector<Byte> bytes;
    std::vector<unsigned> data;
    unsigned calls = 0, body, header, row, name;
    bool mounted = true, sequel;

    void put(unsigned offset, unsigned value) {
        for (int i = 0; i < 4; ++i) bytes.at(offset + i) = Byte(value >> (8 * i));
    }
    void block(unsigned offset, unsigned color) {
        put(body + header + offset, color);
    }
    static std::size_t read(void* user, const char* path, std::uint64_t off,
                            void* dst, std::size_t n) {
        auto& s = *static_cast<File*>(user);
        assert(!std::strcmp(path, s.sequel ? "aoc:data/FFX2_Data.vbf" : "data/FFX_Data.vbf"));
        assert(s.mounted);
        ++s.calls;
        if (!dst) return s.bytes.size();
        assert(off <= s.bytes.size() && n <= s.bytes.size() - off && n <= 65536);
        std::memcpy(dst, &s.bytes[off], n);
        return n;
    }
    static std::int64_t query(void* user, const char* key, std::int64_t) {
        auto& s = *static_cast<File*>(user);
        assert(!std::strcmp(key, s.sequel ? "__source:aoc" : "__source:romfs"));
        return s.mounted;
    }

    File(bool x2, std::initializer_list<Sheet> sheets) : sequel(x2) {
        assert(sheets.size());
        header = sheets.begin()->header;
        host.userdata = this;
        host.read_romfs = read;
        host.get_i64 = query;
        unsigned count = 0, span = 4, blocks = 0;
        for (const auto& s : sheets) {
            count = std::max(count, s.slot + 1);
            span += std::strlen(s.path) + 1;
            blocks += s.payload() / 65536 + 1;
        }
        row = 16 + 32 * (count + sheets.begin()->slot);
        name = 16 + 64 * count + 4;
        body = name - 4 + span + 2 * blocks;
        bytes.resize(body);
        std::memcpy(bytes.data(), "SRYK", 4);
        put(4, body);
        put(8, count);
        put(name - 4, span);
        unsigned path = name, first = 0;
        for (const auto& s : sheets) {
            const unsigned record = 16 + 32 * (count + s.slot);
            const unsigned base = bytes.size(), pixels = base + s.header;
            data.push_back(pixels);
            bytes.resize(pixels + s.payload());
            put(record, first);
            put(record + 8, s.header + s.payload());
            put(record + 16, base);
            put(record + 24, path - name);
            std::memcpy(&bytes[path], s.path, std::strlen(s.path) + 1);
            path += std::strlen(s.path) + 1;
            first += s.payload() / 65536 + 1;
            const unsigned end = name - 4 + span + 2 * first;
            bytes[end - 2] = Byte(s.header);
            bytes[end - 1] = Byte(s.header >> 8);
            std::memcpy(&bytes[base], "RYHP", 4);
            put(base + 80, s.payload());
            put(pixels - 173, s.width);
            put(pixels - 169, s.height);
            std::memcpy(&bytes[pixels - 42], s.bc3 ? "DXT5" : "DXT1", 4);
        }
    }
};

void failures(File& s) {
    std::array<Pixel, 16> dst{};
    dst.fill(0x12345678);
    const auto original = dst;
    auto paint = [&] { return backdrop(&s.host, s.sequel, dst.data(), 4, 4); };
    s.mounted = false;
    assert(!paint());
    s.mounted = true;
    assert(!backdrop(nullptr, s.sequel, dst.data(), 4, 4));
    assert(!backdrop(&s.host, s.sequel, nullptr, 4, 4));
    for (int bad : {INT_MIN, 0, 8193, INT_MAX}) {
        assert(!backdrop(&s.host, s.sequel, dst.data(), bad, 4));
        assert(!backdrop(&s.host, s.sequel, dst.data(), 4, bad));
    }
    assert(!s.calls && dst == original);
    for (auto at : {s.name, s.body, s.body + 80, s.body + s.header - 173,
                    s.body + s.header - 169, s.body + s.header - 42}) {
        s.bytes[at] ^= 1;
        assert(!paint() && dst == original);
        s.bytes[at] ^= 1;
    }
    --s.bytes[s.row + 8];
    --s.bytes[s.body - 2];
    assert(!paint() && dst == original);
    ++s.bytes[s.row + 8];
    ++s.bytes[s.body - 2];
    s.bytes.pop_back();
    assert(!paint() && dst == original);
    s.bytes.push_back(0);
}

constexpr unsigned column = 16 * 512;      // 32 BC1 pixels or 16 BC3 pixels
constexpr unsigned last = 15 * 512 + 208; // block row 127 in a column
void check_x() {
    File s(false, {{2630, "ffx_data/gamedata/ps3data/menu/nvn/ffx_bg.dds.phyre", 3141, 2048, 1024}});
    failures(s);
    // (16,16) to (1903,1007) in a top-down 2048x1024 texture.
    constexpr unsigned band = 64 * column;
    constexpr unsigned left = 256, right = 59 * column + 40;
    constexpr unsigned top = band + 15 * 512 + 80, bottom = 128;
    s.block(top + left, 0xf800);
    s.block(top + right, 0x07e0);
    s.block(bottom + left, 0x001f);
    s.block(bottom + right, 0xffff);

    // The center straddles four BC1 blocks across vertical bands. Averaging
    // all four colors at equal weights must give a neutral gray.
    constexpr unsigned mid = 29 * column + 296, next = 30 * column;
    s.block(band + mid, 0xf800);
    s.block(band + next, 0x07e0);
    s.block(last + mid, 0x001f);
    s.block(last + next, 0xffff);
    Pixel center = 0;
    assert(backdrop(&s.host, false, &center, 1, 1) && center == 0xff808080u);
    constexpr int w = 1240, h = 1080;
    std::vector<Pixel> dst(w * h + 2);
    assert(backdrop(&s.host, false, &dst[1], w, h));
    assert(dst.front() == 0 && dst.back() == 0);
    assert(dst[1] == red && dst[w] == green);
    assert(dst[1 + (h - 1) * w] == blue && dst[h * w] == white);
    assert(dst[1 + 5 * w] == black && dst[1 + 3] == black);
}

void check_x2() {
    File s(true, {{3849, "ffx-2_data/gamedata/ps3data/menu/nvn/menuback.dds.phyre", 3149, 512, 512}});
    failures(s);
    constexpr unsigned right = 15 * column + 296;
    s.block(last, 0xf800);
    s.block(last + right, 0x07e0);
    s.block(0, 0x001f);
    s.block(right, 0xffff);
    s.host.get_i64 = nullptr;
    Pixel base = red;
    const auto missing = scenery(&s.host, &base, 1, 1);
    assert(!missing.dial && !missing.globe && base == red);
    for (int w : {1, 127, 512, 513, 1240}) {
        constexpr int h = 1080;
        std::vector<Pixel> dst(w * h + 2);
        assert(backdrop(&s.host, true, &dst[1], w, h));
        assert(dst.front() == 0 && dst.back() == 0);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const int i = x % 512, j = y % 512;
                Pixel expected = black;
                if (j < 4) expected = i < 4 ? red : i >= 508 ? green : black;
                if (j >= 508) expected = i < 4 ? blue : i >= 508 ? white : black;
                assert(dst[1 + y * w + x] == expected);
            }
        }
    }
}

void check_scenery() {
    File s(true, {
        {3883, "ffx-2_data/gamedata/ps3data/menu/menu_mahojin/tex/nvn/14336_19_0_0_512_512.dds.phyre",
         3173, 2048, 2048, true},
        {3884, "ffx-2_data/gamedata/ps3data/menu/menu_earth/tex/nvn/12992_19_0_0_256_256.dds.phyre",
         3173, 1024, 1024, true},
        {3885, "ffx-2_data/gamedata/ps3data/menu/menu_earth/tex/nvn/13248_19_0_0_256_256.dds.phyre",
         3173, 1024, 1024},
    });
    const auto dial = s.data[0], clouds = s.data[1], ocean = s.data[2];
    // One opaque red BC3 block at the dial center (760,1283) in storage.
    const auto mark = dial + (2 * 128 + 47) * column + 8 * 512 + 256;
    s.put(mark, 255);
    s.put(mark + 8, 0xf800);
    for (unsigned i = 0; i < 1024 * 1024 / 2; i += 8) s.put(ocean + i, 0x001f);

    constexpr int side = 100, center = 1 + 81 * side + 87;
    constexpr Pixel background = 0xff171717u;
    std::array<Pixel, side * side + 2> dst{};
    auto paint = [&](bool has_dial, bool has_globe) {
        dst.fill(background);
        const auto result = scenery(&s.host, &dst[1], side, side);
        assert(result.dial == has_dial && result.globe == has_globe);
        assert(dst.front() == background && dst.back() == background && dst[1] == background);
        assert((dst[1 + 7 * side + 33] != background) == has_dial);
        assert((dst[1 + 33 * side + 4] != background) == has_dial);
        assert((dst[center] != background) == has_globe);
    };
    s.mounted = false;
    paint(false, false);
    const auto original = dst;
    assert(!s.calls);
    s.mounted = true;
    paint(true, true);
    const auto clear = dst;
    assert((clear[center] >> 16 & 255) > (clear[center] & 255));
    // At this resolution the globe center samples cloud texel (472,507).
    s.put(clouds + 30 * column - 64, 255);
    s.put(clouds + 30 * column - 64 + 8, 0xffff);
    paint(true, true);
    assert((dst[center] & 255) > (clear[center] & 255));
    s.bytes[clouds - 42] ^= 1; // A damaged cloud layer leaves the ocean intact.
    paint(true, true);
    assert(dst == clear);
    s.bytes[clouds - 42] ^= 1;
    s.bytes[dial - 42] ^= 1;
    paint(false, true);
    s.bytes[ocean - 42] ^= 1;
    paint(false, false);
    assert(dst == original); // No floating clouds without a valid globe.
    s.bytes[dial - 42] ^= 1;
    paint(true, false);
}
}  // namespace

int main() {
    check_x();
    check_x2();
    check_scenery();
}
