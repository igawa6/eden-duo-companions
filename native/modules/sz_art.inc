// SPDX-FileCopyrightText: Copyright 2026 bitesnake3
// SPDX-License-Identifier: GPL-3.0-or-later
// ---- Art drawn on the device (v0.40) ---------------------------------------------------------------------------
// The package ships no pictures. companion/record.py records every picture the PC art code draws as a recipe (a graph
// of drawing steps: shapes, blurs, scaling, compositing, text, game textures by name), with every game string
// replaced by a reference into the game's own text tables. This file redraws a picture from that graph with the
// player's own game files: the Neue Frutiger fonts and the text tables (Game/Data/Event locres) from the legacy pak,
// the UI textures from the IoStore containers. Operations follow Pillow's arithmetic (AlphaComposite.c, BoxBlur.c,
// Resample.c, Geometry.c) closely enough that pictures match the PC build.
#pragma once
#ifndef SZ_ART_EMBEDDED  // the module includes these at file scope itself (this file sits in its namespace)
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "third_party/stb_truetype.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#endif

namespace art {

enum Op : uint8_t { NEW, TEX, CROP, RESIZE, TRANSFORM, TRANSPOSE, ROTATE, BLUR, CONVERT, QUANTIZE, BAND, POINT, ACOMP,
                    ACOMP2, PASTE, PUTALPHA, THUMBNAIL, MERGE, COMPOSITE, MULTIPLY, DRAW };
enum Draw : uint8_t { D_RECT, D_RRECT, D_POLY, D_ELLIPSE, D_LINE, D_ARC, D_PT, D_TEXT };
enum Key : uint8_t { K_MODE, K_SIZE, K_COL, K_NAME, K_BOX, K_RS, K_RG, K_M, K_DATA, K_FC, K_R, K_N, K_B, K_LUT, K_D, K_S,
                     K_HASIM, K_HASMASK, K_V, K_OUT, K_F, K_XY, K_FILL, K_OL, K_W, K_C, K_J, K_A0, K_A1, K_FONT, K_A,
                     K_SW, K_SF, K_P, K_EX, K_T, K_SIZE2, K_COUNT };

struct Img {
    int w = 0, h = 0, ch = 4;  // ch 4 = RGBA (straight alpha), 1 = L
    std::vector<uint8_t> px;
    Img() = default;
    Img(int w_, int h_, int c) : w(w_), h(h_), ch(c), px(size_t(w_) * h_ * c, 0) {}
    uint8_t* at(int x, int y) { return px.data() + (size_t(y) * w + x) * ch; }
    const uint8_t* at(int x, int y) const { return px.data() + (size_t(y) * w + x) * ch; }
    size_t bytes() const { return px.size(); }
};
using ImgP = std::shared_ptr<Img>;

// Where game resources come from (the module: the player's paks; the PC test harness: the same through files).
struct Resources {
    virtual ~Resources() = default;
    virtual bool Texture(const std::string& name, Img& out) = 0;          // RGBA
    virtual const stbtt_fontinfo* Font(const std::string& file) = 0;      // e.g. "NeueFrutigerWorld-Bold.otf"
    virtual const std::string* Text(const std::string& key) = 0;          // "Namespace|Key" -> UTF-8
};

// ------------------------------------------------------------------------------------------------ recipes
struct Part { bool ref; uint32_t s, a, b; uint8_t up; uint32_t hash; };
struct Val {
    uint8_t t = 0;  // 0 none, 1 number, 2 string, 3 numbers, 4 parts
    float f = 0;
    uint32_t s = 0;
    std::vector<float> v;
    std::vector<Part> parts;
    bool none() const { return t == 0; }
    float num(size_t i) const { return t == 1 ? f : (i < v.size() ? v[i] : 0.f); }
};

class Recipes {
public:
    bool Load(const uint8_t* d, size_t n) {
        d_ = d; n_ = n; p_ = 0;
        if (n < 8 || std::memcmp(d, "SZRC", 4) != 0) return false;
        p_ = 8;
        uint32_t ns = U32();
        strings_.resize(ns);
        for (auto& s : strings_) { uint32_t l = U32(); if (p_ + l > n_) return false; s.assign(reinterpret_cast<const char*>(d_ + p_), l); p_ += l; }
        uint32_t nn = U32();
        node_off_.resize(nn);
        for (uint32_t k = 0; k < nn; ++k) {
            node_off_[k] = uint32_t(p_);
            if (p_ + 3 > n_) return false;
            const uint8_t nin = d_[p_ + 1], np = d_[p_ + 2];
            p_ += 3 + size_t(nin) * 4;
            for (int j = 0; j < np; ++j) { ++p_; SkipVal(); }
        }
        uint32_t npics = U32();
        for (uint32_t k = 0; k < npics; ++k) { uint32_t name = U32(), root = U32(); pics_[strings_[name]] = root; }
        // how many consumers each node has (the shared ones are worth caching)
        uses_.assign(nn, 0);
        for (uint32_t k = 0; k < nn; ++k) for (uint32_t i : Inputs(k)) ++uses_[i];
        for (auto& [name, root] : pics_) ++uses_[root];
        return p_ <= n_;
    }
    size_t Nodes() const { return node_off_.size(); }
    uint8_t OpOf(uint32_t k) const { return d_[node_off_[k]]; }
    std::vector<uint32_t> Inputs(uint32_t k) const {
        const uint8_t* q = d_ + node_off_[k];
        std::vector<uint32_t> in(q[1]);
        std::memcpy(in.data(), q + 3, in.size() * 4);
        return in;
    }
    // all parameters of node k, by key
    void Params(uint32_t k, std::array<Val, K_COUNT>& out) const {
        for (auto& v : out) v = Val{};
        size_t p = node_off_[k];
        const uint8_t nin = d_[p + 1], np = d_[p + 2];
        p += 3 + size_t(nin) * 4;
        for (int j = 0; j < np; ++j) {
            const uint8_t key = d_[p++];
            Val v = ReadVal(p);
            if (key < K_COUNT) out[key] = std::move(v);
        }
    }
    const std::string& Str(uint32_t i) const { static const std::string e; return i < strings_.size() ? strings_[i] : e; }
    bool Root(const std::string& pic, uint32_t& root) const { auto it = pics_.find(pic); if (it == pics_.end()) return false; root = it->second; return true; }
    uint32_t Uses(uint32_t k) const { return uses_[k]; }

private:
    uint32_t U32() { uint32_t v = 0; if (p_ + 4 <= n_) std::memcpy(&v, d_ + p_, 4); p_ += 4; return v; }
    void SkipVal() { size_t p = p_; ReadVal(p, true); p_ = p; }
    Val ReadVal(size_t& p, bool skip = false) const {
        Val v;
        v.t = d_[p++];
        auto u32 = [&]() { uint32_t x; std::memcpy(&x, d_ + p, 4); p += 4; return x; };
        switch (v.t) {
        case 1: std::memcpy(&v.f, d_ + p, 4); p += 4; break;
        case 2: v.s = u32(); break;
        case 3: { uint32_t n = u32(); if (!skip) { v.v.resize(n); std::memcpy(v.v.data(), d_ + p, size_t(n) * 4); } p += size_t(n) * 4; break; }
        case 4: {
            uint32_t n = u32();
            for (uint32_t i = 0; i < n; ++i) {
                Part part{};
                part.ref = d_[p++] == 1;
                part.s = u32();
                if (part.ref) { part.a = u32(); part.b = u32(); part.up = d_[p++]; part.hash = u32(); }
                if (!skip) v.parts.push_back(part);
            }
            break;
        }
        default: break;
        }
        return v;
    }
    const uint8_t* d_ = nullptr;
    size_t n_ = 0, p_ = 0;
    std::vector<std::string> strings_;
    std::vector<uint32_t> node_off_, uses_;
    std::unordered_map<std::string, uint32_t> pics_;
};

// ------------------------------------------------------------------------------------------------ helpers
inline uint8_t Clip8(double v) { return v <= 0 ? 0 : v >= 255 ? 255 : uint8_t(v); }
inline uint8_t Round8(double v) { return v <= 0 ? 0 : v >= 255 ? 255 : uint8_t(v + 0.5); }
inline uint32_t Div255(uint32_t a) { a += 128; return (a + (a >> 8)) >> 8; }

// ink for an image of `ch` channels from a colour value (1..4 numbers); false = no colour
inline bool Ink(const Val& v, int ch, uint8_t out[4]) {
    if (v.t == 0) return false;
    std::vector<float> c = v.t == 1 ? std::vector<float>{v.f} : v.v;
    if (c.empty()) return false;
    if (ch == 1) { out[0] = uint8_t(c[0]); return true; }
    if (c.size() == 1) {  // Pillow: an integer colour in a multi-band mode is packed 0xAABBGGRR (so 0 = transparent)
        const uint32_t v = uint32_t(c[0]);
        out[0] = uint8_t(v); out[1] = uint8_t(v >> 8); out[2] = uint8_t(v >> 16); out[3] = uint8_t(v >> 24);
        return true;
    }
    out[0] = uint8_t(c[0]); out[1] = uint8_t(c[1]); out[2] = uint8_t(c[2]); out[3] = c.size() > 3 ? uint8_t(c[3]) : 255;
    return true;
}

// Pillow ImagingAlphaComposite: `top` over `dst` (both RGBA), in place on dst
inline void Over(uint8_t* d, const uint8_t* s) {
    if (s[3] == 0) return;
    constexpr int PB = 7;
    const uint32_t blend = uint32_t(d[3]) * (255 - s[3]);
    const uint32_t outa255 = uint32_t(s[3]) * 255 + blend;
    const uint32_t coef1 = uint32_t(uint64_t(s[3]) * 255 * 255 * (1u << PB) / outa255);
    const uint32_t coef2 = 255 * (1u << PB) - coef1;
    auto sh = [](uint32_t a) { return ((a >> 8) + a) >> 8; };
    for (int c = 0; c < 3; ++c) d[c] = uint8_t(sh(s[c] * coef1 + d[c] * coef2 + (0x80u << PB)) >> PB);
    d[3] = uint8_t(sh(outa255 + 0x80));
}

inline void AlphaComposite(Img& dst, const Img& src, int dx, int dy, int sx, int sy) {
    if (dst.ch != 4 || src.ch != 4) return;
    for (int y = 0; y + sy < src.h && y + dy < dst.h; ++y) {
        if (y + dy < 0 || y + sy < 0) continue;
        for (int x = 0; x + sx < src.w && x + dx < dst.w; ++x) {
            if (x + dx < 0 || x + sx < 0) continue;
            Over(dst.at(x + dx, y + dy), src.at(x + sx, y + sy));
        }
    }
}

// Pillow BoxBlur.c (ImagingGaussianBlur with 3 passes)
inline float GaussToBox(float radius, int passes) {
    const float sigma2 = radius * radius / passes;
    const float L = std::sqrt(12.f * sigma2 + 1.f);
    const float l = std::floor((L - 1.f) / 2.f);
    float a = (2 * l + 1) * (l * (l + 1) - 3 * sigma2);
    a /= 6 * (sigma2 - (l + 1) * (l + 1));
    return l + a;
}
inline void BoxLine(const uint8_t* in, uint8_t* out, int n, int stride, int ch, float fr) {
    const int r = int(fr);
    const uint32_t ww = uint32_t(double(1 << 24) / (fr * 2 + 1));
    const uint32_t fw = uint32_t(((1u << 24) - uint32_t(r * 2 + 1) * ww) / 2);
    auto px = [&](int i, int c) -> uint32_t { i = i < 0 ? 0 : i >= n ? n - 1 : i; return in[size_t(i) * stride + c]; };
    for (int c = 0; c < ch; ++c) {
        uint64_t acc = 0;
        for (int k = -r; k <= r; ++k) acc += px(k, c);
        for (int x = 0; x < n; ++x) {
            const uint64_t bulk = acc * ww + uint64_t(px(x - r - 1, c) + px(x + r + 1, c)) * fw;
            out[size_t(x) * stride + c] = uint8_t(std::min<uint64_t>(255, (bulk + (1u << 23)) >> 24));
            acc += px(x + r + 1, c);
            acc -= px(x - r, c);
        }
    }
}
inline void GaussianBlur(Img& im, float radius) {
    if (radius <= 0 || im.w == 0 || im.h == 0) return;
    const float br = GaussToBox(radius, 3);
    std::vector<uint8_t> a(std::max(im.w, im.h) * im.ch), b(a.size());
    for (int pass = 0; pass < 3; ++pass)
        for (int y = 0; y < im.h; ++y) {
            std::memcpy(a.data(), im.at(0, y), size_t(im.w) * im.ch);
            BoxLine(a.data(), b.data(), im.w, im.ch, im.ch, br);
            std::memcpy(im.at(0, y), b.data(), size_t(im.w) * im.ch);
        }
    for (int pass = 0; pass < 3; ++pass)
        for (int x = 0; x < im.w; ++x) {
            for (int y = 0; y < im.h; ++y) std::memcpy(&a[size_t(y) * im.ch], im.at(x, y), im.ch);
            BoxLine(a.data(), b.data(), im.h, im.ch, im.ch, br);
            for (int y = 0; y < im.h; ++y) std::memcpy(im.at(x, y), &b[size_t(y) * im.ch], im.ch);
        }
}

// Pillow Resample.c: separable filter resize; RGBA is resized premultiplied (as Image.resize does)
inline double Lanczos(double x) {
    auto sinc = [](double v) { if (v == 0) return 1.0; v *= 3.14159265358979323846; return std::sin(v) / v; };
    return (x > -3 && x < 3) ? sinc(x) * sinc(x / 3) : 0;
}
inline double Bicubic(double x) {
    constexpr double a = -0.5;
    x = std::fabs(x);
    if (x < 1) return ((a + 2) * x - (a + 3)) * x * x + 1;
    if (x < 2) return (((x - 5) * x + 8) * x - 4) * a;
    return 0;
}
inline double Bilinear(double x) { x = std::fabs(x); return x < 1 ? 1 - x : 0; }
inline void Resample1D(const Img& in, Img& out, bool horiz, int rs) {
    double (*filt)(double) = rs == 1 ? Lanczos : rs == 2 ? Bilinear : Bicubic;
    const double support0 = rs == 1 ? 3 : rs == 2 ? 1 : 2;
    const int inSize = horiz ? in.w : in.h, outSize = horiz ? out.w : out.h, other = horiz ? out.h : out.w;
    const double scale = double(inSize) / outSize;
    const double fs = std::max(scale, 1.0), support = support0 * fs;
    std::vector<double> k;
    for (int o = 0; o < outSize; ++o) {
        const double center = (o + 0.5) * scale;
        int xmin = std::max(int(center - support + 0.5), 0);
        int xmax = std::min(int(center + support + 0.5), inSize) - xmin;
        k.assign(xmax, 0);
        double ww = 0;
        for (int x = 0; x < xmax; ++x) { k[x] = filt((x + xmin - center + 0.5) / fs); ww += k[x]; }
        if (ww != 0) for (auto& v : k) v /= ww;
        for (int j = 0; j < other; ++j) {
            double acc[4] = {0, 0, 0, 0};
            for (int x = 0; x < xmax; ++x) {
                const uint8_t* p = horiz ? in.at(xmin + x, j) : in.at(j, xmin + x);
                for (int c = 0; c < in.ch; ++c) acc[c] += p[c] * k[x];
            }
            uint8_t* q = horiz ? out.at(o, j) : out.at(j, o);
            for (int c = 0; c < in.ch; ++c) q[c] = Round8(acc[c]);
        }
    }
}
inline Img Resize(const Img& src, int w, int h, int rs) {
    if (w <= 0 || h <= 0) return Img(std::max(w, 0), std::max(h, 0), src.ch);
    if (rs == 0) {  // nearest
        Img out(w, h, src.ch);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
            std::memcpy(out.at(x, y), src.at(int((x + 0.5) * src.w / w), int((y + 0.5) * src.h / h)), src.ch);
        return out;
    }
    Img pre = src;
    if (pre.ch == 4)
        for (size_t i = 0; i < pre.px.size(); i += 4)
            for (int c = 0; c < 3; ++c) pre.px[i + c] = uint8_t(Div255(uint32_t(pre.px[i + c]) * pre.px[i + 3]));
    Img mid(w, src.h, src.ch);
    if (w != src.w) Resample1D(pre, mid, true, rs); else mid = pre;
    Img out(w, h, src.ch);
    if (h != src.h) Resample1D(mid, out, false, rs); else out = mid;
    if (out.ch == 4)
        for (size_t i = 0; i < out.px.size(); i += 4) {
            const uint32_t a = out.px[i + 3];
            for (int c = 0; c < 3; ++c) out.px[i + c] = a ? uint8_t(std::min<uint32_t>(255, (255u * out.px[i + c]) / a)) : 0;
        }
    return out;
}

// Pillow Geometry.c affine transform with the bicubic filter (straight alpha, as Pillow does)
inline Img Affine(const Img& in, int w, int h, const float* a, const uint8_t fill[4]) {
    Img out(w, h, in.ch);
    auto cub = [](double v1, double v2, double v3, double v4, double d) {
        const double p1 = v2, p2 = -v1 + v3, p3 = 2 * (v1 - v2) + v3 - v4, p4 = -v1 + v2 - v3 + v4;
        return p1 + d * (p2 + d * (p3 + d * p4));
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            double xin = a[0] * (x + 0.5) + a[1] * (y + 0.5) + a[2];
            double yin = a[3] * (x + 0.5) + a[4] * (y + 0.5) + a[5];
            uint8_t* q = out.at(x, y);
            if (xin < 0 || xin >= in.w || yin < 0 || yin >= in.h) { std::memcpy(q, fill, in.ch); continue; }
            xin -= 0.5; yin -= 0.5;
            int ix = int(std::floor(xin)), iy = int(std::floor(yin));
            const double dx = xin - ix, dy = yin - iy;
            ix--; iy--;
            auto X = [&](int v) { return v < 0 ? 0 : v >= in.w ? in.w - 1 : v; };
            auto Y = [&](int v) { return v < 0 ? 0 : v >= in.h ? in.h - 1 : v; };
            for (int c = 0; c < in.ch; ++c) {
                double r[4];
                for (int j = 0; j < 4; ++j) {
                    const int yy = Y(iy + j);
                    r[j] = cub(in.at(X(ix), yy)[c], in.at(X(ix + 1), yy)[c], in.at(X(ix + 2), yy)[c], in.at(X(ix + 3), yy)[c], dx);
                }
                q[c] = Clip8(cub(r[0], r[1], r[2], r[3], dy));
            }
        }
    return out;
}

// ------------------------------------------------------------------------------------------------ shapes
// Pillow draws without anti-aliasing and writes the ink over the pixel (no blending) on RGBA/L images.
struct Painter {
    Img& im;
    uint8_t ink[4];
    void Put(int x, int y) { if (x >= 0 && y >= 0 && x < im.w && y < im.h) std::memcpy(im.at(x, y), ink, im.ch); }
    void Span(int y, int x0, int x1) { if (y < 0 || y >= im.h) return; x0 = std::max(x0, 0); x1 = std::min(x1, im.w - 1); for (int x = x0; x <= x1; ++x) std::memcpy(im.at(x, y), ink, im.ch); }
    void Rect(int x0, int y0, int x1, int y1) { for (int y = y0; y <= y1; ++y) Span(y, x0, x1); }
    // polygon fill, pixel centres, edges included
    void Poly(const std::vector<double>& xy) {
        const size_t n = xy.size() / 2;
        if (n < 2) return;
        double ymin = 1e9, ymax = -1e9;
        for (size_t i = 0; i < n; ++i) { ymin = std::min(ymin, xy[i * 2 + 1]); ymax = std::max(ymax, xy[i * 2 + 1]); }
        std::vector<double> xs;
        for (int y = int(std::floor(ymin)); y <= int(std::ceil(ymax)); ++y) {
            const double yc = y + 0.5;
            xs.clear();
            for (size_t i = 0; i < n; ++i) {
                const double x0 = xy[i * 2], y0 = xy[i * 2 + 1], x1 = xy[((i + 1) % n) * 2], y1 = xy[((i + 1) % n) * 2 + 1];
                if ((y0 <= yc && y1 > yc) || (y1 <= yc && y0 > yc)) xs.push_back(x0 + (yc - y0) * (x1 - x0) / (y1 - y0));
            }
            std::sort(xs.begin(), xs.end());
            for (size_t i = 0; i + 1 < xs.size(); i += 2) Span(y, int(std::ceil(xs[i] - 0.5)), int(std::floor(xs[i + 1] - 0.5)));
        }
        if (ymax - ymin < 1) {  // degenerate (a flat polygon): Pillow still draws its row
            double xmn = 1e9, xmx = -1e9;
            for (size_t i = 0; i < n; ++i) { xmn = std::min(xmn, xy[i * 2]); xmx = std::max(xmx, xy[i * 2]); }
            Span(int(std::floor(ymin)), int(std::round(xmn)), int(std::round(xmx)));
        }
    }
    void Line1(double x0, double y0, double x1, double y1) {  // Bresenham
        int ax = int(std::round(x0)), ay = int(std::round(y0)), bx = int(std::round(x1)), by = int(std::round(y1));
        int dx = std::abs(bx - ax), sx = ax < bx ? 1 : -1, dy = -std::abs(by - ay), sy = ay < by ? 1 : -1, e = dx + dy;
        for (;;) {
            Put(ax, ay);
            if (ax == bx && ay == by) break;
            const int e2 = 2 * e;
            if (e2 >= dy) { e += dy; ax += sx; }
            if (e2 <= dx) { e += dx; ay += sy; }
        }
    }
    void WideLine(double x0, double y0, double x1, double y1, double w) {
        const double dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
        if (len == 0) { Ellipse(x0 - w / 2, y0 - w / 2, x0 + w / 2 - 1, y0 + w / 2 - 1, 0); return; }
        const double nx = -dy / len * (w - 1) / 2, ny = dx / len * (w - 1) / 2;
        Poly({x0 + nx + 0.5, y0 + ny + 0.5, x1 + nx + 0.5, y1 + ny + 0.5, x1 - nx + 0.5, y1 - ny + 0.5, x0 - nx + 0.5, y0 - ny + 0.5});
    }
    // ellipse in the inclusive box; width > 0 = an outline that thick
    void Ellipse(double x0, double y0, double x1, double y1, int width) {
        const double cx = (x0 + x1 + 1) / 2, cy = (y0 + y1 + 1) / 2, rx = (x1 - x0 + 1) / 2, ry = (y1 - y0 + 1) / 2;
        if (rx <= 0 || ry <= 0) return;
        const double irx = rx - width, iry = ry - width;
        for (int y = int(std::floor(y0)); y <= int(std::ceil(y1)); ++y) {
            const double py = y + 0.5 - cy;
            for (int x = int(std::floor(x0)); x <= int(std::ceil(x1)); ++x) {
                const double px = x + 0.5 - cx;
                if ((px * px) / (rx * rx) + (py * py) / (ry * ry) > 1.0) continue;
                if (width > 0 && irx > 0 && iry > 0 && (px * px) / (irx * irx) + (py * py) / (iry * iry) < 1.0) continue;
                Put(x, y);
            }
        }
    }
    // rounded rectangle (inclusive box); width > 0 = outline only
    void RRect(double x0, double y0, double x1, double y1, double r, int width) {
        r = std::min(r, std::min((x1 - x0 + 1) / 2, (y1 - y0 + 1) / 2));
        auto inside = [&](double px, double py, double inset) {
            const double a0 = x0 + inset, b0 = y0 + inset, a1 = x1 + 1 - inset, b1 = y1 + 1 - inset, rr = r - inset;
            if (px < a0 || px > a1 || py < b0 || py > b1) return false;
            if (rr <= 0) return true;
            const double cx = px < a0 + rr ? a0 + rr : px > a1 - rr ? a1 - rr : px;
            const double cy = py < b0 + rr ? b0 + rr : py > b1 - rr ? b1 - rr : py;
            return (px - cx) * (px - cx) + (py - cy) * (py - cy) <= rr * rr;
        };
        for (int y = int(std::floor(y0)); y <= int(std::ceil(y1)); ++y)
            for (int x = int(std::floor(x0)); x <= int(std::ceil(x1)); ++x) {
                const double px = x + 0.5, py = y + 0.5;
                if (!inside(px, py, 0)) continue;
                if (width > 0 && inside(px, py, width)) continue;
                Put(x, y);
            }
    }
};

// ------------------------------------------------------------------------------------------------ text
inline std::string Norm(const std::string& s) {  // collapse whitespace runs (incl. U+3000, line breaks), trim
    std::string out;
    bool sp = false;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = s[i];
        bool ws = c == ' ' || c == '\n' || c == '\r' || c == '\t';
        size_t len = 1;
        if (c == 0xE3 && i + 2 < s.size() && (unsigned char)s[i + 1] == 0x80 && (unsigned char)s[i + 2] == 0x80) { ws = true; len = 3; }
        if (ws) { sp = !out.empty(); i += len; continue; }
        if (sp) { out += ' '; sp = false; }
        out.append(s, i, len);
        i += len;
    }
    return out;
}
inline uint32_t Fnv(const std::string& s) { uint32_t h = 0x811C9DC5; for (unsigned char c : s) h = (h ^ c) * 0x01000193; return h; }
inline std::vector<int> Utf8(const std::string& s) {
    std::vector<int> cps;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = s[i];
        int cp = c, n = 1;
        if (c >= 0xF0) { cp = c & 7; n = 4; } else if (c >= 0xE0) { cp = c & 15; n = 3; } else if (c >= 0xC0) { cp = c & 31; n = 2; }
        for (int k = 1; k < n && i + k < s.size(); ++k) cp = (cp << 6) | (s[i + k] & 63);
        cps.push_back(cp);
        i += n;
    }
    return cps;
}
inline std::string ToUpper(const std::string& s) {  // ASCII and Latin-1 letters (the game's English text)
    std::string o;
    for (int cp : Utf8(s)) {
        if (cp >= 'a' && cp <= 'z') cp -= 32;
        else if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) cp -= 32;
        if (cp < 0x80) o += char(cp);
        else if (cp < 0x800) { o += char(0xC0 | (cp >> 6)); o += char(0x80 | (cp & 63)); }
        else { o += char(0xE0 | (cp >> 12)); o += char(0x80 | ((cp >> 6) & 63)); o += char(0x80 | (cp & 63)); }
    }
    return o;
}
// norm(text) is indexed in Python characters (code points): take code points [a, b)
inline std::string CpSlice(const std::string& s, uint32_t a, uint32_t b) {
    std::string o;
    uint32_t k = 0;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = s[i];
        const int n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        if (k >= a && k < b) o.append(s, i, n);
        ++k;
        i += n;
    }
    return o;
}

