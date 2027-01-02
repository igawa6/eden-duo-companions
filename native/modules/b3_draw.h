// SPDX-License-Identifier: GPL-3.0-or-later
// A small RGBA compositor for the baked page art.
#pragma once
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

#include "b3_assets.h"

namespace b3 {
struct Rgba {
    float r = 0, g = 0, b = 0, a = 1;
    constexpr Rgba() = default;
    constexpr Rgba(u32 argb) : r(float(argb >> 16 & 255)), g(float(argb >> 8 & 255)), b(float(argb & 255)), a(float(argb >> 24) / 255.f) {}
    constexpr Rgba fade(float k) const { Rgba c = *this; c.a *= k; return c; }
};
constexpr Rgba Mix(Rgba x, Rgba y, float t) {
    Rgba o; o.r = x.r + (y.r - x.r) * t; o.g = x.g + (y.g - x.g) * t; o.b = x.b + (y.b - x.b) * t; o.a = x.a + (y.a - x.a) * t; return o;
}

/// Area-filtered resize (bilinear when enlarging), alpha weighted.
inline Image Resize(const Image& s, int w, int h) {
    if (!s || w <= 0 || h <= 0) return {};
    if (s.w == w && s.h == h) return s;
    auto span = [](int n, int m, int i, int& a, int& b, float* wt) { // source taps for output i
        const float k = float(n) / m;
        if (k <= 1.f) {
            const float c = (i + .5f) * k - .5f; a = int(std::floor(c)); b = a + 1; wt[1] = c - a; wt[0] = 1 - wt[1];
        } else {
            const float lo = i * k, hi = lo + k; a = int(lo); b = std::min(int(std::ceil(hi)) - 1, a + 63);
            for (int q = a; q <= b; ++q) wt[q - a] = std::min(hi, q + 1.f) - std::max(lo, float(q));
        }
    };
    std::vector<float> mid(std::size_t(w) * s.h * 4);
    float wt[66];
    for (int x = 0; x < w; ++x) {
        int a, b; span(s.w, w, x, a, b, wt);
        for (int y = 0; y < s.h; ++y) {
            float c[4] = {}, t = 0;
            for (int q = a; q <= b; ++q) {
                const u8* p = s.at(std::clamp(q, 0, s.w - 1), y); const float v = wt[q - a], al = p[3] * v;
                c[0] += p[0] * al; c[1] += p[1] * al; c[2] += p[2] * al; c[3] += al; t += v;
            }
            float* o = &mid[(std::size_t(y) * w + x) * 4];
            for (int k = 0; k < 4; ++k) o[k] = c[k] / (t > 0 ? t : 1);
        }
    }
    Image d(w, h);
    for (int y = 0; y < h; ++y) {
        int a, b; span(s.h, h, y, a, b, wt);
        for (int x = 0; x < w; ++x) {
            float c[4] = {}, t = 0;
            for (int q = a; q <= b; ++q) {
                const float* p = &mid[(std::size_t(std::clamp(q, 0, s.h - 1)) * w + x) * 4];
                for (int k = 0; k < 4; ++k) c[k] += p[k] * wt[q - a];
                t += wt[q - a];
            }
            u8* o = d.at(x, y);
            const float al = c[3] > 0 ? c[3] : 1;
            for (int k = 0; k < 3; ++k) o[k] = u8(std::clamp(c[k] / al + .5f, 0.f, 255.f));
            o[3] = u8(std::clamp(c[3] / (t > 0 ? t : 1) + .5f, 0.f, 255.f));
        }
    }
    return d;
}

class Canvas {
public:
    Image im;
    Canvas(int w, int h) : im(w, h) {}

