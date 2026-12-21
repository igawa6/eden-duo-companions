// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for dq11_tex: the area map pictures (cooked PF_DXT1 Texture2D), on made-up textures (no game data).
#include <algorithm>
#include <cstdio>
#include <string>

#include "dq11_test_files.h"
#include "dq11_tex.h"

using namespace dq11;
using namespace dq11::test;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

namespace {
constexpr unsigned kRed = 0xF800, kGreen = 0x07E0, kBlue = 0x001F, kWhite = 0xFFFF;

bool PixelIs(const Image& img, u32 x, u32 y, u8 r, u8 g, u8 b, u8 a = 255) {
    const u8* p = img.rgba.data() + (std::size_t{y} * img.width + x) * 4;
    return p[0] == r && p[1] == g && p[2] == b && p[3] == a;
}

void bc1_block_colours_and_transparency() {
    u8 block[8] = {0x00, 0xF8, 0x1F, 0x00, 0, 0, 0, 0}, out[64];
    // colour 0 red > colour 1 blue: four opaque colours; index 0 is red
    DecodeBc1Block(block, out);
    CHECK(out[0] == 255 && out[1] == 0 && out[2] == 0 && out[3] == 255);
    block[4] = 0x03; // pixel 0 -> index 3: two thirds of the way to blue
    DecodeBc1Block(block, out);
    CHECK(out[0] == 85 && out[1] == 0 && out[2] == 170 && out[3] == 255);
    // colour 0 <= colour 1: index 2 is the midpoint and index 3 is transparent black
    u8 low[8] = {0x1F, 0x00, 0x00, 0xF8, 0x0E, 0, 0, 0};   // pixel 0 -> 2, pixel 1 -> 3
    DecodeBc1Block(low, out);
    CHECK(out[0] == 127 && out[1] == 0 && out[2] == 127 && out[3] == 255);
    CHECK(out[4] == 0 && out[5] == 0 && out[6] == 0 && out[7] == 0);
    // equal colours count as colour 0 <= colour 1, so index 3 is still transparent
    u8 same[8] = {0x00, 0xF8, 0x00, 0xF8, 0x03, 0, 0, 0};
    DecodeBc1Block(same, out);
    CHECK(out[0] == 0 && out[3] == 0);
}

void full_size_picture_keeps_every_block_in_place() {
    TexPin pin;
    const auto uexp = MapTexture(8, 8, {kRed, kGreen, kBlue, kWhite}, &pin);
    std::string why;
    const auto img = DecodeMapTexture(uexp, pin, 1, &why);
    CHECK(img && why.empty());
    if (!img)
        return;
    CHECK(img->width == 8 && img->height == 8 && img->rgba.size() == 8 * 8 * 4);
    CHECK(PixelIs(*img, 0, 0, 255, 0, 0));       // block (0,0)
    CHECK(PixelIs(*img, 7, 0, 0, 255, 0));       // block (1,0)
    CHECK(PixelIs(*img, 3, 4, 0, 0, 255));       // block (0,1)
    CHECK(PixelIs(*img, 7, 7, 255, 255, 255));   // block (1,1)
}

void half_size_averages_two_by_two() {
    TexPin pin;
    const auto uexp = MapTexture(8, 4, {kRed, kBlue}, &pin);
    const auto img = DecodeMapTexture(uexp, pin, 2);
    CHECK(img && img->width == 4 && img->height == 2);
    if (!img)
        return;
    CHECK(PixelIs(*img, 1, 1, 255, 0, 0));
    CHECK(PixelIs(*img, 2, 0, 0, 0, 255));
    const auto quarter = DecodeMapTexture(uexp, pin, 4);
    CHECK(quarter && quarter->width == 2 && quarter->height == 1 && PixelIs(*quarter, 1, 0, 0, 0, 255));
}

void half_size_mixes_the_four_pixels() {
    // one block: red and blue in a checkerboard, so every 2x2 square holds two of each
    TexPin pin;
    auto uexp = MapTexture(4, 4, {kRed}, &pin);
    const u8 block[8] = {0x00, 0xF8, 0x1F, 0x00, 0x44, 0x11, 0x44, 0x11};
    std::copy(block, block + 8, uexp.begin() + pin.data_at);
    const auto full = DecodeMapTexture(uexp, pin, 1);
    CHECK(full && PixelIs(*full, 0, 0, 255, 0, 0) && PixelIs(*full, 1, 0, 0, 0, 255) && PixelIs(*full, 0, 1, 0, 0, 255));
    const auto half = DecodeMapTexture(uexp, pin, 2);
    CHECK(half && half->width == 2 && half->height == 2);
    if (half)
        for (u32 y = 0; y < 2; ++y)
            for (u32 x = 0; x < 2; ++x)
                CHECK(PixelIs(*half, x, y, 128, 0, 128));
}

void wrong_layouts_are_refused() {
    TexPin pin;
    const auto good = MapTexture(8, 8, {kRed}, &pin);
    std::string why;
    CHECK(!DecodeMapTexture(good, pin, 3, &why) && why == "step");
    auto bad = good;
    bad[pin.format_at + 3] = 'X';   // not PF_DXT1
    CHECK(!DecodeMapTexture(bad, pin, 1, &why) && why == "texture format");
    bad = good;
    Put32(bad, pin.format_at - 16, 16);   // the width before the format name disagrees with the pin
    CHECK(!DecodeMapTexture(bad, pin, 1, &why) && why == "texture format");
    bad = good;
    Put32(bad, pin.data_at - 20, 0x40);   // bulk flags
    CHECK(!DecodeMapTexture(bad, pin, 1, &why) && why == "texture bulk header");
    bad = good;
    Put32(bad, pin.data_at + pin.data_bytes, 9);   // trailer width
    CHECK(!DecodeMapTexture(bad, pin, 1, &why) && why == "texture trailer");
    CHECK(!DecodeMapTexture(std::span<const u8>(good.data(), pin.data_at + pin.data_bytes), pin, 1, &why) &&
          why == "texture too short");
    TexPin odd = pin;
    odd.width = 6;
    CHECK(!DecodeMapTexture(good, odd, 1, &why) && why == "texture pin size");
    TexPin big = pin;
    big.width = big.height = 8192;
    CHECK(!DecodeMapTexture(good, big, 1, &why) && why == "texture pin size");
    TexPin moved = pin;
    moved.data_at += 4;
    CHECK(!DecodeMapTexture(good, moved, 1, &why) && why == "texture pin layout");
    TexPin bytes = pin;
    bytes.data_bytes += 8;
    CHECK(!DecodeMapTexture(good, bytes, 1, &why) && why == "texture pin layout");
}
} // namespace

int main() {
    bc1_block_colours_and_transparency();
    full_size_picture_keeps_every_block_in_place();
    half_size_averages_two_by_two();
    half_size_mixes_the_four_pixels();
    wrong_layouts_are_refused();
    std::printf(failures ? "dq11_tex_test: %d failure(s)\n" : "dq11_tex_test: all passed\n", failures);
    return failures ? 1 : 0;
}
