// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_art.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

namespace MlbArt {
namespace {
using u8 = std::uint8_t;
using u32 = std::uint32_t;

constexpr float Pi = 3.14159265f;

u8* At(Image& img, u32 x, u32 y) {
    return &img.rgba[(static_cast<std::size_t>(y) * img.w + x) * 4];
}
const u8* At(const Image& img, u32 x, u32 y) {
    return &img.rgba[(static_cast<std::size_t>(y) * img.w + x) * 4];
}

// straight-alpha "over" of one pixel, with an extra coverage factor
void Over(u8* d, const u8* s, float cover = 1.0f) {
    const float sa = s[3] / 255.0f * cover;
    if (sa <= 0)
        return;
    const float da = d[3] / 255.0f, oa = sa + da * (1 - sa);
    for (int c = 0; c < 3; ++c)
        d[c] = static_cast<u8>(std::lround((s[c] * sa + d[c] * da * (1 - sa)) / oa));
    d[3] = static_cast<u8>(std::lround(oa * 255));
}

// bilinear sample with premultiplied blending; outside is transparent, or the nearest edge pixel with `clamp`
void Sample(const Image& src, float x, float y, u8* out, bool clamp = false) {
    const float fx = std::floor(x - 0.5f), fy = std::floor(y - 0.5f);
    const float tx = x - 0.5f - fx, ty = y - 0.5f - fy;
    float acc[4]{};
    for (int k = 0; k < 4; ++k) {
        int sx = static_cast<int>(fx) + (k & 1), sy = static_cast<int>(fy) + (k >> 1);
        if (clamp)
            sx = std::clamp(sx, 0, static_cast<int>(src.w) - 1), sy = std::clamp(sy, 0, static_cast<int>(src.h) - 1);
        if (sx < 0 || sy < 0 || sx >= static_cast<int>(src.w) || sy >= static_cast<int>(src.h))
            continue;
        const float w = ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? ty : 1 - ty);
        const u8* p = At(src, sx, sy);
        const float a = p[3] * w;
        acc[0] += p[0] * a, acc[1] += p[1] * a, acc[2] += p[2] * a, acc[3] += a;
    }
    for (int c = 0; c < 3; ++c)
        out[c] = acc[3] > 0 ? static_cast<u8>(std::clamp(acc[c] / acc[3], 0.0f, 255.0f)) : 0;
    out[3] = static_cast<u8>(std::clamp(acc[3], 0.0f, 255.0f));
}

// UTF-8 to code points (invalid bytes become U+FFFD)
std::vector<char32_t> Decode(std::string_view s) {
    std::vector<char32_t> out;
    for (std::size_t i = 0; i < s.size();) {
        const u8 c = s[i];
        const int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (!n || i + n > s.size()) {
            out.push_back(0xFFFD), ++i;
            continue;
        }
        char32_t cp = n == 1 ? c : c & (0xFF >> (n + 1));
        for (int k = 1; k < n; ++k)
            cp = cp << 6 | (s[i + k] & 0x3F);
        out.push_back(cp);
        i += n;
    }
    return out;
}

// the glyphs of `cps` and their pen positions; returns where the pen ends
float Pen(const stbtt_fontinfo& f, const std::vector<char32_t>& cps, float scale, std::vector<std::pair<int, float>>* glyphs) {
    float pen = 0;
    int prev = 0;
    for (char32_t cp : cps) {
        const int g = stbtt_FindGlyphIndex(&f, static_cast<int>(cp));
        if (prev)
            pen += stbtt_GetGlyphKernAdvance(&f, prev, g) * scale;
        if (glyphs)
            glyphs->emplace_back(g, pen);
        int adv, lsb;
        stbtt_GetGlyphHMetrics(&f, g, &adv, &lsb);
        pen += adv * scale;
        prev = g;
    }
    return pen;
}

} // namespace

Image Blank(u32 w, u32 h, Rgba fill) {
    Image img{w, h, std::vector<u8>(static_cast<std::size_t>(w) * h * 4)};
    for (std::size_t i = 0; i < img.rgba.size(); i += 4)
        img.rgba[i] = fill.r, img.rgba[i + 1] = fill.g, img.rgba[i + 2] = fill.b, img.rgba[i + 3] = fill.a;
    return img;
}

