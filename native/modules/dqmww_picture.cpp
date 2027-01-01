// SPDX-License-Identifier: GPL-3.0-or-later
#include "dqmww_picture.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>

namespace dqmww {
namespace {
constexpr std::string_view kDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"; // six bits each
constexpr float kClear = .72f, kGone = .84f; ///< of the brush's radius; the brush is soft, and the game shows no more than this
constexpr int kMaxReach = 99999;             ///< hundredths of a square
constexpr int kPerTile = kCells / kAcross;

struct Window { ///< the squares that can uncover something in a tile
    int x0, y0, x1, y1;
    std::size_t size() const { return static_cast<std::size_t>((x1 - x0) * (y1 - y0)); }
};
Window Around(int tile, int reach) {
    const int margin = static_cast<int>(std::ceil(static_cast<float>(reach) / 100.f * kGone)), x = tile % kAcross * kPerTile, y = tile / kAcross * kPerTile;
    return {std::max(0, x - margin), std::max(0, y - margin), std::min(kCells, x + kPerTile + margin), std::min(kCells, y + kPerTile + margin)};
}
int Hundredths(float reach) {
    return static_cast<int>(std::clamp(reach * 100.f + .5f, 0.f, static_cast<float>(kMaxReach)));
}
bool Number(std::string_view t, int high, int* out) {
    const auto r = std::from_chars(t.data(), t.data() + t.size(), *out);
    return !t.empty() && r.ec == std::errc{} && r.ptr == t.data() + t.size() && *out >= 0 && *out <= high;
}
std::size_t At(int x, int y) {
    return static_cast<std::size_t>(y * kCells + x);
}
float Clearness(float squares, float reach) { ///< at this distance from an uncovered square
    return std::clamp((kGone * reach - squares) / ((kGone - kClear) * reach), 0.f, 1.f);
}
} // namespace

std::optional<u32> BlockHeight(u32 wide, u32 high, u64 bytes) {
    if (!wide || !high || wide > 1024 || high > 1024)
        return std::nullopt;
    const u64 row = u64{(wide * 16 + 63) / 64} * 64;
    const u32 usual = high + high / 2;
    for (u32 n = usual >= 128 ? 16 : usual >= 64 ? 8 : usual >= 32 ? 4 : usual >= 16 ? 2 : 1; n; n /= 2)
        if ((high + 8 * n - 1) / (8 * n) * (8 * n) * row == bytes)
            return n;
    return std::nullopt;
}

std::optional<std::vector<u8>> Untile(std::span<const u8> in, u32 wide, u32 high, u32 block_height) {
    if (!wide || !high || !block_height || wide > 1024 || high > 1024 || block_height > 32)
        return std::nullopt;
    const u32 gobs_wide = (wide * 16 + 63) / 64, tall = 8 * block_height;
    std::vector<u8> out(std::size_t{wide} * high * 16);
    for (u32 y = 0; y < high; ++y)
        for (u32 x = 0; x < wide; ++x) {
            const u32 xb = x * 16;
            const std::size_t gob = std::size_t{y / tall} * gobs_wide * block_height + std::size_t{xb / 64} * block_height + (y % tall) / 8;
            const std::size_t from = gob * 512 + (xb % 64) / 32 * 256 + (y % 8) / 2 * 64 + (xb % 32) / 16 * 32 + (y % 2) * 16;
            if (from + 16 > in.size())
                return std::nullopt;
            std::memcpy(out.data() + (std::size_t{y} * wide + x) * 16, in.data() + from, 16);
        }
    return out;
}

std::optional<Image> DecodePicture(const Decoder& decode, std::span<const u8> tiled, u32 width, u32 height, u32 largest) {
    const u32 wide = (width + kBlock - 1) / kBlock, high = (height + kBlock - 1) / kBlock;
    const auto stack = BlockHeight(wide, high, tiled.size());
    const auto rows = stack ? Untile(tiled, wide, high, *stack) : std::nullopt;
    if (!rows || !largest)
        return std::nullopt;
    u32 f = 1;
    while (std::max(width, height) / f > largest)
        f *= 2;
    Image out{width / f, height / f, {}};
    if (f > 64 || !out.width || !out.height)
        return std::nullopt;
    out.rgba.resize(std::size_t{out.width} * out.height * 4);
    constexpr u32 strip = 32 * kBlock; // 192 rows at a time: a multiple of every f
    std::vector<u8> part;
    for (u32 y = 0; y < height; y += strip) {
        const u32 h = std::min(strip, height - y);
        part.resize(std::size_t{width} * h * 4);
        const std::size_t from = std::size_t{y / kBlock} * wide * 16, size = std::size_t{(h + kBlock - 1) / kBlock} * wide * 16;
        if (!decode(width, h, rows->data() + from, size, part.data(), part.size()))
            return std::nullopt;
        for (u32 oy = y / f; oy < std::min((y + h) / f, out.height); ++oy)
            for (u32 ox = 0; ox < out.width; ++ox) {
                u32 sum[3]{}, alpha = 0;
                for (u32 sy = oy * f - y; sy < (oy + 1) * f - y; ++sy)
                    for (u32 sx = ox * f; sx < (ox + 1) * f; ++sx) {
                        const u8* p = part.data() + 4 * (std::size_t{sy} * width + sx);
                        alpha += p[3];
                        for (int n = 0; n < 3; ++n)
                            sum[n] += u32{p[n]} * p[3];
                    }
                u8* o = out.rgba.data() + 4 * (std::size_t{oy} * out.width + ox);
                for (int n = 0; n < 3 && alpha; ++n)
                    o[n] = static_cast<u8>((sum[n] + alpha / 2) / alpha);
                o[3] = static_cast<u8>((alpha + f * f / 2) / (f * f));
            }
    }
    return out;
}

float Visible(const Cells& cells, float reach, float x, float y) {
    if (cells.size() != At(0, kCells))
        return 1.f;
    const float gx = x * kCells - .5f, gy = y * kCells - .5f, far = kGone * reach;
    const auto side = [far](float g, int* from, int* to) {
        *from = std::max(0, static_cast<int>(std::ceil(g - far)));
        *to = std::min(kCells - 1, static_cast<int>(std::floor(g + far)));
    };
    int x0, x1, y0, y1;
    side(gx, &x0, &x1);
    side(gy, &y0, &y1);
    float nearest = far * far;
    for (int r = y0; r <= y1; ++r)
        for (int c = x0; c <= x1; ++c)
            if (cells[At(c, r)]) {
                const float dx = static_cast<float>(c) - gx, dy = static_cast<float>(r) - gy;
                nearest = std::min(nearest, dx * dx + dy * dy);
            }
    return reach > 0 ? Clearness(std::sqrt(nearest), reach) : 0.f;
}

std::string WriteTile(int generation, int tile, float reach, const Cells& cells) {
    std::string t = std::to_string(generation) + '/' + std::to_string(tile);
    if (cells.size() != At(0, kCells))
        return t;
    const int r = Hundredths(reach);
    const Window w = Around(tile, r);
    t += '/' + std::to_string(r) + '/';
    int v = 0, n = 0;
    for (int y = w.y0; y < w.y1; ++y)
        for (int x = w.x0; x < w.x1; ++x) {
            v = v * 2 + cells[At(x, y)];
            if (++n == 6) {
                t += kDigits[static_cast<std::size_t>(v)];
                v = n = 0;
            }
        }
    if (n)
        t += kDigits[static_cast<std::size_t>(v << (6 - n))];
    return t;
}

std::optional<TileKey> ReadTile(std::string_view t) {
    std::vector<std::string_view> part;
    for (std::size_t from = 0; from <= t.size();) {
        const std::size_t to = std::min(t.find('/', from), t.size());
        part.push_back(t.substr(from, to - from));
        from = to + 1;
    }
    TileKey k;
    if ((part.size() != 2 && part.size() != 4) || !Number(part[0], 2147483647, &k.generation) || !Number(part[1], kTiles - 1, &k.tile))
        return std::nullopt;
    if (part.size() == 2)
        return k;
    int r = 0;
    if (!Number(part[2], kMaxReach, &r))
        return std::nullopt;
    const Window w = Around(k.tile, r);
    if (part[3].size() != (w.size() + 5) / 6)
        return std::nullopt;
    k.reach = static_cast<float>(r) / 100.f;
    k.cells.assign(At(0, kCells), false);
    std::size_t i = 0;
    for (int y = w.y0; y < w.y1; ++y)
        for (int x = w.x0; x < w.x1; ++x, ++i) {
            const std::size_t v = kDigits.find(part[3][i / 6]);
            if (v == kDigits.npos)
                return std::nullopt;
            k.cells[At(x, y)] = v >> (5 - i % 6) & 1;
        }
    return k;
}

bool TileSeen(int tile, float reach, const Cells& cells) {
    if (cells.size() != At(0, kCells))
        return true;
    const Window w = Around(tile, Hundredths(reach));
    for (int y = w.y0; y < w.y1; ++y)
        for (int x = w.x0; x < w.x1; ++x)
            if (cells[At(x, y)])
                return true;
    return false;
}

Image CutTile(const Image& m, const TileKey& k) {
    const u32 column = static_cast<u32>(k.tile % kAcross), row = static_cast<u32>(k.tile / kAcross);
    const u32 x0 = m.width * column / kAcross, x1 = m.width * (column + 1) / kAcross, y0 = m.height * row / kAcross, y1 = m.height * (row + 1) / kAcross;
    Image out{x1 - x0, y1 - y0, std::vector<u8>(std::size_t{x1 - x0} * (y1 - y0) * 4)};
    for (u32 y = y0; y < y1; ++y)
        std::memcpy(out.rgba.data() + std::size_t{y - y0} * out.width * 4, m.rgba.data() + 4 * (std::size_t{y} * m.width + x0), std::size_t{out.width} * 4);
    if (k.cells.empty())
        return out;
    // How clear it is at every fourth pixel of the whole picture (the edge is soft), so neighbouring tiles agree along their seam.
    constexpr u32 step = 4;
    const u32 gx = x0 / step, gy = y0 / step, w = x1 / step + 2 - gx, h = y1 / step + 2 - gy;
    std::vector<float> clear(std::size_t{w} * h);
    const float sx = static_cast<float>(m.width) / kCells, sy = static_cast<float>(m.height) / kCells, far = kGone * k.reach;
    for (int r = 0; r < kCells; ++r)
        for (int c = 0; c < kCells; ++c) {
            if (!k.cells[At(c, r)])
                continue;
            const float cx = (static_cast<float>(c) + .5f) * sx / step - static_cast<float>(gx), cy = (static_cast<float>(r) + .5f) * sy / step - static_cast<float>(gy);
            const float rx = far * sx / step, ry = far * sy / step;
            const auto clip = [](float v, u32 most) { return static_cast<u32>(std::clamp(v, 0.f, static_cast<float>(most))); };
            for (u32 y = clip(std::ceil(cy - ry), h); y < clip(std::floor(cy + ry) + 1, h); ++y)
                for (u32 x = clip(std::ceil(cx - rx), w); x < clip(std::floor(cx + rx) + 1, w); ++x) {
                    float& v = clear[std::size_t{y} * w + x];
                    if (v < 1.f)
                        v = std::max(v, Clearness(std::hypot((static_cast<float>(x) - cx) * step / sx, (static_cast<float>(y) - cy) * step / sy), k.reach));
                }
        }
    for (u32 y = 0; y < out.height; ++y)
        for (u32 x = 0; x < out.width; ++x) {
            const float px = (static_cast<float>(x0 + x) + .5f) / step - static_cast<float>(gx), py = (static_cast<float>(y0 + y) + .5f) / step - static_cast<float>(gy);
            const u32 ix = static_cast<u32>(px), iy = static_cast<u32>(py);
            const float fx = px - static_cast<float>(ix), fy = py - static_cast<float>(iy);
            const float* a = &clear[std::size_t{iy} * w + ix];
            const float v = (a[0] * (1 - fx) + a[1] * fx) * (1 - fy) + (a[w] * (1 - fx) + a[w + 1] * fx) * fy;
            u8* p = &out.rgba[4 * (std::size_t{y} * out.width + x)];
            p[3] = static_cast<u8>(static_cast<float>(p[3]) * v + .5f);
            if (!p[3])
                p[0] = p[1] = p[2] = 0;
        }
    return out;
}

Box ContentOf(const Image& m) {
    u32 x0 = m.width, x1 = 0, y0 = m.height, y1 = 0;
    for (u32 y = 0; y < m.height; ++y)
        for (u32 x = 0; x < m.width; ++x)
            if (m.rgba[4 * (std::size_t{y} * m.width + x) + 3] > 40) {
                x0 = std::min(x0, x);
                x1 = std::max(x1, x + 1);
                y0 = std::min(y0, y);
                y1 = std::max(y1, y + 1);
            }
    if (x0 >= x1 || y0 >= y1)
        return {};
    const float w = static_cast<float>(m.width), h = static_cast<float>(m.height);
    return {static_cast<float>(x0) / w, static_cast<float>(y0) / h, static_cast<float>(x1) / w, static_cast<float>(y1) / h};
}

Box ViewOf(const Cells& cells, float reach, const Box& content) {
    if (cells.size() != At(0, kCells))
        return content;
    int c0 = kCells, c1 = -1, r0 = kCells, r1 = -1;
    for (int r = 0; r < kCells; ++r)
        for (int c = 0; c < kCells; ++c)
            if (cells[At(c, r)]) {
                c0 = std::min(c0, c);
                c1 = std::max(c1, c);
                r0 = std::min(r0, r);
                r1 = std::max(r1, r);
            }
    if (c1 < 0)
        return content;
    // One side of the view: the uncovered ground, at least `least` wide, inside what is drawn.
    const auto side = [reach](int first, int last, float least, float low, float high, float& from, float& to) {
        from = (static_cast<float>(first) + .5f - kGone * reach) / kCells;
        to = (static_cast<float>(last) + .5f + kGone * reach) / kCells;
        const float more = std::max(0.f, least - (to - from)) / 2;
        from -= more;
        to += more;
        const float shift = from < low ? low - from : to > high ? high - to : 0.f;
        from = std::max(low, from + shift);
        to = std::min(high, to + shift);
    };
    Box b;
    side(c0, c1, .32f, content.x0, content.x1, b.x0, b.x1); // any closer and the game's picture gets blurry
    side(r0, r1, .205f, content.y0, content.y1, b.y0, b.y1);
    return b;
}
} // namespace dqmww
