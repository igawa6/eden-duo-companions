// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_field_art.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace MlbFieldArt {
namespace {

using MlbArt::Point;
using MlbArt::Rgba;
using u8 = std::uint8_t;
using u32 = std::uint32_t;

constexpr float Pi = 3.14159265f;
// the design's colours
constexpr Rgba Light{0x78, 0xE0, 0x6C}, Dark{0x4F, 0x91, 0x47}, Blue{0x38, 0x81, 0xFF}, Navy{0x12, 0x2A, 0x54},
               Brick{0x73, 0x23, 0x00};
// the outer edges: a deep shade of each colour, like the game's panel outlines
constexpr Rgba GreenEdge{0x1F, 0x4A, 0x1C}, BlueEdge{0x0A, 0x1C, 0x45}, ButtonEdge{0x0B, 0x2A, 0x6E}, Ink{0x33, 0x01, 0x01};
constexpr Rgba Glint{0xFF, 0xFF, 0xFF, 0x90};
// the pause map's ground and shores
constexpr Rgba Ground{0xFB, 0xF9, 0xCE}, Shore{0x9E, 0x6E, 0x33};

// towards white (k > 0) or black (k < 0)
Rgba Shade(Rgba c, float k) {
    const auto f = [k](u8 v) { return static_cast<u8>(std::lround(k >= 0 ? v + (255 - v) * k : v * (1 + k))); };
    return {f(c.r), f(c.g), f(c.b), c.a};
}

Image Fitted(const Image& img, float box_w, float box_h) {
    const float s = std::min(box_w / img.w, box_h / img.h);
    return MlbArt::Scale(img, std::max(1u, static_cast<u32>(std::lround(img.w * s))), std::max(1u, static_cast<u32>(std::lround(img.h * s))));
}

void BlitCentred(Image& dst, const Image& src, float cx, float cy) {
    MlbArt::Blit(dst, src, static_cast<int>(std::lround(cx - src.w / 2.0f)), static_cast<int>(std::lround(cy - src.h / 2.0f)));
}

// Halftone dots of `ink` where `mask` is opaque, on a staggered grid `pitch` apart, growing from nothing at `from`
// (a fraction of the width) to `radius` at the right edge: the dot fade of the game's buttons.
void Dots(Image& img, const Image& mask, float pitch, float radius, float from, Rgba ink) {
    for (u32 y = 0; y < img.h; ++y) {
        const int row = static_cast<int>(y / pitch);
        const float ox = (row % 2) * pitch / 2, cy = (row + 0.5f) * pitch;
        for (u32 x = 0; x < img.w; ++x) {
            const float t = std::clamp((static_cast<float>(x) / img.w - from) / (1 - from), 0.0f, 1.0f);
            const u8 m = mask.rgba[(static_cast<std::size_t>(y) * mask.w + x) * 4 + 3];
            if (t <= 0 || !m)
                continue;
            const float cx = (std::floor((x + 0.5f - ox) / pitch) + 0.5f) * pitch + ox;
            const float d = std::hypot(x + 0.5f - cx, y + 0.5f - cy);
            const float cover = std::clamp(radius * t - d + 0.5f, 0.0f, 1.0f) * m / 255.0f * ink.a / 255.0f;
            u8* p = &img.rgba[(static_cast<std::size_t>(y) * img.w + x) * 4];
            p[0] = static_cast<u8>(std::lround(p[0] + (ink.r - p[0]) * cover));
            p[1] = static_cast<u8>(std::lround(p[1] + (ink.g - p[1]) * cover));
            p[2] = static_cast<u8>(std::lround(p[2] + (ink.b - p[2]) * cover));
        }
    }
}

Image Shape(u32 w, u32 h, const std::vector<Point>& poly) {
    MlbArt::Canvas c{w, h};
    c.Fill(poly, {255, 255, 255}, {255, 255, 255});
    return c.Finish();
}

// `img` on its own shape grown by `r` px in `color` (a sticker's outline)
Image Outlined(const Image& img, float r, Rgba color) {
    const int pad = static_cast<int>(std::ceil(r)) + 1;
    const u32 w = img.w + 2 * pad, h = img.h + 2 * pad;
    Image out = MlbArt::Blank(w, h);
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x) {
            float cover = 0;
            for (int dy = -pad; dy <= pad; ++dy)
                for (int dx = -pad; dx <= pad; ++dx) {
                    const int sx = static_cast<int>(x) - pad + dx, sy = static_cast<int>(y) - pad + dy;
                    if (sx < 0 || sy < 0 || sx >= static_cast<int>(img.w) || sy >= static_cast<int>(img.h))
                        continue;
                    const float a = img.rgba[(static_cast<std::size_t>(sy) * img.w + sx) * 4 + 3] / 255.0f;
                    cover = std::max(cover, a * std::clamp(r + 0.5f - std::hypot(static_cast<float>(dx), static_cast<float>(dy)), 0.0f, 1.0f));
                }
            u8* p = &out.rgba[(static_cast<std::size_t>(y) * w + x) * 4];
            p[0] = color.r, p[1] = color.g, p[2] = color.b, p[3] = static_cast<u8>(std::lround(255 * cover));
        }
    MlbArt::Blit(out, img, pad, pad);
    return out;
}

