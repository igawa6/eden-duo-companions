// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_ship_art.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace MlbShipArt {

namespace {

using MlbArt::Point;
using MlbArt::Rgba;

constexpr Rgba Foam{0xFF, 0xFF, 0xFF}, Sunk{0x1C, 0x6C, 0xD0}, ShadowInk{0x00, 0x1E, 0x5A, 0x60};
// below the waterline the hull fades to this much and takes this much of the water's colour at its keel
constexpr float KeelAlpha = 0.25f, KeelTint = 0.55f;
// the wake, in ship sizes: shorter than the ship while it sails, about as long as it when fast (seen from ahead, behind the
// island, shorter still); its crests' spacing and size, how far it spreads either side over its length seen from behind
constexpr float WakeLength = 0.45f, FastWakeLength = 0.7f, AheadWake = 0.6f, CrestGap = 0.13f, CrestSize = 0.045f, WakeSpread = 0.3f;

bool Opaque(const Image& img, int x, int y) {
    return img.rgba[(static_cast<std::size_t>(y) * img.w + static_cast<std::size_t>(x)) * 4 + 3] > 128;
}

// the hull's first and last opaque columns on a row
std::pair<int, int> Span(const Image& img, int row) {
    int l = -1, r = -1;
    for (int x = 0; x < static_cast<int>(img.w); ++x)
        if (Opaque(img, x, row))
            l = l < 0 ? x : l, r = x;
    return {l, r};
}

int Keel(const Image& img) {
    for (int y = static_cast<int>(img.h) - 1; y >= 0; --y)
        for (int x = 0; x < static_cast<int>(img.w); ++x)
            if (Opaque(img, x, y))
                return y;
    return static_cast<int>(img.h) - 1;
}

// an ellipse's near (lower) or far (upper) half, from one end to the other
std::vector<Point> HalfRing(Point c, float rx, float ry, bool near, int n = 60) {
    std::vector<Point> out;
    for (int i = 0; i <= n; ++i) {
        const float a = 3.14159265f * (static_cast<float>(i) / n + (near ? 0 : 1));
        out.push_back({c.x + rx * std::cos(a), c.y + ry * std::sin(a)});
    }
    return out;
}

// the alpha of every pixel scaled by `fade(x, y)`
template <typename F>
void FadeBy(Image& img, F fade) {
    for (std::uint32_t y = 0; y < img.h; ++y)
        for (std::uint32_t x = 0; x < img.w; ++x) {
            std::uint8_t& a = img.rgba[(static_cast<std::size_t>(y) * img.w + x) * 4 + 3];
            a = static_cast<std::uint8_t>(std::lround(a * std::clamp(fade(static_cast<float>(x), static_cast<float>(y)), 0.0f, 1.0f)));
        }
}

// the water picture's frame: `side` px for WaterSpan ship sizes, centred on the waterline point; the hull's half width
// at the waterline and its centre's offset, in its px
struct Frame {
    float side, unit, c, half, mid;
};

Frame FrameOf(const Image& cell, std::uint32_t side) {
    const int row = static_cast<int>(std::lround(Waterline * cell.h));
    const auto [l, r] = Span(cell, row);
    const float unit = side / WaterSpan, k = unit / cell.w;
    const float half = l < 0 ? unit * 0.3f : (r - l + 1) * 0.5f * k;
    const float mid = l < 0 ? 0 : ((l + r + 1) * 0.5f - cell.w * 0.5f) * k;
    return {static_cast<float>(side), unit, side * 0.5f, half, mid};
}

// squashed or stretched about the waterline point, on a canvas of the same size
Image Squashed(const Image& img, float sx, float sy) {
    if ((sx == 1 && sy == 1) || !img.w || !img.h)
        return img;
    const float row = Waterline * img.h;
    const auto w = static_cast<std::uint32_t>(std::max(1L, std::lround(img.w * sx))), h = static_cast<std::uint32_t>(std::max(1L, std::lround(img.h * sy)));
    Image out = MlbArt::Blank(img.w, img.h);
    MlbArt::Blit(out, MlbArt::Scale(img, w, h), static_cast<int>(std::lround(img.w * 0.5f - w * 0.5f)), static_cast<int>(std::lround(row - row * sy)));
    return out;
}

} // namespace

