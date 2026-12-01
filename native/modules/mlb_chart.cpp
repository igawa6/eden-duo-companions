// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_chart.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <queue>
#include <unordered_map>
#include <utility>

namespace MlbChart {
namespace {

// a cubic Hermite span, as Unreal's splines interpolate (tangents per span)
Vec2 Hermite(Vec2 p0, Vec2 m0, Vec2 p1, Vec2 m1, float t) {
    const float t2 = t * t, t3 = t2 * t;
    const float h00 = 2 * t3 - 3 * t2 + 1, h10 = t3 - 2 * t2 + t, h01 = -2 * t3 + 3 * t2, h11 = t3 - t2;
    return {h00 * p0[0] + h10 * m0[0] + h01 * p1[0] + h11 * m1[0], h00 * p0[1] + h10 * m0[1] + h01 * p1[1] + h11 * m1[1]};
}

// as the game's chart draws them (colours sampled from the game's chart, sizes in px of a 2048 px chart): currents are
// deep blue bands with light wave marks, a hop between two neighbouring currents is a navy double arrow, a long
// crossing between seas a thin light line
constexpr MlbArt::Rgba Band{6, 70, 212}, Wave{70, 150, 236}, Hop{0, 4, 122}, Crossing{120, 214, 255};
// a current found but not sailable yet is a faded band, the stretches the ship has sailed light cyan, a connection
// not usable yet grey
constexpr MlbArt::Rgba Unavailable{28, 103, 190}, Sailed{0, 180, 218}, Unusable{126, 122, 142};
constexpr float BandWidth = 6, WaveEvery = 150, WaveSize = 2.2f, HopWidth = 2.6f, HeadLength = 5, HeadWidth = 6.5f, CrossingWidth = 1.6f;
// off the paper: the game's dark sea around its chart
constexpr MlbArt::Rgba Off{0, 4, 80};
// the sea's wave tile repeats every SeaTile world units, its marks a faint white
constexpr float SeaTile = 84, SeaWaveAlpha = 0.12f, SeaWaveCut = 0.45f;
// a band's edges waver a little, like the game's brush-drawn currents: two strokes whose middles drift apart
constexpr float Waver = 0.85f, WaverStep = 1.5f;

// the wave tile (a mask) laid over the whole picture, sampled smoothly
void SeaWaves(MlbArt::Image& out, const MlbArt::Image& tile, float tile_px) {
    if (!tile.w || !tile.h || tile_px < 2)
        return;
    const auto mask = [&](int x, int y) {
        return tile.rgba[(static_cast<std::size_t>(y % tile.h) * tile.w + static_cast<std::size_t>(x % tile.w)) * 4];
    };
    const float k = static_cast<float>(tile.w) / tile_px;
    for (std::uint32_t y = 0; y < out.h; ++y) {
        const float ty = y * k;
        const int y0 = static_cast<int>(ty);
        const float fy = ty - y0;
        for (std::uint32_t x = 0; x < out.w; ++x) {
            const float tx = x * k;
            const int x0 = static_cast<int>(tx);
            const float fx = tx - x0;
            // the mask's thin core only, so the marks stay fine lines
            const float v = ((mask(x0, y0) * (1 - fx) + mask(x0 + 1, y0) * fx) * (1 - fy) +
                             (mask(x0, y0 + 1) * (1 - fx) + mask(x0 + 1, y0 + 1) * fx) * fy) / 255;
            const float m = std::clamp((v - SeaWaveCut) / (1 - SeaWaveCut), 0.0f, 1.0f) * SeaWaveAlpha;
            std::uint8_t* p = &out.rgba[(static_cast<std::size_t>(y) * out.w + x) * 4];
            for (int c = 0; c < 3; ++c)
                p[c] = static_cast<std::uint8_t>(std::lround(p[c] + (255 - p[c]) * m));
        }
    }
}

// a polyline with points every `step` px, nudged sideways by a slow wobble of `amp` px (seeded by `seed`), closed again
// when `closed`
std::vector<MlbArt::Point> Wobbled(const std::vector<MlbArt::Point>& pts, float step, float amp, float seed, bool closed) {
    std::vector<MlbArt::Point> out;
    float run = 0;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const MlbArt::Point a = pts[i - 1], b = pts[i];
        const float len = std::hypot(b.x - a.x, b.y - a.y);
        if (len <= 0)
            continue;
        const float nx = -(b.y - a.y) / len, ny = (b.x - a.x) / len;
        for (float d = 0; d < len; d += step, run += step) {
            // a slow swell that comes and goes, with a quicker ripple over it
            const float t = d / len, off = amp * (0.7f * std::sin(run * 0.21f + seed) * std::sin(run * 0.053f + seed * 1.7f) +
                                                  0.3f * std::sin(run * 0.57f + seed * 2.3f));
            out.push_back({a.x + (b.x - a.x) * t + nx * off, a.y + (b.y - a.y) * t + ny * off});
        }
    }
    if (!out.empty())
        out.push_back(closed ? out.front() : pts.back());
    return out;
}

float Length(const std::vector<Vec2>& pts) {
    float total = 0;
    for (std::size_t i = 1; i < pts.size(); ++i)
        total += std::hypot(pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1]);
    return total;
}