// the push pin's ink at the planted size (its needle's tip at the bottom), and a planted pin's height in a `size` square
constexpr float PinInk = 0.84f;
Image PinAt(const Image& pin, float height) {
    const Image ink = MlbArt::Trim(pin);
    return MlbArt::Scale(ink, std::max(1u, static_cast<u32>(std::lround(height * ink.w / ink.h))), static_cast<u32>(std::lround(height)));
}

// an arrow pointing up, `w` wide and `h` tall, its tip at `tip`
std::vector<Point> UpArrow(Point tip, float w, float h) {
    const float head = h * 0.55f, shaft = w * 0.22f;
    return {{tip.x, tip.y},
            {tip.x + w / 2, tip.y + head},
            {tip.x + shaft, tip.y + head},
            {tip.x + shaft, tip.y + h},
            {tip.x - shaft, tip.y + h},
            {tip.x - shaft, tip.y + head},
            {tip.x - w / 2, tip.y + head}};
}

} // namespace

Box IslandBox(const Image& mask, u32 pad) {
    u32 x0 = mask.w, y0 = mask.h, x1 = 0, y1 = 0;
    for (u32 y = 0; y < mask.h; ++y)
        for (u32 x = 0; x < mask.w; ++x)
            if (mask.rgba[(static_cast<std::size_t>(y) * mask.w + x) * 4] > 24)
                x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
    if (x1 < x0)
        return {0, 0, mask.w, mask.h};
    x0 = x0 > pad ? x0 - pad : 0, y0 = y0 > pad ? y0 - pad : 0;
    x1 = std::min(x1 + pad, mask.w - 1), y1 = std::min(y1 + pad, mask.h - 1);
    return {x0, y0, x1 - x0 + 1, y1 - y0 + 1};
}

Image GuideMap(const Image& mask, u32 w, u32 h) {
    // the mask's grey goes from transparent (black) through the shore's brown (grey lines) to the ground (white)
    Image out = mask;
    for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
        u8* p = &out.rgba[i];
        const float v = p[0] / 255.0f;
        const float a = std::clamp(v / 0.45f, 0.0f, 1.0f), t = std::clamp((v - 0.55f) / 0.4f, 0.0f, 1.0f);
        p[0] = static_cast<u8>(std::lround(Shore.r + (Ground.r - Shore.r) * t));
        p[1] = static_cast<u8>(std::lround(Shore.g + (Ground.g - Shore.g) * t));
        p[2] = static_cast<u8>(std::lround(Shore.b + (Ground.b - Shore.b) * t));
        p[3] = static_cast<u8>(std::lround(255 * a));
    }
    return w == out.w && h == out.h ? out : MlbArt::Scale(out, w, h);
}

