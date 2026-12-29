#include "backdrop.h"

#include "archive.h"
#include "surface.h"

#include <algorithm>
#include <cstring>
#include <cmath>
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
    Format format = Format::BC1;
};

constexpr Background x_menu{
    "data/FFX_Data.vbf", 2630, "ffx_data/gamedata/ps3data/menu/nvn/ffx_bg.dds.phyre",
    3141, 2048, 1024};
constexpr Background x2_menu{
    "aoc:data/FFX2_Data.vbf", 3849, "ffx-2_data/gamedata/ps3data/menu/nvn/menuback.dds.phyre",
    3149, 512, 512};

constexpr Background x2_dial{
    x2_menu.archive, 3883, "ffx-2_data/gamedata/ps3data/menu/menu_mahojin/tex/nvn/14336_19_0_0_512_512.dds.phyre",
    3173, 2048, 2048, Format::BC3};
constexpr Background x2_clouds{
    x2_menu.archive, 3884, "ffx-2_data/gamedata/ps3data/menu/menu_earth/tex/nvn/12992_19_0_0_256_256.dds.phyre",
    3173, 1024, 1024, Format::BC3};
constexpr Background x2_world{
    x2_menu.archive, 3885, "ffx-2_data/gamedata/ps3data/menu/menu_earth/tex/nvn/13248_19_0_0_256_256.dds.phyre",
    3173, 1024, 1024};

unsigned le32(const std::uint8_t* p) {
    return p[0] | p[1] << 8 | p[2] << 16 | unsigned(p[3]) << 24;
}

Surface read(const Archive& archive, const Background& spec, Blob& storage) {
    storage = archive.member(spec.slot, spec.member);
    const auto* p = storage.bytes.get();
    const bool bc1 = spec.format == Format::BC1;
    const auto payload = spec.width * spec.height / (bc1 ? 2 : 1);
    if (!p || storage.size != spec.header + payload || std::memcmp(p, "RYHP", 4) ||
        le32(p + 80) != payload || std::memcmp(p + spec.header - 42, bc1 ? "DXT1" : "DXT5", 4) ||
        le32(p + spec.header - 173) != spec.width ||
        le32(p + spec.header - 169) != spec.height)
        return Surface(nullptr, 0, 0, 0, spec.format, 0);
    return Surface(p + spec.header, payload, spec.width, spec.height, spec.format, 16);
}

Pixel tint(Pixel a, Pixel b, unsigned opacity) {
    Pixel result = 0xff000000u;
    for (int shift = 0; shift < 24; shift += 8) {
        const unsigned left = (a >> shift) & 255, right = (b >> shift) & 255;
        result |= ((left * (255 - opacity) + right * opacity + 127) / 255) << shift;
    }
    return result;
}

// The dial occupies only the upper left of its padded sheet. Let the same
// pattern continue off the top and left edges of the lower display.
void dial(const Surface& sheet, Pixel* out, int width, int height, int cx, int cy, int radius) {
    for (int y = std::max(0, cy - radius); y < std::min(height, cy + radius); ++y) {
        const int sy = 2047 - (764 + (y - cy) * 760 / radius);
        for (int x = std::max(0, cx - radius); x < std::min(width, cx + radius); ++x) {
            const int sx = 760 + (x - cx) * 760 / radius;
            const Pixel detail = sheet.pixel(sx, sy);
            const unsigned mask = detail >> 24;
            if (!mask) continue;
            auto& dst = out[y * width + x];
            dst = tint(dst, tint(detail, 0xff14100e, 146), mask * 154 / 255);
        }
    }
}

// Orthographic projection of the two menu layers. The sphere is stationary
// so changing text or refreshing an HP value never changes the background.
void globe(const Surface& sea, const Surface& clouds, Pixel* out, int width, int height) {
    constexpr float pi = 3.14159265f;
    const int cx = width * 87 / 100, cy = height * 81 / 100;
    const int radius = std::max(1, width * 41 / 100);
    for (int y = std::max(0, cy - radius); y < std::min(height, cy + radius); ++y) {
        const float v = (y + .5f - cy) / radius;
        for (int x = std::max(0, cx - radius); x < std::min(width, cx + radius); ++x) {
            const float u = (x + .5f - cx) / radius;
            const float d = 1.f - u*u - v*v;
            if (d <= 0.f) continue;
            const float z = std::sqrt(d);
            const float lon = std::atan2(.96f*u - .28f*v, z) / (2*pi) + .46f;
            const float lat = .5f - std::asin(std::clamp(.28f*u + .96f*v, -1.f, 1.f)) / pi;
            const int col = int(1024 * lon) & 1023, row = int(1024 * lat) & 1023;
            Pixel p = sea.pixel(col, row);
            if (clouds) {
                const Pixel cloud = clouds.pixel(col, row);
                const unsigned a = cloud >> 24;
                p = tint(p, tint(cloud, 0xfffffaf4u, 165), a * 200 / 255);
            }
            const float light = std::clamp(.52f*z - .40f*u - .62f*v, 0.f, 1.f);
            p = tint(p, 0xff2b1007u, unsigned(152.f - 91.f*light));
            const float rim = 1.f - z;
            p = tint(p, 0xffffdeb1u, unsigned(166.f*rim*rim*rim));
            auto& dst = out[y * width + x];
            dst = tint(dst, p, unsigned(std::min(1.f, d * radius * .5f) * 240.f));
        }
    }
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
    Blob texture;
    const auto image = read(archive, spec, texture);
    if (!image) return false;
    if (!x2) return fit(image, rgba, width, height);
    repeat(image, rgba, width, height);
    return true;
}

Scenery scenery(const EdenDsmodHostApi* host, Pixel* rgba, int width, int height) {
    if (!host || !host->read_romfs || !rgba || width <= 0 || height <= 0 ||
        width > 8192 || height > 8192 || (host->get_i64 &&
        host->get_i64(host->userdata, "__source:aoc", -1) == 0)) return {};
    Archive archive(*host, x2_menu.archive);
    Scenery painted;
    {
        Blob large;
        const auto sheet = read(archive, x2_dial, large);
        if (sheet) {
            dial(sheet, rgba, width, height, width/3, height/13, std::max(1, width*31/100));
            dial(sheet, rgba, width, height, width/24, height/3, std::max(1, width/9));
            painted.dial = true;
        }
    }
    // Release the dial before loading the smaller surface and cloud maps.
    Blob ocean, veil;
    const auto world = read(archive, x2_world, ocean);
    if (world) {
        const auto clouds = read(archive, x2_clouds, veil);
        globe(world, clouds, rgba, width, height);
        painted.globe = true;
    }
    return painted;
}
}  // namespace spira::icons