Image Crop(const Image& src, int x, int y, int w, int h) {
    Image out = Blank(static_cast<u32>(std::max(w, 0)), static_cast<u32>(std::max(h, 0)));
    for (int yy = 0; yy < h; ++yy)
        for (int xx = 0; xx < w; ++xx)
            if (x + xx >= 0 && y + yy >= 0 && x + xx < static_cast<int>(src.w) && y + yy < static_cast<int>(src.h))
                std::memcpy(At(out, xx, yy), At(src, x + xx, y + yy), 4);
    return out;
}

Image Trim(const Image& src, u8 threshold) {
    int x0 = static_cast<int>(src.w), y0 = static_cast<int>(src.h), x1 = -1, y1 = -1;
    for (u32 y = 0; y < src.h; ++y)
        for (u32 x = 0; x < src.w; ++x)
            if (At(src, x, y)[3] > threshold)
                x0 = std::min<int>(x0, x), y0 = std::min<int>(y0, y), x1 = std::max<int>(x1, x), y1 = std::max<int>(y1, y);
    return x1 < 0 ? Blank(0, 0) : Crop(src, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}

Image Scale(const Image& src, u32 w, u32 h) {
    Image out = Blank(w, h);
    if (!src.w || !src.h)
        return out;
    const float sx = static_cast<float>(src.w) / w, sy = static_cast<float>(src.h) / h;
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x) {
            if (sx <= 1 && sy <= 1) {
                Sample(src, (x + 0.5f) * sx, (y + 0.5f) * sy, At(out, x, y), true);
                continue;
            }
            // shrinking: average the covered source box (premultiplied)
            const u32 ax = static_cast<u32>(x * sx), bx = std::max(ax + 1, static_cast<u32>((x + 1) * sx));
            const u32 ay = static_cast<u32>(y * sy), by = std::max(ay + 1, static_cast<u32>((y + 1) * sy));
            float acc[4]{};
            u32 n = 0;
            for (u32 yy = ay; yy < by && yy < src.h; ++yy)
                for (u32 xx = ax; xx < bx && xx < src.w; ++xx, ++n) {
                    const u8* p = At(src, xx, yy);
                    acc[0] += p[0] * p[3], acc[1] += p[1] * p[3], acc[2] += p[2] * p[3], acc[3] += p[3];
                }
            u8* d = At(out, x, y);
            for (int c = 0; c < 3; ++c)
                d[c] = acc[3] > 0 ? static_cast<u8>(acc[c] / acc[3]) : 0;
            d[3] = n ? static_cast<u8>(acc[3] / n) : 0;
        }
    return out;
}

Image Rotate(const Image& src, float degrees) {
    Image out = Blank(src.w, src.h);
    const float a = degrees * Pi / 180, c = std::cos(a), s = std::sin(a);
    const float cx = src.w / 2.0f, cy = src.h / 2.0f;
    for (u32 y = 0; y < src.h; ++y)
        for (u32 x = 0; x < src.w; ++x) {
            const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            Sample(src, cx + dx * c + dy * s, cy - dx * s + dy * c, At(out, x, y));
        }
    return out;
}

void Blit(Image& dst, const Image& src, int x, int y) {
    for (u32 yy = 0; yy < src.h; ++yy)
        for (u32 xx = 0; xx < src.w; ++xx) {
            const int dx = x + static_cast<int>(xx), dy = y + static_cast<int>(yy);
            if (dx >= 0 && dy >= 0 && dx < static_cast<int>(dst.w) && dy < static_cast<int>(dst.h))
                Over(At(dst, dx, dy), At(src, xx, yy));
        }
}

void FillRound(Image& dst, float x0, float y0, float x1, float y1, float r, Rgba top, Rgba bottom) {
    const int ya = std::max(0, static_cast<int>(std::floor(y0))), yb = std::min(static_cast<int>(dst.h), static_cast<int>(std::ceil(y1)));
    const int xa = std::max(0, static_cast<int>(std::floor(x0))), xb = std::min(static_cast<int>(dst.w), static_cast<int>(std::ceil(x1)));
    const float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, hx = (x1 - x0) / 2 - r, hy = (y1 - y0) / 2 - r;
    for (int y = ya; y < yb; ++y) {
        const float py = y + 0.5f, t = std::clamp((py - y0) / std::max(y1 - y0, 1.0f), 0.0f, 1.0f);
        const auto mix = [t](u8 a, u8 b) { return static_cast<u8>(a + (b - a) * t + 0.5f); };
        const u8 c[4]{mix(top.r, bottom.r), mix(top.g, bottom.g), mix(top.b, bottom.b), mix(top.a, bottom.a)};
        const float dy = std::max(std::fabs(py - cy) - hy, 0.0f);
        for (int x = xa; x < xb; ++x) {
            const float dx = std::max(std::fabs(x + 0.5f - cx) - hx, 0.0f);
            const float cover = std::clamp(r + 0.5f - (dx == 0 ? dy : dy == 0 ? dx : std::hypot(dx, dy)), 0.0f, 1.0f);
            if (cover > 0)
                Over(At(dst, static_cast<u32>(x), static_cast<u32>(y)), c, cover);
        }
    }
}

