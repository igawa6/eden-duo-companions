// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_challenge_art.h"

#include <algorithm>
#include <cmath>

namespace MlbChallengeArt {
namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;

const u8* Px(const Image& img, u32 x, u32 y) {
    return &img.rgba[(static_cast<std::size_t>(y) * img.w + x) * 4];
}

// a mask texture's value at a pixel: its brightest channel times its alpha, 0..1
float Mask(const Image& img, u32 x, u32 y) {
    const u8* p = Px(img, x, y);
    return std::max({p[0], p[1], p[2]}) / 255.0f * p[3] / 255.0f;
}

u8 Mix(u8 a, u8 b, float t) {
    return static_cast<u8>(a + (b - a) * std::clamp(t, 0.0f, 1.0f) + 0.5f);
}

// a texture stretched smoothly to w x h (bilinear: the board's gradients come in small textures)
Image Stretch(const Image& src, u32 w, u32 h) {
    Image out = MlbArt::Blank(w, h);
    for (u32 y = 0; y < h; ++y) {
        const float sy = std::clamp((y + 0.5f) * src.h / h - 0.5f, 0.0f, src.h - 1.0f);
        const u32 y0 = static_cast<u32>(sy), y1 = std::min(y0 + 1, src.h - 1);
        const float fy = sy - y0;
        for (u32 x = 0; x < w; ++x) {
            const float sx = std::clamp((x + 0.5f) * src.w / w - 0.5f, 0.0f, src.w - 1.0f);
            const u32 x0 = static_cast<u32>(sx), x1 = std::min(x0 + 1, src.w - 1);
            const float fx = sx - x0;
            u8* d = &out.rgba[(static_cast<std::size_t>(y) * w + x) * 4];
            for (int c = 0; c < 4; ++c) {
                const float top = Px(src, x0, y0)[c] * (1 - fx) + Px(src, x1, y0)[c] * fx;
                const float bottom = Px(src, x0, y1)[c] * (1 - fx) + Px(src, x1, y1)[c] * fx;
                d[c] = static_cast<u8>(std::lround(top * (1 - fy) + bottom * fy));
            }
        }
    }
    return out;
}

// how much of the pixel centred at (px, py) a rectangle with round corners of radius r covers, 0..1 (its edge
// anti-aliased over a pixel)
float Cover(float px, float py, float x0, float y0, float x1, float y1, float r) {
    const float dx = std::max(std::fabs(px - (x0 + x1) / 2) - ((x1 - x0) / 2 - r), 0.0f);
    const float dy = std::max(std::fabs(py - (y0 + y1) / 2) - ((y1 - y0) / 2 - r), 0.0f);
    return std::clamp(r + 0.5f - (dx == 0 ? dy : dy == 0 ? dx : std::hypot(dx, dy)), 0.0f, 1.0f);
}

} // namespace

