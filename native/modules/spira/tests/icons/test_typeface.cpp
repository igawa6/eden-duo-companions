#include "icons/typeface.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <climits>
#include <cstring>
#include <string>
#include <vector>

namespace {
using Byte = std::uint8_t;
using Pixel = std::uint32_t;
using spira::icons::Typeface;
constexpr unsigned header = 3157, payload = 512 * 4096;
constexpr int width = 192, height = 80;
constexpr Pixel black = 0xff000000u, red = 0xff0000ffu;

// Two synthetic raw members. A single 4x4 BC3 block per test character
// distinguishes page, row, column and vertical orientation.
struct Font {
    EdenDsmodHostApi host{};
    std::vector<Byte> bytes;
    unsigned body, reads = 0;
    bool mounted = false, sequel;

    void put(unsigned at, unsigned value) {
        for (unsigned i = 0; i < 4; ++i) bytes[at + i] = Byte(value >> (8 * i));
    }
    unsigned base(unsigned page) const { return body + page * (payload + header); }
    void mark(unsigned page, int x, int y, Byte alpha) {
        const unsigned col = x / 4 * 16, row = (4095 - y) / 4;
        const unsigned offset = (row / 128) * 262144 + (col / 64) * 8192 +
            (row % 128 / 8) * 512 + (col & 32) * 8 + (row & 6) * 32 +
            (col & 16) * 2 + (row & 1) * 16;
        bytes[base(page) + header + offset] = alpha;
    }
    explicit Font(bool x2) : sequel(x2) {
        host.userdata = this;
        host.read_romfs = read;
        host.get_i64 = query;
        const unsigned count = x2 ? 4489 : 2996;
        const unsigned index = 16 + 64 * count;
        const unsigned blocks = index + 4 + 256;
        body = blocks + 2 * 33 * 2;
        bytes.resize(body + 2 * (payload + header));
        std::memcpy(bytes.data(), "SRYK", 4);
        put(4, body);
        put(8, count);
        put(index, blocks - index);
        for (unsigned page = 0; page < 2; ++page) {
            const auto row = 16 + 32 * (2 * count - 2 + page);
            put(row, 33 * page);
            put(row + 8, header + payload);
            put(row + 16, base(page));
            put(row + 24, 128 * page);
            const std::string name = std::string(x2 ? "ffx-2" : "ffx") +
                "_data/gamedata/ps3data/menu/base_ftc/nvn/font_0_" +
                std::to_string(page) + ".dds.phyre";
            std::memcpy(&bytes[index + 4 + 128 * page], name.c_str(), name.size() + 1);
            bytes[blocks + 66 * page + 64] = Byte(header);
            bytes[blocks + 66 * page + 65] = Byte(header >> 8);
            const unsigned start = base(page);
            std::memcpy(&bytes[start], "RYHP", 4);
            put(start + 80, payload);
            put(start + header - 173, 512);
            put(start + header - 169, 4096);
            std::memcpy(&bytes[start + header - 42], "DXT5", 4);
        }
        mark(0, 8, 24, 255);                          // 0
        mark(1, 224, 40, 255);                        // 9
        mark(1, 5 * 56, 36, 255);                    // !
        mark(1, 6 * 56, 36, 255);                    // ~
        mark(1, 7 * 56, 28, 255);                    // %
        mark(0, 1 * 56, 116, 255);                   // *
        mark(1, 5 * 56, 116, 255);                   // =
        mark(1, 2 * 56, 116, 255);                   // -
        mark(1, 3 * 56, 120, 255);                   // /
        mark(0, 4 * 56, 128, 255);                   // :
        mark(0, 3 * 56, 128, 255);                   // .
        mark(1, 4 * 56, 120, 255);                   // ;
        mark(1, 6 * 56, 120, 255);                   // ?
        mark(1, 2 * 56, 168, 255);                   // first quotation stroke
        mark(1, 2 * 56 + 12, 168, 255);              // second stroke
        if (!x2) mark(0, 0, 3824, 255);              // separate apostrophe
        mark(0, 5 * 56, x2 ? 828 : 844, 255);        // A
        mark(1, 5 * 56, x2 ? 828 : 844, 128);        // B
        mark(1, 8 * 56, x2 ? 908 : 924, 255);        // Z
        mark(0, 0, x2 ? 980 : 996, 255);             // a
        mark(1, 3 * 56, x2 ? 1060 : 1080, 255);      // z
    }
    static std::size_t read(void* user, const char* path, std::uint64_t offset,
                            void* dst, std::size_t size) {
        auto& f = *static_cast<Font*>(user);
        assert(f.mounted);
        assert(!std::strcmp(path, f.sequel ? "aoc:data/FFX2_Data.vbf" : "data/FFX_Data.vbf"));
        ++f.reads;
        if (!dst) return f.bytes.size();
        assert(size <= 65536 && offset <= f.bytes.size() && size <= f.bytes.size() - offset);
        std::memcpy(dst, &f.bytes[offset], size);
        return size;
    }
    static std::int64_t query(void* user, const char* key, std::int64_t) {
        auto& f = *static_cast<Font*>(user);
        assert(!std::strcmp(key, f.sequel ? "__source:aoc" : "__source:romfs"));
        return f.mounted;
    }
};

void check(Typeface& face, bool x2) {
    Font font(x2);
    std::array<Pixel, width * height> image;
    image.fill(black);
    const auto blank = image;
    const int cap = x2 ? 44 : 45, top = x2 ? 32 : 34;
    auto draw = [&](std::string_view label, int x = 32, int align = 0,
                    int span = width, int opacity = 255) {
        return face.draw(&font.host, x2, image.data(), width, height, x, 60, label,
                         cap, span, 0xff0000, align, opacity, false);
    };
    assert(!draw("A"));
    font.mounted = true;
    assert(!draw("") && !draw("   ") && !draw("A#") && !draw("A\xc3\xa9"));
    assert(!draw("A", INT_MIN) && !draw("A", INT_MAX) && !draw("A", 0, -1));
    assert(!draw("A", 0, 3) && !draw("A", 0, 2, 0) && !draw("A", 0, 0, 40, 256));
    assert(!face.measure(&font.host, x2, "A#", cap));
    assert(!face.measure(&font.host, x2, "A\xe2\x80", cap));
    assert(!face.measure(&font.host, x2, std::string(513, 'A'), cap));
    assert(!draw(std::string(513, 'A')));
    assert(image == blank && !font.reads);
    assert(!draw("AC") && image == blank);
    const unsigned reads = font.reads;
    assert(reads && draw("AB"));
    assert(image[top * width + 32] == red && image[top * width + 40] == (black | 128));
    assert(std::count(image.begin(), image.end(), red) == 16);
    image = blank;
    assert(draw("09AZaz") && std::count(image.begin(), image.end(), red) == 96);
    image = blank;
    assert(draw("0-9/0:9%") && std::count(image.begin(), image.end(), red) == 128);
    image = blank;
    assert(draw("0*9=~0") && std::count(image.begin(), image.end(), red) == 96);
    image = blank;
    assert(face.measure(&font.host, x2, "AB", cap) == 12);
    assert(face.measure(&font.host, x2, " ", cap) == (x2 ? 31 : 30));
    assert(face.measure(&font.host, x2, "A B", cap) == (x2 ? 43 : 42));
    assert(face.measure(&font.host, x2, "'", cap) == 4);
    assert(face.measure(&font.host, x2, "\"", cap) == 16);
    assert(face.measure(&font.host, x2, "\xe2\x80\xa6", cap) ==
           face.measure(&font.host, x2, "...", cap));
    assert(draw("A B", 32, 1) && image[top * width + 11] == red);
    image = blank;
    assert(draw("!?;\"'...") && std::count(image.begin(), image.end(), red) == 144);
    const auto ASCII = image;
    image = blank;
    assert(draw("!?;\xe2\x80\x9c\xe2\x80\x99\xe2\x80\xa6") && image == ASCII);
    image = blank;
    assert(face.draw(&font.host, x2, image.data(), width, height, 32, 60, "A", cap,
                     width, 0xfffefa));
    const auto white = image;
    const auto front = image[top * width + 32] & 255;
    assert(front == (x2 ? 213u : 208u));
    assert(image[top * width + 32] == (black | front * 0x010101u));
    assert(image[(top + 5) * width + 37] == 0xff161616u);
    image = blank;
    assert(face.draw(&font.host, x2, image.data(), width, height, 32, 60, "A", cap,
                     width, 0xffffff) && image == white);
    image = blank;
    assert(face.draw(&font.host, x2, image.data(), width, height, 32, 60, "A", cap,
                     width, 0xffe492, 0, 255, false));
    const Pixel gold = image[top * width + 32];
    assert((gold & 255) > ((gold >> 8) & 255) && ((gold >> 8) & 255) > ((gold >> 16) & 255));
    image = blank;
    assert(draw("AB", 32, 2) && image[top * width + 20] == red);
    image = blank;
    assert(draw("A", -2, 0, width, 128) && image[top * width] == (black | 128));
    image = blank;
    assert(!draw("A", width) && image == blank);
    assert(draw("AB", 0, 0, 6));
    for (int i = 0; i < width * height; ++i) assert(i % width < 6 || image[i] == black);
    assert(font.reads == reads);

    face.clear();
    font.bytes[font.base(1) + header - 42] ^= 1;
    image = blank;
    assert(!draw("AB") && image == blank);
    const auto missed = font.reads;
    font.bytes[font.base(1) + header - 42] ^= 1;
    assert(!draw("AB") && image == blank && font.reads == missed);
    face.clear();
    assert(draw("AB"));
}
}  // namespace

int main() {
    Typeface face;
    check(face, false);
    check(face, true);
    return 0;
}