Image Afloat(const Image& cell, float sx, float sy) {
    if (!cell.w || !cell.h)
        return cell;
    const int row = static_cast<int>(std::lround(Waterline * cell.h)), keel = Keel(cell);
    Image img = cell;
    for (int y = row + 1; y <= keel && keel > row; ++y) {
        const float t = static_cast<float>(y - row) / (keel - row);
        for (std::uint32_t x = 0; x < img.w; ++x) {
            std::uint8_t* p = &img.rgba[(static_cast<std::size_t>(y) * img.w + x) * 4];
            p[0] = static_cast<std::uint8_t>(std::lround(p[0] + (Sunk.r - p[0]) * KeelTint * t));
            p[1] = static_cast<std::uint8_t>(std::lround(p[1] + (Sunk.g - p[1]) * KeelTint * t));
            p[2] = static_cast<std::uint8_t>(std::lround(p[2] + (Sunk.b - p[2]) * KeelTint * t));
            p[3] = static_cast<std::uint8_t>(std::lround(p[3] * (1 - (1 - KeelAlpha) * t)));
        }
    }
    // the near half of the foam ring, where the hull meets the water
    const auto [l, r] = Span(cell, row);
    if (l >= 0) {
        const float s = static_cast<float>(cell.w);
        MlbArt::Canvas foam(cell.w, cell.h, 1, 4);
        foam.Stroke(HalfRing({(l + r + 1) * 0.5f, static_cast<float>(row)}, (r - l + 1) * 0.56f, s * 0.045f, true), s * 0.024f,
                    {Foam.r, Foam.g, Foam.b, 0xE0});
        MlbArt::Blit(img, foam.Finish(), 0, 0);
    }
    return Squashed(img, sx, sy);
}

Image Aloft(const Image& cell, float sx, float sy) {
    return Squashed(cell, sx, sy);
}

Image Water(const Image& cell, int heading, Sail sail, int frame, std::uint32_t side) {
    const Frame f = FrameOf(cell, side);
    const float u = f.unit, c = f.c, cx = c + f.mid;
    MlbArt::Canvas ring(side, side, 1, 4);
    // the far half of the foam ring (the near half is on the ship's own picture), and a calm ripple while it stays
    ring.Stroke(HalfRing({cx, c}, f.half * 1.12f, u * 0.045f, false), u * 0.024f, {Foam.r, Foam.g, Foam.b, 0x99});
    if (sail == Sail::Still)
        ring.Stroke(MlbArt::Ellipse({cx, c}, f.half * 1.6f, u * 0.085f), u * 0.016f, {Foam.r, Foam.g, Foam.b, 0x48}, true);
    Image out = ring.Finish();
    if (sail == Sail::Still)
        return out;

    // the wake: drawn solid, then faded with the distance behind the ship
    const bool fast = sail == Sail::Fast;
    const float length = u * (fast ? FastWakeLength : WakeLength) * (heading == 2 ? AheadWake : 1), gap = u * CrestGap,
                phase = gap * static_cast<float>(frame % WakeFrames) / WakeFrames;
    // a crest: a shallow arc, humped away from the trail's middle
    const auto crest = [&](MlbArt::Canvas& cv, Point at, bool up, float scale) {
        const float r = u * CrestSize * scale;
        cv.Stroke(MlbArt::Arc({at.x, at.y + (up ? r * 0.75f : -r * 0.75f)}, r, up ? 235 : 55, up ? 305 : 125, 10), u * 0.012f, Foam);
    };
    MlbArt::Canvas wake(side, side, 1, 4);
    float sx0 = 0, sy0 = 0, bx = 0, by = 0, dx = 0, dy = 0;
    if (heading == 1 || heading == 3) {
        // sailing across: the trail runs back from the stern along the waterline, crests rolling back on both sides of it
        dx = heading == 1 ? -1.0f : 1.0f;
        sx0 = cx + dx * f.half * 0.92f, sy0 = c;
        bx = cx - dx * f.half * 0.98f, by = c;
        const Point band[]{{sx0, c - u * 0.016f}, {sx0 + dx * length, c - u * 0.003f}, {sx0 + dx * length, c + u * 0.003f}, {sx0, c + u * 0.016f}};
        wake.Fill(band, Foam, Foam);
        for (float d = phase; d < length; d += gap)
            for (const float side_y : {-1.0f, 1.0f}) {
                const float x = sx0 + dx * (d + (side_y > 0 ? gap * 0.5f : 0)), y = c + side_y * u * (0.035f + 0.025f * d / length);
                crest(wake, {x, y}, side_y < 0, 1 - 0.3f * d / length);
            }
        // the bow's wave curling ahead
        const Point curl[]{{bx, c + u * 0.008f}, {bx - dx * u * 0.035f, c - u * 0.025f}, {bx - dx * u * 0.075f, c - u * 0.014f}};
        wake.Stroke(MlbArt::Smooth(curl, false), u * 0.016f, Foam);
        if (fast)
            for (int i = 0; i < 3; ++i) {
                const float y = c - u * (0.12f + 0.13f * i), start = u * (0.03f + 0.04f * ((i + frame) % 2)), len = u * (0.24f + 0.07f * ((i * 2 + frame) % 3));
                const Point line[]{{sx0 + dx * start, y}, {sx0 + dx * (start + len), y}};
                wake.Stroke(line, u * 0.011f, Foam);
            }
    } else {
        // sailing up (seen from behind: the trail spreads down towards us) or down (seen from ahead: it spreads up
        // behind the ship, and the bow pushes a wave out in front)
        dy = heading == 0 ? 1.0f : -1.0f;
        sx0 = cx, sy0 = c + dy * u * 0.02f;
        for (const float side_x : {-1.0f, 1.0f}) {
            const Point arm[]{{cx + side_x * f.half * 0.75f, sy0}, {cx + side_x * (f.half * 0.75f + length * WakeSpread), sy0 + dy * length}};
            wake.Stroke(arm, u * 0.018f, Foam);
            for (float d = phase; d < length; d += gap) {
                const float t = d / length;
                crest(wake, {cx + side_x * (f.half * 0.75f + length * WakeSpread * t + u * 0.04f), sy0 + dy * d}, true, 1 - 0.3f * t);
            }
            if (fast)
                for (int i = 0; i < 2; ++i) {
                    const float x = cx + side_x * f.half * (1.05f + 0.18f * i), start = u * (0.03f + 0.04f * ((i + frame) % 2));
                    const Point line[]{{x, sy0 + dy * start - (dy < 0 ? u * 0.18f : 0)}, {x, sy0 + dy * (start + u * 0.3f) - (dy < 0 ? u * 0.18f : 0)}};
                    wake.Stroke(line, u * 0.011f, Foam);
                }
        }
        if (heading == 2)
            wake.Stroke(HalfRing({cx, c + u * 0.03f}, f.half * 1.15f, u * 0.05f, true), u * 0.016f, Foam);
    }
    Image trail = wake.Finish();
    // faded with the distance behind the stern (the bow's wave and ring keep their strength)
    FadeBy(trail, [&](float x, float y) {
        const float back = dx != 0 ? (x - sx0) * dx : (y - sy0) * dy;
        return back <= 0 ? 0.9f : 0.9f * std::pow(std::max(0.0f, 1 - back / length), 1.3f);
    });
    MlbArt::Blit(out, trail, 0, 0);
    return out;
}

