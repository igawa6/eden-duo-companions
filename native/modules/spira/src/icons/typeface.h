#pragma once

#include "dsmod_module_abi.h"
#include <cstdint>
#include <memory>
#include <string_view>

namespace spira::icons {

// One per View, used only on the image worker. Keeps the active game's
// label glyph coverage in memory. No host pointers or source sheets persist.
class Typeface {
public:
    // Unconstrained width in pixels, excluding the shadow. Returns zero on
    // unavailable or unsupported text. Use the same cap height for wrapping.
    int measure(const EdenDsmodHostApi* host, bool x2, std::string_view text, int cap_height);

    // x anchors the left (0), center (1) or right (2) edge of the label.
    // cap_height is measured above the baseline. Fit to max_width uniformly.
    // Input color is 0xRRGGBB. Output is an opaque RGBA8 canvas.
    // White and gold use the menu gradients. Other RGB inks stay flat.
    // Supports Latin A-Z, a-z, digits, spaces, %&()+,-./:!?;*=~ and quotes.
    // UTF-8 curly quotes and ellipses share the matching English marks.
    // Returns false without drawing for missing assets or unsupported text.
    bool draw(const EdenDsmodHostApi* host, bool x2, std::uint32_t* rgba,
              int width, int height, int x, int baseline, std::string_view text,
              int cap_height, int max_width, std::uint32_t rgb, int align = 0,
              int opacity = 255, bool shade = true);
    void clear();

private:
    struct Glyph {
        int left = 0, width = 0;
        std::uint8_t alpha[58][56];
    };

    struct Run;
    bool prepare(const EdenDsmodHostApi*, bool x2, std::string_view, int cap_height, Run&);
    std::unique_ptr<Glyph[]> glyphs;
    bool sequel = false, missing = false;
    bool load(const EdenDsmodHostApi& host, bool x2);
};

}  // namespace spira::icons
