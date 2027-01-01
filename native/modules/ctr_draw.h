// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Crash Team Racing Nitro-Fueled: the drawing helpers shared by the page pictures (ctr_art.cpp)
// and the adventure hub pictures (ctr_hub_art.cpp): resampling, blending, game-font text.

#pragma once

#include "ctr_alchemy.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace CtrArt::Draw {

using CtrAlchemy::Bytes;
using CtrAlchemy::Image;
using u8 = std::uint8_t;

struct Rgb {
    float r, g, b;
};
constexpr Rgb White{255, 255, 255}, Navy{14, 42, 92}, Ink{22, 12, 10}, Gold{255, 206, 46};
// the race HUD's orange text (timer, rank), sampled from the native top screen: yellow-orange
// at the top of the letters to red-orange at their foot
constexpr Rgb GoldTop{234, 168, 12}, GoldBottom{246, 64, 0};

inline Image Blank(int w, int h) {
    // every picture here is canvas-sized at most; clamp so bad metrics cannot ask for gigabytes
    w = std::clamp(w, 1, 8192);
    h = std::clamp(h, 1, 8192);
    Image i;
    i.width = static_cast<std::uint32_t>(w);
    i.height = static_cast<std::uint32_t>(h);
    i.rgba.assign(static_cast<std::size_t>(w) * h * 4, 0);
    return i;
}

/// Premultiplied area/bilinear resample: area averaging when shrinking, bilinear when growing.
inline Image Resize(const Image& src, int nw, int nh) {
    nw = std::max(nw, 1);
    nh = std::max(nh, 1);
    Image out = Blank(nw, nh);
    const int sw = static_cast<int>(src.width), sh = static_cast<int>(src.height);
    if (!sw || !sh)
        return out;
    std::vector<float> pre(static_cast<std::size_t>(sw) * sh * 4);
    for (std::size_t i = 0; i < static_cast<std::size_t>(sw) * sh; ++i) {
        const float a = src.rgba[4 * i + 3] / 255.0f;
        pre[4 * i] = src.rgba[4 * i] * a;
        pre[4 * i + 1] = src.rgba[4 * i + 1] * a;
        pre[4 * i + 2] = src.rgba[4 * i + 2] * a;
        pre[4 * i + 3] = a;
    }
    const float fx = static_cast<float>(sw) / nw, fy = static_cast<float>(sh) / nh;
    for (int y = 0; y < nh; ++y)
        for (int x = 0; x < nw; ++x) {
            float acc[4]{};
            float wsum = 0;
            if (fx > 1.0f || fy > 1.0f) {
                const float x0 = x * fx, x1 = (x + 1) * fx, y0 = y * fy, y1 = (y + 1) * fy;
                for (int sy = static_cast<int>(y0); sy < std::min(sh, static_cast<int>(std::ceil(y1))); ++sy) {
                    const float wy = std::min<float>(sy + 1, y1) - std::max<float>(sy, y0);
                    for (int sx = static_cast<int>(x0); sx < std::min(sw, static_cast<int>(std::ceil(x1))); ++sx) {
                        const float w = wy * (std::min<float>(sx + 1, x1) - std::max<float>(sx, x0));
                        const float* p = &pre[(static_cast<std::size_t>(sy) * sw + sx) * 4];
                        for (int k = 0; k < 4; ++k)
                            acc[k] += p[k] * w;
                        wsum += w;
                    }
                }
            } else {
                const float sxf = std::clamp((x + 0.5f) * fx - 0.5f, 0.0f, sw - 1.0f);
                const float syf = std::clamp((y + 0.5f) * fy - 0.5f, 0.0f, sh - 1.0f);
                const int ix = static_cast<int>(sxf), iy = static_cast<int>(syf);
                const int jx = std::min(ix + 1, sw - 1), jy = std::min(iy + 1, sh - 1);
                const float tx = sxf - ix, ty = syf - iy;
                const std::array<std::pair<std::size_t, float>, 4> taps{{
                    {(static_cast<std::size_t>(iy) * sw + ix) * 4, (1 - tx) * (1 - ty)},
                    {(static_cast<std::size_t>(iy) * sw + jx) * 4, tx * (1 - ty)},
                    {(static_cast<std::size_t>(jy) * sw + ix) * 4, (1 - tx) * ty},
                    {(static_cast<std::size_t>(jy) * sw + jx) * 4, tx * ty}}};
                for (const auto& [o, w] : taps) {
                    for (int k = 0; k < 4; ++k)
                        acc[k] += pre[o + k] * w;
                    wsum += w;
                }
            }
            if (wsum <= 0)
                continue;
            const float a = acc[3] / wsum;
            u8* d = &out.rgba[(static_cast<std::size_t>(y) * nw + x) * 4];
            if (a > 0) {
                for (int k = 0; k < 3; ++k)
                    d[k] = static_cast<u8>(std::clamp(acc[k] / wsum / a, 0.0f, 255.0f));
                d[3] = static_cast<u8>(std::clamp(a * 255.0f + 0.5f, 0.0f, 255.0f));
            }
        }
    return out;
}

