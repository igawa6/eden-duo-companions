#pragma once
#include <cstdint>

namespace spira::icons {
// Both buffers are tightly packed RGBA8. The destination canvas is opaque.
bool circle(const std::uint32_t* source, int side, std::uint32_t* canvas,
            int width, int height, int cx, int cy, int radius);
}  // namespace spira::icons