// Pillow FreeType text: anchor 'la' etc., stroke drawn first in stroke_fill, then the text; mask "pasted" with ink
inline void DrawText(Img& im, const stbtt_fontinfo* f, float size, double x, double y, const std::string& s,
                     const std::string& anchor, const uint8_t ink[4], int sw, const uint8_t* sink) {
    if (!f || s.empty()) return;
    const float scale = stbtt_ScaleForMappingEmToPixels(f, size);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(f, &asc, &desc, &gap);
    const double A = std::ceil(asc * scale), D = std::floor(desc * scale);
    const std::vector<int> cps = Utf8(s);
    // layout: pen positions (FreeType basic layout with kerning)
    std::vector<double> pen(cps.size());
    double px = 0;
    for (size_t i = 0; i < cps.size(); ++i) {
        pen[i] = px;
        int adv, lsb;
        stbtt_GetCodepointHMetrics(f, cps[i], &adv, &lsb);
        px += adv * scale;
        if (i + 1 < cps.size()) px += stbtt_GetCodepointKernAdvance(f, cps[i], cps[i + 1]) * scale;
    }
    const double width = px;
    double ox = 0, base = 0;
    const char ha = anchor.size() > 0 ? anchor[0] : 'l', va = anchor.size() > 1 ? anchor[1] : 'a';
    if (ha == 'm') ox = -width / 2; else if (ha == 'r') ox = -width;
    if (va == 'a') base = A;
    else if (va == 'm') base = (A + D) / 2;
    else if (va == 'd') base = D;
    else if (va == 't') {
        int top = 0;
        for (int cp : cps) { int x0, y0, x1, y1; stbtt_GetCodepointBitmapBox(f, cp, scale, scale, &x0, &y0, &x1, &y1); top = std::min(top, y0); }
        base = -top;
    }
    // coverage mask of the whole string (with stroke dilation if any)
    const int pad = sw + 2;
    const int mw = int(std::ceil(width)) + 2 * pad + int(size), mh = int(A - D) + 2 * pad + int(size / 2);
    std::vector<uint8_t> mask(size_t(mw) * mh, 0);
    const double gx0 = x + ox - pad, gy0 = y + base - A - pad;  // mask origin on the image
    const double fx = gx0 - std::floor(gx0), fy = gy0 - std::floor(gy0);
    for (size_t i = 0; i < cps.size(); ++i) {
        const double gx = pad + fx + pen[i], gy = pad + fy + A;
        const int ix = int(std::floor(gx)), iy = int(std::floor(gy));
        int x0, y0, x1, y1;
        stbtt_GetCodepointBitmapBoxSubpixel(f, cps[i], scale, scale, float(gx - ix), float(gy - iy), &x0, &y0, &x1, &y1);
        const int gw = x1 - x0, gh = y1 - y0;
        if (gw <= 0 || gh <= 0) continue;
        std::vector<uint8_t> g(size_t(gw) * gh);
        stbtt_MakeCodepointBitmapSubpixel(f, g.data(), gw, gh, gw, scale, scale, float(gx - ix), float(gy - iy), cps[i]);
        for (int yy = 0; yy < gh; ++yy)
            for (int xx = 0; xx < gw; ++xx) {
                const int mx = ix + x0 + xx, my = iy + y0 + yy;
                if (mx < 0 || my < 0 || mx >= mw || my >= mh) continue;
                uint8_t& m = mask[size_t(my) * mw + mx];
                m = uint8_t(std::min(255, m + g[size_t(yy) * gw + xx]));
            }
    }
    auto paste = [&](const std::vector<uint8_t>& mk, const uint8_t* col) {
        const int ox0 = int(std::floor(gx0)), oy0 = int(std::floor(gy0));
        for (int yy = 0; yy < mh; ++yy) {
            const int ty = oy0 + yy;
            if (ty < 0 || ty >= im.h) continue;
            for (int xx = 0; xx < mw; ++xx) {
                const int tx = ox0 + xx;
                const uint32_t m = mk[size_t(yy) * mw + xx];
                if (!m || tx < 0 || tx >= im.w) continue;
                uint8_t* d = im.at(tx, ty);
                for (int c = 0; c < im.ch; ++c) d[c] = uint8_t(Div255(d[c] * (255 - m) + col[c] * m));
            }
        }
    };
    if (sw > 0 && sink) {  // round stroke: dilate the coverage by a disk of radius sw
        std::vector<uint8_t> st(mask.size(), 0);
        for (int yy = 0; yy < mh; ++yy)
            for (int xx = 0; xx < mw; ++xx) {
                int best = 0;
                for (int ky = -sw; ky <= sw && best < 255; ++ky) {
                    const int sy = yy + ky;
                    if (sy < 0 || sy >= mh) continue;
                    for (int kx = -sw; kx <= sw; ++kx) {
                        const int sx = xx + kx;
                        if (sx < 0 || sx >= mw) continue;
                        const double dd = std::sqrt(double(kx * kx + ky * ky));
                        if (dd > sw + 0.5) continue;
                        int v = mask[size_t(sy) * mw + sx];
                        if (dd > sw - 0.5) v = int(v * (sw + 0.5 - dd));
                        best = std::max(best, v);
                    }
                }
                st[size_t(yy) * mw + xx] = uint8_t(best);
            }
        paste(st, sink);
    }
    paste(mask, ink);
}

