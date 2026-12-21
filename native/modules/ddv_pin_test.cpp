// SPDX-License-Identifier: GPL-3.0-or-later
// Desktop test, no game data: villager pins (a dot with a short name under it) drawn on the device,
// on made-up names.
#include "ddv_pin.h"
#include <cstdio>
#include <string>

namespace {
int failures = 0;
void Check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what.c_str());
        ++failures;
    }
}
struct Px {
    int r, g, b, a;
};
Px At(const ce_unity::Image& im, int x, int y) {
    const std::uint8_t* p = &im.rgba[(static_cast<std::size_t>(y) * im.width + static_cast<std::size_t>(x)) * 4];
    return {p[0], p[1], p[2], p[3]};
}
bool Near(Px p, int r, int g, int b, int a, int e = 6) {
    return std::abs(p.r - r) <= e && std::abs(p.g - g) <= e && std::abs(p.b - b) <= e && std::abs(p.a - a) <= e;
}
// The columns and rows inside the pill that hold the name's dark ink.
struct Box {
    int x0 = 999, y0 = 999, x1 = -1, y1 = -1;
};
Box Ink(const ce_unity::Image& im) {
    Box b;
    for (int y = ddv::PinPillTop; y < ddv::PinPillTop + ddv::PinPillHeight; ++y)
        for (int x = 0; x < ddv::PinSize; ++x)
            if (const Px p = At(im, x, y); p.a > 200 && p.r < 120 && p.b > p.r) {
                b.x0 = std::min(b.x0, x), b.x1 = std::max(b.x1, x);
                b.y0 = std::min(b.y0, y), b.y1 = std::max(b.y1, y);
            }
    return b;
}
} // namespace

int main() {
    using namespace ddv;
    // ---- the short name: titles and "The" dropped, a long name cut to its first word
    Check(PinName("Pat") == "Pat", "short name kept");
    Check(PinName("Sam Lee") == "Sam Lee", "two short words kept");
    Check(PinName("Pat Example") == "Pat", "longer than ten letters: the first word");
    Check(PinName("The Forest Keeper") == "Forest", "'The' dropped, then the first word");
    Check(PinName("The Owl") == "Owl", "'The' dropped");
    Check(PinName("Professor Pat Example") == "Example" && PinName("Uncle Bo") == "Bo", "a title: the last word");
    Check(PinName("Pat's Cart") == "Cart" && PinName("Pat Example's Little Cart") == "Little",
          "a possessive: what follows it");
    Check(PinName("Snugglepawsington") == "Snugglepawsington", "one long word stays whole");
    Check(PinName("  Spaced   Out  ") == "Spaced Out", "spaces tidied");
    Check(PinName("").empty(), "empty");

    // ---- the font: Exo 2 Bold, every printable Latin-1 letter
    for (char32_t c = 0x21; c <= 0x7E; ++c)
        Check(PinFontHas(c), "font has ASCII " + std::to_string(static_cast<int>(c)));
    for (char32_t c : {U'\u00e9', U'\u00f1', U'\u00df', U'\u00c5', U'\u00eb', U'\u00e7', U'\u00f8'})
        Check(PinFontHas(c), "font has Latin-1 " + std::to_string(static_cast<int>(c)));
    Check(!PinFontHas(U'\u4e2d') && !PinFontHas(U'\u2014'), "nothing past Latin-1");
    Check(PinTextWidth("Pat") > 20 && PinTextWidth("Pat") < 60, "a short name's width");
    Check(PinTextWidth("Pat Pat") > 2 * PinTextWidth("Pat"), "a space has width");
    Check(PinTextWidth("") == 0, "nothing: no width");

    // ---- the picture
    ce_unity::Image im;
    Check(!DrawPin("", im), "no name: no pin");
    Check(DrawPin("Pat Example", im), "a pin");
    Check(im.width == PinSize && im.height == PinSize && im.rgba.size() == PinSize * PinSize * 4u, "pin size");
    if (im.width == PinSize && im.height == PinSize) {
        const int c = PinSize / 2;
        Check(At(im, 0, 0).a == 0 && At(im, PinSize - 1, 0).a == 0 && At(im, 0, PinSize - 1).a == 0,
              "transparent corners");
        Check(Near(At(im, c, c), 40, 52, 96, 255), "the dot, in ink");
        Check(Near(At(im, c, c - PinDot - 1), 255, 255, 255, 255, 40), "a white ring round the dot");
        Check(At(im, c, c - PinDot - 6).a == 0, "nothing above the ring");
        Check(Near(At(im, c, PinPillTop), 200, 168, 96, 255, 60), "the pill's gold edge");
        const Box ink = Ink(im);
        Check(ink.x1 > ink.x0 && ink.y1 > ink.y0, "the name is drawn in the pill");
        Check(std::abs((ink.x0 + ink.x1) / 2 - c) <= 2, "the name is centred");
        Check(std::abs((ink.y0 + ink.y1) / 2 - (PinPillTop + PinPillHeight / 2)) <= 3, "the name sits in the pill");
        Check(Near(At(im, ink.x0 - 4, PinPillTop + PinPillHeight / 2), 246, 239, 217, 255, 30), "a cream pill");
    }
    // a long single word is made smaller to fit
    ce_unity::Image wide;
    Check(DrawPin("Wwwwwwwwwwwwww", wide), "a long name");
    if (wide.width == PinSize) {
        const Box ink = Ink(wide);
        Check(ink.x0 >= 2 && ink.x1 <= PinSize - 3, "a long name is made smaller to fit");
    }
    ce_unity::Image latin;
    Check(DrawPin("Zo\xC3\xAB", latin) && Ink(latin).x1 > 0, "a Latin-1 letter");
    ce_unity::Image only_unknown;
    Check(!DrawPin("\xE4\xB8\xAD", only_unknown), "nothing the font can draw: no pin");

    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
