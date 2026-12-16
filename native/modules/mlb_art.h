// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// Picture building blocks for the module's generated images (straight RGBA8).
#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "mlb_texture.h"

namespace MlbArt {

using MlbUe::Image;

struct Rgba {
    std::uint8_t r, g, b, a{255};
};

Image Blank(std::uint32_t w, std::uint32_t h, Rgba fill = {0, 0, 0, 0});
Image Crop(const Image& src, int x, int y, int w, int h);
// the box of pixels with alpha above `threshold`
Image Trim(const Image& src, std::uint8_t threshold = 8);
Image Scale(const Image& src, std::uint32_t w, std::uint32_t h);
// turned by `degrees` (clockwise) about its centre, on a canvas of the same size
Image Rotate(const Image& src, float degrees);
// `src` over `dst` with its top-left at (x, y)
void Blit(Image& dst, const Image& src, int x, int y);
// a horizontal capsule: `border` px of `edge` around `fill`, anti-aliased
Image Pill(std::uint32_t w, std::uint32_t h, Rgba fill, Rgba edge, float border);
// stretched to `w`: the first `left` and last `right` columns kept, the middle scaled
Image SliceH(const Image& src, int left, int right, std::uint32_t w);
// a rectangle with round corners of radius `r` laid over `dst`, its colour going from `top` to `bottom` down its height;
// its edge anti-aliased by coverage (no supersampling, only the pixels it covers touched)
void FillRound(Image& dst, float x0, float y0, float x1, float y1, float r, Rgba top, Rgba bottom);

struct Point {
    float x, y;
};
// a Catmull-Rom curve through `knots`, `steps` points per span
std::vector<Point> Smooth(std::span<const Point> knots, bool closed = true, int steps = 8);
// an ellipse turned by `angle` degrees, and a circle's arc between two angles (degrees, clockwise from 3 o'clock)
std::vector<Point> Ellipse(Point centre, float rx, float ry, float angle = 0, int n = 96);
std::vector<Point> Arc(Point centre, float r, float from, float to, int n = 24);
// a rectangle with round corners of radius `r`, clockwise from the top right corner
std::vector<Point> RoundRect(float x0, float y0, float x1, float y1, float r);

// Vector shapes drawn `ss` times larger and box-filtered down, so their edges come out anti-aliased. Coordinates
// are in w x h units; the picture comes out `zoom` times that size.
class Canvas {
public:
    Canvas(std::uint32_t w, std::uint32_t h, float zoom = 1, int ss = 4);
    // a polygon (even-odd), its colour going from `top` to `bottom` over the polygon's own height
    void Fill(std::span<const Point> poly, Rgba top, Rgba bottom);
    // a line `width` px wide with round ends (one point: a dot); `dash` > 0 draws dashes and gaps of that length
    void Stroke(std::span<const Point> line, float width, Rgba color, bool closed = false, float dash = 0);
    // clears what is inside `poly` back to transparent
    void Cut(std::span<const Point> poly);
    // later shapes land only inside `poly`, until Unclip
    void Clip(std::span<const Point> poly);
    void Unclip();
    Image Finish() const;

private:
    void Plot(int x, int y, const Rgba& c);
    std::uint32_t w, h;
    int ss;
    float k;
    Image big;
    std::vector<std::uint8_t> clip;
};

class Font {
public:
    explicit Font(std::vector<std::uint8_t> otf);
    bool Ok() const;
    // `text` (UTF-8) at `px` em size: fill over an outline `outline` px wide, trimmed to its ink; `baseline` and
    // `origin`, when given, get the baseline's row and the pen's starting column in the picture
    Image Text(std::string_view text, float px, Rgba fill, Rgba outline, float outline_px, int* baseline = nullptr,
               int* origin = nullptr) const;
    // the height of a capital H at `px` em size
    float CapHeight(float px) const;
    // how far `text` moves the pen at `px` em size
    float Advance(std::string_view text, float px) const;

private:
    struct Impl;
    std::shared_ptr<Impl> impl;
};

} // namespace MlbArt
