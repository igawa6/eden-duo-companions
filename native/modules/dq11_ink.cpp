// See dq11_ink.h.
#include "dq11_ink.h"

#include <algorithm>
#include <cmath>

namespace dq11 {
namespace {

float Ramp(float v, float a, float b) {
    return std::clamp((v - a) / (b - a), 0.0f, 1.0f);
}

/// 0 = parchment by its colour (dark, red : green about 1 : 0.64, hardly any blue), 1 = not.
float NotPaper(float r, float g, float b) {
    const float m = std::max(r, 1.0f);
    return std::max({Ramp(b / m, .17f, .27f), Ramp(g / m, .74f, .82f), Ramp(-g / m, -.50f, -.45f), Ramp(r, 150, 170)});
}
/// 1 = a colour the parchment never has (land, water, walls, exits), however close the sheet is there.
float SurelyDrawn(float r, float g, float b) {
    const float m = std::max(r, 1.0f);
    return std::max({Ramp(b / m, .36f, .46f), Ramp(g / m, .86f, .96f), Ramp(r, 150, 170)}) * Ramp(std::max(r, g), 35, 60);
}

/// A Gaussian blur of an interleaved RGB picture, one row then one column pass; edges repeat.
void Blur(std::vector<float>& px, u32 w, u32 h, float sigma) {
    const int radius = std::max(1, static_cast<int>(std::ceil(sigma * 2.5f)));
    std::vector<float> k(radius + 1);
    float sum = 0;
    for (int i = 0; i <= radius; ++i) {
        k[i] = std::exp(-0.5f * i * i / (sigma * sigma));
        sum += i ? 2 * k[i] : k[i];
    }
    for (float& v : k) v /= sum;
    std::vector<float> tmp(px.size());
    const int W = static_cast<int>(w), H = static_cast<int>(h);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            for (int c = 0; c < 3; ++c) {
                const float* row = px.data() + std::size_t(y) * w * 3 + c;
                float s = row[x * 3] * k[0];
                for (int i = 1; i <= radius; ++i)
                    s += k[i] * (row[std::max(x - i, 0) * 3] + row[std::min(x + i, W - 1) * 3]);
                tmp[(std::size_t(y) * w + x) * 3 + c] = s;
            }
    const std::size_t line = std::size_t{w} * 3;
    for (int y = 0; y < H; ++y) {
        float* out = px.data() + y * line;
        const float* mid = tmp.data() + y * line;
        for (std::size_t x = 0; x < line; ++x) out[x] = mid[x] * k[0];
        for (int i = 1; i <= radius; ++i) {
            const float *a = tmp.data() + std::max(y - i, 0) * line, *b = tmp.data() + std::min(y + i, H - 1) * line;
            for (std::size_t x = 0; x < line; ++x) out[x] += k[i] * (a[x] + b[x]);
        }
    }
}

} // namespace

std::vector<u8> PaperTile(const Image& img) {
    if (img.width < kPaperSide || img.height < kPaperSide || img.rgba.size() != std::size_t{img.width} * img.height * 4)
        return {};
    std::vector<u8> out(std::size_t{kPaperSide} * kPaperSide * 3);
    for (u32 y = 0; y < kPaperSide; ++y)
        for (u32 x = 0; x < kPaperSide; ++x) {
            const u32 x0 = x * img.width / kPaperSide, x1 = (x + 1) * img.width / kPaperSide;
            const u32 y0 = y * img.height / kPaperSide, y1 = (y + 1) * img.height / kPaperSide;
            u32 s[3]{}, n = (x1 - x0) * (y1 - y0);
            for (u32 v = y0; v < y1; ++v)
                for (u32 u = x0; u < x1; ++u)
                    for (int c = 0; c < 3; ++c) s[c] += img.rgba[(std::size_t{v} * img.width + u) * 4 + c];
            for (int c = 0; c < 3; ++c) out[(std::size_t{y} * kPaperSide + x) * 3 + c] = static_cast<u8>(s[c] / n);
        }
    return out;
}

Paper MakePaper(std::span<const std::vector<u8>> tiles) {
    Paper p;
    constexpr std::size_t size = std::size_t{kPaperSide} * kPaperSide * 3;
    if (tiles.empty()) return p;
    for (const auto& t : tiles)
        if (t.size() != size) return p;
    p.rgb.resize(size);
    std::vector<u8> v[3];
    for (std::size_t at = 0; at < size; at += 3) {
        for (auto& c : v) c.clear();
        for (const auto& t : tiles)
            if (NotPaper(t[at], t[at + 1], t[at + 2]) <= .5f)
                for (int c = 0; c < 3; ++c) v[c].push_back(t[at + c]);
        constexpr u8 usual[3]{108, 70, 6}; // where every page is drawn over
        for (int c = 0; c < 3; ++c) {
            if (v[c].empty()) {
                p.rgb[at + c] = usual[c];
                continue;
            }
            std::nth_element(v[c].begin(), v[c].begin() + v[c].size() / 2, v[c].end());
            p.rgb[at + c] = v[c][v[c].size() / 2];
        }
    }
    return p;
}

void CutPaper(Image& img, const Paper& paper) {
    const u32 w = img.width, h = img.height;
    const std::size_t n = std::size_t{w} * h;
    if (!n || img.rgba.size() != n * 4) return;
    std::vector<float> a(n * 3);
    for (std::size_t i = 0; i < n; ++i)
        for (int c = 0; c < 3; ++c) a[i * 3 + c] = img.rgba[i * 4 + c];
    Blur(a, w, h, 1.6f * static_cast<float>(w) / 600.0f);
    const bool known = paper.rgb.size() == std::size_t{kPaperSide} * kPaperSide * 3;
    std::vector<float> keep(n), sure(n);
    const u32 margin = std::max(w, h) / 50; // the sheet's own torn edge
    for (u32 y = 0; y < h; ++y) {
        const float fy = std::clamp((y + .5f) * kPaperSide / h - .5f, 0.0f, kPaperSide - 1.0f);
        const u32 y0 = static_cast<u32>(fy), y1 = std::min(y0 + 1, kPaperSide - 1);
        for (u32 x = 0; x < w; ++x) {
            const std::size_t i = std::size_t{y} * w + x;
            const float r = a[i * 3], g = a[i * 3 + 1], b = a[i * 3 + 2];
            float k = NotPaper(r, g, b);
            if (known) {
                const float fx = std::clamp((x + .5f) * kPaperSide / w - .5f, 0.0f, kPaperSide - 1.0f);
                const u32 x0 = static_cast<u32>(fx), x1 = std::min(x0 + 1, kPaperSide - 1);
                float d2 = 0;
                for (int c = 0; c < 3; ++c) {
                    const auto at = [&](u32 u, u32 v) { return float(paper.rgb[(std::size_t{v} * kPaperSide + u) * 3 + c]); };
                    const float top = at(x0, y0) + (at(x1, y0) - at(x0, y0)) * (fx - x0);
                    const float low = at(x0, y1) + (at(x1, y1) - at(x0, y1)) * (fx - x0);
                    const float d = a[i * 3 + c] - (top + (low - top) * (fy - y0));
                    d2 += d * d;
                }
                const float d = std::sqrt(d2);
                k = std::max(Ramp(d, 44, 60), std::min(Ramp(d, 16, 32), k));
            }
            sure[i] = SurelyDrawn(r, g, b);
            if (x < margin || y < margin || x >= w - margin || y >= h - margin) k = 0;
            keep[i] = std::max(k, sure[i]);
        }
    }
    // Small islands of faint parchment left over: gone, unless part of one is surely drawn.
    std::vector<u8> seen(n);
    std::vector<u32> part;
    const std::size_t small = n / 700;
    for (std::size_t s = 0; s < n; ++s) {
        if (seen[s] || keep[s] <= .05f) continue;
        part.assign(1, static_cast<u32>(s));
        seen[s] = 1;
        bool drawn = false;
        for (std::size_t q = 0; q < part.size(); ++q) {
            const u32 i = part[q], x = i % w, y = i / w;
            drawn |= sure[i] > .6f;
            const auto go = [&](u32 j) {
                if (!seen[j] && keep[j] > .05f) seen[j] = 1, part.push_back(j);
            };
            if (x) go(i - 1);
            if (x + 1 < w) go(i + 1);
            if (y) go(i - w);
            if (y + 1 < h) go(i + w);
        }
        if (!drawn && part.size() < small)
            for (u32 i : part) keep[i] = 0;
    }
    for (std::size_t i = 0; i < n; ++i) {
        for (int c = 0; c < 3; ++c) img.rgba[i * 4 + c] = static_cast<u8>(img.rgba[i * 4 + c] * keep[i] + .5f);
        img.rgba[i * 4 + 3] = 255;
    }
}

} // namespace dq11