/// src over dst at (x, y), scaled by `opacity`.
inline void Over(Image& dst, const Image& src, int ox, int oy, float opacity = 1.0f) {
    const int y0 = std::max(0, -oy), y1 = std::min<int>(src.height, static_cast<int>(dst.height) - oy);
    const int x0 = std::max(0, -ox), x1 = std::min<int>(src.width, static_cast<int>(dst.width) - ox);
    for (int y = y0; y < y1; ++y) {
        const int dy = oy + y;
        for (int x = x0; x < x1; ++x) {
            const int dx = ox + x;
            const u8* s = &src.rgba[(static_cast<std::size_t>(y) * src.width + x) * 4];
            u8* d = &dst.rgba[(static_cast<std::size_t>(dy) * dst.width + dx) * 4];
            const float sa = s[3] / 255.0f * opacity;
            if (sa <= 0)
                continue;
            const float da = d[3] / 255.0f, oa = sa + da * (1 - sa);
            for (int k = 0; k < 3; ++k)
                d[k] = static_cast<u8>(std::clamp((s[k] * sa + d[k] * da * (1 - sa)) / oa, 0.0f, 255.0f));
            d[3] = static_cast<u8>(std::clamp(oa * 255.0f + 0.5f, 0.0f, 255.0f));
        }
    }
}

inline Image Gradient(int w, int h, Rgb top, Rgb bottom) {
    Image i = Blank(w, h);
    for (int y = 0; y < h; ++y) {
        const float t = h > 1 ? static_cast<float>(y) / (h - 1) : 0;
        const u8 c[4]{static_cast<u8>(top.r + (bottom.r - top.r) * t),
                      static_cast<u8>(top.g + (bottom.g - top.g) * t),
                      static_cast<u8>(top.b + (bottom.b - top.b) * t), 255};
        for (int x = 0; x < w; ++x)
            std::memcpy(&i.rgba[(static_cast<std::size_t>(y) * w + x) * 4], c, 4);
    }
    return i;
}

/// Horizontal shear about the vertical centre (the HUD's italic numerals), bilinear.
inline Image Shear(const Image& src, float k) {
    const int h = static_cast<int>(src.height);
    const int extra = static_cast<int>(std::ceil(std::abs(k) * h / 2)) + 2;
    Image out = Blank(static_cast<int>(src.width) + 2 * extra, h);
    for (int y = 0; y < h; ++y) {
        const float shift = k * (h * 0.5f - y);
        for (int x = 0; x < static_cast<int>(out.width); ++x) {
            const float sx = x - extra - shift;
            const int ix = static_cast<int>(std::floor(sx));
            const float t = sx - ix;
            float acc[4]{};
            for (int j = 0; j < 2; ++j) {
                const int xx = ix + j;
                if (xx < 0 || xx >= static_cast<int>(src.width))
                    continue;
                const u8* p = &src.rgba[(static_cast<std::size_t>(y) * src.width + xx) * 4];
                const float w = j ? t : 1 - t, a = p[3] / 255.0f * w;
                for (int c = 0; c < 3; ++c)
                    acc[c] += p[c] * a;
                acc[3] += a;
            }
            if (acc[3] <= 0)
                continue;
            u8* d = &out.rgba[(static_cast<std::size_t>(y) * out.width + x) * 4];
            for (int c = 0; c < 3; ++c)
                d[c] = static_cast<u8>(std::clamp(acc[c] / acc[3], 0.0f, 255.0f));
            d[3] = static_cast<u8>(std::clamp(acc[3] * 255.0f, 0.0f, 255.0f));
        }
    }
    return out;
}