// ------------------------------------------------------------------------------------------------ renderer
class Renderer {
public:
    explicit Renderer(size_t cache_bytes = size_t(96) << 20) : cap_(cache_bytes) {}
    bool Load(const uint8_t* d, size_t n) { return rec_.Load(d, n); }
    const Recipes& recipes() const { return rec_; }

    // Draw picture `name` ("hud/sw_lock.png"); false if unknown or a resource is missing
    bool Picture(const std::string& name, Resources& res, Img& out, std::string* err = nullptr) {
        uint32_t root;
        if (!rec_.Root(name, root)) { if (err) *err = "no recipe"; return false; }
        std::lock_guard<std::mutex> lock(mu_);
        err_.clear();
        ImgP im = Get(root, res);
        if (!im || !err_.empty()) { if (err) *err = err_.empty() ? "failed" : err_; if (!im) return false; }
        out = *im;
        if (out.ch == 1) {  // pictures are served as RGBA
            Img o(out.w, out.h, 4);
            for (size_t i = 0; i < size_t(out.w) * out.h; ++i) { o.px[i * 4] = o.px[i * 4 + 1] = o.px[i * 4 + 2] = out.px[i]; o.px[i * 4 + 3] = 255; }
            out = std::move(o);
        }
        return true;
    }

    // test harness: alpha range of given nodes
    void DebugNodes(const std::vector<uint32_t>& ks, Resources& res) {
        for (uint32_t x : ks) {
            ImgP im = Get(x, res);
            if (!im) { std::fprintf(stderr, "%u failed %s\n", x, err_.c_str()); continue; }
            int mn = 255, mx = 0;
            if (im->ch == 4) for (size_t i = 3; i < im->px.size(); i += 4) { mn = std::min<int>(mn, im->px[i]); mx = std::max<int>(mx, im->px[i]); }
            std::fprintf(stderr, "%u op %d %dx%dx%d alpha %d..%d px0 %d,%d,%d,%d\n", x, rec_.OpOf(x), im->w, im->h, im->ch, mn, mx,
                         im->px[0], im->ch > 1 ? im->px[1] : 0, im->ch > 2 ? im->px[2] : 0, im->ch > 3 ? im->px[3] : 0);
        }
    }

public:
#ifdef ART_PROF
    double prof[64 * 64] = {};
    int profn[64 * 64] = {};
#endif
private:
    ImgP Get(uint32_t k, Resources& res) {
        // evaluate the nodes this one needs that are not cached, oldest first, freeing what is no longer needed
        if (auto c = Cached(k)) return c;
        std::vector<uint32_t> order, todo{k};
        std::unordered_map<uint32_t, ImgP> local;
        std::unordered_map<uint32_t, int> seen;
        while (!todo.empty()) {
            const uint32_t x = todo.back(); todo.pop_back();
            if (seen.count(x) || Cached(x)) continue;
            seen[x] = 1;
            order.push_back(x);
            for (uint32_t i : rec_.Inputs(x)) if (!seen.count(i)) todo.push_back(i);
        }
        std::sort(order.begin(), order.end());
        std::unordered_map<uint32_t, int> left;
        for (uint32_t x : order) for (uint32_t i : rec_.Inputs(x)) ++left[i];
        for (uint32_t x : order) {
            std::vector<ImgP> ins;
            bool first = true;
            for (uint32_t i : rec_.Inputs(x)) {
                auto it = local.find(i);
                ImgP p = it != local.end() ? it->second : Cached(i);
                // last use of an uncached first input: hand it over so the step can draw on it in place
                if (first && it != local.end() && left[i] == 1 && i != k) local.erase(it);
                first = false;
                if (!p) p = Get(i, res);  // evicted meanwhile
                ins.push_back(p);
            }
#ifdef ART_PROF
            const auto pt0 = std::chrono::steady_clock::now();
#endif
            ImgP im = Eval(x, ins, res);
#ifdef ART_PROF
            {
                std::array<Val, K_COUNT> PP; rec_.Params(x, PP);
                const int op = rec_.OpOf(x), sub = op == DRAW ? int(PP[K_F].f) : 0;
                prof[op * 64 + (sub & 63)] += std::chrono::duration<double>(std::chrono::steady_clock::now() - pt0).count();
                ++profn[op * 64 + (sub & 63)];
            }
#endif
            if (!im) return nullptr;
            local[x] = im;
            if (rec_.Uses(x) > 1) Put(x, im);
            for (uint32_t i : rec_.Inputs(x)) if (--left[i] == 0 && i != k) local.erase(i);
        }
        return local[k];
    }
    ImgP Cached(uint32_t k) {
        auto it = cache_.find(k);
        if (it == cache_.end()) return nullptr;
        lru_.splice(lru_.begin(), lru_, it->second.second);
        return it->second.first;
    }
    void Put(uint32_t k, const ImgP& im) {
        if (cache_.count(k) || im->bytes() > cap_ / 4) return;
        lru_.push_front(k);
        cache_[k] = {im, lru_.begin()};
        used_ += im->bytes();
        while (used_ > cap_ && !lru_.empty()) {
            const uint32_t old = lru_.back(); lru_.pop_back();
            used_ -= cache_[old].first->bytes();
            cache_.erase(old);
        }
    }