Image Glowing(const Image& icon, u32 size) {
    // colour stops along the radius, sampled from the game's map: a golden disc, a pale ring, a soft edge
    struct Stop {
        float at;
        Rgba c;
    };
    constexpr Stop Stops[]{{0, {0xF5, 0xD1, 0x84}},          {0.72f, {0xEE, 0xC2, 0x71}},       {0.77f, {0xFF, 0xF2, 0xCC}},
                           {0.83f, {0xFF, 0xF8, 0xDC}},      {0.88f, {0xF6, 0xDF, 0xAA, 216}}, {1, {0xF8, 0xE9, 0xB8, 0}}};
    Image out = MlbArt::Blank(size, size);
    const float c = size / 2.0f;
    for (u32 y = 0; y < size; ++y)
        for (u32 x = 0; x < size; ++x) {
            const float d = std::hypot(x + 0.5f - c, y + 0.5f - c) / c;
            if (d >= 1)
                continue;
            std::size_t k = 1;
            while (Stops[k].at < d)
                ++k;
            const float t = (d - Stops[k - 1].at) / (Stops[k].at - Stops[k - 1].at);
            const auto mix = [t](u8 a, u8 b) { return static_cast<u8>(std::lround(a + (b - a) * t)); };
            const Rgba &a = Stops[k - 1].c, &b = Stops[k].c;
            u8* p = &out.rgba[(static_cast<std::size_t>(y) * size + x) * 4];
            p[0] = mix(a.r, b.r), p[1] = mix(a.g, b.g), p[2] = mix(a.b, b.b), p[3] = mix(a.a, b.a);
        }
    BlitCentred(out, Fitted(icon, size * 0.66f, size * 0.66f), c, c);
    return out;
}

Image BroMarker(const Image& face, bool luigi, float degrees, float size) {
    constexpr Rgba Red[2]{{0xFF, 0x70, 0x5E}, {0xD0, 0x14, 0x20}}, Green[2]{{0x9C, 0xEE, 0x80}, {0x22, 0x96, 0x34}};
    // a small arrowhead just outside the face, turned with the facing
    const float r = size / 2, base = r + size * 0.02f, reach = r + size * 0.44f, half = size * 0.14f;
    const u32 side = static_cast<u32>(std::ceil(2 * (reach + size * 0.08f)));
    const Point centre{side / 2.0f, side / 2.0f};
    const float a = degrees * Pi / 180, ux = std::sin(a), uy = -std::cos(a);
    const auto at = [&](float along, float across) {
        return Point{centre.x + along * ux - across * uy, centre.y + along * uy + across * ux};
    };
    const std::vector<Point> arrow{at(base, -half), at(reach, 0), at(base, half), at(base + size * 0.1f, 0)};
    MlbArt::Canvas c{side, side};
    c.Stroke(arrow, size * 0.09f, Ink, true);
    const auto& fill = luigi ? Green : Red;
    c.Fill(arrow, fill[0], fill[1]);
    Image out = c.Finish();
    BlitCentred(out, Fitted(face, size, size), centre.x, centre.y);
    return out;
}

namespace {

// a tab's body `w` px wide, on the left of a `canvas_w` wide picture
Image Body(u32 w, bool selected, u32 canvas_w) {
    const u32 h = selected ? TabSelH : TabH;
    const float fw = static_cast<float>(w), bottom = h + 40.0f;
    // the colours swap: an idle tab is light with a dark rim, the selected one dark with a light rim
    const Rgba rim = selected ? Light : Dark, body = selected ? Dark : Light;
    const auto inner = MlbArt::RoundRect(8, 8, fw - 8, bottom, 15);
    MlbArt::Canvas c{canvas_w, h};
    c.Fill(MlbArt::RoundRect(0, 0, fw, bottom, 22), GreenEdge, GreenEdge);
    c.Fill(MlbArt::RoundRect(2.5f, 2.5f, fw - 2.5f, bottom, 19.5f), Shade(rim, 0.3f), Shade(rim, -0.08f));
    c.Fill(inner, Shade(body, 0.24f), Shade(body, -0.1f));
    const Point glint[2]{{24, 14}, {fw - 24, 14}};
    c.Stroke(glint, 3.5f, Glint);
    Image out = c.Finish();
    Image dots = MlbArt::Crop(out, 0, 0, static_cast<int>(w), static_cast<int>(h));
    Dots(dots, Shape(w, h, inner), 9, 3.2f, 0.35f, Shade(body, selected ? 0.12f : 0.3f));
    MlbArt::Blit(out, dots, 0, 0);
    return out;
}

} // namespace

