#include "icons/menu.h"

#include <array>
#include <cassert>
#include <climits>
#include <cstring>
#include <vector>

namespace {
using Byte = std::uint8_t;
using Pixel = std::uint32_t;
using spira::icons::Menu;
using spira::icons::MenuSheet;
using Rect = spira::icons::MenuRect;
constexpr Pixel black = 0xff000000, red = 0xff0000ff, green = 0xff00ff00;
constexpr Pixel blue = 0xffff0000, yellow = 0xff00ffff;
constexpr unsigned payload = 1024 * 1024;

// Only the requested directory record is present. Blocks use synthetic
// endpoint colors, with known locations in the two 512-pixel vertical bands.
struct Source {
    EdenDsmodHostApi host{};
    std::vector<Byte> bytes;
    unsigned body = 0, calls = 0;
    unsigned row;
    const unsigned header;
    bool mounted = true, sequel;

    void put(unsigned at, unsigned value) {
        for (unsigned i = 0; i < 4; ++i) bytes[at + i] = Byte(value >> (8 * i));
    }
    void block(unsigned address, unsigned rgb565, unsigned a = 255) {
        const auto at = body + header + address;
        bytes[at] = Byte(a);
        put(at + 8, rgb565);
    }
    Source(bool x2, unsigned slot, const char* name, unsigned head = 3149) : header(head), sequel(x2) {
        host.userdata = this;
        host.read_romfs = read;
        host.get_i64 = query;
        const unsigned count = slot + 1;
        row = 16 + 32 * (count + slot);
        const unsigned index = 16 + 64 * count;
        const unsigned span = 4 + std::strlen(name) + 1;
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
        put(body + header - 173, 1024);
        put(body + header - 169, 1024);
        std::memcpy(&bytes[body + header - 42], "DXT5", 4);

        // A GOB contains 16x32 BC3 pixels. The top row of the last GOB
        // in a 16-GOB column is block row 7, offset 192 + 16.
        constexpr unsigned last = 15 * 512 + 192 + 16;
        constexpr unsigned top = payload / 2 + last;
        block(top, 0xf800);
        bytes[body + header + top + 10] = 0x1f;
        bytes[body + header + top + 14] = 0x55; // blue in the second row
        block(top + 32, 0x07e0, 0);             // (4, 0) transparent green
        block(top + 256, 0x001f, 128);          // (8, 0) half-blue
        block(top + 8192, 0xffe0);              // (16, 0)
        block(payload / 2, 0xf800);             // (0, 511)
        block(last, 0x07e0);                    // (0, 512)
        block(0, 0x07e0);                       // bottom left
        block(payload - 16, 0x001f);            // top right
        block(63 * 8192 + 256 + 32, 0xffe0);   // bottom right
    }
    static std::size_t read(void* user, const char* path, std::uint64_t offset,
                            void* dst, std::size_t size) {
        auto& s = *static_cast<Source*>(user);
        assert(s.mounted);
        assert(!std::strcmp(path, s.sequel ? "aoc:data/FFX2_Data.vbf" : "data/FFX_Data.vbf"));
        ++s.calls;
        if (!dst) return s.bytes.size();
        assert(size <= 65536 && offset <= s.bytes.size() && size <= s.bytes.size() - offset);
        std::memcpy(dst, &s.bytes[offset], size);
        return size;
    }
    static std::int64_t query(void* user, const char* key, std::int64_t) {
        auto& s = *static_cast<Source*>(user);
        assert(!std::strcmp(key, s.sequel ? "__source:aoc" : "__source:romfs"));
        return s.mounted;
    }
};

void check(Source& file, MenuSheet sheet) {
    Menu menu;
    std::array<Pixel, 64> pixels{};
    pixels.fill(black);
    const Rect unit{0, 0, 1, 1};
    auto draw = [&](Rect src, Rect dst, int opacity = 255) {
        return menu.draw(&file.host, sheet, src, pixels.data(), 8, 8, dst, opacity);
    };
    file.mounted = false;
    assert(!draw(unit, unit));
    file.mounted = true;
    const auto initial = pixels;
    for (auto r : {Rect{INT_MIN, 0, 1, 1}, Rect{1, INT_MAX, 3, 4},
                   Rect{1, 0, INT_MAX, 1}, Rect{2, 2, 1, INT_MIN}, Rect{0, 0, 0, 0}}) {
        assert(!draw(unit, r) && !draw(r, unit));
    }
    assert(!draw({1023, 0, 2, 1}, unit) && !draw(unit, {-1, 0, 1, 1}));
    assert(!draw(unit, unit, 0) && !draw(unit, unit, 256));
    assert(!menu.draw(nullptr, sheet, unit, pixels.data(), 8, 8, unit));
    assert(!menu.draw(&file.host, MenuSheet(-1), unit, pixels.data(), 8, 8, unit));
    assert(!menu.draw(&file.host, sheet, unit, pixels.data(), 8, INT_MAX, unit));
    assert(!menu.draw(&file.host, sheet, unit, nullptr, 8, 8, unit));
    assert(file.calls == 0 && pixels == initial);

    assert(draw({0, 0, 4, 4}, {2, 2, 4, 4}));
    const auto calls = file.calls;
    assert(calls && pixels[18] == red && pixels[26] == blue && pixels[17] == black);
    assert(draw({0, 511, 1, 2}, {6, 0, 1, 2}) && pixels[6] == red && pixels[14] == green);
    assert(draw({16, 0, 1, 1}, unit) && pixels[0] == yellow);
    assert(draw({1023, 0, 1, 1}, unit) && pixels[0] == blue);
    assert(draw({0, 1023, 1, 1}, unit) && pixels[0] == green);
    assert(draw({0, 0, 1024, 1024}, {-1023, -1023, 1024, 1024}) && pixels[0] == yellow);

    // Only the last destination pixel intersects the canvas. Use the largest
    // accepted spans in both axes to exercise the tap products.
    assert(draw({0, 0, 1024, 1024}, {-8191, -8191, 8192, 8192}) && pixels[0] == yellow);
    assert(!draw(unit, {0, 0, 8193, 1}) && !draw(unit, {0, 0, 1, 8193}));

    pixels.fill(black);
    assert(!draw({4, 0, 1, 1}, {0, 0, 8, 8}) && pixels == initial);
    assert(draw({3, 0, 2, 1}, {0, 0, 4, 1}));
    assert(pixels[0] == red && pixels[1] == (black | 191) && pixels[2] == (black | 64));
    assert(pixels[3] == black);
    // Half of this 2x2 sprite is transparent green. Its other two texels
    // are red and blue. Both axes interpolate, without any green fringe.
    assert(draw({3, 0, 2, 2}, {1, 1, 1, 1}) && pixels[9] == 0xff400040u);
    // A one-pixel crop must not sample either adjacent color or alpha.
    assert(draw({3, 0, 1, 1}, {2, 2, 4, 4}));
    assert(pixels[18] == red && pixels[21] == red && pixels[42] == red && pixels[45] == red);
    assert(draw({8, 0, 1, 1}, {7, 7, 4, 4}, 128) && pixels.back() == 0xff400000u);
    assert(draw({8, 0, 1, 1}, {-3, 5, 4, 4}) && pixels[40] == 0xff800000u);

    // Force both slot and pixel-budget eviction, then hit the same sheet again.
    for (int i = 1; i <= 40; ++i) assert(draw(unit, {0, 0, i, 1}));
    for (int i = 254; i <= 261; ++i) assert(draw(unit, {0, 0, i, i}));
    assert(draw({1023, 0, 1, 1}, unit) && pixels[0] == blue && file.calls == calls);

    const auto before = pixels;
    // Truncate the declared length by one byte while keeping all markers.
    file.put(file.row + 8, payload + file.header - 1);
    --file.bytes[file.body - 2];
    menu.clear();
    assert(!draw(unit, unit) && pixels == before);
    ++file.bytes[file.body - 2];
    file.put(file.row + 8, payload + file.header);
    for (auto at : {0u, 80u, file.header - 173, file.header - 169, file.header - 42}) {
        file.bytes[file.body + at] ^= 1;
        menu.clear();
        assert(!draw(unit, unit) && pixels == before);
        const auto miss = file.calls;
        file.bytes[file.body + at] ^= 1;
        assert(!draw(unit, unit) && file.calls == miss && pixels == before);
    }
    menu.clear();
    assert(draw(unit, unit) && pixels[0] == red);
}
}  // namespace