/// Crops to the bounding box of alpha > 0.
inline Image Trim(const Image& src) {
    int x0 = static_cast<int>(src.width), y0 = static_cast<int>(src.height), x1 = -1, y1 = -1;
    for (int y = 0; y < static_cast<int>(src.height); ++y)
        for (int x = 0; x < static_cast<int>(src.width); ++x)
            if (src.rgba[(static_cast<std::size_t>(y) * src.width + x) * 4 + 3]) {
                x0 = std::min(x0, x);
                y0 = std::min(y0, y);
                x1 = std::max(x1, x);
                y1 = std::max(y1, y);
            }
    if (x1 < 0)
        return Blank(1, 1);
    Image out = Blank(x1 - x0 + 1, y1 - y0 + 1);
    for (int y = y0; y <= y1; ++y)
        std::memcpy(&out.rgba[static_cast<std::size_t>(y - y0) * out.width * 4],
                    &src.rgba[(static_cast<std::size_t>(y) * src.width + x0) * 4], out.width * 4);
    return out;
}

inline Image Mirror(const Image& src) {
    Image o = Blank(static_cast<int>(src.width), static_cast<int>(src.height));
    for (std::uint32_t y = 0; y < src.height; ++y)
        for (std::uint32_t x = 0; x < src.width; ++x)
            std::memcpy(&o.rgba[(static_cast<std::size_t>(y) * src.width + x) * 4],
                        &src.rgba[(static_cast<std::size_t>(y) * src.width + (src.width - 1 - x)) * 4], 4);
    return o;
}

/// The menus' slanted navy panel with a white rim (left/right edges lean by a fifth of h).
inline Image Panel(int w, int h) {
    Image p = Blank(w, h);
    const float lean = h * 0.2f, rim = 7;
    for (int y = 0; y < h; ++y) {
        const float l = lean * (1 - static_cast<float>(y) / h), r = w - lean * static_cast<float>(y) / h;
        for (int x = 0; x < w; ++x) {
            const float in = std::min({x - l, r - x, static_cast<float>(y), static_cast<float>(h - 1 - y)});
            if (in < -0.5f)
                continue;
            const float a = std::clamp(in + 0.5f, 0.0f, 1.0f);
            u8* d = &p.rgba[(static_cast<std::size_t>(y) * w + x) * 4];
            const bool edge = in < rim;
            const float shade = 1 - 0.25f * static_cast<float>(y) / h;
            d[0] = edge ? 255 : static_cast<u8>(Navy.r * shade);
            d[1] = edge ? 255 : static_cast<u8>(Navy.g * shade);
            d[2] = edge ? 255 : static_cast<u8>(Navy.b * shade);
            d[3] = static_cast<u8>(a * (edge ? 255 : 235));
        }
    }
    return p;
}

inline void Centre(Image& dst, const Image& src, int y) {
    Over(dst, src, (static_cast<int>(dst.width) - static_cast<int>(src.width)) / 2, y);
}

/// An opaque white w x h picture (chequer squares).
inline Image Solid(int w, int h) {
    Image i = Blank(w, h);
    std::fill(i.rgba.begin(), i.rgba.end(), u8{255});
    return i;
}

/// Exact 1-D squared distance transform (Felzenszwalb & Huttenlocher) of f over n samples.
inline void Edt1d(const float* f, int n, float* d, int* v, float* z) {
    int k = 0;
    v[0] = 0;
    z[0] = -1e20f;
    z[1] = 1e20f;
    for (int q = 1; q < n; ++q) {
        float s = ((f[q] + q * q) - (f[v[k]] + v[k] * v[k])) / (2.0f * q - 2.0f * v[k]);
        while (s <= z[k]) {
            --k;
            s = ((f[q] + q * q) - (f[v[k]] + v[k] * v[k])) / (2.0f * q - 2.0f * v[k]);
        }
        ++k;
        v[k] = q;
        z[k] = s;
        z[k + 1] = 1e20f;
    }
    k = 0;
    for (int q = 0; q < n; ++q) {
        while (z[k + 1] < q)
            ++k;
        d[q] = static_cast<float>((q - v[k]) * (q - v[k])) + f[v[k]];
    }
}

/// A white picture (icons, arrows) recoloured, alpha kept.
inline Image Tint(Image o, Rgb c) {
    for (std::size_t i = 0; i + 3 < o.rgba.size(); i += 4) {
        o.rgba[i] = static_cast<u8>(c.r);
        o.rgba[i + 1] = static_cast<u8>(c.g);
        o.rgba[i + 2] = static_cast<u8>(c.b);
    }
    return o;
}