    ImgP Eval(uint32_t k, const std::vector<ImgP>& in, Resources& res) {
        std::array<Val, K_COUNT> P;
        rec_.Params(k, P);
        const uint8_t op = rec_.OpOf(k);
        auto copy0 = [&]() { return in[0].use_count() == 1 ? in[0] : std::make_shared<Img>(*in[0]); };  // sole owner: reuse
        switch (op) {
        case NEW: {
            const int ch = int(P[K_MODE].f) == 1 ? 1 : 4;
            auto im = std::make_shared<Img>(int(P[K_SIZE].num(0)), int(P[K_SIZE].num(1)), ch);
            uint8_t c[4] = {0, 0, 0, 0};
            if (Ink(P[K_COL], ch, c)) for (size_t i = 0; i < im->px.size(); i += ch) std::memcpy(&im->px[i], c, ch);
            return im;
        }
        case TEX: {
            auto im = std::make_shared<Img>();
            if (!res.Texture(rec_.Str(P[K_NAME].s), *im)) { err_ = "texture " + rec_.Str(P[K_NAME].s); return nullptr; }
            return im;
        }
        case CROP: {
            const Img& s = *in[0];
            const int x0 = int(P[K_BOX].num(0)), y0 = int(P[K_BOX].num(1)), x1 = int(P[K_BOX].num(2)), y1 = int(P[K_BOX].num(3));
            auto im = std::make_shared<Img>(std::max(0, x1 - x0), std::max(0, y1 - y0), s.ch);
            for (int y = 0; y < im->h; ++y) for (int x = 0; x < im->w; ++x) {
                const int sx = x0 + x, sy = y0 + y;
                if (sx >= 0 && sy >= 0 && sx < s.w && sy < s.h) std::memcpy(im->at(x, y), s.at(sx, sy), s.ch);
            }
            return im;
        }
        case RESIZE: case THUMBNAIL: {
            const Val& sz = op == THUMBNAIL ? P[K_OUT] : P[K_SIZE];
            return std::make_shared<Img>(Resize(*in[0], int(sz.num(0)), int(sz.num(1)), int(P[K_RS].f)));
        }
        case TRANSFORM: {
            float a[6];
            for (int i = 0; i < 6; ++i) a[i] = P[K_DATA].num(i);
            uint8_t fill[4] = {0, 0, 0, 0};
            Ink(P[K_FC], in[0]->ch, fill);
            return std::make_shared<Img>(Affine(*in[0], int(P[K_SIZE].num(0)), int(P[K_SIZE].num(1)), a, fill));
        }
        case TRANSPOSE: {
            const Img& s = *in[0];
            auto im = std::make_shared<Img>(s.w, s.h, s.ch);
            const int m = int(P[K_M].f);  // 0 flip left-right, 1 top-bottom
            for (int y = 0; y < s.h; ++y) for (int x = 0; x < s.w; ++x)
                std::memcpy(im->at(x, y), m == 0 ? s.at(s.w - 1 - x, y) : s.at(x, s.h - 1 - y), s.ch);
            return im;
        }
        case BLUR: { auto im = copy0(); GaussianBlur(*im, P[K_R].f); return im; }
        case CONVERT: {
            const Img& s = *in[0];
            const int ch = int(P[K_MODE].f) == 1 ? 1 : 4;
            if (s.ch == ch) return in[0];
            auto im = std::make_shared<Img>(s.w, s.h, ch);
            for (size_t i = 0; i < size_t(s.w) * s.h; ++i) {
                if (ch == 4) { std::memset(&im->px[i * 4], s.px[i], 3); im->px[i * 4 + 3] = 255; }
                else im->px[i] = uint8_t((s.px[i * 4] * 299 + s.px[i * 4 + 1] * 587 + s.px[i * 4 + 2] * 114) / 1000);
            }
            return im;
        }
        case QUANTIZE: return in[0];  // palette reduction only made the PC files smaller
        case BAND: {
            const Img& s = *in[0];
            auto im = std::make_shared<Img>(s.w, s.h, 1);
            const int b = int(P[K_B].f);
            for (size_t i = 0; i < size_t(s.w) * s.h; ++i) im->px[i] = s.px[i * s.ch + std::min(b, s.ch - 1)];
            return im;
        }
        case POINT: {
            auto im = copy0();
            const auto& lut = P[K_LUT].v;
            for (size_t i = 0; i < im->px.size(); ++i) {
                const size_t idx = (i % im->ch) * 256 + im->px[i];
                if (idx < lut.size()) im->px[i] = uint8_t(lut[idx]);
            }
            return im;
        }
        case ACOMP: {
            auto im = copy0();
            AlphaComposite(*im, *in[1], int(P[K_D].num(0)), int(P[K_D].num(1)), int(P[K_S].num(0)), int(P[K_S].num(1)));
            return im;
        }
        case ACOMP2: { auto im = copy0(); AlphaComposite(*im, *in[1], 0, 0, 0, 0); return im; }
        case PUTALPHA: {
            auto im = copy0();
            if (im->ch != 4) return im;
            for (size_t i = 0; i < size_t(im->w) * im->h; ++i)
                im->px[i * 4 + 3] = in.size() > 1 ? in[1]->px[i * in[1]->ch] : uint8_t(P[K_V].f);
            return im;
        }
        case MULTIPLY: {
            auto im = copy0();
            for (size_t i = 0; i < im->px.size() && i < in[1]->px.size(); ++i) im->px[i] = uint8_t(uint32_t(im->px[i]) * in[1]->px[i] / 255);
            return im;
        }
        case MERGE: {
            auto im = std::make_shared<Img>(in[0]->w, in[0]->h, int(in.size()) == 4 ? 4 : 1);
            for (size_t i = 0; i < size_t(im->w) * im->h; ++i) for (size_t b = 0; b < in.size() && b < 4; ++b) im->px[i * im->ch + b] = in[b]->px[i];
            return im;
        }
        case COMPOSITE: {  // Image.composite(a, b, mask)
            auto im = std::make_shared<Img>(*in[0]);
            for (size_t i = 0; i < size_t(im->w) * im->h; ++i) {
                const uint32_t m = in[2]->px[i * in[2]->ch];
                for (int c = 0; c < im->ch; ++c) im->px[i * im->ch + c] = uint8_t(Div255(in[0]->px[i * im->ch + c] * m + in[1]->px[i * im->ch + c] * (255 - m)));
            }
            return im;
        }
        case PASTE: case ROTATE: err_ = "unsupported op"; return nullptr;
        case DRAW: { auto im = copy0(); DrawOp(*im, P, res); return im; }
        default: err_ = "bad op"; return nullptr;
        }
    }

