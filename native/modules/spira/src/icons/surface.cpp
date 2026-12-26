#include "surface.h"

namespace spira::icons {
namespace {
using Byte = std::uint8_t;
using Word = std::uint32_t;

unsigned half(const Byte* p) {
    return p[0] | p[1] << 8;
}

Word rgb565(unsigned packed) {
    unsigned r = packed >> 11, g = (packed >> 5) & 63, b = packed & 31;
    return (r << 3 | r >> 2) | ((g << 2 | g >> 4) << 8) | ((b << 3 | b >> 2) << 16);
}

// S3TC, Khronos Data Format Specification, chapter 18. Each 4x4 block has
// one pair of RGB endpoints. BC3 adds an independent palette for coverage.
Word s3tc(const Byte* bytes, unsigned pixel, bool bc3) {
    unsigned alpha = 255;
    if (bc3) {
        const unsigned shift = 3 * pixel;
        const unsigned a = bytes[0], b = bytes[1];
        const unsigned index = (half(bytes + 2 + shift / 8) >> (shift & 7)) & 7;
        if (index < 2) alpha = bytes[index];
        else if (a > b) alpha = ((8 - index) * a + (index - 1) * b + 3) / 7;
        else if (index >= 6) alpha = index == 6 ? 0 : 255;
        else alpha = ((6 - index) * a + (index - 1) * b + 2) / 5;
        bytes += 8;
    }
    const unsigned idx = (bytes[4 + pixel / 4] >> (2 * (pixel & 3))) & 3;
    const unsigned a = half(bytes), b = half(bytes + 2);
    if (idx < 2) return (alpha << 24) | rgb565(idx ? b : a);
    const bool three = !bc3 && a <= b;
    if (three && idx == 3) return 0;
    const Word c = rgb565(a), d = rgb565(b);
    const unsigned denom = three ? 2 : 3, weight = idx - 1;
    Word result = alpha << 24;
    for (unsigned shift = 0; shift < 24; shift += 8) {
        const auto ca = (c >> shift) & 255, cb = (d >> shift) & 255;
        result |= ((ca * (denom - weight) + cb * weight) / denom) << shift;
    }
    return result;
}
}  // namespace

Surface::Surface(const Byte* data, std::size_t n, unsigned w, unsigned h,
                 Format codec, unsigned tile_height)
    : width(w), height(h), tile(tile_height), format(codec) {
    if (!data || !w || !h || w > 4096 || h > 4096 || tile > 16 || (tile & (tile - 1)))
        return;
    if (format != Format::RGBA8 && format != Format::BC1 && format != Format::BC3) return;
    const unsigned rows = format == Format::RGBA8 ? h : (h + 3) / 4;
    pitch = format == Format::RGBA8 ? w * 4 : ((w + 3) / 4) * (format == Format::BC1 ? 8 : 16);
    unsigned needed = pitch * rows;
    if (tile) {
        pitch = (pitch + 63) & ~63u;
        const unsigned band = tile * 8;
        needed = pitch * ((rows + band - 1) / band) * band;
    }
    if (needed <= n) bytes = data;
}

Word Surface::pixel(unsigned x, unsigned y) const {
    if (!bytes || x >= width || y >= height) return 0;
    const unsigned row = format == Format::RGBA8 ? y : y / 4;
    const unsigned col = format == Format::RGBA8 ? x * 4 : (x / 4) * (format == Format::BC1 ? 8 : 16);
    unsigned at = row * pitch + col;
    if (tile) {
        // Tegra X1 interleaves byte-column bits 5 and 4 with the lowest
        // three row bits inside each group of 512 bytes.
        const unsigned band = 8 * tile;
        const unsigned group = (col / 64) * tile + (row % band) / 8;
        at = (row / band) * band * pitch + 512 * group +
             ((col & 32) << 3) + ((row & 6) << 5) + ((col & 16) << 1) +
             ((row & 1) << 4) + (col & 15);
    }
    const Byte* p = bytes + at;
    if (format == Format::RGBA8) return half(p) | (half(p + 2) << 16);
    return s3tc(p, 4 * (y % 4) + x % 4, format == Format::BC3);
}
}  // namespace spira::icons