inline std::vector<std::uint32_t> Utf8(std::string_view s) {
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; i < s.size();) {
        const u8 c = static_cast<u8>(s[i]);
        std::uint32_t cp;
        int n;
        if (c < 0x80) {
            cp = c;
            n = 1;
        } else if ((c >> 5) == 6) {
            cp = c & 0x1F;
            n = 2;
        } else if ((c >> 4) == 14) {
            cp = c & 0x0F;
            n = 3;
        } else {
            cp = c & 0x07;
            n = 4;
        }
        for (int k = 1; k < n && i + k < s.size(); ++k)
            cp = (cp << 6) | (static_cast<u8>(s[i + k]) & 0x3F);
        out.push_back(cp);
        i += n;
    }
    return out;
}

/// Game-font text: fill (or a vertical gradient) where the atlas says fill, `outline` on the
/// atlas's outline ring; `px` is the glyph cell height on the page.
inline Image Text(const CtrAlchemy::Font& f, std::string_view text, int px, Rgb fill, Rgb outline,
           const Rgb* gradient_bottom = nullptr, float italic = 0, float stroke = -1) {
    // The *_Outline atlases carry only a hairline edge (luminance ~ alpha); the game draws its
    // heavy outline at render time. Ours: a disc dilation of the glyph alpha in the outline
    // colour, `stroke` px wide (default 3 + 2% of the size, matching the race HUD).
    if (stroke < 0)
        stroke = 3.0f + px * 0.02f;
    const int margin = static_cast<int>(std::ceil(stroke)) + 2;
    const float scale = px / f.cell_height;
    float pen = 0;
    struct Placed {
        float x, y;
        const CtrAlchemy::Glyph* g;
    };
    std::vector<Placed> placed;
    for (const std::uint32_t cp : Utf8(text)) {
        const auto it = f.glyphs.find(cp);
        if (it == f.glyphs.end()) {
            pen += f.cell_height * 0.3f;
            continue;
        }
        placed.push_back({pen + it->second.off_x, it->second.off_y, &it->second});
        pen += it->second.step + it->second.kern_left;
    }
    Image canvas = Blank(static_cast<int>(pen * scale) + px + 2 * margin, static_cast<int>(px * 1.6f) + 2 * margin);
    for (const Placed& p : placed) {
        const auto& g = *p.g;
        const int ax0 = std::clamp(static_cast<int>(std::lround(g.u0 * f.atlas_w)), 0, static_cast<int>(f.atlas_w));
        const int ay0 = std::clamp(static_cast<int>(std::lround(g.v0 * f.atlas_h)), 0, static_cast<int>(f.atlas_h));
        const int ax1 = std::clamp(static_cast<int>(std::lround(g.u1 * f.atlas_w)), ax0, static_cast<int>(f.atlas_w));
        const int ay1 = std::clamp(static_cast<int>(std::lround(g.v1 * f.atlas_h)), ay0, static_cast<int>(f.atlas_h));
        if (ax1 <= ax0 || ay1 <= ay0)
            continue;
        Image cell = Blank(ax1 - ax0, ay1 - ay0);
        for (int y = ay0; y < ay1; ++y)
            for (int x = ax0; x < ax1; ++x) {
                const u8* a = &f.atlas_la[(static_cast<std::size_t>(y) * f.atlas_w + x) * 2];
                u8* d = &cell.rgba[(static_cast<std::size_t>(y - ay0) * cell.width + (x - ax0)) * 4];
                const float l = a[0] / 255.0f;
                d[0] = static_cast<u8>(outline.r * (1 - l) + fill.r * l);
                d[1] = static_cast<u8>(outline.g * (1 - l) + fill.g * l);
                d[2] = static_cast<u8>(outline.b * (1 - l) + fill.b * l);
                d[3] = a[1];
            }
        const Image scaled = Resize(cell, std::max(1, static_cast<int>(g.w * scale)),
                                    std::max(1, static_cast<int>(g.h * scale)));
        Over(canvas, scaled, static_cast<int>(p.x * scale) + margin, static_cast<int>(p.y * scale) + margin);
    }
    const int cw = static_cast<int>(canvas.width), ch = static_cast<int>(canvas.height);
    if (gradient_bottom) {
        // the gradient spans the letters' ink rows (not the padded canvas)
        int top = ch, bottom = -1;
        for (int y = 0; y < ch; ++y)
            for (int x = 0; x < cw; ++x)
                if (canvas.rgba[(static_cast<std::size_t>(y) * cw + x) * 4 + 3] > 128) {
                    top = std::min(top, y);
                    bottom = std::max(bottom, y);
                    break;
                }
        for (int y = 0; y < ch; ++y) {
            const float t = bottom > top ? std::clamp(static_cast<float>(y - top) / (bottom - top), 0.0f, 1.0f) : 0;
            const Rgb c{fill.r + (gradient_bottom->r - fill.r) * t, fill.g + (gradient_bottom->g - fill.g) * t,
                        fill.b + (gradient_bottom->b - fill.b) * t};
            for (int x = 0; x < cw; ++x) {
                u8* d = &canvas.rgba[(static_cast<std::size_t>(y) * cw + x) * 4];
                const float l = std::clamp((d[0] - outline.r) / std::max(1.0f, fill.r - outline.r), 0.0f, 1.0f);
                d[0] = static_cast<u8>(c.r * l + outline.r * (1 - l));
                d[1] = static_cast<u8>(c.g * l + outline.g * (1 - l));
                d[2] = static_cast<u8>(c.b * l + outline.b * (1 - l));
            }
        }
    }
    if (stroke > 0) {
        // outline coverage = a disc of radius `stroke` around the ink, anti-aliased by distance:
        // exact squared Euclidean distance to the nearest ink texel (alpha >= 1/2), O(pixels)
        const std::size_t n = static_cast<std::size_t>(cw) * ch;
        constexpr float Far = 1e20f;
        std::vector<float> dist(n);
        for (std::size_t i = 0; i < n; ++i)
            dist[i] = canvas.rgba[i * 4 + 3] >= 128 ? 0.0f : Far;
        const int longest = std::max(cw, ch);
        std::vector<float> f(longest), d(longest), z(longest + 1);
        std::vector<int> v(longest);
        for (int x = 0; x < cw; ++x) {
            for (int y = 0; y < ch; ++y)
                f[y] = dist[static_cast<std::size_t>(y) * cw + x];
            Edt1d(f.data(), ch, d.data(), v.data(), z.data());
            for (int y = 0; y < ch; ++y)
                dist[static_cast<std::size_t>(y) * cw + x] = d[y];
        }
        for (int y = 0; y < ch; ++y) {
            float* row = &dist[static_cast<std::size_t>(y) * cw];
            std::copy(row, row + cw, f.begin());
            Edt1d(f.data(), cw, row, v.data(), z.data());
        }
        Image out = Blank(cw, ch);
        for (std::size_t i = 0; i < n; ++i) {
            const float a = std::clamp(stroke + 0.5f - std::sqrt(dist[i]), 0.0f, 1.0f);
            out.rgba[i * 4 + 0] = static_cast<u8>(outline.r);
            out.rgba[i * 4 + 1] = static_cast<u8>(outline.g);
            out.rgba[i * 4 + 2] = static_cast<u8>(outline.b);
            out.rgba[i * 4 + 3] = static_cast<u8>(a * 255.0f + 0.5f);
        }
        Over(out, canvas, 0, 0);
        canvas = std::move(out);
    }
    if (italic != 0)
        canvas = Shear(canvas, italic);
    return Trim(canvas);
}

