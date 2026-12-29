#pragma once
#include <cstdint>

namespace spira::icons {
enum class PortraitShape { Circle, Full };

// Both buffers are tightly packed RGBA8. The destination canvas is opaque.
// Full keeps the portrait's original transparency across the entire square.
bool sample_portrait(const std::uint32_t* source, int side, std::uint32_t* canvas,
                     int width, int height, int cx, int cy, int radius,
                     PortraitShape shape = PortraitShape::Circle);
}  // namespace spira::icons
