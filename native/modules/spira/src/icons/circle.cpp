#include "circle.h"

#include <algorithm>
#include <cmath>

namespace spira::icons {
namespace {
using Word = std::uint32_t;
struct Sample {
    int first, second;
    unsigned weight;
};

// Pixel centers line up at 1:1. Clamp the source edge during enlargement.
Sample coordinate(int v, int radius, int side) {
    int u = (2 * (v + radius) + 1) * side * 64 / radius - 128;
    u = std::clamp(u, 0, 256 * (side - 1));
    return {u / 256, std::min(side - 1, u / 256 + 1), unsigned(u % 256)};
}

Word blend(const Word* src, int side, Sample u, Sample v, Word background, unsigned coverage) {
    const Word* row = src + v.first * side;
    const Word* next = src + v.second * side;
    const Word color[] = {row[u.first], row[u.second], next[u.first], next[u.second]};
    // Weight colors by alpha before filtering, to prevent fringes where the
    // original portrait meets transparent padding in its source atlas.
    const unsigned a[] = {
        (256 - u.weight) * (256 - v.weight) * (color[0] >> 24),
        u.weight * (256 - v.weight) * (color[1] >> 24),
        (256 - u.weight) * v.weight * (color[2] >> 24),
        u.weight * v.weight * (color[3] >> 24),
    };
    const unsigned total = a[0] + a[1] + a[2] + a[3];
    if (!total) return background;
    const unsigned alpha = (total * coverage + (1u << 23)) >> 24;
    Word result = 0xff000000u;
    for (int shift = 0; shift < 24; shift += 8) {
        unsigned sum = 0;
        for (int j = 0; j < 4; ++j) sum += ((color[j] >> shift) & 255) * a[j];
        const unsigned component = (sum + total / 2) / total;
        const unsigned base = (background >> shift) & 255;
        result |= ((component * alpha + base * (255 - alpha) + 127) / 255) << shift;
    }
    return result;
}
}  // namespace

bool sample_portrait(const Word* source, int side, Word* canvas, int width, int height,
                     int cx, int cy, int radius, PortraitShape shape) {
    if (!source || !canvas || side < 1 || side > 1024 || width < 1 || height < 1 ||
        width > 8192 || height > 8192 || cx < 0 || cx >= width || cy < 0 || cy >= height ||
        radius < 1 || radius > 512) return false;

    const int outer = (radius * 2 + 1) * (radius * 2 + 1);
    const int inner = (radius * 2 - 1) * (radius * 2 - 1);
    for (int y = std::max(0, cy - radius); y < std::min(height, cy + radius); ++y) {
        const int dy = 2 * (y - cy) + 1;
        const auto v = coordinate(y - cy, radius, side);
        for (int x = std::max(0, cx - radius); x < std::min(width, cx + radius); ++x) {
            unsigned coverage = 256;
            if (shape == PortraitShape::Circle) {
                const int dx = 2 * (x - cx) + 1;
                const int d2 = dx * dx + dy * dy;
                if (d2 >= outer) continue;
                if (d2 > inner)
                    coverage = unsigned((2 * radius + 1 - std::sqrt(float(d2))) * 128);
            }
            const auto u = coordinate(x - cx, radius, side);
            Word& dst = canvas[y * width + x];
            dst = blend(source, side, u, v, dst, coverage);
        }
    }
    return true;
}
}  // namespace spira::icons