    void Blend(int x, int y, Rgba c, float cover = 1) {
        if (x < 0 || y < 0 || x >= im.w || y >= im.h) return;
        const float a = c.a * cover;
        if (a <= 0) return;
        u8* p = im.at(x, y);
        const float da = p[3] / 255.f, oa = a + da * (1 - a);
        const float s[3] = {c.r, c.g, c.b};
        for (int k = 0; k < 3; ++k) p[k] = u8(std::clamp((s[k] * a + p[k] * da * (1 - a)) / oa + .5f, 0.f, 255.f));
        p[3] = u8(std::min(255.f, oa * 255 + .5f));
    }
    void Add(int x, int y, Rgba c, float k) { // light
        if (x < 0 || y < 0 || x >= im.w || y >= im.h) return;
        u8* p = im.at(x, y);
        const float s[3] = {c.r, c.g, c.b};
        for (int i = 0; i < 3; ++i) p[i] = u8(std::min(255.f, p[i] + s[i] * c.a * k));
    }
    void Glow(float cx, float cy, float rx, float ry, Rgba c) {
        for (int y = std::max(0, int(cy - ry)); y < std::min(im.h, int(cy + ry) + 1); ++y)
            for (int x = std::max(0, int(cx - rx)); x < std::min(im.w, int(cx + rx) + 1); ++x) {
                const float dx = (x - cx) / rx, dy = (y - cy) / ry, d = dx * dx + dy * dy;
                if (d < 1) Add(x, y, c, (1 - d) * (1 - d));
            }
    }
    /// Sprite scaled into the box. tint multiplies; light adds instead of blending.
    void Draw(const Image& s, int x, int y, int w, int h, Rgba tint = 0xFFFFFFFFu, bool light = false, bool flip = false) {
        const Image r = Resize(s, w, h);
        for (int j = 0; j < r.h; ++j) for (int i = 0; i < r.w; ++i) {
            const u8* p = r.at(flip ? r.w - 1 - i : i, j);
            if (!p[3]) continue;
            Rgba c; c.r = p[0] * tint.r / 255; c.g = p[1] * tint.g / 255; c.b = p[2] * tint.b / 255; c.a = tint.a * p[3] / 255;
            if (light) Add(x + i, y + j, c, 1); else Blend(x + i, y + j, c);
        }
    }
    /// Panel with two cut corners (top right, bottom left): the slanted plates of the game's menus.
    static float PlateDist(float x, float y, float w, float h, float cut) { // signed distance, negative inside
        float d = std::max({-x, -y, x - w, y - h});
        d = std::max(d, (x - (w - cut) - y) * .70710678f);
        return std::max(d, (y - (h - cut) - x) * .70710678f);
    }
    void Plate(int x, int y, int w, int h, int cut, Rgba top, Rgba bottom, Rgba edge, float line = 1.6f) {
        for (int j = -2; j < h + 2; ++j) for (int i = -2; i < w + 2; ++i) {
            const float d = PlateDist(i + .5f, j + .5f, float(w), float(h), float(cut));
            const float in = std::clamp(.5f - d, 0.f, 1.f);
            if (in <= 0) continue;
            Blend(x + i, y + j, Mix(top, bottom, std::clamp(float(j) / h, 0.f, 1.f)), in);
            const float e = in * std::clamp(d + line + .5f, 0.f, 1.f);
            if (e > 0) Blend(x + i, y + j, edge.fade(.35f + .65f * std::abs(1 - 2 * float(i) / w)), e);
        }
    }
    void Line(int x, int y, int w, Rgba c, bool fade_both = false) {
        for (int i = 0; i < w; ++i) {
            const float t = float(i) / w, k = fade_both ? std::min(1.f, 4 * std::min(t, 1 - t)) : std::min(1.f, 3 * (1 - t));
            Blend(x + i, y, c, k); Blend(x + i, y + 1, c, k * .35f);
        }
    }
    void Diamond(float cx, float cy, float r, Rgba c) {
        for (int y = int(cy - r - 1); y <= int(cy + r + 1); ++y) for (int x = int(cx - r - 1); x <= int(cx + r + 1); ++x)
            Blend(x, y, c, std::clamp((r - std::abs(x + .5f - cx) - std::abs(y + .5f - cy)) * .7071f + .5f, 0.f, 1.f));
    }
};

/// Text in the game's own message fonts.
class Type {
public:
    explicit Type(Assets& a) : a_(a) {}
    struct Cell { Image im; int advance = 0; };