// the part of a polyline from `a` to `b` world units along it (a < b)
std::vector<Vec2> Slice(const std::vector<Vec2>& pts, float a, float b) {
    std::vector<Vec2> out;
    float run = 0;
    for (std::size_t i = 1; i < pts.size() && run < b; ++i) {
        const float len = std::hypot(pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1]);
        const auto at = [&](float d) {
            const float t = len > 0 ? (d - run) / len : 0;
            return Vec2{pts[i - 1][0] + (pts[i][0] - pts[i - 1][0]) * t, pts[i - 1][1] + (pts[i][1] - pts[i - 1][1]) * t};
        };
        if (run + len > a) {
            if (out.empty())
                out.push_back(at(std::max(a, run)));
            out.push_back(at(std::min(b, run + len)));
        }
        run += len;
    }
    return out;
}

// a current's sailed stretches as sorted, merged, non-wrapping spans of [0, total], and the spans between them
std::pair<std::vector<std::array<float, 2>>, std::vector<std::array<float, 2>>> Stretches(const std::vector<std::array<float, 2>>& sailed, float total) {
    std::vector<std::array<float, 2>> spans;
    for (auto [a, b] : sailed) {
        a = std::clamp(a, 0.0f, total), b = std::clamp(b, 0.0f, total);
        if (b >= a)
            spans.push_back({a, b});
        else
            spans.push_back({a, total}), spans.push_back({0, b});
    }
    std::sort(spans.begin(), spans.end());
    std::vector<std::array<float, 2>> merged, rest;
    for (const auto& s : spans)
        if (s[1] > s[0]) {
            if (!merged.empty() && s[0] <= merged.back()[1])
                merged.back()[1] = std::max(merged.back()[1], s[1]);
            else
                merged.push_back(s);
        }
    float at = 0;
    for (const auto& s : merged) {
        if (s[0] > at)
            rest.push_back({at, s[0]});
        at = s[1];
    }
    if (at < total)
        rest.push_back({at, total});
    return {merged, rest};
}

// the paper's alpha is a mask for the game's material, not a see-through (made opaque before scaling, which weighs
// colours by alpha)
MlbArt::Image Paper(const MlbArt::Image& paper, std::uint32_t w, std::uint32_t h) {
    MlbArt::Image opaque = paper;
    for (std::size_t i = 3; i < opaque.rgba.size(); i += 4)
        opaque.rgba[i] = 255;
    return MlbArt::Scale(opaque, w, h);
}

// the paper's soft outer edge: off the paper, the game's dark sea around its chart
void Edge(MlbArt::Image& out, const MlbArt::Image* edge) {
    if (!edge || !edge->w || !edge->h)
        return;
    const MlbArt::Image m = MlbArt::Scale(*edge, out.w, out.h);
    for (std::size_t i = 0; i + 3 < out.rgba.size(); i += 4) {
        const int k = m.rgba[i];
        out.rgba[i] = static_cast<std::uint8_t>((out.rgba[i] * (255 - k) + Off.r * k) / 255);
        out.rgba[i + 1] = static_cast<std::uint8_t>((out.rgba[i + 1] * (255 - k) + Off.g * k) / 255);
        out.rgba[i + 2] = static_cast<std::uint8_t>((out.rgba[i + 2] * (255 - k) + Off.b * k) / 255);
    }
}

// the explored mask at texel coordinates (texel middles at whole numbers), smoothly; off it, unexplored
float MaskAt(std::span<const std::uint8_t> mask, float u, float v) {
    const int u0 = static_cast<int>(std::floor(u)), v0 = static_cast<int>(std::floor(v));
    const float fu = u - u0, fv = v - v0;
    const auto at = [&](int x, int y) -> float {
        return x < 0 || y < 0 || x >= MaskSide || y >= MaskSide ? 255.0f : mask[static_cast<std::size_t>(y) * MaskSide + x];
    };
    return (at(u0, v0) * (1 - fu) + at(u0 + 1, v0) * fu) * (1 - fv) + (at(u0, v0 + 1) * (1 - fu) + at(u0 + 1, v0 + 1) * fu) * fv;
}
// a world point's texel coordinates in the mask
float MaskU(float y) {
    return MaskSide / 2.0f + y * MaskSide / MaskSpan - 0.5f;
}
float MaskV(float x) {
    return MaskSide / 2.0f - x * MaskSide / MaskSpan - 0.5f;
}

float Linear(std::uint8_t c) {
    const float s = c / 255.0f;
    return s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
}
std::uint8_t Srgb(float l) {
    const float s = l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1 / 2.4f) - 0.055f;
    return static_cast<std::uint8_t>(std::lround(std::clamp(s, 0.0f, 1.0f) * 255));
}

} // namespace

std::vector<Vec2> Sampled(const MlbTables::DriftLine& line, int per_span) {
    const std::size_t n = line.points.size();
    std::vector<Vec2> out;
    if (n < 2 || line.arrive.size() != n || line.leave.size() != n)
        return out;
    for (std::size_t i = 0; i < n; ++i) {
        if (i >= line.types.size() || line.types[i] == 0) {
            out.push_back(line.points[i]);
            continue;
        }
        for (int k = 0; k < per_span; ++k)
            out.push_back(Hermite(line.points[i], line.leave[i], line.points[(i + 1) % n], line.arrive[(i + 1) % n],
                                  static_cast<float>(k) / static_cast<float>(per_span)));
    }
    out.push_back(out.front());
    return out;
}