Image Tab(const Image& icon, const Image* name, bool selected, float name_mid) {
    const u32 w = selected ? TabSelW : TabW, h = selected ? TabSelH : TabH;
    const float fw = static_cast<float>(w);
    Image out = Body(w, selected, w);
    // what shows is the body above the bar: the content sits in its middle, centred by ink
    const float visible = h - (selected ? 30.0f : 28.0f), mid = (8 + visible) / 2;
    if (!selected || !name) {
        BlitCentred(out, MlbArt::Trim(Fitted(icon, 70, 70)), fw / 2, mid);
        return out;
    }
    constexpr float Gap = 16, Margin = 12;
    const Image i = MlbArt::Trim(Fitted(icon, 84, 84));
    const float room = fw - 16 - 2 * Margin - i.w - Gap;
    const Image n = name->w > room ? Fitted(*name, room, static_cast<float>(name->h)) : *name;
    const float k = static_cast<float>(n.h) / name->h, at = (name_mid < 0 ? name->h / 2.0f : name_mid) * k;
    const float x0 = (fw - (i.w + Gap + n.w)) / 2;
    BlitCentred(out, i, x0 + i.w / 2.0f, mid);
    MlbArt::Blit(out, n, static_cast<int>(std::lround(x0 + i.w + Gap)), static_cast<int>(std::lround(mid - at)));
    return out;
}

Image TabBody(u32 w, bool selected, u32 canvas_w) {
    return Body(std::clamp(w, TabW, canvas_w), selected, canvas_w);
}

Image TabIcon(const Image& icon, float max_h) {
    Image out = MlbArt::Blank(TabIconBox, TabIconBox);
    BlitCentred(out, MlbArt::Trim(Fitted(icon, TabIconBox, max_h)), TabIconBox / 2.0f, TabIconBox / 2.0f);
    return out;
}

Image TabName(const Image& name, const Image& icon, float room, bool two_lines, u32& width) {
    // the tab's inner edge; its face under the light rim, from the picked tab's top; the gaps round the name: the least
    // that keeps the tab TabSelW wide, those of a wider tab, the least before the name is narrowed
    constexpr float Edge = 8, FaceTop = 16, FaceBottom = 96, FitGap = 10, WideGap = 19, MinGap = 12;
    int ink_r = 0;
    for (u32 y = 0; y < icon.h; ++y)
        for (u32 x = 0; x < icon.w; ++x)
            if (icon.rgba[(static_cast<std::size_t>(y) * icon.w + x) * 4 + 3] > 40)
                ink_r = std::max(ink_r, static_cast<int>(x));
    const float icon_right = TabIconX(1) - TabIconBox / 2.0f + static_cast<float>(ink_r + 1);
    Image ink = name;
    width = TabSelW;
    if (const float room_sel = TabSelW - Edge - icon_right - 2 * FitGap; two_lines && ink.w > room_sel)
        ink = Fitted(ink, room_sel, TabNameH);
    if (icon_right + ink.w + 2 * FitGap + Edge > TabSelW) {
        width = static_cast<u32>(std::clamp(icon_right + ink.w + 2 * WideGap + Edge, static_cast<float>(TabSelW), std::min(room, static_cast<float>(TabMaxW))));
        const float fit = width - Edge - icon_right - 2 * MinGap;
        if (ink.w > fit) {
            const float across = std::max(0.8f, fit / ink.w), k = std::min(1.0f, fit / (ink.w * across));
            ink = MlbArt::Scale(ink, static_cast<u32>(ink.w * across * k), static_cast<u32>(ink.h * k));
        }
    }
    Image out = MlbArt::Blank(TabMaxW, TabNameH);
    MlbArt::Blit(out, ink, static_cast<int>(std::lround(icon_right + (width - Edge - icon_right - ink.w) / 2)),
                 static_cast<int>(std::lround((FaceTop + FaceBottom) / 2 - TabNameY - ink.h / 2.0f)));
    return out;
}

