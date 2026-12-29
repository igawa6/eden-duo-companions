#include "icons/circle.h"

#include <array>
#include <cassert>
#include <climits>

int main() {
    using spira::icons::sample_portrait;
    using spira::icons::PortraitShape;
    constexpr std::uint32_t black = 0xff000000, red = 0xff0000ff, clear_blue = 0x00ff0000;
    std::array<std::uint32_t, 100> out{};
    out.fill(black);
    std::array<std::uint32_t, 4> image{red, clear_blue, red, clear_blue};
    assert(sample_portrait(image.data(), 2, out.data(), 10, 10, 5, 5, 4));
    assert(out[0] == black && out.back() == black && out[22] != black);
    assert(out[52] == red && out[57] == black);
    assert((out[54] & 255) > (out[55] & 255));
    for (auto p : out) assert((p & 0xffffff00) == black);
    const auto copy = out;
    assert(!sample_portrait(image.data(), 2, out.data(), 10, 10, INT_MAX, 0, 1));
    assert(!sample_portrait(image.data(), 2, out.data(), 10, 10, 0, 0, 0));
    assert(!sample_portrait(image.data(), 2, out.data(), 10, INT_MAX, 0, 0, 1));
    assert(!sample_portrait(nullptr, 2, out.data(), 10, 10, 5, 5, 4));
    assert(!sample_portrait(image.data(), 2, nullptr, 10, 10, 5, 5, 4));
    assert(out == copy);
    assert(sample_portrait(&red, 1, out.data(), 10, 10, 0, 0, 8));
    assert(out[0] == red && out.back() == black);

    // A full portrait preserves both shoulder corners and the transparent
    // padding. The circular version of the same source omits the corners.
    out.fill(black);
    assert(sample_portrait(image.data(), 2, out.data(), 10, 10, 5, 5, 4, PortraitShape::Full));
    assert(out[11] == red && out[81] == red && copy[11] == black && copy[81] == black);
    assert(out[18] == black && out[88] == black && out[80] == black);
    assert(out[54] == copy[54] && out[55] == copy[55]);
    assert(sample_portrait(&red, 1, out.data(), 10, 10, 9, 9, 5, PortraitShape::Full));
    assert(out[99] == red && out[49] == red && out[39] == black);
}
