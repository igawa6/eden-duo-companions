// SPDX-License-Identifier: GPL-3.0-or-later
#include "w3_plan.h"
#include <algorithm>
#include <cmath>

namespace w3 {
namespace {
constexpr double PinMarginPx = 40.0; // keep a pin whose picture pokes into the view
}

std::string OverlayName(int level, int x, int y) {
    return "w3.ov." + std::to_string(level) + "." + std::to_string(x) + "." + std::to_string(y);
}

Marker SteadyMarker(const std::optional<Marker>& last, const Marker& now, std::optional<double> ppw) {
    if (!last || !ppw || !(*ppw > 0))
        return now;
    if (now.at_ms - last->at_ms < MarkerMinMs)
        return *last;
    const double moved = std::hypot(now.x - last->x, now.y - last->y) * *ppw;
    const double turned = std::fabs(std::remainder(now.yaw - last->yaw, 360.0));
    return moved >= MarkerStepPx || turned >= MarkerStepDeg ? now : *last;
}

Planned Plan(const HubArt& art, const Pose& geralt, const std::optional<View>& view, const std::optional<Home>& last_home) {
    Planned out;
    out.area = art.hub->name;
    out.base = std::string("module:w3:base/") + art.hub->id;
    out.me_x = geralt.x / art.size;
    out.me_y = geralt.y / art.size;
    out.yaw = geralt.yaw;
    // the home view: FollowRadius around Geralt, slid inside the hub near its edges; the last one
    // (if it is this size) while he is in its middle half
    const double r = std::min(FollowRadius / art.size, 0.5);
    const auto middle = [&](const Home& h) {
        const double hx = (h[0] + h[2]) / 2, hy = (h[1] + h[3]) / 2;
        return std::fabs((h[2] - h[0]) - 2 * r) < 1e-9 && std::fabs((h[3] - h[1]) - 2 * r) < 1e-9 &&
               std::fabs(out.me_x - hx) <= r / 2 && std::fabs(out.me_y - hy) <= r / 2;
    };
    if (last_home && middle(*last_home)) {
        out.home = *last_home;
    } else {
        const double cx = std::clamp(out.me_x, -0.5 + r, 0.5 - r), cy = std::clamp(out.me_y, -0.5 + r, 0.5 - r);
        out.home = {cx - r, cy - r, cx + r, cy + r};
    }
    if (!view || !(view->ppw > 0) || !std::isfinite(view->ppw) || !std::isfinite(view->cx) ||
        !std::isfinite(view->cy) || !(view->w > 0) || !(view->h > 0))
        return out;
    const double hw = view->w / 2 / view->ppw, hh = view->h / 2 / view->ppw;
    const double x0 = view->cx - hw, x1 = view->cx + hw, y0 = view->cy - hh, y1 = view->cy + hh;

    const double need = view->ppw / MaxMagnify; // texels per unit
    if (need > BaseSide && !art.detail_levels.empty()) {
        std::size_t pick = art.detail_levels.size() - 1;
        for (std::size_t i = 0; i < art.detail_levels.size(); ++i)
            if (static_cast<double>(TileTexels) * (1 << art.detail_levels[i]) >= need) {
                pick = i;
                break;
            }
        for (std::size_t i = pick > 0 ? pick - 1 : 0; i <= pick; ++i) {
            const int l = art.detail_levels[i], n = 1 << l;
            const auto cell = [n](double v) { return std::clamp(static_cast<int>(std::floor((v + 0.5) * n)), 0, n - 1); };
            for (int y = cell(y0); y <= cell(y1); ++y)
                for (int x = cell(x0); x <= cell(x1); ++x)
                    if (art.Has(l, x, y))
                        out.overlays.push_back({OverlayName(l, x, y), "module:w3:tile/" + std::string(art.hub->id) + "/" +
                                                                          std::to_string(l) + "/" + std::to_string(x) + "/" + std::to_string(y)});
        }
    }
    const double m = PinMarginPx / view->ppw;
    for (const auto& p : art.pins) {
        if (out.pins.size() >= PinSlots)
            break;
        const double px = p.x / art.size, py = p.y / art.size;
        if (px < x0 - m || px > x1 + m || py < y0 - m || py > y1 + m || !IconFor(p.type))
            continue;
        out.pins.push_back({px, py, "module:w3:icon/" + p.type});
    }
    return out;
}

} // namespace w3