Vec2 AtDistance(const MlbTables::DriftLine& line, float distance) {
    const auto pts = Sampled(line, 64);
    float run = 0;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const float step = std::hypot(pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1]);
        if (step > 0 && run + step >= distance) {
            const float t = (distance - run) / step;
            return {pts[i - 1][0] + (pts[i][0] - pts[i - 1][0]) * t, pts[i - 1][1] + (pts[i][1] - pts[i - 1][1]) * t};
        }
        run += step;
    }
    return pts.empty() ? Vec2{} : pts.back();
}

float LevelWidth(int level, float w, float h) {
    if (level <= 1)
        return std::max(SeasWidth + WideMargin, (SeasHeight + WideMargin) * w / h);
    return LevelWidths[std::min(level, Levels) - 2];
}

Vec2 ToChart(Vec2 world, float w, float h) {
    return {(world[1] - WorldY0) / (WorldY1 - WorldY0) * w, (WorldX1 - world[0]) / (WorldX1 - WorldX0) * h};
}

MlbArt::Image Lit(const MlbArt::Image& paper, const MlbArt::Image* waves, const MlbArt::Image* edge, std::uint32_t w, std::uint32_t h) {
    MlbArt::Image out = Paper(paper, w, h);
    if (waves)
        SeaWaves(out, *waves, SeaTile * static_cast<float>(w) / (WorldY1 - WorldY0));
    Edge(out, edge);
    return out;
}

void Currents(MlbArt::Image& chart, const Data& data, const State& state) {
    const auto line_of = [&](const std::string& label) { return state.line ? state.line(label) : Line{}; };
    MlbArt::Canvas canvas(chart.w, chart.h, 1, 2);
    const float fw = static_cast<float>(chart.w), fh = static_cast<float>(chart.h), unit = fw / 2048;
    const auto onto = [&](const std::vector<Vec2>& world) {
        std::vector<MlbArt::Point> out;
        out.reserve(world.size());
        for (const Vec2& p : world) {
            const Vec2 c = ToChart(p, fw, fh);
            out.push_back({c[0], c[1]});
        }
        return out;
    };
    const float world_px = fw / (WorldY1 - WorldY0);
    // a stretch of current: the band, with upright wave marks along it where it is sailable and not sailed yet
    float seed = 0;
    const auto band = [&](const std::vector<MlbArt::Point>& pts, MlbArt::Rgba colour, bool closed, bool marks) {
        seed += 1.37f;
        for (const float s : {seed, seed + 4.1f})
            canvas.Stroke(Wobbled(pts, WaverStep * unit, Waver * unit, s, closed), (BandWidth - Waver) * unit, colour, closed);
        if (!marks)
            return;
        float run = WaveEvery * world_px / 2;
        for (std::size_t i = 1; i < pts.size(); ++i) {
            const MlbArt::Point a = pts[i - 1], b = pts[i];
            const float len = std::hypot(b.x - a.x, b.y - a.y);
            for (; run < len; run += WaveEvery * world_px) {
                const float t = run / len, x = a.x + (b.x - a.x) * t, y = a.y + (b.y - a.y) * t, d = WaveSize * unit;
                const MlbArt::Point mark[]{{x - d, y + d * 0.6f}, {x, y - d * 0.4f}, {x + d, y + d * 0.6f}};
                canvas.Stroke(mark, 0.8f * unit, Wave);
            }
            run -= len;
        }
    };
    // a hop: an arrow with a head at both ends
    const auto hop = [&](MlbArt::Point a, MlbArt::Point b, MlbArt::Rgba colour) {
        const float len = std::hypot(b.x - a.x, b.y - a.y);
        if (len < 1)
            return;
        const float dx = (b.x - a.x) / len, dy = (b.y - a.y) / len, hl = HeadLength * unit, hw = HeadWidth * unit / 2;
        const MlbArt::Point shaft[]{{a.x + dx * hl, a.y + dy * hl}, {b.x - dx * hl, b.y - dy * hl}};
        canvas.Stroke(shaft, HopWidth * unit, colour);
        for (const auto& [tip, dir] : {std::pair{b, 1.0f}, std::pair{a, -1.0f}}) {
            const MlbArt::Point base{tip.x - dx * dir * hl, tip.y - dy * dir * hl};
            const MlbArt::Point head[]{tip, {base.x - dy * hw, base.y + dx * hw}, {base.x + dy * hw, base.y - dx * hw}};
            canvas.Fill(head, colour, colour);
        }
    };
    for (const auto& line : data.lines) {
        const Line l = line_of(line.label);
        if (l.look == Look::Hidden)
            continue;
        const std::vector<Vec2> loop = Sampled(line);
        if (l.look == Look::Unavailable || l.all_sailed || l.sailed.empty()) {
            band(onto(loop), l.look == Look::Unavailable ? Unavailable : l.all_sailed ? Sailed : Band, true, l.look == Look::Open && !l.all_sailed);
            continue;
        }
        const auto [sailed, rest] = Stretches(l.sailed, Length(loop));
        for (const auto& [a, b] : rest)
            band(onto(Slice(loop, a, b)), Band, false, true);
        for (const auto& [a, b] : sailed)
            band(onto(Slice(loop, a, b)), Sailed, false, false);
    }
    const auto sailable = [&](const std::string& label) { return line_of(label).look == Look::Open; };
    for (const auto& c : data.connects) {
        // a pair (A and B, the two ways) is drawn once
        if (!c.pair.empty() && c.pair < c.label && std::any_of(data.connects.begin(), data.connects.end(), [&](const auto& o) { return o.label == c.pair; }))
            continue;
        const Link link = state.link ? state.link(c.label) : sailable(c.from) && sailable(c.to) ? Link::Open : Link::Hidden;
        const auto from = std::find_if(data.lines.begin(), data.lines.end(), [&](const auto& l) { return l.label == c.from; });
        const auto to = std::find_if(data.lines.begin(), data.lines.end(), [&](const auto& l) { return l.label == c.to; });
        if (link == Link::Hidden || from == data.lines.end() || to == data.lines.end())
            continue;
        const auto ends = onto({AtDistance(*from, c.from_distance), AtDistance(*to, c.to_distance)});
        if (c.duration > 0)
            canvas.Stroke(ends, CrossingWidth * unit, link == Link::Open ? Crossing : Unusable);
        else
            hop(ends[0], ends[1], link == Link::Open ? Hop : Unusable);
    }
    MlbArt::Blit(chart, canvas.Finish(), 0, 0);
}

