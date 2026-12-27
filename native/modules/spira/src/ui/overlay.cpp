#include "overlay.h"

#include <algorithm>

namespace spira::ui {
namespace {
using icons::MenuRect;
using icons::MenuSheet;

// The rectangles are top-down. The slate help strip's shadow belongs to
// the strip itself. The HELP lettering sits above its leading edge.
constexpr MenuRect help{667, 963, 80, 26};
constexpr MenuRect strip{0, 544, 1600, 55};
constexpr MenuRect stat{983, 95, 601, 52};
}  // namespace

bool overlay(icons::Menu& menu, const EdenDsmodHostApi* host, std::uint32_t* rgba,
             int width, int height, MenuRect dst, Overlay kind, int opacity) {
    if (!host || !host->read_romfs || !rgba || width <= 0 || height <= 0 ||
        width > 8192 || height > 8192 || dst.w <= 0 || dst.h <= 0 ||
        dst.w > 8192 || dst.h > 8192 || dst.x <= -dst.w || dst.y <= -dst.h ||
        dst.x >= width || dst.y >= height || opacity <= 0 || opacity > 255) return false;

    if (kind == Overlay::Help)
        return menu.draw(host, MenuSheet::XWindow, help, rgba, width, height, dst, opacity);
    if (kind != Overlay::Strip && kind != Overlay::Stat) return false;

    const bool active = kind == Overlay::Stat;
    const auto src = active ? stat : strip;
    const int top = active ? 5 : 7, bottom = 7;
    auto band = [&](int sy, int sh, int dy, int dh) {
        return menu.draw(host, MenuSheet::XFrame, {src.x, src.y + sy, src.w, sh},
                         rgba, width, height, {dst.x, dst.y + dy, dst.w, dh}, opacity);
    };
    if (dst.h <= top + bottom) return band(0, src.h, 0, dst.h);

    // Keep the fine rules and shadow at their native weight, even on tall
    // panels. The stat row has forty identical scanlines between its rules.
    // Reusing one cached row avoids decoding a full panel on every HP change.
    bool drew = band(0, top, 0, top);
    const int body = dst.h - top - bottom;
    if (active) {
        const int first = std::max(top, -dst.y);
        const int end = std::min(dst.h - bottom, height - dst.y);
        for (int y = first; y < end; ++y) {
            if (!band(top, 1, y, 1)) break;
            drew = true;
        }
    } else if (dst.w * body > 64 * 1024 && dst.w <= src.w) {
        // Split the middle of a wide strip into two cacheable bands. At
        // these widths each downsamples independently, with both rules whole.
        const int left = dst.w / 2;
        auto half = [&](int sx, int dx, int w) {
            return menu.draw(host, MenuSheet::XFrame,
                             {sx, src.y + top, src.w / 2, src.h - top - bottom},
                             rgba, width, height, {dst.x + dx, dst.y + top, w, body}, opacity);
        };
        drew |= half(src.x, 0, left);
        drew |= half(src.x + src.w / 2, left, dst.w - left);
    } else {
        drew |= band(top, src.h - top - bottom, top, body);
    }
    drew |= band(src.h - bottom, bottom, dst.h - bottom, bottom);
    return drew;
}
}  // namespace spira::ui
