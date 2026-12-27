#include "digits.h"
#include "canvas.h"

#include <algorithm>
#include <memory>
#include <new>

namespace spira::ui {
namespace {
using icons::MenuRect;
using icons::MenuSheet;
using Pixel = std::uint32_t;

// Top-left crops in the two battle sheets. X has two rows of five.
// Its six extends one pixel above the other digits in the second row.
constexpr MenuRect x_digits[] = {
    {443, 254, 50, 64}, {493, 254, 50, 64}, {541, 254, 50, 64},
    {589, 254, 50, 64}, {639, 254, 50, 64}, {443, 319, 50, 64},
    {493, 318, 50, 65}, {541, 319, 50, 64}, {590, 319, 50, 64},
    {638, 319, 50, 64},
};
constexpr int x2_left[] = {421, 481, 542, 603, 664, 725, 786, 847, 907, 968};

int advance(bool x2, int height) {
    const int native = x2 ? 54 : 64;
    return height > 0 && height <= H ? (height * 50 + native / 2) / native : 0;
}
}  // namespace

int digit_width(bool x2, std::uint32_t value, int height) {
    int count = 1;
    while (value >= 10) {
        value /= 10;
        ++count;
    }
    return advance(x2, height) * count;
}

bool digits(Canvas& canvas, icons::Menu& menu, const EdenDsmodHostApi* host,
            bool x2, std::uint32_t value, int right, int bottom, int height, int opacity) {
    const int step = advance(x2, height);
    const int width = digit_width(x2, value, height);
    if (!host || !host->read_romfs || !step || opacity <= 0 || opacity > 255 ||
        right < width || right > W || bottom < height || bottom > H ||
        canvas.pixels.size() != W * H) return false;

    // Composite against the real background in a small staging area. If a
    // late digit is missing, the caller can still draw a clean text fallback.
    std::unique_ptr<Pixel[]> strip(new(std::nothrow) Pixel[width * height]);
    if (!strip) return false;
    auto* dst = canvas.pixels.data() + (bottom - height) * W + right - width;
    for (int row = 0; row < height; ++row)
        std::copy_n(dst + row * W, width, strip.get() + row * width);

    const auto sheet = x2 ? MenuSheet::X2Battle1 : MenuSheet::XBattle;
    for (int x = width - step; x >= 0; x -= step, value /= 10) {
        const auto d = value % 10;
        const auto src = x2 ? MenuRect{x2_left[d], 190, 50, 54} : x_digits[d];
        if (!menu.draw(host, sheet, src, strip.get(), width, height,
                       {x, 0, step, height}, opacity)) return false;
    }
    for (int row = 0; row < height; ++row)
        std::copy_n(strip.get() + row * width, width, dst + row * W);
    return true;
}
}  // namespace spira::ui
