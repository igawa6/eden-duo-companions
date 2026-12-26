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
constexpr u8 kUsual[3]{108, 70, 6}; ///< the parchment, where nothing better is known

/// Each value becomes the largest within `r` points along a row and then along a column (a square).
void Spread(std::vector<float>& a, u32 w, u32 h, float r) {
    const int reach = std::max(1, static_cast<int>(r + .5f));
    std::vector<float> line;
    const auto run = [&](std::size_t first, std::size_t step, int count) {
        line.resize(count);
        for (int i = 0; i < count; ++i) line[i] = a[first + step * i];
        for (int i = 0; i < count; ++i) {
            float top = 0;
            for (int k = std::max(0, i - reach); k <= std::min(count - 1, i + reach); ++k) top = std::max(top, line[k]);
            a[first + step * i] = top;
        }
    };
    for (u32 y = 0; y < h; ++y) run(std::size_t{y} * w, 1, static_cast<int>(w));
    for (u32 x = 0; x < w; ++x) run(x, w, static_cast<int>(h));
}

/// A Gaussian blur of a picture with `parts` values a point, one row then one column pass; edges repeat.
void Blur(std::vector<float>& px, u32 w, u32 h, float sigma, int parts) {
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
            for (int c = 0; c < parts; ++c) {
                const float* row = px.data() + std::size_t(y) * w * parts + c;
                float s = row[x * parts] * k[0];
                for (int i = 1; i <= radius; ++i)
                    s += k[i] * (row[std::max(x - i, 0) * parts] + row[std::min(x + i, W - 1) * parts]);
                tmp[(std::size_t(y) * w + x) * parts + c] = s;
            }
    const std::size_t line = std::size_t{w} * parts;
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
        for (int c = 0; c < 3; ++c) {
            if (v[c].empty()) {
                p.rgb[at + c] = kUsual[c]; // (every page is drawn over)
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
    const float unit = static_cast<float>(std::max(w, h)) / 600.0f;
    std::vector<float> a(n * 3);
    for (std::size_t i = 0; i < n; ++i)
        for (int c = 0; c < 3; ++c) a[i * 3 + c] = img.rgba[i * 4 + c];
    Blur(a, w, h, 1.2f * unit, 3);

    // Each point against the bare sheet there: how light it is (1: as the sheet), and how much more blue it has than the sheet would at
    // that light. The sheet has hardly any blue, in its creases and its shadows too; all that is drawn on it has some, brown floors as well.
    const bool known = paper.rgb.size() == std::size_t{kPaperSide} * kPaperSide * 3;
    std::vector<float> light(n), blue(n), green(n), lit(n);
    // `lit` is the same light, but never against less than the sheet's usual, and so is the green: the sheet's dark rim and its (redder)
    // compass are not on every page.
    double all = 0, tones = 0;
    for (std::size_t i = 0; known && i < paper.rgb.size(); i += 3) all += std::hypot(double(paper.rgb[i]), double(paper.rgb[i + 1])), tones += paper.rgb[i + 1] / std::max(1.0, double(paper.rgb[i]));
    const float common = known ? static_cast<float>(all / (kPaperSide * kPaperSide)) : std::hypot(float(kUsual[0]), float(kUsual[1]));
    const float tone = known ? static_cast<float>(tones / (kPaperSide * kPaperSide)) : float(kUsual[1]) / kUsual[0]; // green to red
    for (u32 y = 0; y < h; ++y) {
        const float fy = std::clamp((y + .5f) * kPaperSide / h - .5f, 0.0f, kPaperSide - 1.0f);
        const u32 y0 = static_cast<u32>(fy), y1 = std::min(y0 + 1, kPaperSide - 1);
        for (u32 x = 0; x < w; ++x) {
            const std::size_t i = std::size_t{y} * w + x;
            const float fx = std::clamp((x + .5f) * kPaperSide / w - .5f, 0.0f, kPaperSide - 1.0f);
            const u32 x0 = static_cast<u32>(fx), x1 = std::min(x0 + 1, kPaperSide - 1);
            float sheet[3]{kUsual[0], kUsual[1], kUsual[2]};
            for (int c = 0; known && c < 3; ++c) {
                const auto at = [&](u32 u, u32 v) { return float(paper.rgb[(std::size_t{v} * kPaperSide + u) * 3 + c]); };
                const float top = at(x0, y0) + (at(x1, y0) - at(x0, y0)) * (fx - x0), low = at(x0, y1) + (at(x1, y1) - at(x0, y1)) * (fx - x0);
                sheet[c] = top + (low - top) * (fy - y0);
            }
            light[i] = (a[i * 3] * sheet[0] + a[i * 3 + 1] * sheet[1]) / std::max(1.0f, sheet[0] * sheet[0] + sheet[1] * sheet[1]);
            const float strength = std::hypot(sheet[0], sheet[1]);
            lit[i] = light[i] * strength / std::max({strength, common, 1.0f});
            blue[i] = a[i * 3 + 2] - light[i] * sheet[2];
            green[i] = a[i * 3 + 1] / std::max(a[i * 3], 1.0f) - std::max(sheet[1] / std::max(sheet[0], 1.0f), tone);
        }
    }
    // Some pages are a little lighter or bluer as a whole.
    std::vector<float> l, b;
    for (std::size_t i = 0; i < n; i += 7)
        if (light[i] > .8f && light[i] < 1.2f && std::abs(blue[i]) < 12) l.push_back(light[i]), b.push_back(blue[i]);
    if (l.size() > n / 7 / 20) {
        const auto middle = [](std::vector<float>& v) {
            std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
            return v[v.size() / 2];
        };
        const float usual = std::clamp(middle(l), .85f, 1.2f), more = std::clamp(middle(b), -4.0f, 6.0f);
        for (std::size_t i = 0; i < n; ++i) light[i] /= usual, lit[i] /= usual, blue[i] -= more;
    }

    // What is drawn: by its blue, or green, or by its light alone (floors of gold have the sheet's own
    // colour). Creases that look like it have no point that is surely drawn.
    std::vector<float> keep(n);
    std::vector<u8> sure(n);
    const u32 margin = std::max(w, h) / 50; // the sheet's own torn edge
    const auto edge = [&](std::size_t i) {
        const u32 x = static_cast<u32>(i % w), y = static_cast<u32>(i / w);
        return std::min({x, y, w - 1 - x, h - 1 - y});
    };
    for (std::size_t i = 0; i < n; ++i) {
        const float r = a[i * 3], g = a[i * 3 + 1], strong = std::max(r, g), excess = blue[i] - 12 * std::max(0.0f, light[i] - 1);
        sure[i] = excess > 24 || (green[i] > .30f && strong > 50) || lit[i] > 1.36f || r > 185;
        keep[i] = std::max({Ramp(excess, 7, 14), Ramp(lit[i], 1.20f, 1.30f), Ramp(green[i], .08f, .17f) * Ramp(strong, 30, 50), Ramp(r, 165, 185)});
        if (edge(i) < margin && !sure[i]) keep[i] = 0;
    }
    std::vector<u8> seen(n);
    std::vector<u32> part;
    // The points around `s` for which `in` holds.
    const auto gather = [&](std::size_t s, const auto& in) {
        part.assign(1, static_cast<u32>(s)), seen[s] = 1;
        for (std::size_t q = 0; q < part.size(); ++q) {
            const u32 i = part[q], x = i % w, y = i / w;
            const auto go = [&](u32 j) {
                if (!seen[j] && in(j)) seen[j] = 1, part.push_back(j);
            };
            if (x) go(i - 1);
            if (x + 1 < w) go(i + 1);
            if (y) go(i - w);
            if (y + 1 < h) go(i + w);
        }
    };
    const auto drawn = [&](std::size_t i) { return keep[i] > .1f; };
    for (std::size_t s = 0; s < n; ++s) {
        if (seen[s] || !drawn(s)) continue;
        gather(s, drawn);
        const auto certain = static_cast<std::size_t>(std::count_if(part.begin(), part.end(), [&](u32 i) { return sure[i] != 0; }));
        if (certain < 6 || certain < part.size() / 12)
            for (const u32 i : part) keep[i] = 0;
    }

    // The shade around it, and the floors above and below, which the game draws as if in shadow: softly, and only where they reach
    // something drawn (the compass does not).
    std::vector<float> shade(n);
    for (std::size_t i = 0; i < n; ++i) shade[i] = 1 - light[i];
    Blur(shade, w, h, 2.5f * unit, 1);
    for (std::size_t i = 0; i < n; ++i) shade[i] = Ramp(shade[i], .14f, .34f) * Ramp(static_cast<float>(edge(i)), static_cast<float>(margin), 3.0f * margin);
    std::fill(seen.begin(), seen.end(), u8{0});
    const auto dark = [&](std::size_t i) { return shade[i] > .04f || keep[i] > .5f; };
    for (std::size_t s = 0; s < n; ++s) {
        if (seen[s] || !dark(s)) continue;
        gather(s, dark);
        if (std::any_of(part.begin(), part.end(), [&](u32 i) { return keep[i] > .5f; }))
            for (const u32 i : part) keep[i] = std::max(keep[i], shade[i]);
    }

    // Holes: floors in the sheet's own colour, which are lighter than the sheet or much darker; then small ones, half cut out ones too. What is open is
    // reached from the page's edge by a way of some width: outlines have narrow gaps.
    std::vector<float> reach(n);
    std::vector<u8> open(n);
    const float gap = 2.0f * unit;
    const auto fill = [&](float below, const auto& wanted) {
        for (std::size_t i = 0; i < n; ++i) reach[i] = keep[i] < below ? 0.0f : 1.0f;
        Spread(reach, w, h, gap);
        std::fill(seen.begin(), seen.end(), u8{0});
        std::fill(open.begin(), open.end(), u8{0});
        const auto wide = [&](std::size_t i) { return reach[i] < .5f; };
        for (std::size_t s = 0; s < n; ++s) {
            if (edge(s) || seen[s] || !wide(s)) continue;
            gather(s, wide);
            for (const u32 i : part) open[i] = 1;
        }
        for (std::size_t i = 0; i < n; ++i) reach[i] = open[i];
        Spread(reach, w, h, gap + 1);
        const auto hole = [&](std::size_t i) { return keep[i] < below && reach[i] < .5f; };
        std::fill(seen.begin(), seen.end(), u8{0});
        for (std::size_t s = 0; s < n; ++s) {
            if (seen[s] || !hole(s)) continue;
            gather(s, hole);
            double sum = 0;
            bool rim = false;
            for (const u32 i : part) sum += light[i], rim |= edge(i) == 0;
            if (!rim && wanted(part.size(), sum / static_cast<double>(part.size())))
                for (const u32 i : part) keep[i] = 1;
        }
    };
    fill(.5f, [&](std::size_t size, double mean) { return size < n / 1500 || mean > 1.045 || mean < .82; });
    fill(.9f, [&](std::size_t size, double) { return size < n / 1500; });
    for (std::size_t i = 0; i < n; ++i) {
        for (int c = 0; c < 3; ++c) img.rgba[i * 4 + c] = static_cast<u8>(img.rgba[i * 4 + c] * keep[i] + .5f);
        img.rgba[i * 4 + 3] = 255;
    }
}

} // namespace dq11