MlbArt::Image Dark(const MlbArt::Image& paper, const MlbArt::Image* edge, std::uint32_t w, std::uint32_t h) {
    MlbArt::Image out = Paper(paper, w, h);
    Edge(out, edge);
    return out;
}

float Explored(std::span<const std::uint8_t> mask, Vec2 world) {
    if (mask.size() < static_cast<std::size_t>(MaskSide) * MaskSide)
        return 1;
    return 1 - MaskAt(mask, MaskU(world[1]), MaskV(world[0])) / 255;
}

MlbArt::Image Explore(const MlbArt::Image& lit, const MlbArt::Image& dark, std::span<const std::uint8_t> mask) {
    if (mask.size() < static_cast<std::size_t>(MaskSide) * MaskSide || dark.w != lit.w || dark.h != lit.h)
        return lit;
    MlbArt::Image out = lit;
    std::vector<float> us(lit.w);
    for (std::uint32_t x = 0; x < lit.w; ++x)
        us[x] = MaskU(WorldY0 + (x + 0.5f) / lit.w * (WorldY1 - WorldY0));
    for (std::uint32_t y = 0; y < lit.h; ++y) {
        const float v = MaskV(WorldX1 - (y + 0.5f) / lit.h * (WorldX1 - WorldX0));
        for (std::uint32_t x = 0; x < lit.w; ++x) {
            const float e = 1 - MaskAt(mask, us[x], v) / 255;
            if (e >= 1)
                continue;
            const std::size_t i = (static_cast<std::size_t>(y) * lit.w + x) * 4;
            for (int c = 0; c < 3; ++c)
                out.rgba[i + c] = e <= 0 ? dark.rgba[i + c] : Srgb(Linear(dark.rgba[i + c]) * (1 - e) + Linear(lit.rgba[i + c]) * e);
        }
    }
    return out;
}

namespace {

// the chart actors' pictures (under Resources/UI/) and sizes in world units, from the game's class defaults and tables
constexpr std::string_view ReefArt = "NauticalChart/Textures/UiTX_NauticalChart_Icon_RockReef"; // 128 px cells, 8 across
constexpr std::string_view IslandArt = "Common/Textures/UiTX_Icon_Island_Large";                 // 280 px cells, 4 across
constexpr std::string_view PinArt = "NauticalChart/Textures/UiTX_Tmp_MistSurvey";
constexpr std::uint32_t ReefCell = 128, ReefCells = 8, IslandCell = 280, IslandCells = 4;
// an island not known in detail (UnknownTexID: the black "?")
constexpr std::uint32_t UnknownIsland = 6;
constexpr float IslandSize = 300, HintSize = 200, PinSize = 200;
// billboards (islands, hints, the ship) stand up off the sea: their picture's middle sits this much of its size above
// their place, and the level 1 overview shows them this much bigger
constexpr float IslandLift = 0.15f, WideScale = 2.5f;
// the name boards: SizeScale 3 and 7 (100 unit planes) tall, as wide as their pictures' shape
constexpr float SeaNameHeight = 300, WorldNameHeight = 700;
// EDriftObjectType: drifting and small islands; EDriftIslandStatus: shown, known in detail
constexpr std::uint8_t DriftIslandType = 0, SmallIslandType = 1;
constexpr int Shown = 3, Detailed = 4;
// an island shows where the sea is at least this explored
constexpr float SeenExplored = 0.5f;
// the name boards' tints over the chart: dark sea-blue letters in a pale rim, and the world's mid-blue letters in a
// light rim (DrMi_WorldName)
constexpr MlbArt::Rgba SeaFill{20, 60, 150, 220}, SeaRim{170, 215, 255, 200}, WorldFill{56, 107, 160, 166}, WorldRim{116, 177, 228, 128};

// the sea name textures' language suffix for the module's language (the title logo's)
std::string SeaNameSuffix(std::string_view lang) {
    static const std::pair<std::string_view, std::string_view> names[]{
        {"euen", "engb"}, {"usen", "enus"}, {"eufr", "fr"}, {"usfr", "frca"}, {"eues", "es"}, {"ussp", "es419"},
        {"uspt", "ptbr"}, {"cn", "zhcn"}, {"tw", "zhtw"}};
    for (const auto& [from, to] : names)
        if (lang == from)
            return std::string{to};
    return std::string{lang};
}

std::array<std::uint32_t, 4> Cell(std::uint32_t n, std::uint32_t size, std::uint32_t across) {
    return {n % across * size, n / across * size, size, size};
}

} // namespace