Image Pill(u32 w, u32 h, Rgba fill, Rgba edge, float border) {
    Image out = Blank(w, h);
    const float r = h / 2.0f;
    const u8 f[4]{fill.r, fill.g, fill.b, fill.a}, e[4]{edge.r, edge.g, edge.b, edge.a};
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x) {
            const float px = x + 0.5f, py = y + 0.5f;
            const float cx = std::clamp(px, r, w - r);
            const float d = std::hypot(px - cx, py - r); // distance from the capsule's spine
            const float outer = std::clamp(r - d + 0.5f, 0.0f, 1.0f), inner = std::clamp(r - border - d + 0.5f, 0.0f, 1.0f);
            u8* o = At(out, x, y);
            Over(o, e, outer);
            Over(o, f, inner);
        }
    return out;
}

Image SliceH(const Image& src, int left, int right, u32 w) {
    const int mid = static_cast<int>(src.w) - left - right, out_mid = static_cast<int>(w) - left - right;
    if (mid <= 0 || out_mid <= 0)
        return Scale(src, w, src.h);
    Image out = Blank(w, src.h);
    Blit(out, Crop(src, 0, 0, left, src.h), 0, 0);
    Blit(out, Scale(Crop(src, left, 0, mid, src.h), out_mid, src.h), left, 0);
    Blit(out, Crop(src, left + mid, 0, right, src.h), left + out_mid, 0);
    return out;
}

struct Font::Impl {
    std::vector<u8> data;
    stbtt_fontinfo info{};
    bool ok{};
};

Font::Font(std::vector<u8> otf) : impl{std::make_shared<Impl>()} {
    impl->data = std::move(otf);
    const int offset = impl->data.empty() ? -1 : stbtt_GetFontOffsetForIndex(impl->data.data(), 0);
    impl->ok = offset >= 0 && stbtt_InitFont(&impl->info, impl->data.data(), offset);
}

bool Font::Ok() const {
    return impl->ok;
}

float Font::CapHeight(float px) const {
    int x0, y0, x1, y1;
    const int g = impl->ok ? stbtt_FindGlyphIndex(&impl->info, 'H') : 0;
    if (!g || !stbtt_GetGlyphBox(&impl->info, g, &x0, &y0, &x1, &y1))
        return px * 0.7f;
    return y1 * stbtt_ScaleForMappingEmToPixels(&impl->info, px);
}

float Font::Advance(std::string_view text, float px) const {
    return impl->ok ? Pen(impl->info, Decode(text), stbtt_ScaleForMappingEmToPixels(&impl->info, px), nullptr) : 0;
}

