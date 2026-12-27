#include "ui/overlay.h"

#include <cassert>
#include <climits>
#include <cstring>
#include <vector>

namespace {
using Byte = std::uint8_t;
using Pixel = std::uint32_t;
using namespace spira::icons;
using namespace spira::ui;
constexpr Pixel red = 0xff0000ffu, blue = 0xffff0000u, grey = 0xff565656u;

// A synthetic, uncompressed VBF member. The two halves of the wide sheet
// have different colors. One-pixel blue rules mark each edge of its rows.
struct File {
    EdenDsmodHostApi host{};
    std::vector<Byte> bytes;
    unsigned body, calls = 0;
    static constexpr unsigned header = 3149;
    void put(unsigned at, unsigned value) {
        for (int i = 0; i < 4; ++i) bytes.at(at + i) = Byte(value >> (i * 8));
    }
    static std::size_t read(void* user, const char* path, std::uint64_t off,
                            void* dst, std::size_t size) {
        auto& s = *static_cast<File*>(user);
        assert(!std::strcmp(path, "data/FFX_Data.vbf"));
        ++s.calls;
        if (!dst) return s.bytes.size();
        assert(off <= s.bytes.size() && size <= s.bytes.size() - off);
        std::memcpy(dst, &s.bytes[off], size);
        return size;
    }
    explicit File(bool wide) {
        host.userdata = this;
        host.read_romfs = read;
        const char* name = wide ? "ffx_data/gamedata/ps3data/menu/nvn/battle_kuang.dds.phyre"
                                : "ffx_data/gamedata/ps3data/menu_us/nvn/meswin.dds.phyre";
        const unsigned width = wide ? 2048 : 1024, payload = width * 1024;
        const unsigned slot = wide ? 2627 : 2550, count = slot + 1;
        const unsigned row = 16 + 32 * (slot + count), index = 16 + 64 * count;
        const unsigned span = std::strlen(name) + 5;
        body = index + span + 2 * (payload / 65536 + 1);
        bytes.resize(body + header + payload);
        std::memcpy(bytes.data(), "SRYK", 4);
        put(4, body);
        put(8, count);
        put(row + 8, header + payload);
        put(row + 16, body);
        put(index, span);
        std::memcpy(&bytes[index + 4], name, span - 4);
        bytes[body - 2] = Byte(header);
        bytes[body - 1] = Byte(header >> 8);
        std::memcpy(&bytes[body], "RYHP", 4);
        put(body + 80, payload);
        put(body + header - 173, width);
        put(body + header - 169, 1024);
        std::memcpy(&bytes[body + header - 42], "DXT5", 4);

        // Each 8 KiB column covers 16 by 512 texels. Color selectors
        // occupy one byte per scanline at the end of each BC3 block.
        for (unsigned off = 0; off < payload; off += 16) {
            const auto at = body + header + off;
            bytes[at] = 255;
            put(at + 8, 0x001ff800); // RGB565 red and blue
            const bool right = off % (payload / 2) >= 1024 * 512;
            const int raw = (off / (payload / 2)) * 512 + (off / 512 % 16) * 32 +
                            (off / 64 % 4) * 8 + (off / 16 % 2) * 4;
            for (int k = 0; k < 4; ++k) {
                const int y = 1023 - raw - k;
                const bool line = y == 95 || y == 99 || y == 140 || y == 146 ||
                                  y == 544 || y == 550 || y == 592 || y == 598;
                if (right != line) bytes[at + 12 + k] = 0x55;
            }
        }
    }
};
}  // namespace

int main() {
    File frame(true), text(false);
    Menu menu;
    constexpr int w = 1154, h = 204;
    std::vector<Pixel> pixels(w * h, grey);
    const MenuRect all{0, 0, w, h};
    auto paint = [&](Overlay kind, MenuRect dst, int a = 255) {
        return overlay(menu, kind == Overlay::Help ? &text.host : &frame.host,
                       pixels.data(), w, h, dst, kind, a);
    };
    const auto initial = pixels;
    for (auto r : {MenuRect{INT_MIN, 0, w, h}, MenuRect{0, INT_MAX, 2, 2},
                   MenuRect{0, 0, -1, 3}, MenuRect{0, 0, 1, INT_MAX}})
        assert(!paint(Overlay::Stat, r));
    assert(!paint(Overlay::Stat, all, 0) && !paint(Overlay::Strip, all, 256));
    assert(!paint(Overlay(-1), all));
    assert(!overlay(menu, nullptr, pixels.data(), w, h, all, Overlay::Strip));
    assert(!menu.draw(&frame.host, MenuSheet::XFrame, {2047, 0, 2, 1}, pixels.data(), w, h, all));
    assert(!frame.calls && pixels == initial);

    // A wrong declared width is a safe miss. After reinitialization, verify
    // both sides of the wide image and fixed-height trims at a tall scale.
    frame.put(frame.body + File::header - 173, 1024);
    assert(!paint(Overlay::Stat, all) && pixels == initial);
    frame.put(frame.body + File::header - 173, 2048);
    menu.clear();
    assert(paint(Overlay::Stat, all));
    const unsigned calls = frame.calls;
    for (int y = 0; y < h; ++y) {
        const bool trim = y == 0 || y == 4 || y == h - 7 || y == h - 1;
        assert(pixels[y * w] == (trim ? blue : red));
        assert(pixels[y * w + w - 1] == (trim ? red : blue));
    }
    assert(paint(Overlay::Strip, {0, 0, w, 89}));
    for (int y = 0; y < 89; ++y) {
        const bool trim = y == 0 || y == 6 || y == 82 || y == 88;
        assert(pixels[y * w] == (trim ? blue : red));
        assert(pixels[y * w + w - 1] == (trim ? red : blue));
    }
    pixels = initial;
    assert(paint(Overlay::Stat, {w - 1, -10, 30, 40}));
    assert(pixels[w - 1] == red && pixels[w - 2] == grey);
    assert(pixels[30 * w - 1] == blue && pixels[31 * w - 1] == grey);
    assert(paint(Overlay::Strip, {0, 0, 1, 1}) && pixels[0] == red);
    assert(frame.calls == calls);
    assert(paint(Overlay::Help, {4, 2, 73, 24}));
    assert(pixels[2 * w + 4] == red && pixels[2 * w + 3] == grey);
    assert(text.calls && frame.calls == calls);
}