std::vector<Mark> Marks(const Data& data, const State& state, int level, std::string_view lang) {
    std::vector<Mark> out;
    const float wide = level <= 1 ? WideScale : 1;
    const auto status = [&](const std::string& label) { return state.status ? state.status(label) : -1; };
    const auto flag = [&](const std::string& name) { return name.empty() || name == "None" || (state.flag && state.flag(name)); };
    const auto unset = [&](const std::string& name) { return name.empty() || name == "None" || !state.flag || !state.flag(name); };
    // the landmark reefs: flat on the sea at every level, a silhouette until known in detail
    for (const auto& u : data.uniques) {
        const auto place = std::find_if(data.islands.begin(), data.islands.end(), [&](const auto& i) { return i.label == u.label; });
        const int s = status(u.label);
        if (place == data.islands.end() || s < 0 || u.size <= 0)
            continue;
        const std::uint32_t cell = static_cast<std::uint32_t>(u.icon) + (s >= Detailed ? 0 : 1);
        out.push_back({std::string{ReefArt}, Cell(cell, ReefCell, ReefCells), {place->at[0] + u.offset[0], place->at[1] + u.offset[1]}, u.size,
                       u.size, 1, Tint::None, Kind::Reef});
    }
    // the islands on the sea (one linked to the ship is gone from the save's list): the "?" until known in detail, then
    // their own picture; unseen where the sea is unexplored (the game fades them in with the explored sea)
    for (const auto& i : data.islands) {
        const int s = status(i.label);
        if ((i.type != DriftIslandType && i.type != SmallIslandType) || s < Shown)
            continue;
        const Vec2 at = state.place ? state.place(i.label).value_or(i.at) : i.at;
        const auto [cell, own] = s >= Detailed && state.island ? state.island(i.label) : std::pair<int, float>{-1, 0};
        if ((s >= Detailed && cell < 0) || Explored(state.mask, at) < SeenExplored)
            continue;
        const float size = (s >= Detailed && own > 0 ? own : IslandSize) * wide;
        out.push_back({std::string{IslandArt}, Cell(s >= Detailed ? static_cast<std::uint32_t>(cell) : UnknownIsland, IslandCell, IslandCells),
                       {at[0] + IslandLift * size, at[1]}, size, size, 1, Tint::None, Kind::Island});
    }
    // the hint icons: an island hinted at and the lighthouse pin, until that island is found
    const auto hinted = [&](const MlbTables::DriftIcon& icon) {
        const int s = status(icon.island);
        return flag(icon.valid) && unset(icon.invalid) && (icon.island.empty() || icon.island == "None" || (s >= 0 && s < Shown));
    };
    for (const auto& icon : data.icons) {
        if (icon.kind == "NauticalChart3DIconIsland_C" && hinted(icon) && !icon.numbers.empty()) {
            const float size = HintSize * wide;
            out.push_back({std::string{IslandArt}, Cell(static_cast<std::uint32_t>(icon.numbers[0]), IslandCell, IslandCells),
                           {icon.at[0] + IslandLift * size, icon.at[1]}, size, size, 1, Tint::None, Kind::Pin});
        } else if (icon.kind == "NauticalChart3DIconLightHouseHint_C" && hinted(icon)) {
            out.push_back({std::string{PinArt}, {}, icon.at, PinSize * wide, PinSize * wide, 1, Tint::None, Kind::Pin});
        }
    }
    // the name boards: the seas' once opened, the world's in the overview
    for (const auto& icon : data.icons) {
        if (icon.kind == "NauticalChart3DIconSeaAreaBoard_C" && flag(icon.valid) && unset(icon.invalid) && !icon.strings.empty() &&
            icon.strings[0].starts_with("NauticalChart_SeaName_"))
            out.push_back({"NauticalChart/Textures/UiTX_SeaAreaName_" + icon.strings[0].substr(22) + "_" + SeaNameSuffix(lang), {}, icon.at, 0,
                           SeaNameHeight, 1, Tint::SeaName, Kind::Board});
        else if (icon.kind == "NauticalChart3DIconWorldNameBoard_C" && level <= 1)
            out.push_back({"NauticalChart/Textures/UiTX_NauticalChart_ConnectalLand_" + std::string{lang}, {}, icon.at, 0, WorldNameHeight, 1,
                           Tint::WorldName, Kind::Board});
    }
    return out;
}