Image Font::Text(std::string_view text, float px, Rgba fill, Rgba outline, float outline_px, int* baseline, int* origin_x) const {
    if (!impl->ok)
        return Blank(0, 0);
    const stbtt_fontinfo& f = impl->info;
    const float scale = stbtt_ScaleForMappingEmToPixels(&f, px);
    int ascent, descent, gap;
    stbtt_GetFontVMetrics(&f, &ascent, &descent, &gap);
    // pen positions first, to size the coverage plane
    std::vector<std::pair<int, float>> glyphs;
    const float pen = Pen(f, Decode(text), scale, &glyphs);
    // the plane spans the font's ascent and descent and every glyph's own box: Yuruka's descenders reach below its
    // descent, and a glyph's ink can start left of the pen or end past its advance
    int left = 0, right = static_cast<int>(std::ceil(pen));
    int top = -static_cast<int>(std::ceil(ascent * scale)), bottom = static_cast<int>(std::ceil(-descent * scale));
    for (const auto& [g, x] : glyphs) {
        int x0, y0, x1, y1;
        stbtt_GetGlyphBitmapBoxSubpixel(&f, g, scale, scale, x - std::floor(x), 0, &x0, &y0, &x1, &y1);
        if (x1 <= x0 || y1 <= y0)
            continue;
        const int at = static_cast<int>(std::floor(x));
        left = std::min(left, at + x0), right = std::max(right, at + x1);
        top = std::min(top, y0), bottom = std::max(bottom, y1);
    }
    const int pad = static_cast<int>(std::ceil(outline_px)) + 2;
    const int origin = pad - left, base = pad - top;
    const u32 w = static_cast<u32>(right - left + 2 * pad), h = static_cast<u32>(bottom - top + 2 * pad);
    std::vector<u8> cover(static_cast<std::size_t>(w) * h);
    for (const auto& [g, x] : glyphs) {
        int x0, y0, x1, y1;
        const float shift = x - std::floor(x);
        stbtt_GetGlyphBitmapBoxSubpixel(&f, g, scale, scale, shift, 0, &x0, &y0, &x1, &y1);
        const int gw = x1 - x0, gh = y1 - y0;
        if (gw <= 0 || gh <= 0)
            continue;
        std::vector<u8> bmp(static_cast<std::size_t>(gw) * gh);
        stbtt_MakeGlyphBitmapSubpixel(&f, bmp.data(), gw, gh, gw, scale, scale, shift, 0, g);
        const int ox = origin + static_cast<int>(std::floor(x)) + x0, oy = base + y0;
        for (int yy = 0; yy < gh; ++yy)
            for (int xx = 0; xx < gw; ++xx) {
                const int dx = ox + xx, dy = oy + yy;
                if (dx >= 0 && dy >= 0 && dx < static_cast<int>(w) && dy < static_cast<int>(h)) {
                    u8& c = cover[static_cast<std::size_t>(dy) * w + dx];
                    c = static_cast<u8>(std::min(255, c + bmp[static_cast<std::size_t>(yy) * gw + xx]));
                }
            }
    }
    // the outline: the coverage dilated by a disc, its rim anti-aliased by distance
    std::vector<u8> ring(cover.size());
    const int r = static_cast<int>(std::ceil(outline_px));
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x) {
            float best = 0;
            for (int dy = -r; dy <= r; ++dy)
                for (int dx = -r; dx <= r; ++dx) {
                    const int sx = static_cast<int>(x) + dx, sy = static_cast<int>(y) + dy;
                    if (sx < 0 || sy < 0 || sx >= static_cast<int>(w) || sy >= static_cast<int>(h))
                        continue;
                    const float fall = std::clamp(outline_px + 0.5f - std::hypot(static_cast<float>(dx), static_cast<float>(dy)), 0.0f, 1.0f);
                    best = std::max(best, cover[static_cast<std::size_t>(sy) * w + sx] * fall);
                }
            ring[static_cast<std::size_t>(y) * w + x] = static_cast<u8>(best);
        }
    Image out = Blank(w, h);
    const u8 o[4]{outline.r, outline.g, outline.b, outline.a}, fl[4]{fill.r, fill.g, fill.b, fill.a};
    for (std::size_t i = 0; i < cover.size(); ++i) {
        u8* d = &out.rgba[i * 4];
        Over(d, o, ring[i] / 255.0f);
        Over(d, fl, cover[i] / 255.0f);
    }
    if (baseline) {
        // the first row with ink is where Trim cuts
        const auto blank = [&](u32 y) {
            for (u32 x = 0; x < w; ++x)
                if (At(out, x, y)[3])
                    return false;
            return true;
        };
        u32 top = 0;
        while (top < h && blank(top))
            ++top;
        *baseline = base - static_cast<int>(top);
    }
    if (origin_x) {
        // the first column with ink, likewise
        u32 lx = 0;
        while (lx < w && [&] {
            for (u32 y = 0; y < h; ++y)
                if (At(out, lx, y)[3])
                    return false;
            return true;
        }())
            ++lx;
        *origin_x = origin - static_cast<int>(lx);
    }
    return Trim(out, 0);
}

std::vector<Point> Smooth(std::span<const Point> knots, bool closed, int steps) {
    std::vector<Point> out;
    const std::size_t n = knots.size();
    if (n < 2)
        return {knots.begin(), knots.end()};
    // an open curve repeats its end knots
    auto knot = [&](std::size_t i, int d) -> const Point& {
        const auto j = static_cast<std::ptrdiff_t>(i) + d, m = static_cast<std::ptrdiff_t>(n);
        return knots[static_cast<std::size_t>(closed ? (j % m + m) % m : std::clamp<std::ptrdiff_t>(j, 0, m - 1))];
    };
    for (std::size_t i = 0; i < (closed ? n : n - 1); ++i) {
        const Point &p0 = knot(i, -1), &p1 = knot(i, 0), &p2 = knot(i, 1), &p3 = knot(i, 2);
        for (int k = 0; k < steps; ++k) {
            const float t = static_cast<float>(k) / steps, t2 = t * t, t3 = t2 * t;
            auto f = [&](float a, float b, float c, float d) {
                return 0.5f * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t2 + (3 * b - a - 3 * c + d) * t3);
            };
            out.push_back({f(p0.x, p1.x, p2.x, p3.x), f(p0.y, p1.y, p2.y, p3.y)});
        }
    }
    if (!closed)
        out.push_back(knots[n - 1]);
    return out;
}

