// SPDX-License-Identifier: GPL-3.0-or-later
#include "ddv_pin.h"
#include "dread_mapgen_util.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ddv {
namespace {
struct PinGlyph {
    std::uint16_t cp;
    std::int8_t x, y; // from the pen on the baseline to the glyph's top-left
    std::uint8_t w, h;
    std::uint16_t advance; // 1/64 px
    std::uint32_t offset;  // into the inflated coverage
};
#include "ddv_pin_font.inc"

using Rgb = std::array<float, 3>;
// The private build's pin colours: an ink dot in a white ring, a cream pill with a gold edge.
constexpr Rgb Ink{40, 52, 96}, White{255, 255, 255}, Cream{246, 239, 217}, Gold{200, 168, 96};
constexpr int Ring = 3, PillPad = 14, PillEdge = 2, MaxText = PinSize - 4 - PillPad;

std::size_t At(int x, int y, int w) {
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
}
const std::vector<std::uint8_t>& Coverage() {
    static const std::vector<std::uint8_t> coverage = [] {
        std::vector<std::uint8_t> out;
        if (!dread_mapgen::Inflate(PinCoverageDeflate, out, PinCoverageSize) || out.size() != PinCoverageSize)
            out.clear();
        return out;
    }();
    return coverage;
}
const PinGlyph* Glyph(char32_t c) {
    const auto it = std::lower_bound(std::begin(PinGlyphs), std::end(PinGlyphs), c,
                                     [](const PinGlyph& g, char32_t k) { return g.cp < k; });
    return it != std::end(PinGlyphs) && it->cp == c ? &*it : nullptr;
}
// UTF-8 (as CleanText gives it: code points 32-255) to code points; anything longer is dropped.
std::u32string Decode(std::string_view s) {
    std::u32string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const auto c = static_cast<std::uint8_t>(s[i]);
        const auto next = [&] { return i + 1 < s.size() ? static_cast<std::uint8_t>(s[i + 1]) : std::uint8_t{0}; };
        if (c < 0x80) {
            out.push_back(c);
        } else if ((c & 0xE0) == 0xC0 && (next() & 0xC0) == 0x80) {
            out.push_back(static_cast<char32_t>((c & 0x1Fu) << 6 | (next() & 0x3Fu)));
            ++i;
        } else {
            while ((next() & 0xC0) == 0x80)
                ++i;
        }
    }
    return out;
}
std::vector<std::string> Words(std::string_view s) {
    std::vector<std::string> out;
    for (std::size_t at = 0; at < s.size();) {
        const std::size_t start = s.find_first_not_of(' ', at);
        if (start == std::string_view::npos)
            break;
        const std::size_t end = std::min(s.find(' ', start), s.size());
        out.emplace_back(s.substr(start, end - start));
        at = end;
    }
    return out;
}