MlbArt::Image Tinted(const MlbArt::Image& picture, Tint tint) {
    if (tint == Tint::None)
        return picture;
    const MlbArt::Rgba fill = tint == Tint::SeaName ? SeaFill : WorldFill, rim = tint == Tint::SeaName ? SeaRim : WorldRim;
    MlbArt::Image out = picture;
    for (std::size_t i = 0; i + 3 < out.rgba.size(); i += 4) {
        // the mask: black around, a grey rim, white letters
        const int l = picture.rgba[i];
        const float t = std::clamp((l - 128) / 127.0f, 0.0f, 1.0f);
        const auto mix = [&](std::uint8_t a, std::uint8_t b) { return static_cast<std::uint8_t>(std::lround(a + (b - a) * t)); };
        out.rgba[i] = mix(rim.r, fill.r);
        out.rgba[i + 1] = mix(rim.g, fill.g);
        out.rgba[i + 2] = mix(rim.b, fill.b);
        out.rgba[i + 3] = static_cast<std::uint8_t>(std::min(l * 2, 255) * mix(rim.a, fill.a) / 255);
    }
    return out;
}

namespace {

// the nearest point to `p` on the polyline `pts`: its distance from `p` and how far along the polyline it lies
std::pair<float, float> Nearest(const std::vector<Vec2>& pts, Vec2 p) {
    float best = std::numeric_limits<float>::max(), along = 0, run = 0;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const float dx = pts[i][0] - pts[i - 1][0], dy = pts[i][1] - pts[i - 1][1], len2 = dx * dx + dy * dy;
        const float t = len2 > 0 ? std::clamp(((p[0] - pts[i - 1][0]) * dx + (p[1] - pts[i - 1][1]) * dy) / len2, 0.0f, 1.0f) : 0;
        const float d = std::hypot(pts[i - 1][0] + dx * t - p[0], pts[i - 1][1] + dy * t - p[1]);
        if (d < best)
            best = d, along = run + t * std::sqrt(len2);
        run += std::sqrt(len2);
    }
    return {best, along};
}

// a closed loop holds the point (even-odd)
bool Holds(const std::vector<Vec2>& loop, Vec2 p) {
    bool in = false;
    for (std::size_t i = 0, j = loop.size() - 1; i < loop.size(); j = i++)
        if ((loop[i][1] > p[1]) != (loop[j][1] > p[1]) &&
            p[0] < (loop[j][0] - loop[i][0]) * (p[1] - loop[i][1]) / (loop[j][1] - loop[i][1]) + loop[i][0])
            in = !in;
    return in;
}

// the stretch of a loop from `a` forward to `b` (through its first point when `b` comes before `a`)
void Forward(const std::vector<Vec2>& loop, float total, float a, float b, std::vector<Vec2>& out) {
    const auto add = [&](float x, float y) {
        for (const Vec2& p : Slice(loop, x, y))
            if (out.empty() || out.back() != p)
                out.push_back(p);
    };
    if (b >= a)
        add(a, b);
    else
        add(a, total), add(0, b);
}

} // namespace

float DistanceAlong(const MlbTables::DriftLine& line, Vec2 world) {
    return Nearest(Sampled(line), world).second;
}

std::string LineAt(const Data& data, const State& state, Vec2 world, float reach) {
    std::string best;
    float nearest = std::numeric_limits<float>::max();
    for (const auto& line : data.lines) {
        if (state.line && state.line(line.label).look == Look::Hidden)
            continue;
        const std::vector<Vec2> loop = Sampled(line);
        if (loop.size() < 2)
            continue;
        const float d = Nearest(loop, world).first;
        if ((d <= reach || (loop.size() > 3 && Holds(loop, world))) && d < nearest)
            nearest = d, best = line.label;
    }
    return best;
}

