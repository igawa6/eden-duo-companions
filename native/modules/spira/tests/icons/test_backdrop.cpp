#include "icons/backdrop.h"

#include <array>
#include <cassert>
#include <climits>
#include <cstring>
#include <vector>

namespace {
using spira::icons::backdrop;
using Byte = std::uint8_t;
using Pixel = std::uint32_t;
constexpr Pixel red = 0xff0000ffu, green = 0xff00ff00u, blue = 0xffff0000u;
constexpr Pixel white = 0xffffffffu, black = 0xff000000u;

// A synthetic archive holding only the requested directory record. All BC1
// blocks default to solid black. The test supplies the corners and center.
struct File {
    EdenDsmodHostApi host{};
    std::vector<Byte> bytes;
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

    explicit File(bool x2) : header(x2 ? 3149 : 3141), sequel(x2) {
        host.userdata = this;
        host.read_romfs = read;
        host.get_i64 = query;
        const unsigned slot = x2 ? 3849 : 2630;
        const char* path = x2 ? "ffx-2_data/gamedata/ps3data/menu/nvn/menuback.dds.phyre"
                              : "ffx_data/gamedata/ps3data/menu/nvn/ffx_bg.dds.phyre";
        const unsigned width = x2 ? 512 : 2048, height = x2 ? 512 : 1024;
        const unsigned payload = width * height / 2;
        const unsigned count = slot + 1, span = 4 + std::strlen(path) + 1;
        row = 16 + 32 * (count + slot);
        name = 16 + 64 * count + 4;
        body = name - 4 + span + 2 * (payload / 65536 + 1);
        bytes.resize(body + header + payload);
        std::memcpy(bytes.data(), "SRYK", 4);
        put(4, body);
        put(8, count);
        put(row + 8, header + payload);
        put(row + 16, body);
        put(name - 4, span);
        std::memcpy(&bytes[name], path, span - 4);
        bytes[body - 2] = Byte(header);
        bytes[body - 1] = Byte(header >> 8);
        std::memcpy(&bytes[body], "RYHP", 4);
        put(body + 80, payload);
        put(body + header - 173, width);
        put(body + header - 169, height);
        std::memcpy(&bytes[body + header - 42], "DXT1", 4);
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

constexpr unsigned column = 16 * 512;      // 32 pixels wide
constexpr unsigned last = 15 * 512 + 208; // block row 127 in a column
void check_x() {
    File s(false);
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
    File s(true);
    failures(s);
    constexpr unsigned right = 15 * column + 296;
    s.block(last, 0xf800);
    s.block(last + right, 0x07e0);
    s.block(0, 0x001f);
    s.block(right, 0xffff);
    s.host.get_i64 = nullptr;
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
}  // namespace

int main() {
    check_x();
    check_x2();
}