int main() {
    Source a(false, 2548, "ffx_data/gamedata/ps3data/menu_us/nvn/battle.dds.phyre");
    Source b(false, 2550, "ffx_data/gamedata/ps3data/menu_us/nvn/meswin.dds.phyre");
    Source c(true, 3764, "ffx-2_data/gamedata/ps3data/menu_us/nvn/b_menu1.dds.phyre");
    Source d(true, 3765, "ffx-2_data/gamedata/ps3data/menu_us/nvn/b_menu2.dds.phyre");
    Source e(true, 3761, "ffx-2_data/gamedata/ps3data/menu_us/shape/tex/nvn/15872_19_0_0_256_256.dds.phyre", 3173);
    Source f(true, 3767, "ffx-2_data/gamedata/ps3data/menu_us/menu_plate/tex/nvn/12032_19_0_0_256_256.dds.phyre", 3173);
    check(a, MenuSheet::XBattle);
    check(b, MenuSheet::XWindow);
    check(c, MenuSheet::X2Battle1);
    check(d, MenuSheet::X2Battle2);
    check(e, MenuSheet::X2MenuA);
    check(f, MenuSheet::X2MenuB);

    // Different sheets can use the same source and destination rectangles.
    Menu menu;
    Pixel pixel = black;
    const Rect src{0, 1023, 1, 1}, dst{0, 0, 1, 1};
    d.block(0, 0xf800);
    assert(menu.draw(&a.host, MenuSheet::XBattle, src, &pixel, 1, 1, dst) && pixel == green);
    const unsigned calls = a.calls;
    assert(menu.draw(&d.host, MenuSheet::X2Battle2, src, &pixel, 1, 1, dst) && pixel == red);
    assert(menu.draw(&a.host, MenuSheet::XBattle, src, &pixel, 1, 1, dst) && pixel == green);
    assert(a.calls == calls);

    // Rotate out the first BC3 sheet. A warm crop still needs no I/O,
    // while a different crop from that sheet should load it once more.
    assert(menu.draw(&b.host, MenuSheet::XWindow, src, &pixel, 1, 1, dst));
    assert(menu.draw(&c.host, MenuSheet::X2Battle1, src, &pixel, 1, 1, dst));
    assert(menu.draw(&e.host, MenuSheet::X2MenuA, src, &pixel, 1, 1, dst));
    assert(menu.draw(&f.host, MenuSheet::X2MenuB, src, &pixel, 1, 1, dst));
    assert(menu.draw(&a.host, MenuSheet::XBattle, src, &pixel, 1, 1, dst) && pixel == green);
    assert(a.calls == calls);
    assert(menu.draw(&a.host, MenuSheet::XBattle, dst, &pixel, 1, 1, dst) && pixel == red);
    assert(a.calls > calls);
}