Image Bar(u32 w, u32 h) {
    const float fw = static_cast<float>(w), fh = static_cast<float>(h);
    MlbArt::Canvas c{w, h};
    c.Fill(MlbArt::RoundRect(0, 0, fw, fh, 26), BlueEdge, BlueEdge);
    c.Fill(MlbArt::RoundRect(2.5f, 2.5f, fw - 2.5f, fh - 2.5f, 23.5f), Shade(Blue, 0.22f), Shade(Blue, -0.18f));
    c.Fill(MlbArt::RoundRect(9, 9, fw - 9, fh - 9, 17), Shade(Navy, 0.07f), Shade(Navy, -0.15f));
    const Point glint[2]{{34, 5.5f}, {fw - 34, 5.5f}};
    c.Stroke(glint, 2.5f, Glint);
    return c.Finish();
}

Image Toggle(const Image& label, u32 w, u32 h, bool on, Tone tone) {
    const bool red = tone == Tone::Red;
    const Rgba lip = red ? Rgba{0xA8, 0x14, 0x14} : Rgba{0x22, 0x50, 0xC0}, face = red ? Rgba{0xE8, 0x22, 0x1E} : Blue,
               edge = red ? Rgba{0x5C, 0x08, 0x08} : ButtonEdge, sunk_edge = red ? Rgba{0x3C, 0x04, 0x04} : BlueEdge,
               rim = red ? Rgba{0xD0, 0x1C, 0x1C} : Blue, well = red ? Rgba{0x72, 0x08, 0x08} : Navy;
    constexpr float R = 16, LipH = 6;
    const float fw = static_cast<float>(w), fh = static_cast<float>(h);
    MlbArt::Canvas c{w, h};
    float top = 2.5f, bottom = fh - 2.5f;
    if (on) {
        // raised as the bar's buttons: dark edge, lip, the face with its glint
        c.Fill(MlbArt::RoundRect(0, 0, fw, fh, R), edge, edge);
        c.Fill(MlbArt::RoundRect(2.5f, 2.5f, fw - 2.5f, fh - 2.5f, R - 2.5f), lip, Shade(lip, -0.25f));
        bottom -= LipH;
        c.Fill(MlbArt::RoundRect(2.5f, top, fw - 2.5f, bottom, R - 2.5f), Shade(face, 0.3f), Shade(face, -0.04f));
        const Point glint[2]{{16, top + 7}, {fw - 16, top + 7}};
        c.Stroke(glint, 2.5f, Glint);
    } else {
        // sunk as the bar itself: its edge, its rim, its well
        c.Fill(MlbArt::RoundRect(0, 0, fw, fh, R), sunk_edge, sunk_edge);
        c.Fill(MlbArt::RoundRect(2.5f, 2.5f, fw - 2.5f, fh - 2.5f, R - 2.5f), Shade(rim, 0.22f), Shade(rim, -0.18f));
        top = 6, bottom = fh - 6;
        c.Fill(MlbArt::RoundRect(6, top, fw - 6, bottom, R - 6), Shade(well, 0.07f), Shade(well, -0.15f));
    }
    Image out = c.Finish();
    // the label as drawn, smaller only when it does not fit
    const float s = std::min({1.0f, (fw - 24) / static_cast<float>(label.w), (bottom - top - 6) / static_cast<float>(label.h)});
    BlitCentred(out, s < 1 ? Fitted(label, label.w * s, label.h * s) : label, fw / 2, (top + bottom) / 2);
    return out;
}

