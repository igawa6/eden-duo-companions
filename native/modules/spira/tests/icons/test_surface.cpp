#include "icons/surface.h"

#include <array>
#include <cassert>
#include <cstdint>

int main() {
    using spira::icons::Format;
    using spira::icons::Surface;
    // A synthetic block with a row of red, green and two interpolants.
    std::array<std::uint8_t, 16> bc{255, 0, 0x88, 0x06, 0, 0, 0, 0,
                                    0, 0xf8, 0xe0, 7, 0xe4, 0, 0, 0};
    Surface a(bc.data(), bc.size(), 4, 4, Format::BC3, 0);
    assert(a && a.pixel(0, 0) == 0xff0000ff && a.pixel(1, 0) == 0x0000ff00);
    assert(a.pixel(2, 0) == 0xdb0055aa && a.pixel(3, 0) == 0xb600aa55);
    assert(a.pixel(4, 0) == 0 && a.pixel(0, 4) == 0);
    bc[0] = 0;
    bc[1] = 10;
    bc[2] = 0x3e;
    bc[7] = 0xe0;
    assert(a.pixel(0, 0) == 0x000000ff && a.pixel(1, 0) == 0xff00ff00);
    assert(a.pixel(3, 3) == 0xff0000ff);
    Surface b(&bc[8], 8, 4, 4, Format::BC1, 0);
    assert(b && b.pixel(0, 0) == 0xff0000ff && b.pixel(3, 0) == 0xff00aa55);
    bc[9] = 0;
    assert(b.pixel(3, 0) == 0);
    assert(a.pixel(3, 0) != 0);
    assert(!Surface(bc.data(), 7, 4, 4, Format::BC1, 0));
    assert(!Surface(bc.data(), 15, 4, 4, Format::BC3, 0));
    assert(!Surface(bc.data(), 16, 4, 4, Format::BC3, 1));
    assert(!Surface(bc.data(), 16, 0, 0, Format::BC3, 0));
    assert(!Surface(nullptr, 32, 2, 2, Format::RGBA8, 0));
    assert(!Surface(bc.data(), 16, UINT32_MAX, 2, Format::RGBA8, 0));
    assert(!Surface(bc.data(), 16, 2, 2, Format::RGBA8, 3));

    // A 32x32 surface with hand-computed byte locations in two tile bands.
    std::array<std::uint8_t,4096> rgba{};
    rgba[0] = 1; rgba[16] = 2; rgba[32] = 3; rgba[64] = 4;
    rgba[256] = 5; rgba[512] = 6; rgba[1024] = 7; rgba[2048] = 8;
    rgba[4095] = 0xff;
    Surface t(rgba.data(), rgba.size(), 32, 32, Format::RGBA8, 2);
    assert(t && t.pixel(0, 0) == 1 && t.pixel(0, 1) == 2);
    assert(t.pixel(4, 0) == 3 && t.pixel(0, 2) == 4 && t.pixel(8, 0) == 5);
    assert(t.pixel(0, 8) == 6 && t.pixel(16, 0) == 7 && t.pixel(0, 16) == 8);
    assert(t.pixel(31, 31) == 0xff000000);
    assert(!Surface(rgba.data(), 4095, 32, 32, Format::RGBA8, 2));
}