std::vector<Point> Ellipse(Point centre, float rx, float ry, float angle, int n) {
    std::vector<Point> out;
    const float c = std::cos(angle * Pi / 180), s = std::sin(angle * Pi / 180);
    for (int i = 0; i < n; ++i) {
        const float t = 2 * Pi * i / n, x = rx * std::cos(t), y = ry * std::sin(t);
        out.push_back({centre.x + x * c - y * s, centre.y + x * s + y * c});
    }
    return out;
}

std::vector<Point> Arc(Point centre, float r, float from, float to, int n) {
    std::vector<Point> out;
    for (int i = 0; i <= n; ++i) {
        const float t = (from + (to - from) * i / n) * Pi / 180;
        out.push_back({centre.x + r * std::cos(t), centre.y + r * std::sin(t)});
    }
    return out;
}

std::vector<Point> RoundRect(float x0, float y0, float x1, float y1, float r) {
    std::vector<Point> out;
    const Point corners[4]{{x1 - r, y0 + r}, {x1 - r, y1 - r}, {x0 + r, y1 - r}, {x0 + r, y0 + r}};
    for (int i = 0; i < 4; ++i)
        for (const Point& p : Arc(corners[i], r, -90.0f + 90.0f * i, 90.0f * i, 12))
            out.push_back(p);
    return out;
}

Canvas::Canvas(u32 w_, u32 h_, float zoom, int ss_)
    : w{static_cast<u32>(std::lround(w_ * zoom))}, h{static_cast<u32>(std::lround(h_ * zoom))}, ss{ss_}, k{zoom * ss_},
      big{Blank(w * ss_, h * ss_)} {}

void Canvas::Plot(int x, int y, const Rgba& c) {
    if (x < 0 || y < 0 || x >= static_cast<int>(big.w) || y >= static_cast<int>(big.h))
        return;
    const std::size_t i = static_cast<std::size_t>(y) * big.w + x;
    if (!clip.empty() && !clip[i])
        return;
    const u8 s[4]{c.r, c.g, c.b, c.a};
    Over(At(big, x, y), s);
}

namespace {
// the spans of an even-odd polygon on each row of a `k`-times grid: (row, from, to) inclusive
template <typename F>
void Spans(std::span<const Point> poly, float k, int rows, F&& span) {
    float top = 1e9f, bottom = -1e9f;
    for (const Point& p : poly)
        top = std::min(top, p.y), bottom = std::max(bottom, p.y);
    const int y0 = std::max(0, static_cast<int>(std::floor(top * k))), y1 = std::min(rows - 1, static_cast<int>(std::ceil(bottom * k)));
    std::vector<float> xs;
    for (int y = y0; y <= y1; ++y) {
        const float fy = (y + 0.5f) / k;
        xs.clear();
        for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
            const Point &a = poly[i], &b = poly[j];
            if ((a.y > fy) != (b.y > fy))
                xs.push_back(a.x + (fy - a.y) * (b.x - a.x) / (b.y - a.y));
        }
        std::sort(xs.begin(), xs.end());
        for (std::size_t i = 0; i + 1 < xs.size(); i += 2)
            span(y, static_cast<int>(std::ceil(xs[i] * k - 0.5f)), static_cast<int>(std::floor(xs[i + 1] * k - 0.5f)), top, bottom);
    }
}
} // namespace

void Canvas::Fill(std::span<const Point> poly, Rgba top, Rgba bottom) {
    if (poly.size() < 3)
        return;
    Spans(poly, k, static_cast<int>(big.h), [&](int y, int x0, int x1, float t0, float t1) {
        const float t = t1 > t0 ? std::clamp(((y + 0.5f) / k - t0) / (t1 - t0), 0.0f, 1.0f) : 0.0f;
        auto mix = [t](u8 a, u8 b) { return static_cast<u8>(std::lround(a + (b - a) * t)); };
        const Rgba c{mix(top.r, bottom.r), mix(top.g, bottom.g), mix(top.b, bottom.b), mix(top.a, bottom.a)};
        for (int x = x0; x <= x1; ++x)
            Plot(x, y, c);
    });
}