/// `src` placed in a fixed w x h box (widgets stretch pictures to their rect, so text pictures
/// get a constant size): ax/ay 0 = left/top, 1 = centre, 2 = right/bottom; shrunk to fit.
inline Image Pad(Image img, int w, int h, int ax, int ay) {
    if (static_cast<int>(img.width) > w || static_cast<int>(img.height) > h) {
        const float s = std::min(static_cast<float>(w) / img.width, static_cast<float>(h) / img.height);
        img = Resize(img, std::max(1, static_cast<int>(img.width * s)), std::max(1, static_cast<int>(img.height * s)));
    }
    Image box = Blank(w, h);
    const int x = ax == 0 ? 0 : ax == 1 ? (w - static_cast<int>(img.width)) / 2 : w - static_cast<int>(img.width);
    const int y = ay == 0 ? 0 : ay == 1 ? (h - static_cast<int>(img.height)) / 2 : h - static_cast<int>(img.height);
    Over(box, img, x, y);
    return box;
}

inline std::string Lower(std::string s) {
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline std::vector<std::string> Split(std::string_view s, char sep, std::size_t max_parts) {
    std::vector<std::string> out;
    while (out.size() + 1 < max_parts) {
        const auto p = s.find(sep);
        if (p == std::string_view::npos)
            break;
        out.emplace_back(s.substr(0, p));
        s.remove_prefix(p + 1);
    }
    out.emplace_back(s);
    return out;
}

inline bool SafeName(std::string_view s) {
    if (s.empty() || s.size() > 64)
        return false;
    for (const char c : s)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_')
            return false;
    return true;
}

} // namespace CtrArt::Draw