std::vector<Vec2> Route(const Data& data, const State& state, std::string_view from, float at, std::string_view to,
                        const std::vector<std::string>* connects) {
    std::vector<Vec2> out;
    const auto line_of = [&](std::string_view label) -> const MlbTables::DriftLine* {
        const auto it = std::find_if(data.lines.begin(), data.lines.end(), [&](const auto& l) { return l.label == label; });
        return it == data.lines.end() ? nullptr : &*it;
    };
    const MlbTables::DriftLine* start = line_of(from);
    if (!start || from == to)
        return out;
    struct Loop {
        std::vector<Vec2> pts;
        float total{};
    };
    std::unordered_map<const MlbTables::DriftLine*, Loop> loops;
    const auto loop_of = [&](const MlbTables::DriftLine* l) -> const Loop& {
        auto it = loops.find(l);
        if (it == loops.end()) {
            Loop lp{Sampled(*l)};
            lp.total = Length(lp.pts);
            it = loops.emplace(l, std::move(lp)).first;
        }
        return it->second;
    };
    const auto usable = [&](const MlbTables::DriftConnect& c) {
        return !state.link || state.link(c.label) == Link::Open;
    };
    // the connections taken, in order
    std::vector<const MlbTables::DriftConnect*> taken;
    if (connects) {
        for (const std::string& label : *connects) {
            const auto c = std::find_if(data.connects.begin(), data.connects.end(),
                                        [&](const auto& x) { return std::equal(x.label.begin(), x.label.end(), label.begin(), label.end(),
                                                                               [](char a, char b) { return std::tolower(a) == std::tolower(b); }); });
            if (c == data.connects.end())
                return out;
            taken.push_back(&*c);
        }
    } else {
        // shortest by world units sailed: each connection reached from the ship's place
        const std::size_t n = data.connects.size();
        std::vector<float> cost(n, std::numeric_limits<float>::max());
        std::vector<int> prev(n, -1);
        using Item = std::pair<float, int>;
        std::priority_queue<Item, std::vector<Item>, std::greater<>> open;
        const auto relax = [&](const MlbTables::DriftLine* line, float d, float base, int from_connect) {
            const Loop& lp = loop_of(line);
            for (std::size_t i = 0; i < n; ++i) {
                const auto& c = data.connects[i];
                if (c.from != line->label || !usable(c))
                    continue;
                const MlbTables::DriftLine* next = line_of(c.to);
                if (!next)
                    continue;
                float along = std::fmod(c.from_distance - d + lp.total, lp.total > 0 ? lp.total : 1);
                const Vec2 a = AtDistance(*line, c.from_distance), b = AtDistance(*next, c.to_distance);
                const float total = base + along + std::hypot(b[0] - a[0], b[1] - a[1]);
                if (total < cost[i])
                    cost[i] = total, prev[i] = from_connect, open.push({total, static_cast<int>(i)});
            }
        };
        relax(start, at, 0, -1);
        int goal = -1;
        while (!open.empty()) {
            const auto [c, i] = open.top();
            open.pop();
            if (c > cost[static_cast<std::size_t>(i)])
                continue;
            const auto& con = data.connects[static_cast<std::size_t>(i)];
            if (con.to == to) {
                goal = i;
                break;
            }
            if (const MlbTables::DriftLine* next = line_of(con.to))
                relax(next, con.to_distance, c, i);
        }
        for (int i = goal; i >= 0; i = prev[static_cast<std::size_t>(i)])
            taken.insert(taken.begin(), &data.connects[static_cast<std::size_t>(i)]);
        if (taken.empty())
            return out;
    }
    // the points: along each current to its connection, across, and so on
    const MlbTables::DriftLine* line = start;
    float d = at;
    for (const MlbTables::DriftConnect* c : taken) {
        const MlbTables::DriftLine* next = line_of(c->to);
        if (!line || !next || c->from != line->label)
            return {};
        const Loop& lp = loop_of(line);
        Forward(lp.pts, lp.total, d, c->from_distance, out);
        out.push_back(AtDistance(*next, c->to_distance));
        line = next, d = c->to_distance;
    }
    return out;
}

namespace {

// lit currents (sizes in px of a 2048 px chart, as the bands): a bright core over the band, a softer halo around it
constexpr MlbArt::Rgba RouteHalo{255, 186, 16}, RouteCore{255, 214, 58}, RouteShine{255, 247, 204};
constexpr MlbArt::Rgba PickHalo{255, 255, 255}, PickCore{246, 250, 255};
constexpr float CoreWidth = 7, ShineWidth = 2.2f, HaloWidth = 13, HaloBlur = 4.5f, HaloAlpha = 0.8f;
// a picked current's route is a preview, fainter and without its shine until the trip is confirmed
constexpr std::uint8_t PreviewAlpha = 140;
// how far the light reaches from a current's middle (the halo and its blur)
constexpr float GlowReach = HaloWidth / 2 + 3 * HaloBlur;

// a current's loop (world points; empty: no such current)
std::vector<Vec2> Loop(const Data& data, std::string_view label) {
    const auto it = std::find_if(data.lines.begin(), data.lines.end(), [&](const auto& l) { return l.label == label; });
    return it == data.lines.end() ? std::vector<Vec2>{} : Sampled(*it);
}

// a box blur over premultiplied colour, `passes` times (three come close to a gaussian)
void Blur(MlbArt::Image& img, int radius, int passes = 3) {
    if (radius < 1 || !img.w || !img.h)
        return;
    const std::size_t n = static_cast<std::size_t>(img.w) * img.h;
    std::vector<float> a(n * 4), b(n * 4);
    for (std::size_t i = 0; i < n; ++i) {
        const float al = img.rgba[i * 4 + 3] / 255.0f;
        for (int c = 0; c < 3; ++c)
            a[i * 4 + c] = img.rgba[i * 4 + c] * al;
        a[i * 4 + 3] = img.rgba[i * 4 + 3];
    }
    const auto run = [&](std::vector<float>& from, std::vector<float>& to, std::size_t count, std::size_t lines, std::size_t step, std::size_t stride) {
        const float k = 1.0f / (2 * radius + 1);
        for (std::size_t l = 0; l < lines; ++l) {
            const std::size_t base = l * stride;
            for (int c = 0; c < 4; ++c) {
                float sum = 0;
                const auto at = [&](long i) {
                    return i < 0 || i >= static_cast<long>(count) ? 0.0f : from[(base + static_cast<std::size_t>(i) * step) * 4 + c];
                };
                for (long i = -radius; i <= radius; ++i)
                    sum += at(i);
                for (std::size_t i = 0; i < count; ++i) {
                    to[(base + i * step) * 4 + c] = sum * k;
                    sum += at(static_cast<long>(i) + radius + 1) - at(static_cast<long>(i) - radius);
                }
            }
        }
    };
    for (int p = 0; p < passes; ++p) {
        run(a, b, img.w, img.h, 1, img.w);
        run(b, a, img.h, img.w, img.w, 1);
    }
    for (std::size_t i = 0; i < n; ++i) {
        const float al = a[i * 4 + 3];
        img.rgba[i * 4 + 3] = static_cast<std::uint8_t>(std::clamp(std::lround(al), 0L, 255L));
        for (int c = 0; c < 3; ++c)
            img.rgba[i * 4 + c] = al > 0 ? static_cast<std::uint8_t>(std::clamp(std::lround(a[i * 4 + c] * 255 / al), 0L, 255L)) : 0;
    }
}

} // namespace