Image Board(const Image& color, const Image& gold, const Image& pattern, const Image& mark, u32 w, u32 h) {
    // the frame's width and outer corner, the diamond tile's size, how much the tile and the watermark darken the red,
    // the watermark's share of the frame's inside
    constexpr float Frame = 9, Corner = 26, Tile = 30, PatternDark = 0.2f, MarkDark = 0.16f, MarkFill = 0.88f;
    const float fw = static_cast<float>(w), fh = static_cast<float>(h);
    const Image red = Stretch(color, w, h), shine = Stretch(gold, w, h);
    const Image tile = MlbArt::Scale(pattern, static_cast<u32>(Tile), static_cast<u32>(Tile));
    const float s = std::min((fw - 2 * Frame) * MarkFill / mark.w, (fh - 2 * Frame) * MarkFill / mark.h);
    const u32 mw = static_cast<u32>(std::lround(mark.w * s)), mh = static_cast<u32>(std::lround(mark.h * s));
    const Image star = MlbArt::Scale(mark, mw, mh);
    const int mx = static_cast<int>(w - mw) / 2, my = static_cast<int>(h - mh) / 2;
    Image out = MlbArt::Blank(w, h);
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x) {
            const float px = x + 0.5f, py = y + 0.5f;
            const float a_out = Cover(px, py, 0, 0, fw, fh, Corner), a_in = Cover(px, py, Frame, Frame, fw - Frame, fh - Frame, Corner - Frame);
            if (a_out <= 0)
                continue;
            const int sx = static_cast<int>(x) - mx, sy = static_cast<int>(y) - my;
            const float m = sx >= 0 && sy >= 0 && sx < static_cast<int>(mw) && sy < static_cast<int>(mh) ? Mask(star, sx, sy) : 0;
            const float k = (1 - PatternDark * Mask(tile, x % tile.w, y % tile.h)) * (1 - MarkDark * m);
            const u8 *r = Px(red, x, y), *g = Px(shine, x, y);
            u8* d = &out.rgba[(static_cast<std::size_t>(y) * w + x) * 4];
            const float t = a_in / a_out;
            for (int c = 0; c < 3; ++c)
                d[c] = Mix(g[c], static_cast<u8>(r[c] * k + 0.5f), t);
            d[3] = static_cast<u8>(std::lround(a_out * 255));
        }
    return out;
}

Image LockCell(const Image& base, const Image& lock, u32 size) {
    // the mask's light face and dark rim as the board's reds
    constexpr Rgba Rim{0x5C, 0x05, 0x0E}, Face{0x95, 0x0F, 0x1B};
    constexpr float LockShare = 0.54f;
    Image cell = MlbArt::Scale(base, size, size);
    float top = 0;
    for (u32 y = 0; y < cell.h; ++y)
        for (u32 x = 0; x < cell.w; ++x)
            if (Px(cell, x, y)[3] > 128)
                top = std::max(top, Mask(cell, x, y) / (Px(cell, x, y)[3] / 255.0f));
    for (u32 y = 0; y < cell.h; ++y)
        for (u32 x = 0; x < cell.w; ++x) {
            u8* d = &cell.rgba[(static_cast<std::size_t>(y) * cell.w + x) * 4];
            const float l = top > 0 && d[3] ? std::max({d[0], d[1], d[2]}) / 255.0f / top : 0;
            d[0] = Mix(Rim.r, Face.r, l), d[1] = Mix(Rim.g, Face.g, l), d[2] = Mix(Rim.b, Face.b, l);
        }
    const u32 side = static_cast<u32>(std::lround(size * LockShare));
    const Image pad = MlbArt::Scale(lock, side, side * lock.h / std::max(lock.w, 1u));
    MlbArt::Blit(cell, pad, static_cast<int>(size - pad.w) / 2, static_cast<int>(size - pad.h) / 2);
    return cell;
}

Image DotLine(const Image& dot, u32 w, float dot_px, float gap, Rgba color) {
    const u32 d = std::max(1u, static_cast<u32>(std::lround(dot_px)));
    Image disc = MlbArt::Scale(MlbArt::Trim(dot), d, d);
    for (std::size_t i = 0; i < disc.rgba.size(); i += 4)
        disc.rgba[i] = color.r, disc.rgba[i + 1] = color.g, disc.rgba[i + 2] = color.b,
        disc.rgba[i + 3] = static_cast<u8>(disc.rgba[i + 3] * color.a / 255);
    Image out = MlbArt::Blank(w, d);
    for (float x = 0; x + d <= w; x += gap)
        MlbArt::Blit(out, disc, static_cast<int>(std::lround(x)), 0);
    return out;
}

Image Caption(u32 w, u32 h) {
    constexpr Rgba Top{0x2E, 0x68, 0xCC}, Bottom{0x24, 0x58, 0xB8};
    MlbArt::Canvas c{w, h};
    c.Fill(MlbArt::RoundRect(0, 0, static_cast<float>(w), static_cast<float>(h), h * 0.3f), Top, Bottom);
    return c.Finish();
}

} // namespace MlbChallengeArt
