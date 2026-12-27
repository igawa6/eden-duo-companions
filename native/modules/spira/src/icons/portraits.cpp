#include "portraits.h"

#include "archive.h"
#include "circle.h"
#include "surface.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <new>

namespace spira::icons {
namespace {
using Pixel = std::uint32_t;
constexpr unsigned side = 256;
constexpr const char* actors[] = {
    "Tidus", "Yuna", "Auron", "Kimahri", "Wakka", "Lulu", "Rikku", "Seymour",
    "Yuna", "Rikku", "Paine",
};
constexpr int defaults[] = {1, 11, 4};
constexpr const char* jobs[] = {
    "", "Gunner", "Gun Mage", "Alchemist", "Warrior", "Samurai", "Dark Knight",
    "Berserker", "Songstress", "Black Mage", "White Mage", "Thief", "Trainer",
    "Lady Luck", "Mascot",
};

int variant(unsigned member, const char* status, int previous) {
    if (member < 8) return 0;
    if (status) {
        for (unsigned i = 1; i < std::size(jobs); ++i)
            if (!std::strcmp(status, jobs[i])) return int(i);
        if (!std::strcmp(status, "Psychic")) return 28;
        if (!std::strcmp(status, "Festivalist")) return 29;
        if (!std::strcmp(status, "KO") && previous > 0) return previous;
        return -1; // Never substitute the starting outfit for an unknown role.
    }
    return defaults[member - 8];
}

unsigned le32(const std::uint8_t* p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | (unsigned(p[3]) << 24);
}

std::unique_ptr<Pixel[]> decode(const Blob& texture) {
    // Only the portrait layout of Phyre's NVN wrapper. The X-2 save
    // texture has smaller mip levels after the 256x256 BC3 base level.
    const auto* p = texture.bytes.get();
    if (!p || texture.size < side * side + 173 || std::memcmp(p, "RYHP", 4)) return {};
    const auto payload = le32(p + 80);
    if ((payload != side * side && payload != 89600) || payload > texture.size - 173)
        return {};
    const auto* start = p + (texture.size - payload);
    if (std::memcmp(start - 42, "DXT5", 4) || le32(start - 173) != side ||
        le32(start - 169) != side) return {};

    const Surface surface(start, side * side, side, side, Format::BC3, 8);
    if (!surface) return {};
    std::unique_ptr<Pixel[]> result(new(std::nothrow) Pixel[side * side]);
    if (!result) return {};
    bool visible = false;
    for (unsigned y = 0; y < side; ++y) {
        for (unsigned x = 0; x < side; ++x) {
            // These menu textures start at the bottom left. Canvas rows start at the top.
            const auto color = surface.pixel(x, side - 1 - y);
            result[y * side + x] = color;
            visible |= (color >> 24) > 32;
        }
    }
    if (!visible) return {};
    return result;
}

// The save menu leaves room for tall headpieces, even on costumes
// without one. Remove only empty headroom, keeping the shoulders anchored
// at the bottom. Compact once per outfit so redraws use the usual sampler.
int frame_costume(Pixel* pixels) {
    unsigned top = 0;
    while (top < side / 3) {
        const auto* row = pixels + top * side;
        if (std::any_of(row, row + side, [](Pixel p) { return (p >> 24) > 32; })) break;
        ++top;
    }
    if (top <= 12) return side;
    const auto trim = (top - 12) & ~1u;
    const auto width = side - trim;
    for (unsigned y = 0; y < width; ++y)
        std::memmove(pixels + y * width, pixels + (y + trim) * side + trim / 2,
                     width * sizeof(Pixel));
    return width;
}

std::unique_ptr<Pixel[]> load(const EdenDsmodHostApi& h, unsigned member, int job) {
    Archive file(h, member >= 8 ? "aoc:data/FFX2_Data.vbf" : "data/FFX_Data.vbf");
    char path[128];
    unsigned slot = 0;
    if (member < 8) {
        std::snprintf(path, sizeof(path),
            "ffx_data/gamedata/ps3data/menu/cloudsavetex/nvn/face%02u.dds.phyre", member + 1);
        slot = 2704 + member;
    } else {
        const unsigned actor = member - 8;
        // Directory order is lexical (1, 10, 11, ..., 2, 28, 29, 3, ...).
        constexpr unsigned order[] = {1, 10, 11, 12, 13, 14, 2, 28, 29, 3, 4, 5, 6, 7, 8, 9};
        unsigned pos = 0;
        while (pos < std::size(order) && order[pos] != unsigned(job)) ++pos;
        if (pos == std::size(order)) return {};
        std::snprintf(path, sizeof(path),
            "ffx-2_data/gamedata/ps3data/menu/cloudsavetex/nvn/%u_%d.dds.phyre", actor + 1, job);
        slot = 4242 + actor * std::size(order) + pos;
    }
    auto image = decode(file.member(slot, path));
    if (!image && member >= 8) {
        // The named menu faces are available independently of the save UI.
        // Some default dresspheres have no separate face in this set.
        const unsigned actor = member - 8;
        constexpr const char* faces[] = {"yuna", "rikku", "paine"};
        if (job > 14 || (!actor && job == 1) || (actor == 1 && job == 11)) return {};
        const unsigned bases[] = {4223, 4207, 4189};
        slot = bases[actor] + unsigned(job) - unsigned(actor == 1 && job > 11);
        std::snprintf(path, sizeof(path),
            "ffx-2_data/gamedata/ps3data/menu/face_data/nvn/%sface_%03d.dds.phyre",
            faces[actor], job);
        image = decode(file.member(slot, path));
    }
    return image;
}
}  // namespace

bool Portraits::draw(const EdenDsmodHostApi* host, bool x2, const char* name,
                     Pixel* rgba, int width, int height, int cx, int cy, int radius,
                     const char* status) {
    static_assert(std::size(actors) == sizeof(entries) / sizeof(entries[0]));
    if (!host || !host->read_romfs || !name || !rgba) return false;
    for (unsigned i = x2 ? 8 : 0; i < (x2 ? 11u : 8u); ++i) {
        if (std::strcmp(name, actors[i])) continue;
        auto& image = entries[i];
        const int requested = variant(i, status, image.variant);
        if (requested < 0) return false;
        if (image.variant != requested) {
            image.pixels = load(*host, i, requested);
            image.extent = x2 && image.pixels ? frame_costume(image.pixels.get()) : side;
            image.variant = requested;
        }
        return circle(image.pixels.get(), image.extent, rgba, width, height, cx, cy, radius);
    }
    return false;
}
}  // namespace spira::icons