void Canvas::Stroke(std::span<const Point> line, float width, Rgba color, bool closed, float dash) {
    const std::size_t n = line.size();
    const float r = width * k / 2;
    // a see-through line is laid once where its segments overlap, so its joints do not build up
    std::vector<bool> laid(color.a < 255 ? static_cast<std::size_t>(big.w) * big.h : 0);
    auto segment = [&](Point a, Point b) {
        a = {a.x * k, a.y * k}, b = {b.x * k, b.y * k};
        const float dx = b.x - a.x, dy = b.y - a.y, len2 = dx * dx + dy * dy;
        const int x0 = static_cast<int>(std::floor(std::min(a.x, b.x) - r)), x1 = static_cast<int>(std::ceil(std::max(a.x, b.x) + r));
        const int y0 = static_cast<int>(std::floor(std::min(a.y, b.y) - r)), y1 = static_cast<int>(std::ceil(std::max(a.y, b.y) + r));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float px = x + 0.5f - a.x, py = y + 0.5f - a.y;
                const float t = len2 > 0 ? std::clamp((px * dx + py * dy) / len2, 0.0f, 1.0f) : 0.0f;
                if (std::hypot(px - t * dx, py - t * dy) > r)
                    continue;
                if (!laid.empty()) {
                    if (x < 0 || y < 0 || x >= static_cast<int>(big.w) || y >= static_cast<int>(big.h))
                        continue;
                    const std::size_t i = static_cast<std::size_t>(y) * big.w + x;
                    if (laid[i])
                        continue;
                    laid[i] = true;
                }
                Plot(x, y, color);
            }
    };
    if (n == 1)
        segment(line[0], line[0]);
    float along = 0; // position in the dash pattern
    for (std::size_t i = 0; i + 1 < n + (closed ? 1 : 0); ++i) {
        const Point a = line[i], b = line[(i + 1) % n];
        if (dash <= 0) {
            segment(a, b);
            continue;
        }
        const float len = std::hypot(b.x - a.x, b.y - a.y);
        for (float d = 0; d < len;) {
            const float phase = std::fmod(along, 2 * dash), step = std::min(len - d, (phase < dash ? dash : 2 * dash) - phase);
            if (phase < dash) {
                const float t0 = d / len, t1 = (d + step) / len;
                segment({a.x + (b.x - a.x) * t0, a.y + (b.y - a.y) * t0}, {a.x + (b.x - a.x) * t1, a.y + (b.y - a.y) * t1});
            }
            d += step, along += step;
        }
    }
}

void Canvas::Cut(std::span<const Point> poly) {
    if (poly.size() < 3)
        return;
    Spans(poly, k, static_cast<int>(big.h), [&](int y, int x0, int x1, float, float) {
        for (int x = std::max(x0, 0); x <= std::min(x1, static_cast<int>(big.w) - 1); ++x)
            std::memset(At(big, x, y), 0, 4);
    });
}

void Canvas::Clip(std::span<const Point> poly) {
    clip.assign(static_cast<std::size_t>(big.w) * big.h, 0);
    Spans(poly, k, static_cast<int>(big.h), [&](int y, int x0, int x1, float, float) {
        for (int x = std::max(x0, 0); x <= std::min(x1, static_cast<int>(big.w) - 1); ++x)
            clip[static_cast<std::size_t>(y) * big.w + x] = 1;
    });
}

void Canvas::Unclip() {
    clip.clear();
}

Image Canvas::Finish() const {
    Image out = Blank(w, h);
    const float n = static_cast<float>(ss * ss);
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x) {
            float acc[4]{};
            for (int j = 0; j < ss; ++j)
                for (int i = 0; i < ss; ++i) {
                    const u8* p = At(big, x * ss + i, y * ss + j);
                    const float a = p[3] / 255.0f;
                    acc[0] += p[0] * a, acc[1] += p[1] * a, acc[2] += p[2] * a, acc[3] += a;
                }
            u8* o = At(out, x, y);
            if (acc[3] > 0)
                for (int c = 0; c < 3; ++c)
                    o[c] = static_cast<u8>(std::lround(acc[c] / acc[3]));
            o[3] = static_cast<u8>(std::lround(acc[3] / n * 255));
        }
    return out;
}

} // namespace MlbArt
