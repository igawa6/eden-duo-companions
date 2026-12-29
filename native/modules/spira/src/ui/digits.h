#pragma once

#include "icons/menu.h"
#include <cstdint>

namespace spira::ui {
struct Canvas;

// All digits use the same advance at a given height. Zero occupies one cell.
int digit_width(bool x2, std::uint32_t value, int height);

// Right and bottom are exclusive, including the numerals' own shading.
// On any miss the whole number is left untouched for the lettering fallback.
bool digits(Canvas& canvas, icons::Menu& menu, const EdenDsmodHostApi* host,
            bool x2, std::uint32_t value, int right, int bottom, int height,
            int opacity = 255);
}  // namespace spira::ui
