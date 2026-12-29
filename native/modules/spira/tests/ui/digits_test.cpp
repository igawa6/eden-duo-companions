// Link with src/ui/digits.cpp alone. The real decoder has its own sheet tests.
#include "ui/canvas.h"
#include "ui/digits.h"

#include <cassert>
#include <climits>
#include <string>

namespace {
using namespace spira;
using namespace spira::ui;
using Pixel = std::uint32_t;
constexpr Pixel background = 0xff254360;
struct Check {
    int fail = -1;
    bool x2 = false;
    int opacity = 255;
    int calls = 0;
};
}  // namespace

// Give each crop its own synthetic ink. The asymmetric test cells make
// partial draws, bad ordering and misplaced bounds visible to the checks.
bool spira::icons::Menu::draw(const EdenDsmodHostApi* host, MenuSheet sheet, MenuRect src,
                              Pixel* pixels, int w, int h, MenuRect dst, int opacity, bool mirrored) {
    assert(!mirrored);
    auto& check = *static_cast<Check*>(host->userdata);
    assert(sheet == (check.x2 ? MenuSheet::X2Battle1 : MenuSheet::XBattle));
    assert(opacity == check.opacity && src.w == 50);
    assert(dst.x >= 0 && dst.y == 0 && dst.w > 0 && dst.x + dst.w <= w && dst.h == h);
    int d;
    if (check.x2) {
        d = (src.x - 421 + 30) / 61;
        assert(src.y == 190 && src.h == 54);
    } else {
        d = (src.x - 443 + 24) / 49 + (src.y > 300 ? 5 : 0);
        assert(src.y + src.h == (d < 5 ? 318 : 383));
    }
    assert(d >= 0 && d <= 9);
    ++check.calls;
    if (check.fail == d) return false;
    for (int y = 0; y < h; ++y) {
        for (int x = dst.x; x < dst.x + dst.w; ++x) {
            Pixel& pixel = pixels[y * w + x];
            assert(pixel == background);
            pixel += 1 + d;
        }
    }
    return true;
}

int main() {
    Canvas canvas;
    icons::Menu menu;
    Check check;
    EdenDsmodHostApi host{};
    host.userdata = &check;
    host.read_romfs = [](void*, const char*, std::uint64_t, void*, std::size_t) {
        return std::size_t{0};
    };
    for (bool x2 : {false, true}) {
        check.x2 = x2;
        const int native = x2 ? 54 : 64;
        const int step = x2 ? 33 : 28;
        assert(digit_width(x2, 0, native) == 50);
        assert(digit_width(x2, 10, 36) == step * 2);
        assert(digit_width(x2, UINT32_MAX, native) == 500);
        assert(digit_width(x2, 0, INT_MAX) == 0);
        for (const auto n : {0u, 1u, 100u, 1234567890u, UINT32_MAX}) {
            check.calls = 0;
            check.opacity = n == 0 ? 140 : 255;
            const std::string expected = std::to_string(n);
            std::fill(canvas.pixels.begin(), canvas.pixels.end(), background);
            assert(digits(canvas, menu, &host, x2, n, W, H, 36, check.opacity));
            assert(check.calls == int(expected.size()));
            const int left = W - step * int(expected.size());
            for (int y = H - 36; y < H; ++y) {
                assert(canvas.pixels[y * W + left - 1] == background);
                for (int x = left; x < W; ++x) {
                    int d = expected[(x - left) / step] - '0';
                    assert(canvas.pixels[y * W + x] == background + 1 + d);
                }
            }
            assert(canvas.pixels[(H - 36) * W - 1] == background);
        }
        std::fill(canvas.pixels.begin(), canvas.pixels.end(), background);
        const auto before = canvas.pixels;
        check.calls = 0;
        check.fail = 4;
        assert(!digits(canvas, menu, &host, x2, 402, 500, 500, 36));
        assert(check.calls == 3 && canvas.pixels == before);
        check.fail = -1;
        assert(!digits(canvas, menu, nullptr, x2, 0, W, H, 36));
        assert(!digits(canvas, menu, &host, x2, 0, step - 1, H, 36));
        assert(!digits(canvas, menu, &host, x2, 0, W, 35, 36));
        assert(!digits(canvas, menu, &host, x2, 0, W, H, INT_MIN));
        assert(!digits(canvas, menu, &host, x2, 0, W, H, 36, 0));
        assert(check.calls == 3 && canvas.pixels == before);
        assert(digits(canvas, menu, &host, x2, 0, step, 36, 36));
        assert(canvas.pixels[0] == background + 1 && canvas.pixels[step] == background);
    }
}