// Coverage, 0..1, w x h.
struct Plane {
    int w = 0, h = 0;
    std::vector<float> a;
};
// A line of text cut to its ink.
Plane Render(std::string_view utf8) {
    const auto& cov = Coverage();
    if (cov.empty())
        return {};
    int x0 = 1 << 20, y0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20);
    std::vector<std::pair<const PinGlyph*, int>> placed;
    std::int64_t pen = 0;
    for (const char32_t c : Decode(utf8)) {
        const PinGlyph* g = Glyph(c);
        if (!g)
            continue;
        const int gx = static_cast<int>((pen + 32) >> 6) + g->x;
        if (g->w && g->h) {
            placed.emplace_back(g, gx);
            x0 = std::min(x0, gx), x1 = std::max(x1, gx + g->w);
            y0 = std::min(y0, static_cast<int>(g->y)), y1 = std::max(y1, g->y + g->h);
        }
        pen += g->advance;
    }
    if (placed.empty())
        return {};
    Plane line{x1 - x0, y1 - y0, {}};
    line.a.assign(static_cast<std::size_t>(line.w) * static_cast<std::size_t>(line.h), 0.0f);
    for (const auto& [g, gx] : placed)
        for (int y = 0; y < g->h; ++y)
            for (int x = 0; x < g->w; ++x) {
                float& d = line.a[At(gx - x0 + x, g->y - y0 + y, line.w)];
                d = std::min(1.0f, d + cov[g->offset + At(x, y, g->w)] / 255.0f);
            }
    // a glyph's box is a little larger than its ink: cut to the ink
    int l = line.w, r = -1, t = line.h, b = -1;
    for (int y = 0; y < line.h; ++y)
        for (int x = 0; x < line.w; ++x)
            if (line.a[At(x, y, line.w)] > 0.02f)
                l = std::min(l, x), r = std::max(r, x), t = std::min(t, y), b = std::max(b, y);
    if (r < 0)
        return {};
    Plane cut{r - l + 1, b - t + 1, {}};
    cut.a.resize(static_cast<std::size_t>(cut.w) * static_cast<std::size_t>(cut.h));
    for (int y = 0; y < cut.h; ++y)
        for (int x = 0; x < cut.w; ++x)
            cut.a[At(x, y, cut.w)] = line.a[At(x + l, y + t, line.w)];
    return cut;
}
// Area-average reduction by s (0 < s < 1), one axis at a time.
Plane Reduce(const Plane& in, float s) {
    const auto size = [s](int n) { return std::max(1, static_cast<int>(std::ceil(static_cast<float>(n) * s))); };
    const auto sum = [s](int out_i, int n_in, auto&& value) {
        const float a = static_cast<float>(out_i) / s;
        const float b = std::min(static_cast<float>(out_i + 1) / s, static_cast<float>(n_in));
        float total = 0;
        for (int i = static_cast<int>(a); i < n_in && static_cast<float>(i) < b; ++i)
            total += (std::min(b, static_cast<float>(i) + 1) - std::max(a, static_cast<float>(i))) * value(i);
        return std::min(1.0f, total * s);
    };
    Plane wide{size(in.w), in.h, {}};
    wide.a.resize(static_cast<std::size_t>(wide.w) * static_cast<std::size_t>(wide.h));
    for (int y = 0; y < wide.h; ++y)
        for (int x = 0; x < wide.w; ++x)
            wide.a[At(x, y, wide.w)] = sum(x, in.w, [&](int i) { return in.a[At(i, y, in.w)]; });
    Plane out{wide.w, size(in.h), {}};
    out.a.resize(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h));
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x)
            out.a[At(x, y, out.w)] = sum(y, in.h, [&](int i) { return wide.a[At(x, i, wide.w)]; });
    return out;
}

// Premultiplied RGBA; each shape is laid over what is there with its edge's coverage.
struct Canvas {
    std::vector<std::array<float, 4>> px =
        std::vector<std::array<float, 4>>(static_cast<std::size_t>(PinSize) * PinSize, std::array<float, 4>{});
    void Over(int x, int y, const Rgb& c, float cover) {
        if (x < 0 || y < 0 || x >= PinSize || y >= PinSize || cover <= 0)
            return;
        cover = std::min(cover, 1.0f);
        auto& p = px[At(x, y, PinSize)];
        for (std::size_t i = 0; i < 3; ++i)
            p[i] = c[i] * cover + p[i] * (1 - cover);
        p[3] = cover + p[3] * (1 - cover);
    }
    // A rounded box (a disc when square with r half its side), its edge anti-aliased.
    void Box(float x0, float y0, float x1, float y1, float r, const Rgb& c) {
        const float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, hx = (x1 - x0) / 2 - r, hy = (y1 - y0) / 2 - r;
        const int left = std::max(0, static_cast<int>(x0) - 1), right = std::min(PinSize - 1, static_cast<int>(x1) + 1);
        const int top = std::max(0, static_cast<int>(y0) - 1), bottom = std::min(PinSize - 1, static_cast<int>(y1) + 1);
        for (int y = top; y <= bottom; ++y)
            for (int x = left; x <= right; ++x) {
                const float qx = std::max(std::abs(static_cast<float>(x) + 0.5f - cx) - hx, 0.0f);
                const float qy = std::max(std::abs(static_cast<float>(y) + 0.5f - cy) - hy, 0.0f);
                Over(x, y, c, std::clamp(0.5f + r - std::sqrt(qx * qx + qy * qy), 0.0f, 1.0f));
            }
    }
};
} // namespace

