#include "icons/circle.h"

#include <array>
#include <cassert>
#include <climits>

int main() {
    using spira::icons::circle;
    constexpr std::uint32_t black = 0xff000000, red = 0xff0000ff, clear_blue = 0x00ff0000;
    std::array<std::uint32_t, 100> out{};
    out.fill(black);
    std::array<std::uint32_t, 4> image{red, clear_blue, red, clear_blue};
    assert(circle(image.data(), 2, out.data(), 10, 10, 5, 5, 4));
    assert(out[0] == black && out.back() == black && out[22] != black);
    assert(out[52] == red && out[57] == black);
    assert((out[54] & 255) > (out[55] & 255));
    for (auto p : out) assert((p & 0xffffff00) == black);
    const auto copy = out;
    assert(!circle(image.data(), 2, out.data(), 10, 10, INT_MAX, 0, 1));
    assert(!circle(image.data(), 2, out.data(), 10, 10, 0, 0, 0));
    assert(!circle(image.data(), 2, out.data(), 10, INT_MAX, 0, 0, 1));
    assert(!circle(nullptr, 2, out.data(), 10, 10, 5, 5, 4));
    assert(!circle(image.data(), 2, nullptr, 10, 10, 5, 5, 4));
    assert(out == copy);
    assert(circle(&red, 1, out.data(), 10, 10, 0, 0, 8));
    assert(out[0] == red && out.back() == black);
}
