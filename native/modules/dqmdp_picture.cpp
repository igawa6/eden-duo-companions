// SPDX-License-Identifier: GPL-3.0-or-later
#include "dqmdp_picture.h"

#include <algorithm>
#include <charconv>
#include <cmath>

namespace dqmdp {
namespace {
constexpr std::string_view kDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"; // six bits each
constexpr int kMaxCells = 24000;
constexpr float kClear = 15.f, kGone = 22.f; ///< metres from an explored cell: fully clear / fully hidden

void WriteBits(std::string& out, const std::vector<bool>& bits) {
    for (std::size_t i = 0; i < bits.size(); i += 6) {
        int v = 0;
        for (std::size_t b = 0; b < 6; ++b)
            v = v * 2 + (i + b < bits.size() && bits[i + b]);
        out += kDigits[static_cast<std::size_t>(v)];
    }
}
std::optional<std::vector<bool>> ReadBits(std::string_view text, std::size_t n) {
    if (text.size() != (n + 5) / 6)
        return std::nullopt;
    std::vector<bool> bits(n);
    for (std::size_t i = 0; i < text.size(); ++i) {
        const std::size_t v = kDigits.find(text[i]);
        if (v == kDigits.npos)
            return std::nullopt;
        for (std::size_t b = 0; b < 6 && i * 6 + b < n; ++b)
            bits[i * 6 + b] = v >> (5 - b) & 1;
    }
    return bits;
}
std::string_view Cut(std::string_view& text, char at) {
    const std::size_t end = text.find(at);
    const std::string_view head = text.substr(0, end);
    text = end == text.npos ? std::string_view{} : text.substr(end + 1);
    return head;
}
bool Number(std::string_view t, int low, int high, int* out) {
    const auto r = std::from_chars(t.data(), t.data() + t.size(), *out);
    return !t.empty() && r.ec == std::errc{} && r.ptr == t.data() + t.size() && *out >= low && *out <= high;
}
} // namespace

std::string WriteKey(const PictureKey& k) {
    std::string t = std::to_string(k.map) + '/' + std::to_string(k.season) + '/' + std::to_string(k.floor) + '/';
    if (!k.hidden.empty()) {
        t += std::to_string(k.hidden.size()) + '.';
        WriteBits(t, k.hidden);
    }
    t += '/';
    if (k.seen) {
        for (int v : {k.columns, k.rows, k.wide, k.high})
            t += std::to_string(v) + ',';
        WriteBits(t, *k.seen);
    }
    return t;
}

std::optional<PictureKey> ReadKey(std::string_view t) {
    PictureKey k;
    if (std::count(t.begin(), t.end(), '/') != 4 || !Number(Cut(t, '/'), 0, 9999, &k.map) || !Number(Cut(t, '/'), 0, 3, &k.season) ||
        !Number(Cut(t, '/'), 0, 8, &k.floor))
        return std::nullopt;
    if (std::string_view hidden = Cut(t, '/'); !hidden.empty()) {
        int n = 0;
        if (!Number(Cut(hidden, '.'), 1, 999, &n))
            return std::nullopt;
        const auto bits = ReadBits(hidden, static_cast<std::size_t>(n));
        if (!bits)
            return std::nullopt;
        k.hidden = *bits;
    }
    if (!t.empty()) {
        if (!Number(Cut(t, ','), 0, 999, &k.columns) || !Number(Cut(t, ','), 0, 999, &k.rows) || !Number(Cut(t, ','), 0, 999, &k.wide) ||
            !Number(Cut(t, ','), 0, 999, &k.high) || k.wide * k.high > kMaxCells)
            return std::nullopt;
        k.seen = ReadBits(t, static_cast<std::size_t>(k.wide * k.high));
        if (!k.seen)
            return std::nullopt;
    }
    return k;
}

void DrawPart(Image& out, float size, const Part& part, const Image& tex) {
    if (!(size > 0) || !(part.w > 0) || !(part.h > 0) || !tex.width || !tex.height || !out.width || !out.height)
        return;
    const float a = part.degrees * 3.14159265f / 180.f, c = std::cos(a), s = std::sin(a);
    const float half = .5f * (std::abs(part.w * c) + std::abs(part.h * s)), tall = .5f * (std::abs(part.w * s) + std::abs(part.h * c));
    const float px = static_cast<float>(out.width) / size, py = static_cast<float>(out.height) / size;
    const auto clip = [](float v, u32 most) { return static_cast<u32>(std::clamp(v, 0.f, static_cast<float>(most))); };
    const u32 x0 = clip(std::floor((part.x - half + size / 2) * px), out.width), x1 = clip(std::ceil((part.x + half + size / 2) * px), out.width);
    const u32 y0 = clip(std::floor((size / 2 - part.y - tall) * py), out.height), y1 = clip(std::ceil((size / 2 - part.y + tall) * py), out.height);
    const auto texel = [&tex](int x, int y) {
        x = std::clamp(x, 0, static_cast<int>(tex.width) - 1);
        y = std::clamp(y, 0, static_cast<int>(tex.height) - 1);
        return tex.rgba.data() + 4 * (static_cast<std::size_t>(y) * tex.width + static_cast<std::size_t>(x));
    };
    for (u32 y = y0; y < y1; ++y)
        for (u32 x = x0; x < x1; ++x) {
            const float dx = (static_cast<float>(x) + .5f) / px - size / 2 - part.x, dy = size / 2 - (static_cast<float>(y) + .5f) / py - part.y;
            const float u = (dx * c + dy * s) / part.w + .5f, v = (dy * c - dx * s) / part.h + .5f; // v runs up, like the rows
            if (u < 0 || u >= 1 || v < 0 || v >= 1)
                continue;
            const float tx = u * static_cast<float>(tex.width) - .5f, ty = v * static_cast<float>(tex.height) - .5f;
            const int ix = static_cast<int>(std::floor(tx)), iy = static_cast<int>(std::floor(ty));
            const float fx = tx - static_cast<float>(ix), fy = ty - static_cast<float>(iy);
            const u8* t[4] = {texel(ix, iy), texel(ix + 1, iy), texel(ix, iy + 1), texel(ix + 1, iy + 1)};
            const float w[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
            float rgb[3]{}, alpha = 0;
            for (int i = 0; i < 4; ++i) {
                const float wa = w[i] * static_cast<float>(t[i][3]) / 255.f;
                alpha += wa;
                for (int n = 0; n < 3; ++n)
                    rgb[n] += wa * static_cast<float>(t[i][n]);
            }
            if (alpha <= 0)
                continue;
            u8* o = out.rgba.data() + 4 * (static_cast<std::size_t>(y) * out.width + x);
            const float under = static_cast<float>(o[3]) / 255.f * (1 - alpha), total = alpha + under;
            for (int n = 0; n < 3; ++n)
                o[n] = static_cast<u8>(std::clamp((rgb[n] + under * static_cast<float>(o[n])) / total + .5f, 0.f, 255.f));
            o[3] = static_cast<u8>(std::clamp(total * 255.f + .5f, 0.f, 255.f));
        }
}

float Visible(const PictureKey& k, float x, float z) {
    if (!k.seen)
        return 1.f;
    const float gx = x / kFogCell + static_cast<float>(k.columns), gz = z / kFogCell + static_cast<float>(k.rows);
    const int cx = static_cast<int>(std::floor(gx)), cz = static_cast<int>(std::floor(gz));
    float nearest = kGone * kGone;
    for (int c = std::max(0, cx - 1); c <= std::min(k.wide - 1, cx + 2); ++c)
        for (int r = std::max(0, cz - 1); r <= std::min(k.high - 1, cz + 2); ++r)
            if ((*k.seen)[static_cast<std::size_t>(c * k.high + r)]) {
                const float dx = (static_cast<float>(c) - gx) * kFogCell, dz = (static_cast<float>(r) - gz) * kFogCell;
                nearest = std::min(nearest, dx * dx + dz * dz);
            }
    return std::clamp((kGone - std::sqrt(nearest)) / (kGone - kClear), 0.f, 1.f);
}

void HideUnexplored(Image& out, const Map& map, const PictureKey& key) {
    if (!key.seen)
        return;
    constexpr u32 step = 4; // the edge is soft, every fourth point is enough
    const u32 w = out.width / step + 2, h = out.height / step + 2;
    std::vector<float> seen(std::size_t{w} * h);
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x)
            seen[std::size_t{y} * w + x] =
                Visible(key, map.cx + (static_cast<float>(x * step) / static_cast<float>(out.width) - .5f) * map.size,
                        map.cz + (.5f - static_cast<float>(y * step) / static_cast<float>(out.height)) * map.size);
    for (u32 y = 0; y < out.height; ++y)
        for (u32 x = 0; x < out.width; ++x) {
            const float* a = &seen[std::size_t{y / step} * w + x / step];
            const float fx = static_cast<float>(x % step) / step, fy = static_cast<float>(y % step) / step;
            const float v = (a[0] * (1 - fx) + a[1] * fx) * (1 - fy) + (a[w] * (1 - fx) + a[w + 1] * fx) * fy;
            u8& alpha = out.rgba[4 * (std::size_t{y} * out.width + x) + 3];
            alpha = static_cast<u8>(static_cast<float>(alpha) * v + .5f);
        }
}

Bounds ViewOf(const Map& map, const PictureKey& key) {
    const Bounds area{map.x0, map.z0, map.x1, map.z1};
    if (!key.seen)
        return area;
    int c0 = key.wide, c1 = -1, r0 = key.high, r1 = -1;
    for (int c = 0; c < key.wide; ++c)
        for (int r = 0; r < key.high; ++r)
            if ((*key.seen)[static_cast<std::size_t>(c * key.high + r)]) {
                c0 = std::min(c0, c);
                c1 = std::max(c1, c);
                r0 = std::min(r0, r);
                r1 = std::max(r1, r);
            }
    if (c1 < 0)
        return area;
    // One side of the view: the explored ground, at least `least` metres wide, inside the area.
    const auto side = [](int first, int last, int zero, float least, float low, float high, float& from, float& to) {
        from = static_cast<float>(first - zero) * kFogCell - kGone;
        to = static_cast<float>(last - zero) * kFogCell + kGone;
        const float more = std::max(0.f, least - (to - from)) / 2;
        from -= more;
        to += more;
        const float shift = from < low ? low - from : to > high ? high - to : 0.f;
        from = std::max(low, from + shift);
        to = std::min(high, to + shift);
    };
    Bounds b{};
    side(c0, c1, key.columns, 360.f, area.x0, area.x1, b.x0, b.x1); // any closer and the game's picture gets blurry
    side(r0, r1, key.rows, 230.f, area.z0, area.z1, b.z0, b.z1);
    return b;
}

bool PartShown(const Map& map, int index, const PictureKey& key) {
    if (index < 0 || index >= map.parts)
        return false;
    const Part& p = kPartTable[map.part + index];
    const bool hidden = static_cast<std::size_t>(index) < key.hidden.size() && key.hidden[static_cast<std::size_t>(index)];
    return !hidden && (p.season < 0 || p.season == key.season) && (p.floor == 0 || p.floor == (key.floor ? key.floor : 1));
}
} // namespace dqmdp