    void DrawOp(Img& im, const std::array<Val, K_COUNT>& P, Resources& res) {
        const int f = int(P[K_F].f);
        const std::vector<float>& xy = P[K_XY].v;
        uint8_t fill[4], ol[4];
        const bool hasFill = Ink(P[K_FILL], im.ch, fill), hasOl = Ink(P[K_OL], im.ch, ol);
        const int w = int(P[K_W].t ? P[K_W].f : 1);
        auto box = [&](double& x0, double& y0, double& x1, double& y1) {
            x0 = xy.size() > 0 ? xy[0] : 0; y0 = xy.size() > 1 ? xy[1] : 0; x1 = xy.size() > 2 ? xy[2] : 0; y1 = xy.size() > 3 ? xy[3] : 0;
        };
        Painter p{im, {0, 0, 0, 0}};
        switch (f) {
        case D_RECT: {
            double x0, y0, x1, y1; box(x0, y0, x1, y1);
            const int a = int(x0), b = int(y0), c = int(x1), d = int(y1);
            if (hasFill) { std::memcpy(p.ink, fill, 4); p.Rect(a, b, c, d); }
            if (hasOl) { std::memcpy(p.ink, ol, 4); for (int k = 0; k < w; ++k) { p.Rect(a + k, b + k, c - k, b + k); p.Rect(a + k, d - k, c - k, d - k); p.Rect(a + k, b + k, a + k, d - k); p.Rect(c - k, b + k, c - k, d - k); } }
            break;
        }
        case D_RRECT: {
            double x0, y0, x1, y1; box(x0, y0, x1, y1);
            const double r = P[K_R].f;
            if (hasFill) { std::memcpy(p.ink, fill, 4); p.RRect(x0, y0, x1, y1, r, 0); }
            if (hasOl && w > 0) { std::memcpy(p.ink, ol, 4); p.RRect(x0, y0, x1, y1, r, w); }
            break;
        }
        case D_ELLIPSE: {
            double x0, y0, x1, y1; box(x0, y0, x1, y1);
            if (hasFill) { std::memcpy(p.ink, fill, 4); p.Ellipse(x0, y0, x1, y1, 0); }
            if (hasOl && w > 0) { std::memcpy(p.ink, ol, 4); p.Ellipse(x0, y0, x1, y1, w); }
            break;
        }
        case D_POLY: {
            std::vector<double> pts(xy.begin(), xy.end());
            for (size_t i = 0; i < pts.size(); ++i) pts[i] += 0.0;
            if (hasFill) { std::memcpy(p.ink, fill, 4); p.Poly(pts); }
            if (hasOl) {
                std::memcpy(p.ink, ol, 4);
                const size_t n = pts.size() / 2;
                for (size_t i = 0; i < n; ++i) p.Line1(pts[i * 2], pts[i * 2 + 1], pts[((i + 1) % n) * 2], pts[((i + 1) % n) * 2 + 1]);
            }
            break;
        }
        case D_LINE: {
            if (!hasFill) break;
            // width 0: the Pillow the PC art was built with (Windows) draws a 1-pixel line; Pillow 12 draws nothing.
            // The companion's look (the gradient behind every page and panel) comes from the former.
            const int lw = w <= 0 ? 1 : w;
            std::memcpy(p.ink, fill, 4);
            const size_t n = xy.size() / 2;
            for (size_t i = 0; i + 1 < n; ++i) {
                if (lw == 1) p.Line1(xy[i * 2], xy[i * 2 + 1], xy[i * 2 + 2], xy[i * 2 + 3]);
                else p.WideLine(xy[i * 2], xy[i * 2 + 1], xy[i * 2 + 2], xy[i * 2 + 3], lw);
            }
            if (w > 1 && P[K_J].f == 1)  // 'curve' joints
                for (size_t i = 1; i + 1 < n; ++i) p.Ellipse(xy[i * 2] - w / 2.0, xy[i * 2 + 1] - w / 2.0, xy[i * 2] + w / 2.0 - 1, xy[i * 2 + 1] + w / 2.0 - 1, 0);
            break;
        }
        case D_ARC: {
            if (!hasFill) break;
            std::memcpy(p.ink, fill, 4);
            double x0, y0, x1, y1; box(x0, y0, x1, y1);
            const double cx = (x0 + x1 + 1) / 2, cy = (y0 + y1 + 1) / 2, rx = (x1 - x0 + 1) / 2, ry = (y1 - y0 + 1) / 2;
            const double a0 = P[K_A0].f * 3.14159265358979323846 / 180, a1 = P[K_A1].f * 3.14159265358979323846 / 180;
            for (double t = a0; t <= a1; t += 0.5 / std::max(rx, ry))
                for (int k = 0; k < w; ++k) p.Put(int(cx + (rx - k - 0.5) * std::cos(t)), int(cy + (ry - k - 0.5) * std::sin(t)));
            break;
        }
        case D_PT: {
            if (!hasFill) break;
            std::memcpy(p.ink, fill, 4);
            for (size_t i = 0; i + 1 < xy.size(); i += 2) p.Put(int(xy[i]), int(xy[i + 1]));
            break;
        }
        case D_TEXT: {
            std::string s;
            for (const Part& part : P[K_P].parts) {
                if (!part.ref) { s += rec_.Str(part.s); continue; }
                const std::string* t = res.Text(rec_.Str(part.s));
                if (!t) { err_ = "text " + rec_.Str(part.s); continue; }
                const std::string n = Norm(*t);
                if (Fnv(n) != part.hash) err_ = "text changed " + rec_.Str(part.s);  // drawn anyway
                const std::string piece = CpSlice(n, part.a, part.b);
                s += part.up ? ToUpper(piece) : piece;
            }
            uint8_t sink[4];
            const bool hasSink = Ink(P[K_SF], im.ch, sink);
            DrawText(im, res.Font(rec_.Str(P[K_FONT].s)), P[K_SIZE].f, xy.size() > 0 ? xy[0] : 0, xy.size() > 1 ? xy[1] : 0, s,
                     P[K_A].t == 2 ? rec_.Str(P[K_A].s) : "la", hasFill ? fill : (const uint8_t*)"\0\0\0\xff",
                     int(P[K_SW].f), hasSink ? sink : (const uint8_t*)"\0\0\0\xff");
            break;
        }
        default: break;
        }
    }

    Recipes rec_;
    std::mutex mu_;
    std::string err_;
    size_t cap_, used_ = 0;
    std::list<uint32_t> lru_;
    std::unordered_map<uint32_t, std::pair<ImgP, std::list<uint32_t>::iterator>> cache_;
};

}  // namespace art