std::optional<Box> GlowBox(const Data& data, std::span<const Vec2> route, std::string_view picked) {
    const std::vector<Vec2> loop = Loop(data, picked);
    if (loop.size() < 2 && route.size() < 2)
        return std::nullopt;
    Box b{std::numeric_limits<float>::max(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::max(),
          std::numeric_limits<float>::lowest()};
    const auto grow = [&](Vec2 p) { b.x0 = std::min(b.x0, p[0]), b.x1 = std::max(b.x1, p[0]), b.y0 = std::min(b.y0, p[1]), b.y1 = std::max(b.y1, p[1]); };
    std::for_each(loop.begin(), loop.end(), grow);
    std::for_each(route.begin(), route.end(), grow);
    const float pad = GlowReach * (WorldY1 - WorldY0) / 2048;
    return Box{b.x0 - pad, b.x1 + pad, b.y0 - pad, b.y1 + pad};
}

MlbArt::Image Highlight(const Data& data, std::span<const Vec2> route, std::string_view picked, bool trip, const Box& box,
                        float px) {
    const float unit = px * (WorldY1 - WorldY0) / 2048;
    // drawn with a margin, so the halo of a stroke just outside the box still shows in it
    const auto m = static_cast<std::uint32_t>(std::ceil(GlowReach * unit));
    const auto w = static_cast<std::uint32_t>(std::lround((box.y1 - box.y0) * px)), h = static_cast<std::uint32_t>(std::lround((box.x1 - box.x0) * px));
    const auto onto = [&](auto&& pts) {
        std::vector<MlbArt::Point> out;
        out.reserve(pts.size());
        for (const Vec2& p : pts)
            out.push_back({(p[1] - box.y0) * px + m, (box.x1 - p[0]) * px + m});
        return out;
    };
    const std::vector<MlbArt::Point> lp = onto(Loop(data, picked)), rp = onto(route);
    const auto faint = [&](MlbArt::Rgba c) { return trip ? c : MlbArt::Rgba{c.r, c.g, c.b, PreviewAlpha}; };
    MlbArt::Canvas halo(w + 2 * m, h + 2 * m, 1, 1);
    if (lp.size() > 1)
        halo.Stroke(lp, HaloWidth * unit, PickHalo, true);
    if (rp.size() > 1)
        halo.Stroke(rp, HaloWidth * unit, faint(RouteHalo));
    MlbArt::Image out = halo.Finish();
    Blur(out, static_cast<int>(std::lround(HaloBlur * unit)));
    for (std::size_t i = 3; i < out.rgba.size(); i += 4)
        out.rgba[i] = static_cast<std::uint8_t>(std::lround(out.rgba[i] * HaloAlpha));
    MlbArt::Canvas core(w + 2 * m, h + 2 * m, 1, 2);
    if (lp.size() > 1)
        core.Stroke(lp, CoreWidth * unit, PickCore, true);
    if (rp.size() > 1)
        core.Stroke(rp, CoreWidth * unit, faint(RouteCore));
    if (rp.size() > 1 && trip)
        core.Stroke(rp, ShineWidth * unit, RouteShine);
    MlbArt::Blit(out, core.Finish(), 0, 0);
    return MlbArt::Crop(out, static_cast<int>(m), static_cast<int>(m), static_cast<int>(w), static_cast<int>(h));
}

void Lay(MlbArt::Image& chart, const Mark& mark, const MlbArt::Image& picture) {
    if (!picture.w || !picture.h || !chart.w || !chart.h)
        return;
    const float fw = static_cast<float>(chart.w), fh = static_cast<float>(chart.h);
    const float h = mark.height / (WorldX1 - WorldX0) * fh;
    const float w = (mark.width > 0 ? mark.width : mark.height * picture.w / picture.h) / (WorldY1 - WorldY0) * fw;
    const auto sw = static_cast<std::uint32_t>(std::max(1L, std::lround(w))), sh = static_cast<std::uint32_t>(std::max(1L, std::lround(h)));
    const Vec2 c = ToChart(mark.at, fw, fh);
    MlbArt::Blit(chart, MlbArt::Scale(picture, sw, sh), static_cast<int>(std::lround(c[0] - w / 2)), static_cast<int>(std::lround(c[1] - h / 2)));
}

} // namespace MlbChart