Image SquareButton(const Image& icon, const Image* count, u32 w, u32 h, Look look) {
    constexpr Rgba Lip{0x22, 0x50, 0xC0}, Grey{0x9A, 0xA2, 0xB2}, GreyLip{0x62, 0x69, 0x7A}, GreyEdge{0x3A, 0x3F, 0x4C};
    constexpr float LipH = 8, R = 18;
    const bool disabled = look == Look::Off, lit = look == Look::Lit;
    const float fw = static_cast<float>(w), fh = static_cast<float>(h);
    const Rgba face_colour = disabled ? Grey : lit ? Shade(Blue, 0.45f) : Blue, lip = disabled ? GreyLip : Lip,
               edge = disabled ? GreyEdge : ButtonEdge;
    MlbArt::Canvas c{w, h};
    c.Fill(MlbArt::RoundRect(0, 0, fw, fh, R), edge, edge);
    c.Fill(MlbArt::RoundRect(2.5f, 2.5f, fw - 2.5f, fh - 2.5f, R - 2.5f), lip, Shade(lip, -0.25f));
    const float top = 2.5f, bottom = fh - 2.5f - LipH;
    c.Fill(MlbArt::RoundRect(2.5f, top, fw - 2.5f, bottom, R - 2.5f), Shade(face_colour, 0.3f), Shade(face_colour, -0.04f));
    if (lit) {
        constexpr Rgba White{0xFF, 0xFF, 0xFF};
        c.Fill(MlbArt::RoundRect(6, top + 4, fw - 6, bottom - 4, R - 6), White, White);
        c.Fill(MlbArt::RoundRect(11, top + 9, fw - 11, bottom - 9, R - 11), Shade(face_colour, 0.3f), Shade(face_colour, -0.04f));
    }
    const Point glint[2]{{20, top + 8}, {fw - 20, top + 8}};
    c.Stroke(glint, 3, disabled ? Rgba{0xFF, 0xFF, 0xFF, 0x50} : Glint);
    Image out = c.Finish();
    Image ink = icon;
    if (disabled) {
        // grey and see-through, as the game greys the commands it cannot take
        for (std::size_t i = 0; i < ink.rgba.size(); i += 4) {
            u8* q = &ink.rgba[i];
            const u8 l = static_cast<u8>(std::lround(0.3f * q[0] + 0.59f * q[1] + 0.11f * q[2]) * 0.85f + 0x26);
            q[0] = q[1] = q[2] = l, q[3] = static_cast<u8>(q[3] * 0.6f);
        }
    }
    const float face = bottom - top, mid = (top + bottom) / 2;
    if (count) {
        BlitCentred(out, Fitted(ink, fw * 0.6f, face * 0.56f), fw / 2, mid - face * 0.17f);
        BlitCentred(out, *count, fw / 2, mid + face * 0.27f);
    } else {
        BlitCentred(out, Fitted(ink, fw * 0.74f, face * 0.74f), fw / 2, mid);
    }
    return out;
}

Image PlantedPin(const Image& pin, u32 size) {
    constexpr Rgba Shadow{0x30, 0x18, 0x08, 0x78};
    const float s = static_cast<float>(size), tip = s * PinTipY;
    MlbArt::Canvas c{size, size};
    c.Fill(MlbArt::Ellipse({s / 2, tip}, s * 0.15f, s * 0.05f), Shadow, Shadow);
    Image out = c.Finish();
    const Image p = PinAt(pin, s * PinInk);
    MlbArt::Blit(out, p, static_cast<int>(std::lround(s / 2 - p.w / 2.0f)), static_cast<int>(std::lround(tip - p.h + 2)));
    return out;
}

