// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_mission_art.h"

#include <algorithm>
#include <cmath>

namespace MlbMissionArt {
namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;

// the game's Missions page colours: the list frame (as the Set Plugs list: the same Shop list base), the idle tabs' khaki
// with their light inner line, a row's edge, shadow, cream face and the picked row's yellow, light rim and dots
constexpr Rgba White{0xFF, 0xFF, 0xFF}, OutlineRed{0x55, 0x03, 0x00}, OutlineTeal{0x1E, 0x54, 0x60}, BandLeft{0xEA, 0x6B, 0x20},
               BandRight{0xFE, 0xD3, 0x53}, Page{0xFB, 0xFA, 0xC9}, TabTop{0xC8, 0xC2, 0x8A}, TabBottom{0xD6, 0xD0, 0x9C},
               TabLine{0xF6, 0xF2, 0xCC}, RowDark{0x36, 0x09, 0x05}, RowViolet{0x68, 0x5E, 0xE8}, RowShadowColour{0x6F, 0x4C, 0x3D},
               FaceTop{0xFD, 0xFC, 0xCC}, FaceBottom{0xF4, 0xF3, 0xBE}, PickedFill{0xFC, 0xDA, 0x49}, PickedRim{0xFF, 0xFF, 0x7E},
               Dot{0xFF, 0xEE, 0x8C};

u8* At(Image& img, u32 x, u32 y) {
    return &img.rgba[(static_cast<std::size_t>(y) * img.w + x) * 4];
}

Rgba Mix(Rgba a, Rgba b, float t) {
    const auto m = [t](u8 x, u8 y) { return static_cast<u8>(std::lround(x + (y - x) * t)); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}
float Smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// signed distance to a rectangle with round corners (negative inside)
float RoundBox(float x, float y, float x0, float y0, float x1, float y1, float r) {
    const float qx = std::abs(x - (x0 + x1) / 2) - ((x1 - x0) / 2 - r), qy = std::abs(y - (y0 + y1) / 2) - ((y1 - y0) / 2 - r);
    return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
}
// the union of two shapes with a round fillet of about `k` where they meet
float Union(float a, float b, float k) {
    const float h = std::clamp(0.5f + 0.5f * (b - a) / k, 0.0f, 1.0f);
    return b + (a - b) * h - k * h * (1 - h);
}

// paints `colour(x, y)` over every pixel of `img` inside the shape `dist` (its distance, negative inside) by `inset` px
template <class D, class C>
void Paint(Image& img, float inset, D&& dist, C&& colour) {
    for (u32 y = 0; y < img.h; ++y)
        for (u32 x = 0; x < img.w; ++x) {
            const float px = x + 0.5f, py = y + 0.5f, a = std::clamp(0.5f - dist(px, py) - inset, 0.0f, 1.0f);
            if (a <= 0)
                continue;
            const Rgba c = colour(px, py);
            u8* p = At(img, x, y);
            const float ca = a * c.a / 255.0f, keep = 1 - ca, da = p[3] / 255.0f, oa = ca + da * keep;
            p[0] = static_cast<u8>(std::lround((c.r * ca + p[0] * da * keep) / oa));
            p[1] = static_cast<u8>(std::lround((c.g * ca + p[1] * da * keep) / oa));
            p[2] = static_cast<u8>(std::lround((c.b * ca + p[2] * da * keep) / oa));
            p[3] = static_cast<u8>(std::lround(oa * 255));
        }
}

} // namespace

float TabWidth(u32 w, int tabs) {
    return (static_cast<float>(w) - 2 * TabMargin - static_cast<float>(tabs - 1) * TabGap) / static_cast<float>(tabs);
}

float TabLeft(u32 w, int tabs, int k) {
    return TabMargin + (TabWidth(w, tabs) + TabGap) * static_cast<float>(k);
}

Image ListFrame(u32 w, u32 h, int tabs, int picked) {
    constexpr float Rim = 3, Outline = 5, Band = 11, Corner = 24, TabR = 26, Fillet = 12;
    const float fw = static_cast<float>(w), fh = static_cast<float>(h);
    Image out = MlbArt::Blank(w, h);
    const float tab_w = TabWidth(w, tabs);
    const auto tab_x = [&](int k) { return TabLeft(w, tabs, k); };
    const auto outline = [&](float x, float y) { return Mix(OutlineRed, OutlineTeal, Smooth(-0.12f, 0.12f, x / fw + y / fh - 1)); };
    const auto band = [&](float x, float) { return Mix(BandLeft, BandRight, x / fw); };
    // the idle tabs behind the frame: white rim, dark outline (teal toward their right side), light line, khaki
    for (int k = 0; k < tabs; ++k) {
        if (k == picked)
            continue;
        const float x0 = tab_x(k), x1 = x0 + tab_w;
        const auto d = [&](float x, float y) { return RoundBox(x, y, x0, IdleTabTop, x1, BodyY + 40, TabR); };
        Paint(out, 0, d, [](float, float) { return White; });
        Paint(out, Rim, d, [&](float x, float) { return Mix(OutlineRed, OutlineTeal, Smooth(0.55f, 1.0f, (x - x0) / tab_w)); });
        Paint(out, Rim + Outline, d, [](float, float) { return TabLine; });
        Paint(out, Rim + Outline + 2, d, [&](float, float y) { return Mix(TabTop, TabBottom, (y - IdleTabTop) / (BodyY - IdleTabTop)); });
    }
    // the frame and the picked tab as one shape: white rim, outline, band (the tab's inside is the band's orange)
    const bool has = picked >= 0 && picked < tabs;
    const float px0 = has ? tab_x(picked) : 0, px1 = px0 + tab_w;
    const auto shape = [&](float x, float y) {
        const float body = RoundBox(x, y, 0, BodyY, fw, fh, Corner);
        return has ? Union(body, RoundBox(x, y, px0, 0, px1, BodyY + 40, TabR), Fillet) : body;
    };
    Paint(out, 0, shape, [](float, float) { return White; });
    Paint(out, Rim, shape, outline);
    Paint(out, Rim + Outline, shape, band);
    // a light line inside the band, then the page
    const float p0 = Frame;
    const auto page = [&](float x, float y) { return RoundBox(x, y, p0, BodyY + p0, fw - p0, fh - p0, 12); };
    Paint(out, -1.5f, page, [&](float x, float y) { return Mix(band(x, y), White, 0.45f); });
    Paint(out, 0, page, [](float, float) { return Page; });
    return out;
}

Image Row(u32 w, u32 h, Look look, const Image& mask) {
    constexpr float Edge = 3, Light = 2;
    const float fw = static_cast<float>(w), fh = static_cast<float>(h - RowShadow), r = fh / 2;
    Image out = MlbArt::Blank(w, h);
    const auto pill = [&](float x, float y) { return RoundBox(x, y, 0, 0, fw, fh, r); };
    Paint(out, 0, [&](float x, float y) { return pill(x, y - RowShadow); }, [](float, float) { return RowShadowColour; });
    Paint(out, 0, pill, [&](float x, float y) { return Mix(RowDark, RowViolet, Smooth(0.25f, 0.95f, 0.85f * x / fw + 0.15f * y / fh)); });
    if (look == Look::Normal) {
        Paint(out, Edge, pill, [&](float, float y) { return Mix(FaceTop, FaceBottom, y / fh); });
        return out;
    }
    Paint(out, Edge, pill, [](float, float) { return PickedRim; });
    Paint(out, Edge + Light, pill, [](float, float) { return PickedFill; });
    // the game's dots: its button's lower half (a pill, dots in green toward the right) laid over the row's length
    const u32 half = mask.h / 2;
    if (mask.w < 4 || half < 4)
        return out;
    Image dots = MlbArt::Crop(mask, 0, static_cast<int>(half), static_cast<int>(mask.w), static_cast<int>(half));
    const u32 dh = static_cast<u32>(std::lround(fh)), cap = dh / 2;
    dots = MlbArt::Scale(dots, static_cast<u32>(std::lround(static_cast<float>(mask.w) * fh / half)), dh);
    dots = MlbArt::SliceH(dots, static_cast<int>(cap), static_cast<int>(cap), w);
    for (u32 y = 0; y < dh && y < out.h; ++y)
        for (u32 x = 0; x < w && x < dots.w; ++x) {
            const u8* s = &dots.rgba[(static_cast<std::size_t>(y) * dots.w + x) * 4];
            const float inside = std::clamp(0.5f - pill(x + 0.5f, y + 0.5f) - Edge - Light, 0.0f, 1.0f);
            const float a = s[1] / 255.0f * (s[3] / 255.0f) * inside * 0.7f;
            if (a <= 0)
                continue;
            u8* p = At(out, x, y);
            p[0] = static_cast<u8>(std::lround(p[0] + (Dot.r - p[0]) * a));
            p[1] = static_cast<u8>(std::lround(p[1] + (Dot.g - p[1]) * a));
            p[2] = static_cast<u8>(std::lround(p[2] + (Dot.b - p[2]) * a));
        }
    return out;
}

} // namespace MlbMissionArt
