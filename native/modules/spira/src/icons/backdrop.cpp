#include "backdrop.h"

#include "archive.h"
#include "surface.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>

namespace spira::icons {
namespace {
using Pixel = std::uint32_t;

struct Background {
    const char* archive;
    unsigned slot;
    const char* member;
    unsigned header, width, height;
};

constexpr Background x_menu{
    "data/FFX_Data.vbf", 2630, "ffx_data/gamedata/ps3data/menu/nvn/ffx_bg.dds.phyre",
    3141, 2048, 1024};
constexpr Background x2_menu{
    "aoc:data/FFX2_Data.vbf", 3849, "ffx-2_data/gamedata/ps3data/menu/nvn/menuback.dds.phyre",
    3149, 512, 512};

unsigned le32(const std::uint8_t* p) {
    return p[0] | p[1] << 8 | p[2] << 16 | unsigned(p[3]) << 24;
}

// X-2 repeats a neutral texture at its original resolution. Decode at most
// one tile, using the destination itself as the source of all repeats.
void repeat(const Surface& image, Pixel* out, int width, int height) {
    constexpr int side = x2_menu.width;
    for (int y = 0; y < height; ++y) {
        auto* row = out + y * width;
        if (y >= side) {
            std::copy_n(row - side * width, width, row);
            continue;
        }
        for (int x = 0; x < std::min(width, side); ++x)
            row[x] = image.pixel(x, side - 1 - y) | 0xff000000u;
        for (int x = side; x < width; x += side)
            std::copy_n(row, std::min(side, width - x), row + x);
    }
}

// Align the first and last pixels of each axis to the edges of the crop.
// A one-pixel axis samples the center. Weights are in units of 1/256.
struct Tap { int first, second; unsigned weight; };
Tap tap(int pos, int output, int size) {
    const int last = size - 1;
    const int fixed = output == 1 ? last * 128 :
        int((256LL * pos * last + (output - 1) / 2) / (output - 1));
    const int base = fixed >> 8;
    return {base, std::min(base + 1, last), unsigned(fixed & 255)};
}

Pixel blend(Pixel a, Pixel b, Pixel c, Pixel d, unsigned u, unsigned v) {
    Pixel result = 0xff000000u;
    for (int shift = 0; shift < 24; shift += 8) {
        const unsigned top = ((a >> shift) & 255) * (256 - u) + ((b >> shift) & 255) * u;
        const unsigned bot = ((c >> shift) & 255) * (256 - u) + ((d >> shift) & 255) * u;
        result |= ((top * (256 - v) + bot * v + 32768) >> 16) << shift;
    }
    return result;
}

// X has 1920 active columns, a 16-pixel frame and padding to the right.
// Keep only two decompressed scanlines. Adjacent taps on either axis and
// repeated rows during upscaling then share the same BC1 samples.
bool fit(const Surface& image, Pixel* out, int width, int height) {
    constexpr int border = 16, w = 1920 - 2 * border, h = x_menu.height - 2 * border;
    std::unique_ptr<Pixel[]> lines(new(std::nothrow) Pixel[2 * w]);
    std::unique_ptr<Tap[]> columns(new(std::nothrow) Tap[width]);
    if (!lines || !columns) return false;
    for (int x = 0; x < width; ++x) columns[x] = tap(x, width, w);

    int loaded[2] = {-1, -1};
    auto line = [&](int y) {
        const int slot = y & 1;
        auto* row = lines.get() + slot * w;
        if (loaded[slot] != y) {
            const int source_y = x_menu.height - 1 - border - y;
            for (int x = 0; x < w; ++x) row[x] = image.pixel(border + x, source_y);
            loaded[slot] = y;
        }
        return row;
    };
    for (int y = 0; y < height; ++y) {
        const auto v = tap(y, height, h);
        const auto* top = line(v.first);
        const auto* bot = line(v.second);
        for (int x = 0; x < width; ++x) {
            const auto u = columns[x];
            out[y * width + x] = blend(top[u.first], top[u.second], bot[u.first],
                                       bot[u.second], u.weight, v.weight);
        }
    }
    return true;
}
}  // namespace

bool backdrop(const EdenDsmodHostApi* host, bool x2, Pixel* rgba, int width, int height) {
    if (!host || !host->read_romfs || !rgba || width <= 0 || height <= 0 ||
        width > 8192 || height > 8192) return false;
    if (host->get_i64 && host->get_i64(host->userdata,
        x2 ? "__source:aoc" : "__source:romfs", -1) == 0) return false;

    const auto& spec = x2 ? x2_menu : x_menu;
    Archive archive(*host, spec.archive);
    const auto texture = archive.member(spec.slot, spec.member);
    const auto* p = texture.bytes.get();
    const auto payload = spec.width * spec.height / 2;
    if (!p || texture.size != spec.header + payload || std::memcmp(p, "RYHP", 4) ||
        le32(p + 80) != payload || std::memcmp(p + spec.header - 42, "DXT1", 4) ||
        le32(p + spec.header - 173) != spec.width ||
        le32(p + spec.header - 169) != spec.height) return false;

    const Surface image(p + spec.header, payload, spec.width, spec.height, Format::BC1, 16);
    if (!image) return false;
    if (!x2) return fit(image, rgba, width, height);
    repeat(image, rgba, width, height);
    return true;
}
}  // namespace spira::icons