    /// One glyph at 1:1 cell height (display 76 px, serif 74 px); missing letters are derived.
    Cell Get(int font, char32_t c) {
        Cell o;
        if (font == 10 && c == '"') { // drawn as two apostrophes
            const Cell q = Snug(Get(10, '\''));
            if (!q.im) return o;
            o.im = Image(q.im.w * 2 + 3, q.im.h);
            for (int y = 0; y < q.im.h; ++y) for (int k = 0; k < 2; ++k) std::copy_n(q.im.at(0, y), std::size_t(q.im.w) * 4, o.im.at(k * (q.im.w + 3), y));
            o.advance = o.im.w + 9;
            return o;
        }
        o.im = a_.GlyphImage(font, c, &o.advance);
        if (o.im) { // the display sheet keeps an empty cell for some letters
            int ink = 0;
            for (int y = 0; y < o.im.h; ++y) for (int x = 0; x < o.im.w; ++x) ink += o.im.at(x, y)[3] > 64;
            if (ink > 12 || c == ' ') return font == 4 ? Snug(std::move(o)) : o;
            o = {};
        }
        if (font == 10 && c == 'q') { // the serif sheet has no q: a mirrored p
            o.im = a_.GlyphImage(10, 'p', &o.advance);
            for (int y = 0; y < o.im.h; ++y) for (int x = 0; x < o.im.w / 2; ++x)
                for (int k = 0; k < 4; ++k) std::swap(o.im.at(x, y)[k], o.im.at(o.im.w - 1 - x, y)[k]);
            return o;
        }
        if (font == 4) { // display capitals missing from the sheet: the small capital, enlarged
            const char32_t low = c >= 'A' && c <= 'Z' ? c + 32 : c >= 'a' && c <= 'z' ? c - 32 : 0;
            int adv = 0;
            if (const Image g = low ? a_.GlyphImage(4, low, &adv) : Image{}) {
                const float k = c < 'a' ? 1.34f : .75f;
                const Image r = Resize(g, std::max(1, int(g.w * k)), std::max(1, int(g.h * k)));
                o.im = Image(r.w, 76);
                const int dy = int(57 - 57 * k); // keep the baseline
                for (int y = 0; y < r.h; ++y) if (y + dy >= 0 && y + dy < 76) std::copy_n(r.at(0, y), std::size_t(r.w) * 4, o.im.at(0, y + dy));
                o.advance = int(adv * k);
                return Snug(std::move(o));
            }
            return Get(10, c);
        }
        const Image g = a_.FallbackGlyph(c);
        if (!g) return o;
        const float k = 1.62f; // font_02's 41 px cells to the serif's 74 px cells
        const Image r = Resize(g, std::max(1, int(g.w * k)), int(g.h * k));
        o.im = Image(r.w, 74);
        for (int y = 0; y < r.h && y + 7 < 74; ++y) for (int x = 0; x < r.w; ++x) { // a touch heavier, to match
            const int v = r.at(x, y)[3], u = x ? r.at(x - 1, y)[3] : 0;
            u8* p = o.im.at(x, y + 7); p[0] = p[1] = p[2] = 255; p[3] = u8(std::max(v, u));
        }
        o.advance = r.w - 5;
        return o;
    }
    /// The display cells are far wider than some letters: trim to the ink and space evenly.
    static Cell Snug(Cell o) {
        int a = o.im.w, b = -1;
        for (int y = 0; y < o.im.h; ++y) for (int x = 0; x < o.im.w; ++x) if (o.im.at(x, y)[3] > 40) { a = std::min(a, x); b = std::max(b, x); }
        if (b < a) return o;
        Image r(b - a + 1, o.im.h);
        for (int y = 0; y < r.h; ++y) std::copy_n(o.im.at(a, y), std::size_t(r.w) * 4, r.at(0, y));
        o.im = std::move(r); o.advance = o.im.w + 5;
        return o;
    }
    int Measure(int font, const std::u32string& s, float k) {
        float w = 0;
        for (char32_t c : s) w += c == ' ' ? 22 * k : Get(font, c).advance * k;
        return int(w);
    }
    /// Draws a line; `px` is the cell height, align 0 left, 1 centre, 2 right. Returns the width.
    int Draw(Canvas& cv, int font, const std::u32string& s, int x, int y, int px, Rgba c, int align = 0, Rgba c2 = Rgba(0u)) {
        const float k = px / (font == 4 ? 76.f : 74.f);
        std::vector<Cell> cells;
        float w = 0;
        for (char32_t ch : s) { cells.push_back(ch == ' ' ? Cell{} : Get(font, ch)); w += ch == ' ' ? 22 * k : cells.back().advance * k; }
        float pen = x - (align == 1 ? w / 2 : align == 2 ? w : 0);
        for (std::size_t i = 0; i < s.size(); ++i) {
            const Cell& g = cells[i];
            if (g.im) {
                const Image r = Resize(g.im, std::max(1, int(g.im.w * k + .5f)), std::max(1, int(g.im.h * k + .5f)));
                for (int b = 0; b < r.h; ++b) for (int a = 0; a < r.w; ++a) if (const int v = r.at(a, b)[3]) {
                    const Rgba q = c2.a > 0 ? Mix(c, c2, std::clamp((float(b) / r.h - .22f) * 1.8f, 0.f, 1.f)) : c;
                    cv.Blend(int(pen) + a, y + b, q, v / 255.f);
                }
            }
            pen += s[i] == ' ' ? 22 * k : g.advance * k;
        }
        return int(w);
    }

private:
    Assets& a_;
};

inline std::u32string Wide(std::string_view s) {
    std::u32string o;
    for (std::size_t i = 0; i < s.size();) {
        const u8 c = u8(s[i]);
        const int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        char32_t v = n == 1 ? c : c & (0x7F >> n);
        for (int k = 1; k < n && i + k < s.size(); ++k) v = v << 6 | (u8(s[i + k]) & 63);
        o += v; i += n;
    }
    return o;
}
} // namespace b3
