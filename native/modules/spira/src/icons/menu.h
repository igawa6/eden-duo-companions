#pragma once

#include "dsmod_module_abi.h"
#include <cstdint>
#include <memory>

namespace spira::icons {

enum class MenuSheet { XBattle, XWindow, X2Battle1, X2Battle2, X2MenuA, X2MenuB, XFrame, X2Shapes, X2Stone, Count };
struct MenuRect { int x, y, w, h; };

// One instance per View on the image worker. The caller chooses which sprites
// are visible. No guest addresses, host pointers or decoded files persist.
class Menu {
public:
    // Rectangles use top-left origins. The source stays inside the sheet,
    // the destination may clip at any canvas edge. A miss (including a fully
    // transparent crop) returns false without touching the opaque RGBA8 canvas.
    bool draw(const EdenDsmodHostApi* host, MenuSheet sheet, MenuRect src,
              std::uint32_t* rgba, int width, int height, MenuRect dst, int opacity = 255,
              bool mirrored = false);

    // Discard hits and misses together if a View is reused across mounts.
    void clear();

private:
    struct Sheet {
        MenuSheet id{};
        std::unique_ptr<std::uint8_t[]> bytes;
    };
    struct Sprite {
        MenuSheet sheet{};
        MenuRect src{};
        int w = 0, h = 0;
        std::unique_ptr<std::uint32_t[]> pixels;
    };

    const std::uint8_t* compressed(const EdenDsmodHostApi&, MenuSheet);
    Sheet sheets[4];
    bool missing[unsigned(MenuSheet::Count)]{};
    unsigned next_sheet = 0;
    Sprite sprites[32];
    unsigned first = 0, count = 0;
    int cached_pixels = 0;
};

}  // namespace spira::icons