Image Shadow(const Image& cell, std::uint32_t side) {
    const Frame f = FrameOf(cell, side);
    MlbArt::Canvas c(side, side, 1, 4);
    c.Fill(MlbArt::Ellipse({f.c + f.mid, f.c}, f.half * 0.95f, f.unit * 0.075f), ShadowInk, ShadowInk);
    return c.Finish();
}

Image Splash(const Image& cell, int frame, std::uint32_t side) {
    const Frame f = FrameOf(cell, side);
    const float u = f.unit, k = static_cast<float>(std::clamp(frame, 0, SplashFrames - 1)), cx = f.c + f.mid;
    MlbArt::Canvas c(side, side, 1, 4);
    const auto alpha = static_cast<std::uint8_t>(std::lround(255 * (0.95f - 0.22f * k)));
    c.Stroke(MlbArt::Ellipse({cx, f.c}, f.half * (1.05f + 0.45f * k), u * (0.07f + 0.035f * k)), u * (0.035f - 0.006f * k), {Foam.r, Foam.g, Foam.b, alpha}, true);
    if (k < 2)
        for (int i = 0; i < 7; ++i) {
            const float a = (200 + 140.0f * i / 6) * 3.14159265f / 180;
            const float r = f.half * (0.9f + 0.35f * k);
            c.Fill(MlbArt::Ellipse({cx + std::cos(a) * r, f.c + std::sin(a) * r * 0.55f - u * (0.06f + 0.05f * k)}, u * 0.018f, u * 0.024f),
                   {Foam.r, Foam.g, Foam.b, alpha}, {Foam.r, Foam.g, Foam.b, alpha});
        }
    return c.Finish();
}

} // namespace MlbShipArt
