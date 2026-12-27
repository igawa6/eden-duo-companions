#pragma once

#include <cstddef>
#include <cstdint>

namespace spira::icons {
enum class Format {
    RGBA8,
    BC1,
    BC3,
};

// A validated view of a single mip level. A zero tile height means linear
// storage. Otherwise it counts 64-byte by 8-row tiles per vertical group.
class Surface {
    const std::uint8_t* bytes = nullptr;
    unsigned width = 0, height = 0;
    unsigned tile = 0, pitch = 0;
    Format format = Format::RGBA8;
public:
    Surface(const std::uint8_t* data, std::size_t n, unsigned w, unsigned h,
            Format codec, unsigned tile_height);
    explicit operator bool() const { return bytes != nullptr; }
    std::uint32_t pixel(unsigned x, unsigned y) const;
};

}  // namespace spira::icons