Image PickedPin(const Image& pin, u32 size) {
    // the pin as large as a planted one (a planted pin is drawn in a square two thirds of this one)
    constexpr Rgba White{0xFF, 0xFF, 0xFF}, Orange[2]{{0xFF, 0xB8, 0x4C}, {0xF0, 0x6E, 0x14}}, ArrowInk{0x5A, 0x1E, 0x00},
                   Shadow{0x30, 0x18, 0x08, 0x78};
    const float s = static_cast<float>(size), tip = s * PinTipY, planted = s * 2 / 3;
    MlbArt::Canvas c{size, size};
    c.Fill(MlbArt::Ellipse({s / 2, tip}, planted * 0.15f, planted * 0.05f), Shadow, Shadow);
    const Image p = Outlined(PinAt(pin, planted * PinInk), 4, White);
    const float top = tip - p.h + 6;
    const auto arrow = UpArrow({s / 2, top - s * 0.29f}, s * 0.26f, s * 0.24f);
    c.Stroke(arrow, 7, ArrowInk, true);
    c.Fill(arrow, Orange[0], Orange[1]);
    Image out = c.Finish();
    MlbArt::Blit(out, p, static_cast<int>(std::lround(s / 2 - p.w / 2.0f)), static_cast<int>(std::lround(top)));
    return out;
}

Image DraggedPin(const Image& pin, u32 w, u32 h) {
    constexpr Rgba Needle{0x40, 0x24, 0x18, 0xB0}, CrossInk{0x2A, 0x14, 0x0C}, White{0xFF, 0xFF, 0xFF};
    const float fw = static_cast<float>(w), fh = static_cast<float>(h), cross = fh - CrossLift;
    Image p = PinAt(pin, fw * 0.62f);
    // a little see-through while it floats, as the game's ghost
    for (std::size_t i = 3; i < p.rgba.size(); i += 4)
        p.rgba[i] = static_cast<u8>(p.rgba[i] * 0.9f);
    MlbArt::Canvas c{w, h};
    const Point line[2]{{fw / 2, static_cast<float>(p.h) - 4}, {fw / 2, cross}};
    c.Stroke(line, 3, Needle);
    const Point across[2]{{fw / 2 - 17, cross}, {fw / 2 + 17, cross}}, down[2]{{fw / 2, cross - 17}, {fw / 2, cross + 17}};
    for (const auto& [width, color] : {std::pair{12.0f, CrossInk}, std::pair{5.0f, White}}) {
        c.Stroke(across, width, color);
        c.Stroke(down, width, color);
    }
    Image out = c.Finish();
    MlbArt::Blit(out, p, static_cast<int>(std::lround(fw / 2 - p.w / 2.0f)), 0);
    return out;
}

Image GoalPill(const Image& pin, const Image& text, u32 row, u32 h, u32 min_w) {
    const float fr = static_cast<float>(row), fh = static_cast<float>(h), r = fr / 2;
    const Image p = Fitted(pin, fr * GoalPin, fr * GoalPin);
    const float x0 = fr * GoalPad + p.w + fr * GoalGap;
    const u32 w = std::max(min_w, static_cast<u32>(std::lround(x0 + text.w + fr * GoalEnd)));
    const float fw = static_cast<float>(w);
    MlbArt::Canvas c{w, h};
    c.Fill(MlbArt::RoundRect(0, 0, fw, fh, r), Shade(Brick, -0.45f), Shade(Brick, -0.45f));
    c.Fill(MlbArt::RoundRect(2.5f, 2.5f, fw - 2.5f, fh - 2.5f, r - 2.5f), Shade(Brick, 0.12f), Shade(Brick, -0.12f));
    Image out = c.Finish();
    BlitCentred(out, p, fr * GoalPad + p.w / 2.0f, fh / 2);
    BlitCentred(out, text, x0 + text.w / 2.0f, fh / 2);
    return out;
}

} // namespace MlbFieldArt