std::string PinName(std::string_view name) {
    static constexpr std::string_view Titles[]{"Prince", "Princess", "Mother", "Professor",
                                               "Mister", "Uncle",    "King",   "Queen"};
    std::vector<std::string> words = Words(name);
    if (words.empty())
        return {};
    if (words[0] == "The" && words.size() > 1)
        words.erase(words.begin());
    if (words.size() > 1 && std::find(std::begin(Titles), std::end(Titles), words[0]) != std::end(Titles))
        return words.back();
    for (std::size_t i = 0; i + 1 < words.size(); ++i)
        if (words[i].size() > 2 && words[i].ends_with("'s")) {
            words.erase(words.begin(), words.begin() + static_cast<std::ptrdiff_t>(i) + 1);
            break;
        }
    std::string all;
    for (const std::string& w : words)
        all += (all.empty() ? "" : " ") + w;
    return Decode(all).size() > 10 ? words[0] : all;
}

bool PinFontHas(char32_t c) {
    const PinGlyph* g = Glyph(c);
    return g && g->w && g->h;
}

int PinTextWidth(std::string_view utf8) {
    std::int64_t pen = 0;
    for (const char32_t c : Decode(utf8))
        if (const PinGlyph* g = Glyph(c))
            pen += g->advance;
    return static_cast<int>((pen + 32) >> 6);
}

bool DrawPin(std::string_view name, ce_unity::Image& out) {
    out = {};
    Plane text = Render(PinName(name));
    if (text.w == 0)
        return false;
    if (text.w > MaxText) // a long name is made smaller to fit (the private build stopped at 0.6 and cut it)
        text = Reduce(text, static_cast<float>(MaxText) / static_cast<float>(text.w));
    Canvas cv;
    const float c = PinSize / 2.0f, dot = PinDot, ring = PinDot + Ring;
    cv.Box(c - ring, c - ring, c + ring, c + ring, ring, White);
    cv.Box(c - dot, c - dot, c + dot, c + dot, dot, Ink);
    const float pw = static_cast<float>(text.w + PillPad), x0 = std::round(c - pw / 2), y0 = PinPillTop;
    const float x1 = x0 + pw, y1 = y0 + PinPillHeight, r = PinPillHeight / 2.0f;
    cv.Box(x0, y0, x1, y1, r, Gold);
    cv.Box(x0 + PillEdge, y0 + PillEdge, x1 - PillEdge, y1 - PillEdge, r - PillEdge, Cream);
    const int tx = static_cast<int>(std::lround(c - static_cast<float>(text.w) / 2));
    const int ty = static_cast<int>(std::lround(y0 + static_cast<float>(PinPillHeight - text.h) / 2));
    for (int y = 0; y < text.h; ++y)
        for (int x = 0; x < text.w; ++x)
            cv.Over(tx + x, ty + y, Ink, text.a[At(x, y, text.w)]);
    out.width = out.height = PinSize;
    out.rgba.resize(static_cast<std::size_t>(PinSize) * PinSize * 4);
    for (std::size_t i = 0; i < cv.px.size(); ++i) {
        const auto& p = cv.px[i];
        for (std::size_t k = 0; k < 3; ++k)
            out.rgba[i * 4 + k] =
                static_cast<std::uint8_t>(p[3] > 0 ? std::clamp(std::lround(p[k] / p[3]), 0L, 255L) : 0);
        out.rgba[i * 4 + 3] = static_cast<std::uint8_t>(std::clamp(std::lround(p[3] * 255), 0L, 255L));
    }
    return true;
}
} // namespace ddv
