#include "mcd_mapview.h"
#include "mcd_path_dump.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "mcd_rates.h"

namespace McdMapView {
namespace {
template <class T>
T Get(const u8* p, std::size_t at) {
    T v;
    std::memcpy(&v, p + at, sizeof v);
    return v;
}
bool GoodFloat(float f) { return std::isfinite(f) && std::fabs(f) < 1e8f; }
std::string Hex(u64 v) {
    char b[24];
    std::snprintf(b, sizeof b, "0x%llx", static_cast<unsigned long long>(v));
    return b;
}
std::string Num(long long v) { return std::to_string(v); }
} // namespace
PinClass ClassifyPin(std::string_view n, int& tier) {
    tier = 0;
    const auto has = [&](std::string_view k) { return n.find(k) != std::string_view::npos; };
    if (has("LootChestMapPin")) {
        tier = has("Finest") ? 3 : has("Fancy") ? 2 : 1;
        return PinClass::Chest;
    }
    if (has("TravelEntranceMapPin"))
        return PinClass::Door;
    if (has("ItemMapPin"))
        return PinClass::Loot;
    // the picture draws these from its own lists (objectives, rewards, players), so a pin of that class is not drawn twice
    if (has("ObjectiveMapPin") || has("ChallengeRewardMapPin") || has("PlayerMapPin") || has("PlayerMapArrow"))
        return PinClass::Skip;
    const struct {
        const char* key;
        int kind;
    } kOthers[] = {{"MysteryTokenMapPin", kOtherMystery}, {"RaidCaptainMapPin", kOtherCaptain}, {"DifficultyTokenMapPin", kOtherDifficulty}, {"MerchantMapPin", kOtherMerchant},
                   {"PodiumMapPin", kOtherPodium}, {"OxygenSourceMapPin", kOtherOxygen}, {"PointOfInterest", kOtherPoi}};
    for (const auto& o : kOthers)
        if (has(o.key)) {
            tier = o.kind;
            return PinClass::Other;
        }
    return PinClass::Unknown;
}
namespace {

// ---- the look: ALL the style constants are here. like the game's own map overlay: the area the hero has seen but does not see now (reveal level 1, FogPercent 55)
// is an OUTLINE only on the dark ground, no fill at all; the lit area (reveal level 2 and up) is a filled blue shape with a light outline, shaded by height class inside; the hero is a white marker.
// Colours are this package's own, close to the game's, not copied.
struct Rgb {
    int r, g, b;
};
constexpr Rgb kBg = {0x0D, 0x0E, 0x11};
constexpr Rgb kLitFill[4] = {{0, 0, 0}, {0x2A, 0x42, 0x70}, {0x3C, 0x5C, 0x92}, {0x5A, 0x7C, 0xB4}}; // by height class: lower, level, higher (index 0 unused)
constexpr Rgb kLitOutline = {0xE6, 0xEE, 0xFB};   // the edge of the lit area
constexpr Rgb kDimOutline = {0x7A, 0x84, 0x96};   // the edge of the seen but dim area (a thin line on the dark ground)
constexpr Rgb kChestC[3] = {{0xC9, 0x8A, 0x3A}, {0x5B, 0xA8, 0xE8}, {0xF0, 0xC8, 0x3C}}, kDoorC = {0xE0, 0x8A, 0x4A}, kLootC = {0xF2, 0xE0, 0x5A}, kOtherC = {0xB0, 0xB8, 0xC8};
constexpr Rgb kHeroC = {0xFF, 0xFF, 0xFF}, kObjC = {0xF2, 0xC0, 0x3C}, kRewC = {0xC9, 0x7B, 0xF0}, kPlayerC = {0x3F, 0xD0, 0xD6}, kEdgeC = {0xFF, 0xFF, 0xFF};

void Put(std::vector<u8>& o, int x, int y, Rgb c, int a = 255) {
    if (x < 0 || y < 0 || x >= kImgW || y >= kImgH)
        return;
    u8* p = &o[(static_cast<std::size_t>(y) * kImgW + static_cast<std::size_t>(x)) * 4];
    if (a >= 255) {
        p[0] = static_cast<u8>(c.r);
        p[1] = static_cast<u8>(c.g);
        p[2] = static_cast<u8>(c.b);
    } else {
        p[0] = static_cast<u8>((p[0] * (255 - a) + c.r * a) / 255);
        p[1] = static_cast<u8>((p[1] * (255 - a) + c.g * a) / 255);
        p[2] = static_cast<u8>((p[2] * (255 - a) + c.b * a) / 255);
    }
    p[3] = 255;
}
void Disc(std::vector<u8>& o, float cx, float cy, float r, Rgb c, Rgb ring) {
    for (int y = static_cast<int>(std::floor(cy - r - 1)); y <= static_cast<int>(std::ceil(cy + r + 1)); ++y)
        for (int x = static_cast<int>(std::floor(cx - r - 1)); x <= static_cast<int>(std::ceil(cx + r + 1)); ++x) {
            const float d = std::hypot(static_cast<float>(x) + 0.5f - cx, static_cast<float>(y) + 0.5f - cy);
            if (d <= r - 1.5f)
                Put(o, x, y, c);
            else if (d <= r)
                Put(o, x, y, ring);
        }
}
// a triangle pointing along angle (degrees, 0 = right, 90 = down), tip at distance len from the centre
void Arrow(std::vector<u8>& o, float cx, float cy, float ang, float len, float half, Rgb c, Rgb ring) {
    const float a = ang * 0.0174532925f, ca = std::cos(a), sa = std::sin(a);
    for (int y = static_cast<int>(cy - len - 2); y <= static_cast<int>(cy + len + 2); ++y)
        for (int x = static_cast<int>(cx - len - 2); x <= static_cast<int>(cx + len + 2); ++x) {
            const float px = static_cast<float>(x) + 0.5f - cx, py = static_cast<float>(y) + 0.5f - cy;
            const float u = px * ca + py * sa, v = -px * sa + py * ca; // u along the arrow, v across
            // the tip at u = len, the base at u = -len * 0.6, width half at the base
            const float t = (len - u) / (len * 1.6f);
            if (t < 0.0f || t > 1.0f)
                continue;
            const float w = half * t;
            if (std::fabs(v) <= w - 1.2f && t < 0.97f)
                Put(o, x, y, c);
            else if (std::fabs(v) <= w)
                Put(o, x, y, ring);
        }
}
// 3 x 5 digits and 'm' for the distance labels
const char* kGlyph[11] = {"111101101101111", "010110010010111", "111001111100111", "111001111001111", "101101111001001", "111100111001111",
                          "111100111101111", "111001001001001", "111101111101111", "111101111001111", "000111111101101"};
void Text(std::vector<u8>& o, int x, int y, const std::string& s, int sc, Rgb c) {
    for (char ch : s) {
        const int g = ch >= '0' && ch <= '9' ? ch - '0' : ch == 'm' ? 10 : -1;
        if (g >= 0)
            for (int r = 0; r < 5; ++r)
                for (int q = 0; q < 3; ++q)
                    if (kGlyph[g][r * 3 + q] == '1')
                        for (int j = 0; j < sc; ++j)
                            for (int i = 0; i < sc; ++i)
                                Put(o, x + q * sc + i, y + r * sc + j, c);
        x += 4 * sc;
    }
}
void Blit(std::vector<u8>& o, const Sprite& s, float cx, float cy) {
    const int x0 = static_cast<int>(std::lround(cx)) - s.w / 2, y0 = static_cast<int>(std::lround(cy)) - s.h / 2;
    for (int y = 0; y < s.h; ++y)
        for (int x = 0; x < s.w; ++x) {
            const u8* p = &s.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(s.w) + static_cast<std::size_t>(x)) * 4];
            if (p[3])
                Put(o, x0 + x, y0 + y, Rgb{p[0], p[1], p[2]}, p[3]);
        }
}
} // namespace

int HeightClass(u8 type, std::uint16_t height, int fz, int step) {
    if ((type != 0 && type != 3) || step <= 0)
        return 0;
    const std::uint16_t hq = static_cast<std::uint16_t>((fz / step) * step);
    const int diff = hq > height ? hq - height : height - hq;
    if (hq < height)
        return diff > step ? 3 : 2;
    return diff <= step ? 2 : 1;
}

EdgePos EdgeFor(float dx_cm, float dy_cm, float cm_per_px) {
    EdgePos e;
    const float dx = dx_cm / cm_per_px, dy = dy_cm / cm_per_px; // pixels
    constexpr float kInset = 20.0f;
    const float hw = kImgW / 2.0f, hh = kImgH / 2.0f;
    e.metres = std::hypot(dx_cm, dy_cm) / 100.0f;
    e.ang = std::atan2(dy, dx) * 57.29578f;
    e.inside = std::fabs(dx) <= hw - kInset && std::fabs(dy) <= hh - kInset;
    if (e.inside) {
        e.x = hw + dx;
        e.y = hh + dy;
        return e;
    }
    const float tx = std::fabs(dx) > 1e-6f ? (hw - kInset) / std::fabs(dx) : 1e9f, ty = std::fabs(dy) > 1e-6f ? (hh - kInset) / std::fabs(dy) : 1e9f;
    const float t = std::min(tx, ty);
    e.x = hw + dx * t;
    e.y = hh + dy * t;
    return e;
}

void Render(const Window& win, const Scene& sc, const Art* art, std::vector<u8>& out) {
    out.resize(static_cast<std::size_t>(kImgW) * kImgH * 4);
    for (std::size_t i = 0; i < out.size(); i += 4) {
        out[i] = static_cast<u8>(kBg.r);
        out[i + 1] = static_cast<u8>(kBg.g);
        out[i + 2] = static_cast<u8>(kBg.b);
        out[i + 3] = 255;
    }
    // world pixel of the hero: 1 px = 50 cm (a coarse cell is 4 px). A cell's left edge is at cx * kPx - hpx + kImgW / 2.
    // at every zoom a cell is `ppc` pixels (1, 2, 4 or 8) and a pixel is `cmpp` cm; markers, outlines and text keep their pixel size
    const int zl = ClampZoom(sc.zoom), ppc = kZoomPx[zl], shift = zl == 0 ? 0 : zl == 1 ? 1 : zl == 2 ? 2 : 3;
    const float cmpp = ZoomCmPerPx(zl);
    const long long hpx = static_cast<long long>(std::floor(sc.hx / cmpp)), hpy = static_cast<long long>(std::floor(sc.hy / cmpp));
    const int fz = static_cast<int>(std::floor(sc.hz * 0.01f));
    const auto drawn = [&](int ix, int iy, int& pct, int& cls) {
        pct = 0;
        cls = 0;
        if (ix < 0 || iy < 0 || ix >= win.w || iy >= win.h)
            return false;
        const std::size_t k = static_cast<std::size_t>(iy) * static_cast<std::size_t>(win.w) + static_cast<std::size_t>(ix);
        cls = HeightClass(win.type[k], win.height[k], fz, sc.step);
        if (!cls)
            return false;
        if (sc.no_fog || win.camp)
            pct = 100;
        else if (win.any_reveal_rows)
            pct = FogPercent(win.reveal[k]);
        else {
            const long long dx = win.x0 + ix - static_cast<long long>(std::floor(sc.hx / 200.0f)), dy = win.y0 + iy - static_cast<long long>(std::floor(sc.hy / 200.0f));
            pct = std::abs(dx) <= kCampDisc && std::abs(dy) <= kCampDisc ? 55 : 0;
        }
        return pct > 0;
    };
    // the picture is turned like the game's own map (see GridToScreen). Every output pixel is mapped back to the grid (nearest cell); the cells' drawn state is
    // worked out once, then a pixel is an outline when one of its four screen neighbours is a cell that is not drawn.
    std::vector<std::uint8_t> cpct(static_cast<std::size_t>(win.w) * static_cast<std::size_t>(win.h)), ccls(cpct.size());
    for (int iy = 0; iy < win.h; ++iy)
        for (int ix = 0; ix < win.w; ++ix) {
            int pct, cls;
            const std::size_t k = static_cast<std::size_t>(iy) * static_cast<std::size_t>(win.w) + static_cast<std::size_t>(ix);
            cpct[k] = static_cast<std::uint8_t>(drawn(ix, iy, pct, cls) ? pct : 0);
            ccls[k] = static_cast<std::uint8_t>(cls);
        }
    constexpr int kBW = kImgW + 2, kBH = kImgH + 2; // one pixel of border for the neighbour test
    std::vector<std::int32_t> hit(static_cast<std::size_t>(kBW) * kBH, -1);
    std::vector<std::uint8_t> lvl(static_cast<std::size_t>(kBW) * kBH, 0); // 0 nothing, 1 seen but dim, 2 lit (the cell's level, per pixel)
    {
        // gx, gy are linear in X, so a row steps by a constant; a positive offset (a multiple of 4 pixels) turns the floor into a plain conversion
        constexpr double kOff = 1 << 20;
        const double stepx = -kGridTurnA, stepy = kGridTurnA; // the grid pixel's change for one screen pixel to the right
        // at one and two pixels a cell, pixel centres on the diagonal through the hero land exactly on a cell boundary (grid offset 0): a tiny bias, far above the stepping's rounding error, makes that tie the same everywhere
        constexpr double kTie = 1e-7;
        const double ox = static_cast<double>(hpx) + kOff + kTie, oy = static_cast<double>(hpy) + kOff + kTie;
        const long long wx0 = static_cast<long long>(win.x0) + (1 << 20) / ppc, wy0 = static_cast<long long>(win.y0) + (1 << 20) / ppc;
        for (int Y = -1; Y <= kImgH; ++Y) {
            const double sy = Y + 0.5 - kImgH / 2.0, sx0 = -1 + 0.5 - kImgW / 2.0;
            double gx, gy;
            ScreenToGrid(sx0, sy, gx, gy);
            double px = ox + gx, py = oy + gy;
            std::int32_t* row = &hit[static_cast<std::size_t>(Y + 1) * kBW];
            for (int X = -1; X <= kImgW; ++X, px += stepx, py += stepy) {
                const long long cx = (static_cast<long long>(px) >> shift) - wx0, cy = (static_cast<long long>(py) >> shift) - wy0;
                if (static_cast<unsigned long long>(cx) >= static_cast<unsigned long long>(win.w) || static_cast<unsigned long long>(cy) >= static_cast<unsigned long long>(win.h))
                    continue;
                const std::size_t k = static_cast<std::size_t>(cy) * static_cast<std::size_t>(win.w) + static_cast<std::size_t>(cx);
                if (cpct[k]) {
                    row[X + 1] = static_cast<std::int32_t>(k);
                    lvl[static_cast<std::size_t>(Y + 1) * kBW + static_cast<std::size_t>(X + 1)] = cpct[k] >= 100 ? 2 : 1;
                }
            }
        }
    }
    // An outline pixel has a neighbour of a lower level (0 nothing, 1 seen but dim, 2 lit).
    for (int Y = 0; Y < kImgH; ++Y) {
        const std::uint8_t* lr = &lvl[static_cast<std::size_t>(Y + 1) * kBW + 1];
        for (int X = 0; X < kImgW; ++X) {
            const int l = lr[X];
            if (!l)
                continue;
            const bool ol = lr[X - 1] < l || lr[X + 1] < l || lr[X - kBW] < l || lr[X + kBW] < l;
            if (l == 2) {
                const Rgb& fill = kLitFill[ccls[static_cast<std::size_t>(hit[static_cast<std::size_t>(Y + 1) * kBW + static_cast<std::size_t>(X + 1)])]];
                // the outline stays one pixel, but at the whole level and far zooms a cell is 1 or 2 pixels, so a 1 px outline would hide the fill of every thin part:
                // there an outline pixel of a lit cell is the outline colour mixed half and half with the cell's fill, so the height class stays visible
                if (ol && ppc <= 2)
                    Put(out, X, Y, Rgb{(kLitOutline.r + fill.r) / 2, (kLitOutline.g + fill.g) / 2, (kLitOutline.b + fill.b) / 2});
                else
                    Put(out, X, Y, ol ? kLitOutline : fill);
            } else if (l == 1 && ol)
                Put(out, X, Y, kDimOutline);
        }
    }
    // the game's pins (chests, doors, dropped loot, others), under the objective and the players. A pin shows only where the game has revealed its cell (reveal > 1) and only
    // inside the picture (no edge arrow: there can be dozens). Its picture is the game's own icon when the art layer served it, else a drawn shape.
    for (const Pt& m : sc.marks) {
        if (!IsPinKind(m.kind))
            continue;
        const int wx = static_cast<int>(std::floor(m.x / 200.0f)) - win.x0, wy = static_cast<int>(std::floor(m.y / 200.0f)) - win.y0;
        if (wx < 0 || wy < 0 || wx >= win.w || wy >= win.h)
            continue;
        // every pin kind follows the game's rule, the raid captain too. The game's per-pin visibility function (0xaa4820; the reveal test is at 0xaa4a80) tests the owner's cell with
        // the reveal value > 1 whatever the owner's class; its only way round is one flag on the widget's state object (+0x238) that skips the test for every pin, not by class or owner
        //.
        if (win.reveal.size() != static_cast<std::size_t>(win.w) * static_cast<std::size_t>(win.h) ||
            win.reveal[static_cast<std::size_t>(wy) * static_cast<std::size_t>(win.w) + static_cast<std::size_t>(wx)] < kPinMinReveal)
            continue;
        float rx = m.x - sc.hx, ry = m.y - sc.hy;
        GridToScreen(rx, ry);
        const EdgePos e = EdgeFor(rx, ry, cmpp);
        if (!e.inside)
            continue;
        const Sprite* sp = nullptr;
        if (art)
            sp = m.kind == kMarkChest ? (m.tier >= 3 ? &art->chest3 : m.tier == 2 ? &art->chest2 : &art->chest1)
                 : m.kind == kMarkDoor ? &art->door
                 : m.kind == kMarkOther && m.tier >= kOtherMystery && m.tier < kOtherCount ? &art->other[m.tier - 1] : nullptr;
        if (sp && sp->Valid()) {
            Blit(out, *sp, e.x, e.y);
            continue;
        }
        if (m.kind == kMarkChest) {
            const Rgb c = kChestC[std::clamp(m.tier, 1, 3) - 1];
            for (int y = -6; y <= 6; ++y)
                for (int x = -8; x <= 8; ++x)
                    Put(out, static_cast<int>(e.x) + x, static_cast<int>(e.y) + y, (x == -8 || x == 8 || y == -6 || y == 6) ? kEdgeC : c);
        } else if (m.kind == kMarkDoor) {
            for (int y = -9; y <= 9; ++y)
                for (int x = -6; x <= 6; ++x)
                    Put(out, static_cast<int>(e.x) + x, static_cast<int>(e.y) + y, (x == -6 || x == 6 || y == -9 || y == 9) ? kEdgeC : kDoorC);
        } else if (m.kind == kMarkLoot) {
            for (int y = -7; y <= 7; ++y) // a diamond
                for (int x = -7; x <= 7; ++x) {
                    const int d = std::abs(x) + std::abs(y);
                    if (d <= 7)
                        Put(out, static_cast<int>(e.x) + x, static_cast<int>(e.y) + y, d >= 6 ? kEdgeC : kLootC);
                }
        } else {
            // every other pin has its own easy to see shape and colour when the game's picture is not at hand (a disc each, a ring for the point of interest)
            static const Rgb kOtherKindC[kOtherCount] = {kOtherC, {0xB4, 0x6C, 0xF0}, {0xE8, 0x4A, 0x4A}, {0xE8, 0x9A, 0x30}, {0xF0, 0xD0, 0x50}, {0x6A, 0xB4, 0xF0}, {0x4A, 0xD0, 0xE8}, {0xE0, 0x60, 0xC0}};
            const int k = m.tier >= kOtherMystery && m.tier < kOtherCount ? m.tier : kOtherNone;
            Disc(out, e.x, e.y, k == kOtherNone ? 6.0f : 8.0f, kOtherKindC[k], kEdgeC);
            if (k == kOtherPoi)
                Disc(out, e.x, e.y, 3.0f, kEdgeC, kEdgeC);
        }
    }
    // markers
    for (const Pt& m : sc.marks) {
        if (IsPinKind(m.kind))
            continue;
        float rx = m.x - sc.hx, ry = m.y - sc.hy;
        GridToScreen(rx, ry); // the same turn as the cells
        const EdgePos e = EdgeFor(rx, ry, cmpp);
        const Sprite* sp = art ? (m.kind == kMarkObjective ? &art->objective : m.kind == kMarkReward ? &art->reward : &art->player) : nullptr;
        const Rgb col = m.kind == kMarkObjective ? kObjC : m.kind == kMarkReward ? kRewC : kPlayerC;
        if (e.inside) {
            if (sp && sp->Valid())
                Blit(out, *sp, e.x, e.y);
            else if (m.kind == kMarkPlayer)
                Disc(out, e.x, e.y, 6.0f, col, kEdgeC);
            else
                Disc(out, e.x, e.y, 9.0f, col, kEdgeC);
            if (m.kind != kMarkPlayer) { // the distance under an on-picture marker too
                const std::string t = Num(static_cast<long long>(std::lround(e.metres))) + "m";
                const int tw = static_cast<int>(t.size()) * 8;
                Text(out, static_cast<int>(std::clamp(e.x - static_cast<float>(tw) / 2, 2.0f, static_cast<float>(kImgW - tw - 2))), static_cast<int>(std::clamp(e.y + 16.0f, 2.0f, static_cast<float>(kImgH - 14))), t, 2, kEdgeC);
            }
        } else if (m.kind != kMarkPlayer) {
            // the objective at the picture's edge is the game's gold hexagon with a dark arrow pointing at the target (the HUD's own marker is that); without the picture, the drawn gold arrow
            if (m.kind == kMarkObjective && sp && sp->Valid()) {
                Blit(out, *sp, e.x, e.y);
                Arrow(out, e.x, e.y, e.ang, 9.0f, 6.0f, Rgb{0x2B, 0x1C, 0x10}, Rgb{0x2B, 0x1C, 0x10});
            } else {
                Arrow(out, e.x, e.y, e.ang, 14.0f, 9.0f, col, kEdgeC);
            }
            const std::string t = Num(static_cast<long long>(std::lround(e.metres))) + "m";
            const int tw = static_cast<int>(t.size()) * 8;
            const float lx = std::clamp(e.x - static_cast<float>(tw) / 2, 2.0f, static_cast<float>(kImgW - tw - 2)), ly = std::clamp(e.y + (e.y < kImgH / 2.0f ? 18.0f : -30.0f), 2.0f, static_cast<float>(kImgH - 14));
            Text(out, static_cast<int>(lx), static_cast<int>(ly), t, 2, kEdgeC);
        }
    }
    if (sc.hero_ok) {
        // the facing is a direction in the grid: it turns with the picture (a pure rotation, so the angle moves by a constant)
        const float yr = sc.yaw * 0.0174532925f;
        float fx = std::cos(yr), fy = std::sin(yr);
        GridToScreen(fx, fy);
        Arrow(out, kImgW / 2.0f, kImgH / 2.0f, std::atan2(fy, fx) * 57.29578f, 13.0f, 9.0f, kHeroC, Rgb{0, 0, 0});
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------
View::View(McdUe::Reflection& ue, const EdenDsmodHostApi* host, LogFn log, ArtFn art) : ue_(ue), host_(host), log_(std::move(log)), art_fn_(std::move(art)) {
    Log("on: reads only, writes nothing; build 13f573e3; map 0.0.55");
}
void View::Log(const std::string& s) {
    if (log_)
        log_("map: " + s);
}
bool View::Rd(u64 at, void* out, std::size_t n) {
    if (!host_ || !host_->read_memory || !Addr(at) || n == 0 || n > kMaxRead || at > ~0ull - n)
        return false;
    ++reads_tick_;
    ++reads_total_;
    return host_->read_memory(host_->userdata, at, out, n) != 0;
}
bool View::RdBig(u64 at, void* out, std::size_t n) {
    u8* o = static_cast<u8*>(out);
    for (std::size_t done = 0; done < n;) {
        const std::size_t k = std::min(n - done, kMaxRead);
        if (!Rd(at + done, o + done, k))
            return false;
        done += k;
    }
    return true;
}
bool View::RdPtr(u64 at, u64& out) {
    out = 0;
    u64 v = 0;
    if ((at & 7) != 0 || !Rd(at, &v, 8) || !McdUe::PlausiblePtr(v))
        return false;
    out = v;
    return true;
}
void View::Expect(const std::string& key, bool ok, const std::string& text) {
    if (ok) {
        failed_.erase(key);
        return;
    }
    const auto it = failed_.find(key);
    if (it == failed_.end() || it->second.text != text || tick_ >= it->second.tick + 3600) {
        failed_[key] = Fail{tick_, text};
        Log(text);
    }
}

void View::DropLevel(const std::string& why) {
    ue_.DropLevelCaches(); // the class tables are keyed by class address
    stat_cls_.clear();
    {
        std::scoped_lock lk(mu_);
        for (auto& l : lay_)
            l = Lay{};
        rh_.clear();
        rt_.clear();
        rr_.clear();
        h_.clear();
        t_.clear();
        v_.clear();
        v_known_.clear();
        complete_ = loading_ = false;
        no_rows_ = false;
        rows_done_ = rows_total_ = passes_ = 0;
        fog_ = FogJob{};
        fog_cx_ = fog_cy_ = -1000000;
        fog_near_tick_ = fog_full_tick_ = 0;
        dirty_ = true;
    }
    Log("level dropped: " + why);
}

void View::Clear(const std::string& why) {
    if (!gp_ && key_.empty() && !hero_.ok && !complete_ && !loading_ && pins_.empty())
        return; // already in the state before any level
    DropLevel(why);
    ObjReset();
    gp_ = grid_ = last_pawn_ = world_ptr_ = 0;
    camp_ = fallback_gp_ = state_seen_ = false;
    state63c_ = obj_use_ = 0;
    world_name_.clear();
    lobby_ = lobby_known_ = false;
    lobby_cls_ = 0;
    gp_ident_ok_ = world_ident_ok_ = pawn_ident_ok_ = false;
    hero_ = Hero{};
    objectives_.clear();
    rewards_.clear();
    players_.clear();
    for (int i = 0; i < 4; ++i)
        stats_[i] = 0, stat_have_[i] = false;
    obj_data_ = rew_data_ = 0;
    obj_num_ = rew_num_ = 0;
    stat_actor_ = 0;
    stat_sweep_ = false;
    stat_cursor_ = 0;
    stat_seed_ = true;
    pins_.clear();
    pin_list_.clear();
    pin_marks_.clear();
    pin_next_ = mover_next_ = 0;
    pin_active_ = false;
    pin_counts_ = PinCounts{};
    objective_m_ = -1;
    too_large_ = false;
    no_rows_ = false;
    key_.clear();
    status_.clear();
    counts_.clear();
    chests_.clear();
    secrets_.clear();
    objective_.clear();
    eff_last_ = -1;
    scene_zoom_ = -1;
    eff_pub_.store(-1);
    dirty_ = false;
    std::scoped_lock lk(mu_);
    for (Pub& p : ring_)
        p = Pub{};
}

// ---------------------------------------------------------------------------------------------------------------------------------
// GameBP: the registry (main + 0x8506680) first. Element 0's list gives the GameBP. The object must verify and be an instance of GameBP; an unchanged address needs only
// the cheap liveness check. When the registry has nothing, the bounded sweep below finds the GameBP (and says so in the diagnostics).
bool View::FindGameBp(u64& gp) {
    gp = 0;
    const u64 main = ue_.roots().main_base;
    if (!main)
        return false;
    u8 h[16];
    if (!Rd(main + Layout::Registry, h, sizeof h))
        return false;
    const u64 elems = Get<u64>(h, 0);
    const s32 count = Get<s32>(h, 8);
    if (count < 1 || count > 256 || !McdUe::PlausiblePtr(elems))
        return false;
    // the registry is a sparse set: element 0 can be an empty slot (data 0, num 0) while the GameBP sits in element 1. Every element is looked at.
    const int n = std::min<int>(count, 8);
    u8 e[8 * 32];
    if (!Rd(elems, e, static_cast<std::size_t>(n) * 32))
        return false;
    u64 cand = 0;
    for (int i = 0; i < n && !cand; ++i) {
        const std::size_t at = 32 * static_cast<std::size_t>(i);
        const u64 data = Get<u64>(e, at + 8);
        const s32 num = Get<s32>(e, at + 16);
        u64 first = 0;
        if (num < 1 || num > 64 || !McdUe::PlausiblePtr(data) || !Rd(data, &first, 8) || !McdUe::PlausiblePtr(first))
            continue;
        if (first == gp_ ? ue_.VerifyObject(first) : (ue_.VerifyObject(first) && ue_.InstanceIsA(first, "GameBP")))
            cand = first;
    }
    if (!cand)
        return false;
    gp = cand;
    return true;
}

// The MapStatActor is looked for once after a world change, a new GameBP or the loss of the actor, by the bounded sweep (StatFind), and never again until then.
void View::ObjReset() {
    path_ = PathResult{};
    path_key_ = -1;
    path_tick_ = 0;
    path_first_tick_ = 0; // the dump state stays: it belongs to the GameBP (a level), see ObjPath; a reset also happens when the world is learned a moment after the GameBP
    obj_status_tick_ = 0;
    obj_first_ = true; // the first source line of a new level is logged even if nothing changed (once for the GameBP change and the world change that follow each other)
    obj_source_.clear();
}

void View::ResetStat() {
    stat_actor_ = 0;
    stat_sweep_ = true;
    stat_seed_ = true;
    stat_in_seed_ = false;
    stat_active_ = false;
    stat_cursor_ = 0;
    stat_sweep_done_ = 0;
    for (bool& b : stat_have_)
        b = false;
}

void View::Identity(std::uint64_t tick, u64 pawn, const std::function<u64()>& world_of) {
    (void)tick;
    // a pawn at the same address can be a new object (the identity: slot, serial, class, name)
    McdUe::ObjectIdent pid;
    const bool pid_ok = pawn && ue_.ObjectIdentity(pawn, pid);
    const bool pawn_reborn = last_pawn_ == pawn && pid_ok && pawn_ident_ok_ && pid != pawn_ident_;
    if (pawn_reborn)
        Log("the player's pawn " + Hex(pawn) + " is a new object at the same address (name number " + Num(pawn_ident_.name_number) + " -> " + Num(pid.name_number) + ", slot " + Num(pawn_ident_.index) + " -> " + Num(pid.index) + ")");
    if (last_pawn_ && (pawn != last_pawn_ || pawn_reborn)) {
        DropLevel("the player's pawn changed");
        gp_ = grid_ = 0;
        fallback_gp_ = false;
        ResetStat();
        ObjReset();
        world_name_.clear();
        hero_.ok = false;
        objectives_.clear();
        rewards_.clear();
        pins_.clear();
        pin_marks_.clear();
        pin_active_ = false;
        pin_counts_ = PinCounts{};
        pin_counts_logged_.clear();
        for (bool& b : stat_have_)
            b = false;
    }
    last_pawn_ = pawn;
    if (pid_ok) {
        pawn_ident_ = pid;
        pawn_ident_ok_ = true;
    } else if (!pawn) {
        pawn_ident_ok_ = false;
    }
    u64 gp = 0;
    if (FindGameBp(gp)) {
        McdUe::ObjectIdent gid;
        const bool gid_ok = ue_.ObjectIdentity(gp, gid);
        const bool gp_reborn = gp == gp_ && gid_ok && gp_ident_ok_ && gid != gp_ident_;
        if (gid_ok) {
            gp_ident_ = gid;
            gp_ident_ok_ = true;
        } else {
            gp_ident_ok_ = false;
        }
        if (gp != gp_ || gp_reborn) {
            Log("GameBP " + Hex(gp) + " from the registry" + (gp_reborn ? " (a new object at the address of the old one: name number " + Num(gid.name_number) + ", slot " + Num(gid.index) + ")" : std::string()));
            ++gp_epoch_;
            ObjReset(); // the objective state belongs to the GameBP object
            lobby_known_ = false;
            gp_ = gp;
            level_tick_ = tick_; // the start of the "loading" words
            fallback_gp_ = false;
            ResetStat();
            DropLevel("a new GameBP");
            grid_ = 0;
        }
    } else if (gp_ && !fallback_gp_) {
        Expect("reg", false, "the registry has no GameBP any more");
        gp_ = 0;
    }
    // the world: its name tells the camp (a Lobby world draws without fog)
    if (world_of) {
        const u64 w = world_of();
        McdUe::ObjectIdent wid;
        const bool wid_ok = w && ue_.ObjectIdentity(w, wid);
        const bool world_reborn = w && w == world_ptr_ && wid_ok && world_ident_ok_ && wid != world_ident_;
        if (wid_ok) {
            world_ident_ = wid;
            world_ident_ok_ = true;
        } else if (!w) {
            world_ident_ok_ = false;
        }
        if (w && (w != world_ptr_ || world_reborn)) {
            if (world_reborn)
                Log("the world " + Hex(w) + " is a new object at the same address (name number " + Num(wid.name_number) + ", slot " + Num(wid.index) + ")");
            if (world_ptr_ != 0)
                ++world_changes_;
            world_ptr_ = w;
            world_name_ = McdUe::DiagSafe(ue_.ObjectName(w), 40);
            camp_ = world_name_.find("Lobby") != std::string::npos;
            Log("world " + Hex(w) + " '" + world_name_ + "'" + (camp_ ? " (camp: no fog)" : ""));
            ResetStat();
            ObjReset();
            pins_.clear(); // the pin registry is per world
            pin_marks_.clear();
            pin_active_ = false;
            pin_counts_ = PinCounts{};
            pin_counts_logged_.clear();
            dirty_ = true;
        }
    }
    if (!gp_) {
        if (!stat_sweep_ && !stat_sweep_done_)
            stat_sweep_ = true; // the registry failed: the bounded sweep looks for the GameBP too
        return;
    }
    u8 b[Layout::GridEnd - Layout::Grid];
    if (!Rd(gp_ + Layout::Grid, b, sizeof b)) {
        Expect("bp", false, "GameBP " + Hex(gp_) + " cannot be read");
        return;
    }
    Expect("bp", true, "");
    const u64 grid = Get<u64>(b, 0);
    const u8 state = b[Layout::LoadState - Layout::Grid];
    if (state != state63c_) {
        Log("GameBP +0x63c " + Num(state_seen_ ? state63c_ : -1) + " -> " + Num(state) + (grid_ == grid && grid_ ? " (" + Num(static_cast<long long>(tick_ - level_tick_)) + " ticks after the grid appeared)" : std::string(" (grid not seen yet in this level)")));
        state63c_ = state;
        state_seen_ = true;
    }
    const std::size_t oh = Layout::ObjList - Layout::Grid, rh = Layout::RewList - Layout::Grid;
    obj_data_ = Get<u64>(b, oh);
    obj_num_ = Get<s32>(b, oh + 8);
    obj_use_ = b[Layout::ObjList + 0x10 - Layout::Grid];
    rew_data_ = Get<u64>(b, rh);
    rew_num_ = Get<s32>(b, rh + 8);
    if (grid != grid_) {
        if (grid_)
            DropLevel("the grid was replaced");
        grid_ = grid;
        level_tick_ = tick_;
        no_rows_ = false;
        too_large_ = false;
        fog_over_logged_ = false;
        retries_ = probes_ = 0;
        // for the level's display name (the game's map screen shows "TREETOP TANGLE"): where could an id be? One line a level with what the objects around the grid are called.
        Log("level identity: GameBP " + Hex(gp_) + " class '" + McdUe::DiagSafe(ue_.ClassName(gp_), 60) + "' outer '" + McdUe::DiagSafe(ue_.OuterPath(gp_), 120) + "' world '" + world_name_ + "'");
        if (McdUe::PlausiblePtr(grid))
            StartLevel();
    }
}


// a log-only look at why the grid has no terrain rows: the GameBP, the grid pointer read again, the eight layer descriptors with their raw bytes, and every GameBP in the
// registry with its grid's coarse and fine row counts (a stale or second GameBP shows there). Reads only, the MAP tab only, at most 8 looks a level.
void View::ProbeGrid(const char* why) {
    if (probes_ >= 8)
        return;
    ++probes_;
    const auto hexs = [](const u8* p, std::size_t n) {
        static const char* d = "0123456789abcdef";
        std::string o;
        for (std::size_t i = 0; i < n; ++i) {
            o += d[p[i] >> 4];
            o += d[p[i] & 15];
        }
        return o;
    };
    u64 now_grid = 0;
    u8 st = 0xff;
    Rd(gp_ + Layout::Grid, &now_grid, 8);
    Rd(gp_ + Layout::LoadState, &st, 1);
    Log(std::string("grid probe (") + why + "): GameBP " + Hex(gp_) + " class '" + McdUe::DiagSafe(ue_.ClassName(gp_), 40) + "' name '" + McdUe::DiagSafe(ue_.ObjectName(gp_), 40) + "' outer '" +
        McdUe::DiagSafe(ue_.OuterPath(gp_), 90) + "'; grid now " + Hex(now_grid) + ", stored " + Hex(grid_) + "; +0x63c " + Num(st) + "; world " + Hex(world_ptr_) + " '" + world_name_ + "'; hero cm " +
        Num(static_cast<long long>(hero_.x)) + " " + Num(static_cast<long long>(hero_.y)) + " (coarse cell " + Num(static_cast<long long>(std::floor(hero_.x / 200.0f))) + " " + Num(static_cast<long long>(std::floor(hero_.y / 200.0f))) + ")");
    static const char* const kLayer[8] = {"0", "1", "fine height", "coarse height", "fine type", "coarse type", "fine reveal", "coarse reveal"};
    const auto layers = [&](u64 grid, const std::string& tag) {
        u8 g[Layout::GridBlock];
        if (!Rd(grid, g, sizeof g)) {
            Log("grid probe " + tag + ": " + Hex(grid) + " cannot be read");
            return;
        }
        std::string line = "grid probe " + tag + " " + Hex(grid) + ":";
        for (int i = 0; i < 8; ++i) {
            const std::size_t at = 0x20u * static_cast<std::size_t>(i);
            const u64 b = Get<u64>(g, at + 8), e = Get<u64>(g, at + 16);
            const bool ok = e >= b && (e - b) % 24 == 0;
            line += std::string(" [") + kLayer[i] + " begin " + Hex(b) + " end " + Hex(e) + " rows " + (ok ? Num(static_cast<long long>((e - b) / 24)) : std::string("BAD")) + "]";
        }
        Log(line);
    };
    layers(now_grid ? now_grid : grid_, "layers");
    u8 g[Layout::GridBlock];
    if (Rd(now_grid ? now_grid : grid_, g, sizeof g))
        for (std::size_t at = 0; at < sizeof g; at += 0x40)
            Log("grid probe raw " + Hex(at) + ": " + hexs(g + at, std::min<std::size_t>(0x40, sizeof g - at)));
    // the registry: every element's list, every GameBP in it with its grid
    u8 h[16];
    if (Rd(ue_.roots().main_base + Layout::Registry, h, sizeof h)) {
        const u64 elems = Get<u64>(h, 0);
        const s32 count = Get<s32>(h, 8);
        Log("grid probe registry: " + Hex(elems) + " count " + Num(count));
        if (count >= 1 && count <= 256 && McdUe::PlausiblePtr(elems)) {
            const int n = std::min<int>(count, 8);
            u8 e[8 * 32];
            if (Rd(elems, e, static_cast<std::size_t>(n) * 32))
                for (int i = 0; i < n; ++i) {
                    const u64 data = Get<u64>(e, 32 * static_cast<std::size_t>(i) + 8);
                    const s32 num = Get<s32>(e, 32 * static_cast<std::size_t>(i) + 16);
                    if (num < 1 || num > 64 || !McdUe::PlausiblePtr(data))
                        continue;
                    for (s32 k = 0; k < std::min<s32>(num, 4); ++k) {
                        u64 o = 0, og = 0;
                        if (!Rd(data + 8u * static_cast<u64>(k), &o, 8) || !McdUe::PlausiblePtr(o) || !o)
                            continue;
                        Rd(o + Layout::Grid, &og, 8);
                        Log("grid probe registry[" + Num(i) + "][" + Num(k) + "] " + Hex(o) + " class '" + McdUe::DiagSafe(ue_.ClassName(o), 40) + "' outer '" + McdUe::DiagSafe(ue_.OuterPath(o), 90) + "'" + (o == gp_ ? " (ours)" : "") +
                            " grid " + Hex(og));
                        if (o != gp_ && McdUe::PlausiblePtr(og) && og)
                            layers(og, "of registry[" + Num(i) + "][" + Num(k) + "]");
                    }
                }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------
bool View::ReadLayers() {
    u8 g[Layout::GridBlock];
    if (!Rd(grid_, g, sizeof g))
        return false;
    std::scoped_lock lk(mu_);
    for (int i = 0; i < 8; ++i) {
        Lay& l = lay_[i];
        const std::size_t at = 0x20u * static_cast<std::size_t>(i);
        const u64 es = i == 2 || i == 3 ? 2 : i == 6 || i == 7 ? 4 : 1;
        l.def = 0;
        std::memcpy(&l.def, g + at, static_cast<std::size_t>(es));
        l.begin = Get<u64>(g, at + 8);
        l.end = Get<u64>(g, at + 16);
        const bool formed = l.end >= l.begin && (l.end - l.begin) % 24 == 0 && (l.end == l.begin || Addr(l.begin));
        l.raw = formed ? (l.end - l.begin) / 24 : 0;
        l.over = formed && l.raw > static_cast<u64>(kMaxRows);
        l.ok = formed && !l.over;
        l.rows = l.ok ? static_cast<s32>(l.raw) : 0;
    }
    radius_[0] = g[0x100];
    radius_[1] = g[0x101];
    def_height_ = static_cast<std::uint16_t>(lay_[Layout::kHeight].def);
    def_type_ = static_cast<u8>(lay_[Layout::kType].def);
    return true;
}

bool View::ReadRowHeaders(int layer, std::vector<Row>& out, s32 lo, s32 hi) {
    if (hi <= lo)
        return true;
    std::vector<u64> hdr(static_cast<std::size_t>(hi - lo) * 3);
    if (!RdBig(lay_[layer].begin + 24ull * static_cast<u64>(lo), hdr.data(), hdr.size() * 8))
        return false;
    const u64 es = layer == Layout::kHeight ? 2 : layer == Layout::kReveal ? 4 : 1;
    std::scoped_lock lk(mu_);
    for (s32 r = lo; r < hi; ++r) {
        Row& row = out[static_cast<std::size_t>(r)];
        row.b = hdr[static_cast<std::size_t>(r - lo) * 3];
        row.e = hdr[static_cast<std::size_t>(r - lo) * 3 + 1];
        row.known = true;
        // begin == end (including 0 == 0) is an empty row: the layer's default. Only a row with storage is checked.
        if (row.e > row.b && !(Addr(row.b) && (row.e - row.b) % es == 0 && (row.e - row.b) / es <= static_cast<u64>(layer == Layout::kHeight ? kMaxRowCells : kMaxRowCells * 2))) {
            ++bad_rows_;
            row.e = row.b; // treated as empty
            row.bad = true;
        } else
            row.bad = false;
    }
    return true;
}

void View::StartLevel(bool retry) {
    if (!ReadLayers()) {
        Expect("grid", false, "the grid object " + Hex(grid_) + " cannot be read");
        grid_ = 0;
        return;
    }
    const Lay &lt = lay_[Layout::kType], &lh = lay_[Layout::kHeight];
    if (lt.over || lh.over) {
        // a level larger than the limit says so
        for (const int li : {Layout::kType, Layout::kHeight})
            if (lay_[li].over)
                Log("layer " + Num(li) + " has " + Num(static_cast<long long>(lay_[li].raw)) + " rows, over the limit " + Num(kMaxRows));
        status_ = "Map too large";
        no_rows_ = false;
        too_large_ = true;
        return;
    }
    too_large_ = false;
    if (!lt.ok || !lh.ok || lt.rows == 0 || lh.rows == 0) {
        // the verdict is asked again; a repeat is logged only when asked for by the probe
        if (!retry)
            Log("grid " + Hex(grid_) + ": no terrain rows (type " + Num(lt.rows) + ", height " + Num(lh.rows) + ")");
        status_ = "No map here";
        no_rows_ = true;
        retry_tick_ = tick_ + 300;
        if (!retry)
            ProbeGrid("verdict");
        return;
    }
    if (retry)
        Log("grid " + Hex(grid_) + ": terrain rows appeared " + Num(static_cast<long long>(tick_ - level_tick_)) + " ticks after the grid (type " + Num(lt.rows) + ", height " + Num(lh.rows) + ")");
    no_rows_ = false;
    {
        std::scoped_lock lk(mu_);
        rt_.assign(static_cast<std::size_t>(lt.rows), Row{});
        rh_.assign(static_cast<std::size_t>(lh.rows), Row{});
        t_.assign(static_cast<std::size_t>(lt.rows), {});
        h_.assign(static_cast<std::size_t>(lh.rows), {});
        v_.assign(static_cast<std::size_t>(lay_[Layout::kReveal].rows), {});
        v_known_.assign(static_cast<std::size_t>(lay_[Layout::kReveal].rows), 0);
        rows_total_ = lt.rows + lh.rows;
        rows_done_ = 0;
        loading_ = true;
        complete_ = false;
        passes_ = 0;
        fog_ = FogJob{};
    }
    // the headers of the two terrain layers: one read each
    if (!ReadRowHeaders(Layout::kType, rt_, 0, lt.rows) || !ReadRowHeaders(Layout::kHeight, rh_, 0, lh.rows)) {
        Expect("hdr", false, "the terrain row headers cannot be read");
        std::scoped_lock lk(mu_);
        loading_ = false;
        grid_ = 0; // asked again at the next sample
        return;
    }
    int es_t = 0, ne_t = 0, es_h = 0, ne_h = 0;
    for (const Row& r : rt_)
        (r.e > r.b ? ne_t : es_t)++;
    for (const Row& r : rh_)
        (r.e > r.b ? ne_h : es_h)++;
    Log("level grid " + Hex(grid_) + " type rows " + Num(lt.rows) + " (empty " + Num(es_t) + ", with cells " + Num(ne_t) + ") height rows " + Num(lh.rows) + " (empty " + Num(es_h) + ", with cells " + Num(ne_h) +
        ") reveal rows " + Num(lay_[Layout::kReveal].rows) + " bad rows " + Num(static_cast<long long>(bad_rows_)));
    status_.clear();
    for (std::size_t i = 0; i < rt_.size(); ++i)
        if (rt_[i].e == rt_[i].b) {
            rt_[i].done = true;
            ++rows_done_;
        }
    for (std::size_t i = 0; i < rh_.size(); ++i)
        if (rh_[i].e == rh_[i].b) {
            rh_[i].done = true;
            ++rows_done_;
        }
}

// Reads the cells [c0, c1) of one row of layer 3 (height), 5 (type) or 7 (reveal) into the module's own arrays. The row's header was read before (it is the snapshot the read uses).
bool View::LoadRow(int layer, s32 r, bool whole, s32 c0, s32 c1) {
    std::vector<Row>& rows = layer == Layout::kType ? rt_ : layer == Layout::kHeight ? rh_ : rr_;
    Row& row = rows[static_cast<std::size_t>(r)];
    const u64 es = layer == Layout::kHeight ? 2 : layer == Layout::kReveal ? 4 : 1;
    const long long len = static_cast<long long>((row.e - row.b) / es);
    if (whole) {
        c0 = 0;
        c1 = static_cast<s32>(std::min<long long>(len, 1 << 20));
    }
    c0 = std::max<s32>(c0, 0);
    c1 = static_cast<s32>(std::min<long long>(c1, len));
    if (c1 <= c0 && !whole)
        return true;
    std::vector<u8> tmp(static_cast<std::size_t>(std::max<s32>(c1 - c0, 0)) * static_cast<std::size_t>(es));
    if (!tmp.empty() && (tmp.size() > 4 * kMaxRead || !RdBig(row.b + es * static_cast<u64>(c0), tmp.data(), tmp.size()))) {
        Expect("row" + Num(layer) + "_" + Num(r), false, "row " + Num(r) + " of layer " + Num(layer) + " cannot be read");
        ++bad_rows_;
        return false;
    }
    std::scoped_lock lk(mu_);
    if (layer == Layout::kType) {
        auto& v = t_[static_cast<std::size_t>(r)];
        v.assign(static_cast<std::size_t>(len), def_type_);
        std::memcpy(v.data() + c0, tmp.data(), tmp.size());
    } else if (layer == Layout::kHeight) {
        auto& v = h_[static_cast<std::size_t>(r)];
        v.assign(static_cast<std::size_t>(len), def_height_);
        std::memcpy(v.data() + c0, tmp.data(), tmp.size());
    } else {
        auto& v = v_[static_cast<std::size_t>(r)];
        if (v.size() != static_cast<std::size_t>(len))
            v.assign(static_cast<std::size_t>(len), 0);
        for (s32 i = c0; i < c1; ++i) {
            const u32 nv = Get<u32>(tmp.data(), 4 * static_cast<std::size_t>(i - c0));
            if (v[static_cast<std::size_t>(i)] != nv) {
                v[static_cast<std::size_t>(i)] = nv;
                ++v_rev_;
                dirty_ = true;
            }
        }
        v_known_[static_cast<std::size_t>(r)] = 1;
        return true;
    }
    dirty_ = true;
    return true;
}

void View::TerrainStep(int& budget) {
    // the nearest unfinished row to the hero first
    const s32 hcy = hero_.ok ? static_cast<s32>(std::floor(hero_.y / 200.0f)) : 0;
    while (budget > 0) {
        int best = -1, bl = 0;
        s32 bd = 0x7fffffff;
        for (int l : {Layout::kType, Layout::kHeight}) {
            const std::vector<Row>& rows = l == Layout::kType ? rt_ : rh_;
            for (std::size_t r = 0; r < rows.size(); ++r)
                if (!rows[r].done) {
                    const s32 d = std::abs(static_cast<s32>(r) - hcy);
                    if (d < bd) {
                        bd = d;
                        best = static_cast<int>(r);
                        bl = l;
                    }
                }
        }
        if (best < 0)
            return;
        std::vector<Row>& rows = bl == Layout::kType ? rt_ : rh_;
        const bool ok = LoadRow(bl, best, true, 0, 0);
        --budget;
        std::scoped_lock lk(mu_);
        rows[static_cast<std::size_t>(best)].done = true;
        if (ok)
            ++rows_done_;
        else
            rows[static_cast<std::size_t>(best)].e = 0; // a failed read: the verify pass reads the header again and retries when it differs
    }
}

// All terrain rows are in. Read the layer descriptions and the row headers again; a row whose header changed (the generator was still running, or the level was rebuilt)
// is read again. Two quiet passes in a row, or state63c = 2 with one, end the load. The same check runs every 15 s while the level stays.
void View::VerifyStep(int& budget) {
    if (budget < 3)
        return;
    budget -= 3;
    Lay before[8];
    {
        std::scoped_lock lk(mu_);
        std::copy(std::begin(lay_), std::end(lay_), std::begin(before));
    }
    if (!ReadLayers())
        return;
    if (lay_[Layout::kType].rows != before[Layout::kType].rows || lay_[Layout::kHeight].rows != before[Layout::kHeight].rows) {
        DropLevel("the terrain layers changed size");
        StartLevel();
        return;
    }
    std::vector<Row> nt(rt_.size()), nh(rh_.size());
    if (!ReadRowHeaders(Layout::kType, nt, 0, lay_[Layout::kType].rows) || !ReadRowHeaders(Layout::kHeight, nh, 0, lay_[Layout::kHeight].rows))
        return;
    int changed = 0;
    std::scoped_lock lk(mu_);
    for (std::size_t r = 0; r < rt_.size(); ++r)
        if (nt[r].b != rt_[r].b || nt[r].e != rt_[r].e) {
            rt_[r] = nt[r];
            rt_[r].done = rt_[r].e == rt_[r].b;
            if (rt_[r].done)
                t_[r].clear();
            ++changed;
        }
    for (std::size_t r = 0; r < rh_.size(); ++r)
        if (nh[r].b != rh_[r].b || nh[r].e != rh_[r].e) {
            rh_[r] = nh[r];
            rh_[r].done = rh_[r].e == rh_[r].b;
            if (rh_[r].done)
                h_[r].clear();
            ++changed;
        }
    ++passes_;
    verify_tick_ = tick_;
    if (changed) {
        Log("terrain: " + Num(changed) + " row headers changed since the first read (pass " + Num(passes_) + "): those rows are read again");
        rows_done_ = 0;
        for (const Row& r : rt_)
            rows_done_ += r.done;
        for (const Row& r : rh_)
            rows_done_ += r.done;
        quiet_ = 0;
        complete_ = false;
    } else if (!complete_ && (++quiet_ >= 2 || (state63c_ == 2 && quiet_ >= 1) || passes_ >= 6)) {
        complete_ = true;
        complete_tick_ = tick_;
        Log("terrain complete: " + Num(rows_total_) + " rows, " + Num(passes_) + " passes, " + Num(static_cast<long long>(tick_ - level_tick_)) + " ticks after the grid appeared, state63c " + Num(state63c_) + ", bad rows " +
            Num(static_cast<long long>(bad_rows_)));
    }
}

// ---- fog ----
void View::FogStart(bool full) {
    fog_ = FogJob{};
    u8 d[0x20];
    if (!Rd(grid_ + 0xe0, d, sizeof d))
        return;
    const u64 b = Get<u64>(d, 8), e = Get<u64>(d, 16);
    const s32 rows = e >= b && (e - b) % 24 == 0 && (e - b) / 24 <= static_cast<u64>(kMaxRows) ? static_cast<s32>((e - b) / 24) : 0;
    if (!rows && e > b && (e - b) % 24 == 0 && (e - b) / 24 > static_cast<u64>(kMaxRows) && !fog_over_logged_) {
        fog_over_logged_ = true;
        Log("layer " + Num(Layout::kReveal) + " has " + Num(static_cast<long long>((e - b) / 24)) + " rows, over the limit " + Num(kMaxRows));
    }
    {
        std::scoped_lock lk(mu_);
        lay_[Layout::kReveal].begin = b;
        lay_[Layout::kReveal].end = e;
        lay_[Layout::kReveal].rows = rows;
        if (static_cast<s32>(v_.size()) != rows) {
            v_.resize(static_cast<std::size_t>(rows));
            v_known_.resize(static_cast<std::size_t>(rows), 0);
            ++v_rev_;
            dirty_ = true;
        }
        rr_.assign(static_cast<std::size_t>(rows), Row{});
    }
    const s32 cx = hero_.ok ? static_cast<s32>(std::floor(hero_.x / 200.0f)) : 0, cy = hero_.ok ? static_cast<s32>(std::floor(hero_.y / 200.0f)) : 0;
    const s32 R = std::clamp<s32>(std::max<s32>(radius_[0], radius_[1]) / 2 + 6, 12, 48);
    fog_.full = full;
    fog_.lo = full ? 0 : std::max<s32>(0, cy - R);
    fog_.hi = full ? rows : std::min<s32>(rows, cy + R + 1);
    fog_.c0 = cx - R;
    fog_.c1 = cx + R + 1;
    fog_.next = fog_.lo;
    fog_.active = fog_.hi > fog_.lo;
    fog_cx_ = cx;
    fog_cy_ = cy;
    if (!fog_.active)
        return;
    if (!ReadRowHeaders(Layout::kReveal, rr_, fog_.lo, fog_.hi)) {
        fog_.active = false;
        return;
    }
    int empty = 0;
    for (s32 r = fog_.lo; r < fog_.hi; ++r)
        empty += rr_[static_cast<std::size_t>(r)].e == rr_[static_cast<std::size_t>(r)].b;
    if (full)
        Log("fog (whole layer): reveal rows " + Num(rows) + " (empty " + Num(empty) + ", with cells " + Num(rows - empty) + ")");
}

void View::FogStep(int& budget) {
    while (budget > 0 && fog_.active) {
        if (fog_.next >= fog_.hi) {
            fog_.active = false;
            return;
        }
        const s32 r = fog_.next++;
        const Row& row = rr_[static_cast<std::size_t>(r)];
        if (row.e == row.b) { // an empty row: nothing revealed there
            std::scoped_lock lk(mu_);
            if (!v_[static_cast<std::size_t>(r)].empty()) {
                ++v_rev_;
                dirty_ = true;
            }
            v_[static_cast<std::size_t>(r)].clear();
            v_known_[static_cast<std::size_t>(r)] = 1;
            continue;
        }
        --budget;
        s32 c0 = fog_.c0, c1 = fog_.c1;
        const s32 len = static_cast<s32>((row.e - row.b) / 4);
        if (fog_.full) {
            c0 = 0;
            c1 = std::min<s32>(len, static_cast<s32>(kMaxRead / 4));
        }
        LoadRow(Layout::kReveal, r, false, c0, c1);
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------
void View::ReadHero(u64 pawn) {
    u64 root = 0;
    u8 b[0x2c];
    if (!RdPtr(pawn + Layout::PawnRoot, root) || !Rd(root + Layout::RootQuat, b, sizeof b))
        return;
    float q[4], p[3];
    std::memcpy(q, b, 16);
    std::memcpy(p, b + (Layout::RootPos - Layout::RootQuat), 12);
    if (!GoodFloat(p[0]) || !GoodFloat(p[1]) || !GoodFloat(p[2]))
        return;
    const float yaw = GoodFloat(q[0]) && GoodFloat(q[1]) && GoodFloat(q[2]) && GoodFloat(q[3])
                          ? std::atan2(2.0f * (q[3] * q[2] + q[0] * q[1]), 1.0f - 2.0f * (q[1] * q[1] + q[2] * q[2])) * 57.29578f
                          : 0.0f;
    const bool moved = !hero_.ok || std::fabs(p[0] - hero_.x) >= ZoomCmPerPx(ZoomNow()) || std::fabs(p[1] - hero_.y) >= ZoomCmPerPx(ZoomNow()) || std::floor(p[2] * 0.01f) != std::floor(hero_.z * 0.01f) ||
                       std::fabs(yaw - hero_.yaw) >= 4.0f;
    if (moved) {
        hero_ = Hero{p[0], p[1], p[2], yaw, true};
        dirty_ = true;
    }
}

// the game's marker target, computed from the data the game's own function (0xc54920, found by disassembly of build 13f573e3) reads; nothing of the game is called. The computation is
// McdPath::Compute (mcd_path.h), the same code the PC tests run on a dump; it names the offsets and the instructions that show them. The HUD takes this target only when
// GameBP+0x3c8 is set and the list is not drawn (0x100a770): see ReadLists.
bool View::ObjPath(PathResult& out, const std::vector<Pt>& list) {
    McdPath::In in;
    in.main_base = ue_.roots().main_base;
    in.gp = gp_;
    in.hero_ok = hero_.ok;
    in.hx = hero_.x;
    in.hy = hero_.y;
    in.hz = hero_.z;
    in.use_locations = obj_use_ != 0;
    for (const Pt& p : list)
        in.list.push_back(McdPath::Place{p.x, p.y, p.z});
    in.rd = [this](u64 at, void* o, std::size_t n) { return Rd(at, o, n); };
    const long long key = static_cast<long long>(std::floor(hero_.x / 100.0f)) * 100003 + static_cast<long long>(std::floor(hero_.y / 100.0f)) + static_cast<long long>(list.size()) * 7919 + (hero_.ok ? 1 : 0);
    if (key == path_key_ && tick_ < path_tick_ + 120) {
        out = path_;
        return out.ok;
    }
    path_key_ = key;
    path_tick_ = tick_;
    if (path_first_tick_ == 0)
        path_first_tick_ = tick_ ? tick_ : 1;
    McdPath::Out o;
    McdPath::Compute(in, o);
    out = PathResult{};
    out.ok = o.ok;
    out.x = o.x;
    out.y = o.y;
    out.z = o.z;
    out.lines = o.lines;
    out.text = o.Text();
    out.region_id = o.region_id;
    out.list_here = o.list_here;
    out.tables_ok = o.tables_ok;
    path_ = out;
    if (dump_epoch_ != gp_epoch_) { // a new GameBP object is a new level: its dumps start again
        dump_epoch_ = gp_epoch_;
        dump_lines_.clear();
        dump_next_ = 0;
        dump_region_ = -1;
        dump_count_ = 0;
        dump_tick_ = 0;
    }
    // the mapprobe dump: once per level when the tables are ready, again when the hero's region changes (at most kDumpMaxPerLevel per level, kDumpMinGap ticks apart)
    if (pin_probe_ && o.tables_ok && dump_next_ >= dump_lines_.size() && dump_count_ < kDumpMaxPerLevel && ((dump_count_ == 0 && (o.hero_region_ok || tick_ >= path_first_tick_ + 300)) || (dump_count_ > 0 && o.hero_region_ok && o.region_id != dump_region_ && tick_ >= dump_tick_ + kDumpMinGap))) {
        const std::vector<std::string> body = McdPath::BuildDump(in);
        ++dump_seq_;
        ++dump_count_;
        dump_region_ = o.region_id;
        dump_tick_ = tick_;
        dump_lines_.clear();
        dump_next_ = 0;
        for (std::size_t i = 0; i < body.size(); ++i)
            dump_lines_.push_back(McdPath::DumpLine(dump_seq_, i, body.size(), body[i]));
        Log("objective dump " + Num(dump_seq_) + ": " + Num(static_cast<long long>(body.size())) + " lines follow (objdump ...), region " + Num(o.region_id) + ", hero cell level " + Num(dump_count_));
    }
    return out.ok;
}

void View::DumpStep() {
    for (int i = 0; i < kDumpLinesPerTick && dump_next_ < dump_lines_.size(); ++i)
        Log(dump_lines_[dump_next_++]);
}

// Every kPathEvery ticks while the map is on screen: the lists and the marker target again (the target changes when the hero crosses into another region).
void View::ObjStep() {
    if (gp_ && shown_ && tick_ % kPathEvery == 11)
        ReadLists();
    DumpStep();
}

void View::ReadLists() {
    for (int k = 0; k < 2; ++k) {
        const u64 data = k == 0 ? obj_data_ : rew_data_;
        const s32 num = k == 0 ? obj_num_ : rew_num_;
        std::vector<Pt> v;
        if (num > 0 && num <= 64 && McdUe::PlausiblePtr(data)) {
            float f[16 * 3] = {};
            const int n = std::min<s32>(num, 16);
            if (Rd(data, f, static_cast<std::size_t>(n) * 12))
                for (int i = 0; i < n; ++i)
                    if (GoodFloat(f[3 * i]) && GoodFloat(f[3 * i + 1]))
                        v.push_back(Pt{f[3 * i], f[3 * i + 1], f[3 * i + 2], k == 0 ? kMarkObjective : kMarkReward});
        }
        if (k == 0) {
            // the game's HUD marker (0x100a3e0) draws the GameBP's list when bUseLocations is set and the list has places, unless GameBP+0x3c8 is set and the list is not in the hero's region
            // (0xc5b880, and the GameBP is not a LobbyBP: 0x157b740); then it draws the next passage of the region graph (0xc54920), see ObjPath. The old source, the ObjectiveInterestPoint actors
            // (0x10121c0), was found on no mission in runs 39 and 40 (a whole-array sweep in 60 to 70 s each) and is no longer searched.
            const std::vector<Pt> listv = v;
            const std::size_t list_n = v.size();
            u8 b3c8 = 0;
            const bool r3c8 = gp_ && Rd(gp_ + 0x3c8, &b3c8, 1);
            u64 p488 = 0;
            RdPtr(gp_ + 0x488, p488);
            // the answer belongs to the class read now, not to the GameBP's address.
            // One header read per evaluation; the IsA walk only when the class pointer differs from the one the answer was made for. A class that cannot be read is "unknown" (taken as no).
            const u64 gcls = ue_.ClassOf(gp_);
            if (!gcls) {
                if (lobby_known_)
                    Log("LobbyBP: the GameBP's class cannot be read now: the answer is unknown (taken as no)");
                lobby_known_ = false;
                lobby_ = false;
                lobby_cls_ = 0;
            } else if (!lobby_known_ || gcls != lobby_cls_) {
                lobby_ = ue_.ClassIsA(gcls, "LobbyBP");
                lobby_known_ = true;
                lobby_cls_ = gcls;
                Log("LobbyBP: class " + Hex(gcls) + " '" + McdUe::DiagSafe(ue_.ObjectName(gcls), 60) + "' is " + (lobby_ ? "" : "not ") + "a LobbyBP");
            }
            PathResult pr;
            if (r3c8 && b3c8 != 0)
                ObjPath(pr, listv);
            const bool sp58 = lobby_ || pr.list_here || (obj_num_ <= 0 && obj_use_ != 0);
            std::string src = "none";
            if (r3c8 && b3c8 != 0 && !sp58) {
                if (pr.ok) {
                    v.clear();
                    v.push_back(Pt{pr.x, pr.y, pr.z, kMarkObjective});
                    src = "path";
                } else if (!listv.empty() && obj_use_ != 0) {
                    src = "list (path unreadable)";
                } else {
                    v.clear();
                }
            } else if (!listv.empty() && obj_use_ != 0) {
                src = "list";
            } else {
                v.clear();
            }
            if (src == "none")
                v.clear();
            obj_source_ = src;
            std::string key = src + " " + Num(static_cast<long long>(v.size()));
            for (const Pt& p : v)
                key += " " + Num(std::llround(p.x / 100.0f)) + "," + Num(std::llround(p.y / 100.0f));
            std::string pos, lpos;
            for (std::size_t i = 0; i < v.size() && i < 3; ++i)
                pos += (i ? " " : "") + std::string("[") + Num(std::llround(v[i].x)) + "," + Num(std::llround(v[i].y)) + "," + Num(std::llround(v[i].z)) + "]";
            for (std::size_t i = 0; i < listv.size() && i < 3; ++i)
                lpos += (i ? " " : "") + std::string("[") + Num(std::llround(listv[i].x)) + "," + Num(std::llround(listv[i].y)) + "," + Num(std::llround(listv[i].z)) + "]";
            std::string hero = "none";
            if (hero_.ok)
                hero = "[" + Num(std::llround(hero_.x)) + "," + Num(std::llround(hero_.y)) + "," + Num(std::llround(hero_.z)) + "]";
            std::string at;
            if (hero_.ok && !v.empty()) {
                double best = -1;
                for (const Pt& p : v) {
                    const double d = std::hypot(static_cast<double>(p.x - hero_.x), static_cast<double>(p.y - hero_.y)) / 100.0;
                    best = best < 0 || d < best ? d : best;
                }
                at = ", nearest " + Num(std::llround(best)) + " m";
            }
            const std::string state = "(list " + Num(static_cast<long long>(list_n)) + " " + (lpos.empty() ? std::string("-") : lpos) + ", bUseLocations " + Num(obj_use_) + ", GameBP+0x3c8 " + (r3c8 ? Num(b3c8) : std::string("?")) +
                                      ", +0x488 " + (p488 ? "set" : "null") + ", LobbyBP " + (lobby_known_ ? (lobby_ ? "yes" : "no") : "unknown") + ", list in the hero's region " + (pr.list_here ? "yes" : "no") + ")";
            if (key != obj_logged_ || (obj_first_ && (obj_first_tick_ == 0 || tick_ >= obj_first_tick_ + 300))) {
                obj_logged_ = key;
                obj_first_ = false;
                obj_first_tick_ = tick_ ? tick_ : 1;
                Log("objective: source " + src + ", count " + Num(static_cast<long long>(v.size())) + " " + pos + at + ", hero " + hero + " " + state);
                for (std::size_t i = 0; i < pr.lines.size() && i < 16; ++i)
                    Log("objective path: " + pr.lines[i].substr(0, 700));
            }
            if (obj_status_tick_ == 0 || tick_ >= obj_status_tick_ + kPathStatusEvery) {
                obj_status_tick_ = tick_ ? tick_ : 1;
                Log("objective status: source " + src + ", target " + (pos.empty() ? std::string("-") : pos) + ", hero " + hero + " " + state + (pr.text.empty() ? std::string() : "; path: " + pr.text.substr(0, 1400)));
            }
        }
        auto& dst = k == 0 ? objectives_ : rewards_;
        const auto same = [](const std::vector<Pt>& a, const std::vector<Pt>& b) {
            if (a.size() != b.size())
                return false;
            for (std::size_t i = 0; i < a.size(); ++i)
                if (a[i].x != b[i].x || a[i].y != b[i].y)
                    return false;
            return true;
        };
        if (!same(dst, v)) {
            dst = v;
            dirty_ = true;
        }
    }
}

void View::ReadStat() {
    if (!stat_actor_)
        return;
    if (!ue_.VerifyObject(stat_actor_)) {
        ResetStat(); // searched again once
        return;
    }
    u8 h[16];
    if (!Rd(stat_actor_ + Layout::StatTracked, h, 16))
        return;
    const u64 data = Get<u64>(h, 0);
    const s32 num = Get<s32>(h, 8);
    if (num < 0 || num > 4096 || (num > 0 && !McdUe::PlausiblePtr(data)))
        return;
    int st[4] = {0, 0, 0, 0};
    bool have[4] = {false, false, false, false};
    const int n = std::min<s32>(num, 16);
    u8 e[16 * 8] = {};
    if (n > 0 && Rd(data, e, static_cast<std::size_t>(n) * 8))
        for (int k = 0; k < n; ++k) {
            const int type = e[8 * k];
            if (type < 4) {
                st[type] = Get<s32>(e, 8 * static_cast<std::size_t>(k) + 4);
                have[type] = true;
            }
        }
    for (int i = 0; i < 4; ++i) {
        if (st[i] != stats_[i]) {
            dirty_ = true;
            stats_[i] = st[i];
        }
        stat_have_[i] = have[i];
    }
}

void View::ReadPlayers(u64 world) {
    std::vector<Pt> v;
    u8 h[16];
    if (world && Rd(world + Layout::WorldPlayers, h, 16)) {
        const u64 data = Get<u64>(h, 0);
        const s32 num = Get<s32>(h, 8);
        if (num > 1 && num <= 64 && McdUe::PlausiblePtr(data))
            for (s32 i = 0; i < std::min<s32>(num, 4); ++i) {
                s32 w[2] = {};
                if (!Rd(data + 8ull * static_cast<u64>(i), w, 8))
                    continue;
                const u64 ctl = ue_.Object(w[0]);
                u64 pawn = 0, root = 0;
                float p[3] = {};
                if (ctl && RdPtr(ctl + McdUe::Off::ControllerPawn, pawn) && pawn && pawn != last_pawn_ && RdPtr(pawn + Layout::PawnRoot, root) && Rd(root + Layout::RootPos, p, 12) && GoodFloat(p[0]) &&
                    GoodFloat(p[1]))
                    v.push_back(Pt{p[0], p[1], p[2], kMarkPlayer});
            }
    }
    bool same = v.size() == players_.size();
    for (std::size_t i = 0; same && i < v.size(); ++i)
        same = std::fabs(v[i].x - players_[i].x) < 50.0f && std::fabs(v[i].y - players_[i].y) < 50.0f;
    if (!same) {
        players_ = v;
        dirty_ = true;
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------
// the game's map pins. Source: the registry of MapPinComponents (Layout::PinRegistry), the list the game's own map reads (MapTexture2D::updateAndGetAllMapPinActors): one entry per
// component, added when the component registers and removed when it unregisters, so an opened chest whose pin component is destroyed, a picked-up item and a closed door vanish from it
// by themselves. The kind comes from the pin widget class the component names in its mapPinClasses (UMG_LootChestMapPin_*: chest, UMG_TravelEntranceMapPin: door, UMG_ItemMapPin: loot);
// the place from the owning actor's root component (the same read as the hero). Reads only, bounded: kPinsPerTick components a tick, about 4 reads each, only while the tab is shown.
void View::PinStart(u64 world) {
    const u64 main = ue_.roots().main_base;
    pin_list_.clear();
    pin_entry_buf_.clear();
    pin_next_ = 0;
    if (!main || !world)
        return;
    u8 h[16];
    if (!Rd(main + Layout::PinRegistry, h, sizeof h))
        return;
    const u64 elems = Get<u64>(h, 0);
    const s32 count = Get<s32>(h, 8);
    if (count < 1 || count > 256 || !McdUe::PlausiblePtr(elems)) {
        if (!pin_reg_logged_) {
            pin_reg_logged_ = true;
            Log("pins: the registry at main+0x8503628 has " + Num(count) + " elements at " + Hex(elems) + " (expected 1..256 and a pointer); no pins are drawn");
        }
        return;
    }
    const int n = std::min<int>(count, 64);
    u8 e[64 * 32];
    if (!Rd(elems, e, static_cast<std::size_t>(n) * 32))
        return;
    // The registry is a TMap<TWeakObjectPtr<UWorld>, TArray<TWeakObjectPtr<MapPinComponent>>> (a device run; the game's lookup at 0xea9de0 builds a weak pointer from the world, hashes index ^ serial and
    // compares two 32-bit words): an element's key is {int32 object index, int32 serial number} of the world, not its address. The world's index is in its header and its serial in its object array item.
    u64 want = 0;
    bool have_want = false;
    {
        McdUe::ObjectHeader wh;
        u32 serial = 0;
        const u64 item = ue_.ReadHeader(world, wh) && wh.index >= 0 ? ue_.ItemAddress(wh.index) : 0;
        if (item && Rd(item + 0x10, &serial, 4)) {
            want = (static_cast<u64>(serial) << 32) | static_cast<u32>(wh.index);
            have_want = true;
        }
    }
    pin_pass_cur_ = PinPass{};
    pin_pass_cur_.elements = count;
    std::vector<int> pick;
    for (int i = 0; i < n; ++i) {
        const u64 key = Get<u64>(e, 32 * static_cast<std::size_t>(i));
        if (key == world || (have_want && key == want))
            pick.push_back(i);
    }
    if (pick.empty() && have_want) { // the serial may be read from another word than the game's: the object index alone (unique among live objects) is the second choice, said once
        for (int i = 0; i < n; ++i)
            if (static_cast<u32>(Get<u64>(e, 32 * static_cast<std::size_t>(i))) == static_cast<u32>(want))
                pick.push_back(i);
        if (!pick.empty() && !pin_reg_logged_) {
            pin_reg_logged_ = true;
            Log("pins: registry key matched by object index only (key " + Hex(Get<u64>(e, 32 * static_cast<std::size_t>(pick[0]))) + ", world " + Hex(want) + ")");
        }
    }
    pin_pass_cur_.matched = static_cast<int>(pick.size());
    if (pick.empty()) {
        // no element carries this world: every element with a list is taken (a world not yet registered shows nothing; a changed layout still shows its pins), once and said so
        for (int i = 0; i < n; ++i)
            if (Get<s32>(e, 32 * static_cast<std::size_t>(i) + 16) > 0)
                pick.push_back(i);
        pin_pass_cur_.key_fallback = true;
        if (!pin_reg_logged_) {
            pin_reg_logged_ = true;
            Log("pins: no registry element has the world " + Hex(world) + " (weak pointer " + Hex(want) + ") as its key; taking " + Num(static_cast<long long>(pick.size())) + " of " + Num(count) +
                " elements (key of element 0: " + Hex(Get<u64>(e, 0)) + ")");
        }
    }
    for (const int i : pick) {
        const u64 data = Get<u64>(e, 32 * static_cast<std::size_t>(i) + 8);
        const s32 num = Get<s32>(e, 32 * static_cast<std::size_t>(i) + 16);
        const int room = kMaxPins - static_cast<int>(pin_list_.size());
        if (num < 1 || num > 100000 || !McdUe::PlausiblePtr(data) || room <= 0)
            continue;
        const int take = std::min<int>(num, room);
        if (pin_elem_logged_ < 6) { // (a line is written again only when it differs from the last one) // the registry element and the first words of its array, once a pass for the first passes (all variants): the real layout, when the entries do not read as weak pointers
            ++pin_elem_logged_;
            u64 words[6] = {};
            Rd(data, words, std::min<std::size_t>(sizeof words, static_cast<std::size_t>(take) * 8));
            std::string ws;
            for (const u64 x : words)
                ws += " " + Hex(x);
            const std::string el = "pins: registry element " + Num(i) + ": key " + Hex(Get<u64>(e, 32 * static_cast<std::size_t>(i))) + " array " + Hex(data) + " num " + Num(num) + " max " + Num(Get<s32>(e, 32 * static_cast<std::size_t>(i) + 20)) +
                                   "; first words" + ws;
            if (el != pin_elem_last_) {
                pin_elem_last_ = el;
                Log(el);
            } else {
                --pin_elem_logged_;
            }
        }
        // the array holds raw object pointers (8 bytes each, heap addresses), not weak pointers {index, serial}. The game's own reader (0xe84590) builds a weak pointer from each
        // raw entry (0x1a356d0), then skips it when stale (0x1a35890), null or flagged (item byte +0xb & 0x30), reads the object's pointer at +0xe8 (its owner) and asks the object for its pin.
        std::vector<u64> w(static_cast<std::size_t>(take));
        if (!RdBig(data, w.data(), static_cast<std::size_t>(take) * 8))
            continue;
        pin_list_.insert(pin_list_.end(), w.begin(), w.end());
    }
    pin_pass_cur_.listed = static_cast<int>(pin_list_.size());
    ++pin_pass_id_;
    pin_active_ = true;
}

bool View::PinRead(u64 obj, PinRec& r) {
    // an entry is a raw pointer that may be stale (a level ended, the component was destroyed): it is dereferenced only after it is shown to be an object of the object array
    // (the header's own InternalIndex names an item that points back at it), alive, and a pin component. Every exit is one counter.
    const bool want_note = pin_entry_buf_.size() < 12 && pin_entry_logged_ < 36;
    pin_note_.clear();
    pin_reason_ = "refused: not an object pointer";
    if (!McdUe::PlausiblePtr(obj) || (obj & 7) != 0) {
        ++pin_pass_cur_.rej_ptr;
        return false;
    }
    McdUe::ObjectHeader h;
    if (!ue_.ReadHeader(obj, h) || h.index < 0) {
        ++pin_pass_cur_.rej_header;
        pin_reason_ = "refused: unreadable (no object header)";
        return false;
    }
    const u64 item = ue_.ItemAddress(h.index);
    u64 back = 0;
    u32 flags = 0;
    if (want_note)
        pin_note_ = " index " + Num(h.index) + " flags " + Hex(h.flags) + " class '" + McdUe::DiagSafe(ue_.ClassName(obj), 50) + "'";
    if (!item || !RdPtr(item, back) || back != obj || !Rd(item + 8, &flags, 4)) {
        ++pin_pass_cur_.rej_item; // the slot is free or holds another object: the pointer is stale
        pin_reason_ = "refused: not live (not in the object array at its own index)";
        return false;
    }
    if ((flags & (McdUe::Static::kItemUnreachable | McdUe::Static::kItemPendingKill)) != 0) {
        ++pin_pass_cur_.rej_dead;
        pin_reason_ = "refused: dead (pending kill or unreachable)";
        return false;
    }
    const auto known = pins_.find(obj);
    const s32 index = h.index;
    if (known != pins_.end() && known->second.index == index && known->second.obj_cls == h.cls) {
        r = known->second;
    } else {
        if (!ue_.VerifyObject(obj) || (h.flags & (McdUe::Static::kObjClassDefault | McdUe::Static::kObjBeginDestroyed | McdUe::Static::kObjFinishDestroyed)) != 0 || !ue_.InstanceIsA(obj, "MapPinComponent")) {
            // not a pin component: an actor entry (the registry's own function name says "actors") is named as such; there is no verified route from an actor to its pin component, so it is only counted
            const bool is_actor = ue_.InstanceIsA(obj, "Actor");
            const bool header_ok = ue_.VerifyObject(obj);
            if (!header_ok)
                ++pin_pass_cur_.rej_header;
            else
                ++pin_pass_cur_.rej_notpin;
            pin_reason_ = !header_ok ? "refused: unreadable" : is_actor ? "refused: not a pin (an actor)" : "refused: not a pin";
            if (pin_probe_ && pin_raw_logged_ < 12) {
                ++pin_raw_logged_;
                Log("pin probe: entry " + Hex(obj) + " index " + Num(index) + " class '" + McdUe::DiagSafe(ue_.ClassName(obj), 50) + "' flags " + Hex(h.flags) + (is_actor ? " (an actor)" : ""));
            }
            return false;
        }
        r = PinRec{};
        r.comp = obj;
        r.index = index;
        r.obj_cls = h.cls;
        r.actor = h.outer;
        // the game's reader takes the component's owner from +0xe8 (0xe84590 checks that object's flags); the module's own source is the outer. Both are read once a pass start: if they differ, the owner wins
        // when it is a verified object, and the first cases are named
        u64 own = 0;
        if (RdPtr(obj + 0xe8, own) && McdUe::PlausiblePtr(own) && own != h.outer) {
            if (pin_owner_logged_ < 3) {
                ++pin_owner_logged_;
                Log("pins: component " + Hex(obj) + " owner at +0xe8 " + Hex(own) + " differs from its outer " + Hex(h.outer) + (ue_.VerifyObject(own) ? "; the owner is used" : "; the owner is not an object, the outer is used"));
            }
            if (ue_.VerifyObject(own))
                r.actor = own;
        }
        // the pin widget class: the first entry of mapPinClasses (a TMap<enum, class>; elements of 24 bytes: key, class pointer at +8, the hash links) that names a class
        if (!pin_classes_off_) {
            const auto o = ue_.FindPropertyOffset("MapPinComponent", "mapPinClasses");
            pin_classes_off_ = o ? *o : Layout::MapPinClassesFallback;
            if (!pin_off_logged_) {
                pin_off_logged_ = true;
                Log(std::string("pins: MapPinComponent.mapPinClasses at ") + Hex(pin_classes_off_) + (o ? " (by name)" : " (the table of the build; not found by name)"));
            }
        }
        u8 hd[16];
        if (Rd(obj + pin_classes_off_, hd, sizeof hd)) {
            const u64 data = Get<u64>(hd, 0);
            const s32 num = Get<s32>(hd, 8);
            if (num >= 1 && num <= 16 && McdUe::PlausiblePtr(data)) {
                u8 el[16 * 24];
                if (Rd(data, el, static_cast<std::size_t>(num) * 24))
                    for (s32 k = 0; k < num; ++k) {
                        const u64 cls = Get<u64>(el, 24 * static_cast<std::size_t>(k) + 8);
                        if (!McdUe::PlausiblePtr(cls) || !ue_.VerifyObject(cls))
                            continue;
                        std::string name;
                        for (const char ch : ue_.ObjectName(cls)) // letters, digits and '_' only, at most 60 characters: a name from the game goes into a log line
                            if (name.size() < 60 && (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_'))
                                name += ch;
                        int tier = 0;
                        const PinClass pc = ClassifyPin(name, tier);
                        if (r.pin_class.empty() || (r.cls == PinClass::Unknown && pc != PinClass::Unknown)) {
                            r.pin_class = name;
                            r.cls = pc;
                            r.tier = tier;
                        }
                    }
            }
        }
    }
    // the actor: still a live object, and its root's place
    McdUe::ObjectHeader ah;
    if (!ue_.ReadHeader(r.actor, ah) || ah.index < 0 || (ah.flags & (McdUe::Static::kObjBeginDestroyed | McdUe::Static::kObjFinishDestroyed)) != 0) {
        ++pin_pass_cur_.rej_actor;
        pin_reason_ = "refused: actor";
        return false;
    }
    const u64 ai = ue_.ItemAddress(ah.index);
    u32 af = 0;
    if (!ai || !Rd(ai + 8, &af, 4) || (af & (McdUe::Static::kItemUnreachable | McdUe::Static::kItemPendingKill)) != 0) {
        ++pin_pass_cur_.rej_actor;
        pin_reason_ = "refused: actor";
        return false;
    }
    u64 root = 0;
    float p[3] = {};
    if (!RdPtr(r.actor + Layout::ActorRoot, root) || !McdUe::PlausiblePtr(root) || !Rd(root + Layout::RootPos, p, 12) || !GoodFloat(p[0]) || !GoodFloat(p[1]) || !GoodFloat(p[2])) {
        ++pin_pass_cur_.rej_root;
        pin_reason_ = "refused: no place";
        return false;
    }
    r.x = p[0];
    r.y = p[1];
    r.z = p[2];
    pin_reason_ = "kept";
    r.placed = true;
    return true;
}

void View::PinStep() {
    int n = 0;
    while (pin_next_ < pin_list_.size() && n < kPinsPerTick) {
        const u64 obj = pin_list_[pin_next_++];
        ++n;
        PinRec r;
        const bool ok = PinRead(obj, r);
        ++pin_pass_cur_.walked;
        if (ok)
            ++pin_pass_cur_.kept;
        // the first entries of a pass are named whatever came of them (all variants; 12 a pass, 36 in a process): the raw pointer, its class and the outcome
        if (pin_entry_buf_.size() < 12)
            pin_entry_buf_.push_back("pin entry " + Num(static_cast<long long>(pin_next_ - 1)) + " of " + Num(static_cast<long long>(pin_list_.size())) + ": pointer " + Hex(obj) + pin_note_ + " -> " + (pin_reason_ ? pin_reason_ : "?"));
        if (!ok) {
            pins_.erase(obj); // gone or not readable now: dropped, found again next pass if it is back
            continue;
        }
        const bool fresh = pins_.find(r.comp) == pins_.end();
        r.pass = pin_pass_id_;
        pins_[r.comp] = r;
        if (fresh) {
            const int seen = ++pin_seen_[r.pin_class];
            if (seen == 1) {
                int tier = 0;
                const PinClass pc = ClassifyPin(r.pin_class, tier);
                static const char* const kNames[] = {"UNKNOWN (not drawn)", "skipped (drawn from the lists)", "chest", "door", "loot (a diamond: the game tints it by rarity, not read)", "other"};
                Log("pins: pin class '" + (r.pin_class.empty() ? std::string("(none read)") : r.pin_class) + "' is " + kNames[static_cast<int>(pc)] + (pc == PinClass::Chest ? " tier " + Num(tier) : pc == PinClass::Other ? std::string(" kind ") + Num(tier) + (art_state_[6 + tier] == 1 ? " (the game's picture)" : " (a drawn shape)") : "") + "; owner class '" +
                    McdUe::DiagSafe(ue_.ClassName(r.actor), 50) + "'");
            }
            if (pin_probe_ && pin_probe_lines_ < 200) {
                ++pin_probe_lines_;
                Log("pin probe: component " + Hex(r.comp) + " actor " + Hex(r.actor) + " '" + McdUe::DiagSafe(ue_.ClassName(r.actor), 50) + "' pin '" + r.pin_class + "' at cm " + Num(std::lround(r.x)) + " " +
                    Num(std::lround(r.y)) + " " + Num(std::lround(r.z)));
            }
        }
    }
    if (pin_next_ >= pin_list_.size())
        PinFinish();
}

void View::PinFinish() {
    pin_active_ = false;
    ++pin_passes_;
    for (auto it = pins_.begin(); it != pins_.end();) {
        if (it->second.pass != pin_pass_id_)
            it = pins_.erase(it); // not in this pass's list: unregistered
        else
            ++it;
    }
    PinMarks();
    pin_pass_info_ = pin_pass_cur_;
    const PinPass& pp = pin_pass_info_;
    const PinCounts& c = pin_counts_;
    const int refused = pp.rej_ptr + pp.rej_item + pp.rej_dead + pp.rej_header + pp.rej_notpin + pp.rej_actor + pp.rej_root;
    if (pp.walked != pp.kept + refused || pp.walked != pp.listed) // every exit of the walk is one counter: a gap is a bug of this module, said in red
        Log("[RED] pins: the walk lost entries: listed " + Num(pp.listed) + " walked " + Num(pp.walked) + " kept " + Num(pp.kept) + " refused " + Num(refused));
    // the counts line is logged when it changes, also when everything is zero; it carries what the registry showed: elements, those matched to the world, weak pointers listed, and why some were refused
    const std::string line = "chests " + Num(c.chests) + " doors " + Num(c.doors) + " loot " + Num(c.loot) + " other " + Num(c.other) + " (components " + Num(c.components) + ", skipped " + Num(c.skipped) + ", unknown " + Num(c.unknown) +
                             "; registry elements " + Num(pp.elements) + (pp.key_fallback ? " none matched the world" : " matched " + Num(pp.matched)) + ", entries " + Num(pp.listed) + ", walked " + Num(pp.walked) + " of " + Num(pp.listed) + ", kept " + Num(pp.kept) + ", refused: bad pointer " + Num(pp.rej_ptr) + ", not live " + Num(pp.rej_item) + ", dead " +
                             Num(pp.rej_dead) + ", unreadable " + Num(pp.rej_header) + ", not a pin " + Num(pp.rej_notpin) + ", actor " + Num(pp.rej_actor) + ", no place " + Num(pp.rej_root) + ")";
    if (line != pin_counts_logged_) {
        pin_counts_logged_ = line;
        for (const std::string& e : pin_entry_buf_) // the entries behind a changed line, at most 36 lines in a process
            if (pin_entry_logged_ < 36) {
                ++pin_entry_logged_;
                Log(e);
            }
        Log("markers: " + line);
    }
}

void View::PinMarks() {
    PinCounts c;
    std::vector<Pt> marks;
    for (const auto& kv : pins_) {
        const PinRec& r = kv.second;
        ++c.components;
        if (!r.placed)
            continue;
        switch (r.cls) {
        case PinClass::Chest:
            ++c.chests;
            marks.push_back(Pt{r.x, r.y, r.z, kMarkChest, r.tier});
            break;
        case PinClass::Door:
            ++c.doors;
            marks.push_back(Pt{r.x, r.y, r.z, kMarkDoor, 0});
            break;
        case PinClass::Loot:
            ++c.loot;
            marks.push_back(Pt{r.x, r.y, r.z, kMarkLoot, 0});
            break;
        case PinClass::Other:
            ++c.other;
            marks.push_back(Pt{r.x, r.y, r.z, kMarkOther, r.tier});
            break;
        case PinClass::Skip:
            ++c.skipped;
            break;
        default:
            ++c.unknown;
            break;
        }
    }
    // the same set (kind and place within 25 cm) does not redraw the picture
    std::sort(marks.begin(), marks.end(), [](const Pt& a, const Pt& b) { return a.kind != b.kind ? a.kind < b.kind : a.x != b.x ? a.x < b.x : a.y < b.y; });
    bool same = marks.size() == pin_marks_.size();
    for (std::size_t i = 0; same && i < marks.size(); ++i)
        same = marks[i].kind == pin_marks_[i].kind && marks[i].tier == pin_marks_[i].tier && std::fabs(marks[i].x - pin_marks_[i].x) < 25.0f && std::fabs(marks[i].y - pin_marks_[i].y) < 25.0f;
    pin_counts_ = c;
    if (!same) {
        pin_marks_ = std::move(marks);
        dirty_ = true;
    }
}

// the pins that move are read again between the full passes (every kMapPinsEvery ticks): the raid captain walks and dropped loot falls and rolls. kPinMoversPerTick of them a tick, the same
// checks as a pass (PinRead verifies the component, its owner and the root before it gives a place); one that fails is dropped here and found again by the next pass. Not while a pass runs.
void View::PinMovers() {
    if (pin_active_ || pins_.empty())
        return;
    std::vector<u64> movers;
    for (const auto& kv : pins_)
        if (kv.second.cls == PinClass::Other || kv.second.cls == PinClass::Loot)
            movers.push_back(kv.first);
    if (movers.empty())
        return;
    std::sort(movers.begin(), movers.end());
    bool moved = false;
    for (int n = 0; n < kPinMoversPerTick; ++n) {
        const u64 comp = movers[mover_next_++ % movers.size()];
        auto it = pins_.find(comp);
        if (it == pins_.end())
            continue;
        const PinPass keep = pin_pass_cur_; // PinRead counts its refusals into the pass; a refresh is not part of one
        PinRec r;
        const bool ok = PinRead(comp, r);
        pin_pass_cur_ = keep;
        if (!ok) {
            pins_.erase(it);
            moved = true;
            continue;
        }
        r.pass = it->second.pass;
        if (std::fabs(r.x - it->second.x) >= 25.0f || std::fabs(r.y - it->second.y) >= 25.0f)
            moved = true;
        it->second = r;
    }
    if (moved)
        PinMarks();
}

// The bounded search for the MapStatActor (and for the GameBP when the registry fails): one pass over the newest kStatSweepSpan array slots after a world change, never again until the next one.
void View::StatFind() {
    if (!stat_sweep_ || tick_ % kStatSweepEvery != 0)
        return;
    if (stat_cursor_ <= 0 && !stat_active_) {
        const s32 n = ue_.ObjectCount();
        if (n <= 0)
            return;
        stat_cursor_ = n - 1;
        stat_floor_ = std::max<s32>(0, n - kStatSweepSpan);
        stat_active_ = true;
        // the actor is created with the level, right after the GameBP in the object array, but the newest-first pass needed 45 s
        // to come down to them. With the GameBP known, the pass starts just above its slot and goes down; only when that window has nothing does it continue from the newest.
        McdUe::ObjectHeader gh;
        if (stat_seed_ && gp_ && ue_.ReadHeader(gp_, gh) && gh.index > 0 && gh.index < n) {
            stat_seed_ = false;
            stat_cursor_ = std::min<s32>(n - 1, gh.index + kStatSeedAbove);
            stat_floor_ = std::max<s32>(0, gh.index - kStatSeedBelow);
            stat_in_seed_ = true;
            Log("MapStatActor search starts at the GameBP's slot " + Num(gh.index) + " of " + Num(n));
        }
    }
    const bool want_gp = gp_ == 0;
    const bool want_stat = stat_actor_ == 0;
    const s32 next = ue_.SweepObjectsDown(stat_cursor_, kStatSweepObjects, kStatSweepBudgetUs, [&](u64 object, const McdUe::ObjectHeader& h, u32 item_flags) {
        if ((item_flags & (McdUe::Static::kItemUnreachable | McdUe::Static::kItemPendingKill)) != 0 || (h.flags & McdUe::Static::kObjClassDefault) != 0)
            return;
        auto it = stat_cls_.find(h.cls);
        if (it == stat_cls_.end()) {
            int c = ue_.ClassIsA(h.cls, "MapStatActor") ? 1 : ue_.ClassIsA(h.cls, "GameBP") ? 2 : 0;
            if (stat_cls_.size() < 8192)
                it = stat_cls_.emplace(h.cls, c).first;
            else
                return;
        }
        if (it->second == 1 && !stat_actor_) {
            stat_actor_ = object;
            Log("MapStatActor " + Hex(object) + " found by the sweep");
        } else if (it->second == 2 && want_gp && !gp_) {
            gp_ = object;
            fallback_gp_ = true;
            Log("GameBP " + Hex(object) + " found by the sweep (the registry had none)");
        }
    });
    stat_cursor_ = next;
    const bool done = (!want_gp || gp_) && (!want_stat || stat_actor_);
    if (!done && stat_cursor_ < stat_floor_ && stat_in_seed_) { // the window around the GameBP had nothing: the whole pass from the newest slot, as before
        stat_in_seed_ = false;
        stat_active_ = false;
        stat_cursor_ = 0;
        Log("MapStatActor not near the GameBP: the pass starts at the newest slot");
        return;
    }
    if (done || stat_cursor_ < stat_floor_) {
        stat_in_seed_ = false;
        stat_sweep_ = false;
        stat_active_ = false;
        stat_cursor_ = 0;
        stat_sweep_done_ = tick_ ? tick_ : 1;
        if (!done)
            Log("the sweep ended without " + std::string(want_gp && !gp_ ? "a GameBP" : "a MapStatActor"));
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------
// WHOLE fits what is known. The game's own full-screen map is one fixed scale that shows the revealed area (lit where the hero has been, a dim
// outline where it has been seen) and nothing else: it does not scale the unseen level in. So WHOLE here is "the largest of the four scales that shows every revealed cell (the terrain's
// extent in a camp, which has no fog) around the hero, with a 40 px margin, and the smallest scale when none does". FAR, NORMAL and CLOSE stay fixed. Called with mu_ held.
int View::EffectiveZoom() {
    if (zoom_ != 0 || !hero_.ok) {
        eff_last_ = zoom_;
        eff_pub_ = -1;
        return zoom_;
    }
    if (v_rev_ != fit_rev_ || fit_terrain_ != (camp_ || v_.empty())) {
        fit_rev_ = v_rev_;
        fit_terrain_ = camp_ || v_.empty();
        s32 x0 = 0x7fffffff, x1 = -1, y0 = 0x7fffffff, y1 = -1;
        if (fit_terrain_) {
            y0 = 0;
            y1 = static_cast<s32>(t_.size()) - 1;
            x0 = 0;
            for (const auto& r : t_)
                x1 = std::max<s32>(x1, static_cast<s32>(r.size()) - 1);
        } else {
            for (std::size_t r = 0; r < v_.size(); ++r)
                for (std::size_t x = 0; x < v_[r].size(); ++x)
                    if (v_[r][x] != 0) {
                        x0 = std::min<s32>(x0, static_cast<s32>(x));
                        x1 = std::max<s32>(x1, static_cast<s32>(x));
                        y0 = std::min<s32>(y0, static_cast<s32>(r));
                        y1 = std::max<s32>(y1, static_cast<s32>(r));
                    }
        }
        fit_ok_ = x1 >= x0 && y1 >= y0;
        fit_[0] = x0;
        fit_[1] = x1;
        fit_[2] = y0;
        fit_[3] = y1;
    }
    int level = 0;
    if (fit_ok_) {
        for (int l = kZoomLevels - 1; l >= 0 && level == 0; --l) {
            const float cmpp = ZoomCmPerPx(l);
            bool fits = true;
            for (int k = 0; k < 4 && fits; ++k) {
                float rx = static_cast<float>(((k & 1) ? fit_[1] + 1 : fit_[0]) * 200) - hero_.x, ry = static_cast<float>(((k & 2) ? fit_[3] + 1 : fit_[2]) * 200) - hero_.y;
                GridToScreen(rx, ry);
                fits = std::fabs(rx) / cmpp <= kImgW / 2.0f - 40.0f && std::fabs(ry) / cmpp <= kImgH / 2.0f - 40.0f;
            }
            if (fits)
                level = l;
        }
    }
    if (level != eff_last_) {
        Log(std::string("whole level fits at zoom ") + kZoomName[level] + (fit_ok_ ? "" : " (nothing known yet)"));
        eff_last_ = level;
    }
    if (zoom_ == 0) {
        eff_pub_ = fit_ok_ && level >= 1 ? level : -1;
    }
    return level;
}

Scene View::MakeScene() {
    Scene s;
    s.hx = hero_.x;
    s.hy = hero_.y;
    s.hz = hero_.z;
    s.zoom = EffectiveZoom();
    scene_zoom_ = s.zoom;
    s.yaw = hero_.yaw;
    s.hero_ok = hero_.ok;
    s.step = step_;
    s.no_fog = camp_;
    for (const Pt& p : objectives_)
        s.marks.push_back(p);
    for (const Pt& p : rewards_)
        s.marks.push_back(p);
    for (const Pt& p : players_)
        s.marks.push_back(p);
    for (const Pt& p : pin_marks_)
        s.marks.push_back(p);
    s.chests_open = stats_[0];
    s.chests = stats_[1];
    s.secrets_found = stats_[2];
    s.secrets = stats_[3];
    return s;
}

void View::Status() {
    std::string st;
    if (!gp_)
        st = "Waiting for a mission";
    else if (too_large_)
        st = "Map too large";            // a layer over kMaxRows: its own words, not an empty level
    else if (!McdUe::PlausiblePtr(grid_))
        st = tick_ < level_tick_ + kNoMapAfterTicks ? "Loading the map" : "No map here"; // right after a level change the grid is not there yet (the camp showed "no map" for 5 s): neutral words
    else if (lay_[Layout::kType].rows == 0)
        st = tick_ < level_tick_ + kNoMapAfterTicks ? "Loading the map" : "No map here";
    else if (!complete_)
        st = "Loading the map " + Num(rows_total_ ? 100LL * rows_done_ / rows_total_ : 0) + "%";
    if (st != status_) {
        status_ = st;
        dirty_ = true;
    }
    std::string c;
    if (stat_actor_ || stat_have_[0] || stat_have_[1] || stat_have_[2] || stat_have_[3])
        c = "Chests " + Num(stats_[0]) + "/" + Num(stats_[1]) + "  Secrets " + Num(stats_[2]) + "/" + Num(stats_[3]);
    counts_ = c;
    // the legend card's two numbers and the objective's distance (the page draws them as text; the picture keeps its own marker labels)
    {
        const bool have = stat_actor_ || stat_have_[0] || stat_have_[1] || stat_have_[2] || stat_have_[3];
        const std::string ch = have ? Num(stats_[0]) + "/" + Num(stats_[1]) : std::string{};
        const std::string se = have ? Num(stats_[2]) + "/" + Num(stats_[3]) : std::string{};
        std::string ob;
        if (hero_.ok && !objectives_.empty()) {
            double best = -1;
            for (const Pt& p : objectives_) {
                const double d = std::hypot(static_cast<double>(p.x - hero_.x), static_cast<double>(p.y - hero_.y)) / 100.0;
                if (best < 0 || d < best)
                    best = d;
            }
            ob = Num(static_cast<long long>(std::llround(best))) + " m";
        }
        objective_m_ = ob.empty() ? -1 : std::stoll(ob);
        if (ch != chests_ || se != secrets_ || ob != objective_) {
            chests_ = ch;
            secrets_ = se;
            objective_ = ob;
        }
    }
    char d[400];
    std::snprintf(d, sizeof d, "gp %s%s grid %s rows %d/%d pass %d s63c %d shown %llu ticks reads %llu maxload %llu maxsteady %llu renders %llu bad %llu", Hex(gp_).c_str(), fallback_gp_ ? " (sweep)" : "", Hex(grid_).c_str(), rows_done_, rows_total_, passes_,
                  static_cast<int>(state63c_), static_cast<unsigned long long>(shown_ticks_), static_cast<unsigned long long>(reads_total_), static_cast<unsigned long long>(reads_max_load_), static_cast<unsigned long long>(reads_max_steady_), static_cast<unsigned long long>(renders_), static_cast<unsigned long long>(bad_rows_));
    {
        std::string al;
        {
            std::scoped_lock lk(mu_);
            al = art_line_;
        }
        if (al != art_logged_) {
            art_logged_ = al;
            if (!al.empty())
                Log("marker art: " + al);
        }
        diag_ = std::string(d) + (al.empty() ? " art not asked yet" : " art " + al);
    }
}

void View::Publish() {
    if (!dirty_ || tick_ < last_pub_tick_ + 6)
        return;
    dirty_ = false;
    last_pub_tick_ = tick_;
    ++rev_;
    key_ = "module:mcd:map:" + Num(static_cast<long long>(rev_));
    std::scoped_lock lk(mu_);
    ring_[rev_ % 4].rev = rev_;
    ring_[rev_ % 4].sc = MakeScene();
}

Window View::ExtractWindow(double hx_cm, double hy_cm, int zoom) {
    Window w;
    const int half = WinHalfCells(kZoomPx[ClampZoom(zoom)]);
    const s32 cx0 = static_cast<s32>(std::floor(hx_cm / 200.0)), cy0 = static_cast<s32>(std::floor(hy_cm / 200.0));
    s32 x_lo = cx0 - half, x_hi = cx0 + half, y_lo = cy0 - half, y_hi = cy0 + half;
    std::scoped_lock lk(mu_);
    // clipped to the level where the cells outside it are not drawn anyway (the far zoom's window would be 760 cells wide; a level is about 230 rows): rows 0..rt_.size(), columns 0..the longest row
    if (def_type_ != 0 && def_type_ != 3 && !rt_.empty()) {
        std::size_t cols = 0;
        for (const auto& r : t_)
            cols = std::max(cols, r.size());
        x_lo = std::max<s32>(x_lo, 0);
        y_lo = std::max<s32>(y_lo, 0);
        x_hi = std::min<s32>(x_hi, static_cast<s32>(cols));
        y_hi = std::min<s32>(y_hi, static_cast<s32>(rt_.size()));
    }
    w.x0 = x_lo;
    w.y0 = y_lo;
    w.w = std::max<s32>(0, x_hi - x_lo);
    w.h = std::max<s32>(0, y_hi - y_lo);
    const std::size_t n = static_cast<std::size_t>(w.w) * static_cast<std::size_t>(w.h);
    w.type.assign(n, 0xff);
    w.height.assign(n, 0);
    w.reveal.assign(n, 0);
    w.camp = camp_;
    w.any_reveal_rows = false; // the hero has revealed something: some reveal row has cells (a level whose reveal rows are all empty is still unexplored)
    for (const auto& vr : v_)
        if (!vr.empty()) {
            w.any_reveal_rows = true;
            break;
        }
    for (int iy = 0; iy < w.h; ++iy) {
        const s32 y = w.y0 + iy;
        const bool in_t = y >= 0 && y < static_cast<s32>(rt_.size()), in_h = y >= 0 && y < static_cast<s32>(rh_.size()), in_v = y >= 0 && y < static_cast<s32>(v_.size());
        for (int ix = 0; ix < w.w; ++ix) {
            const s32 x = w.x0 + ix;
            const std::size_t k = static_cast<std::size_t>(iy) * static_cast<std::size_t>(w.w) + static_cast<std::size_t>(ix);
            if (in_t && rt_[static_cast<std::size_t>(y)].done) {
                const auto& r = t_[static_cast<std::size_t>(y)];
                w.type[k] = x >= 0 && x < static_cast<s32>(r.size()) ? r[static_cast<std::size_t>(x)] : def_type_;
            } else if (!in_t && !rt_.empty())
                w.type[k] = def_type_; // outside the level
            if (in_h && rh_[static_cast<std::size_t>(y)].done) {
                const auto& r = h_[static_cast<std::size_t>(y)];
                w.height[k] = x >= 0 && x < static_cast<s32>(r.size()) ? r[static_cast<std::size_t>(x)] : def_height_;
            } else if (!in_h)
                w.height[k] = def_height_;
            else
                w.type[k] = 0xff; // the height of this row is not in yet: the cell stays unknown
            if (in_v && x >= 0 && x < static_cast<s32>(v_[static_cast<std::size_t>(y)].size()))
                w.reveal[k] = static_cast<u8>(std::min<u32>(v_[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)], 255u));
        }
    }
    return w;
}

// the three marker pictures. The first version asked once and never again: a miss (the art index not ready, a read that failed) left the drawn shapes for the whole run, and the
// reward picture was asked for under a wrong path (it lives in UI/Materials/Map/, not in Pins/). Now a failed one is asked again every few seconds, and the reason is kept for the diagnostics.
// the top left cw x ch of a picture, scaled to ow x oh by an area average in premultiplied alpha (the same kind of box filter as the art layer's BoxResample). False when the picture is
// smaller than the crop (a texture of another size than the one the offsets were measured on: the whole picture is not drawn rather than a wrong part of it).
bool CropScale(const Sprite& src, int cw, int ch, int ow, int oh, Sprite& out) {
    out = {};
    if (!src.Valid() || cw <= 0 || ch <= 0 || ow <= 0 || oh <= 0 || src.w < cw || src.h < ch || ow > 256 || oh > 256)
        return false;
    out.w = ow;
    out.h = oh;
    out.rgba.assign(static_cast<std::size_t>(ow) * static_cast<std::size_t>(oh) * 4, 0);
    const double sx = static_cast<double>(cw) / ow, sy = static_cast<double>(ch) / oh;
    for (int y = 0; y < oh; ++y)
        for (int x = 0; x < ow; ++x) {
            double acc[4] = {0, 0, 0, 0}, wt = 0;
            for (int j = static_cast<int>(y * sy); j < ch && j < (y + 1) * sy; ++j) {
                const double cy = std::min<double>((y + 1) * sy, j + 1) - std::max<double>(y * sy, j);
                for (int i = static_cast<int>(x * sx); i < cw && i < (x + 1) * sx; ++i) {
                    const double c = cy * (std::min<double>((x + 1) * sx, i + 1) - std::max<double>(x * sx, i));
                    if (c <= 0)
                        continue;
                    const u8* p = &src.rgba[(static_cast<std::size_t>(j) * static_cast<std::size_t>(src.w) + static_cast<std::size_t>(i)) * 4];
                    const double a = p[3] / 255.0;
                    acc[0] += c * a * p[0];
                    acc[1] += c * a * p[1];
                    acc[2] += c * a * p[2];
                    acc[3] += c * a;
                    wt += c;
                }
            }
            u8* o = &out.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(ow) + static_cast<std::size_t>(x)) * 4];
            if (wt > 0 && acc[3] > 0) {
                for (int k = 0; k < 3; ++k)
                    o[k] = static_cast<u8>(std::clamp(acc[k] / acc[3] + 0.5, 0.0, 255.0));
                o[3] = static_cast<u8>(std::clamp(acc[3] / wt * 255.0 + 0.5, 0.0, 255.0));
            }
        }
    return true;
}

bool View::FetchArt() {
    if (!art_fn_)
        return false;
    struct Spec {
        const char* name;
        const char* path;
        int w, h;
        Sprite Art::*sprite; // null: Art::other[i - 7]
        int src_w = 0, src_h = 0, crop_w = 0, crop_h = 0; // the texture is asked at src_w x src_h (its own size) and its top left crop_w x crop_h is scaled to w x h (see CropScale)
    };
    // the chest icons (60 x 55 in the paks) and the door (70 x 84), asked at about half size: the arrays of Spec could not name an array element, so the chests are three entries
    static const Spec kSpecs[kArtCount] = {{"objective", "UI/Materials/Hints/objective_marker", 24, 28, &Art::objective, 128, 128, 100, 116}, // the HUD's gold hexagon (was Pins/questmarker, a shield with a sword): 100 x 116 of the 128 x 128 texture, the rest is opaque black padding
                                           {"reward", "UI/Materials/Map/treasuremarker", 28, 28, &Art::reward},
                                           {"player", "UI/Materials/Map/Pins/player_dot", 16, 16, &Art::player},
                                           {"chest1", "UI/Materials/Map/Pins/mapicon_chest", 30, 28, &Art::chest1},
                                           {"chest2", "UI/Materials/Map/Pins/mapicon_chest_lev2", 30, 28, &Art::chest2},
                                           {"chest3", "UI/Materials/Map/Pins/mapicon_chest_lev3", 30, 28, &Art::chest3},
                                           {"door", "UI/Materials/Map/Pins/dungeon_door", 26, 32, &Art::door},
                                           // the other pins' textures, read from the pin widgets (UMG_*MapPin: Brush texture of the image). Pak chunks 0, 4 and 50 of the update: all in the overlay list.
                                           {"mystery", "Actors/Items/Tokens/MysteryToken/mapicon_mystery", 30, 30, nullptr},
                                           {"captain", "Actors/Items/Tokens/DifficultyToken/mapicon_raidcaptain", 30, 30, nullptr},
                                           {"difficulty", "Actors/Items/Tokens/DifficultyToken/mapicon_dificulty", 30, 30, nullptr},
                                           {"merchant", "UI/Materials/MissionSelectMap/legend/Marker_merchant", 30, 28, nullptr},
                                           {"podium", "UI/Materials/MissionSelectMap/legend/Marker_TowerSavePoint", 30, 28, nullptr},
                                           {"oxygen", "Effects/Materials/Bubbles/mapicon_Bubble", 26, 26, nullptr},
                                           {"poi", "UI/Materials/Notification/node_event_inline", 24, 24, nullptr},
                                           {"secrets", "UI/Materials/Map/mini-icon_secrets_found", 28, 26, &Art::secrets}};
    const long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    bool changed = false;
    for (int i = 0; i < kArtCount; ++i) {
        if (art_state_[i] == 1 || (art_state_[i] == 2 && (art_fails_[i] >= 20 || now < art_next_ms_[i])))
            continue;
        std::string why;
        Sprite sp;
        bool ok;
        if (kSpecs[i].crop_w > 0) {
            Sprite full;
            ok = art_fn_(kSpecs[i].path, kSpecs[i].src_w, kSpecs[i].src_h, full, &why) && CropScale(full, kSpecs[i].crop_w, kSpecs[i].crop_h, kSpecs[i].w, kSpecs[i].h, sp);
            if (!ok && why.empty())
                why = "crop failed";
        } else {
            ok = art_fn_(kSpecs[i].path, kSpecs[i].w, kSpecs[i].h, sp, &why) && sp.Valid();
        }
        if (ok) {
            (kSpecs[i].sprite ? art_.*(kSpecs[i].sprite) : art_.other[i - 7]) = std::move(sp);
            art_state_[i] = 1;
            art_why_[i].clear();
        } else {
            art_state_[i] = 2;
            ++art_fails_[i];
            art_next_ms_[i] = now + 3000LL * std::min(art_fails_[i], 5);
            art_why_[i] = McdUe::DiagSafe(why.empty() ? std::string("failed") : why, 40);
        }
        changed = true;
    }
    if (changed) {
        std::string l;
        for (int i = 0; i < kArtCount; ++i)
            l += std::string(i ? ", " : "") + kSpecs[i].name + " " + (art_state_[i] == 1 ? "art" : "fallback (" + art_why_[i] + ", tried " + Num(art_fails_[i]) + ")");
        std::scoped_lock lk(mu_);
        art_line_ = l;
    }
    return true;
}

bool View::RenderKey(const std::string& key, int& w, int& h, std::vector<u8>& rgba) {
    static const std::string kPrefix = "module:mcd:map:";
    if (key.compare(0, kPrefix.size(), kPrefix) != 0)
        return false;
    const unsigned long long rev = std::strtoull(key.c_str() + kPrefix.size(), nullptr, 10);
    Scene sc;
    {
        std::scoped_lock lk(mu_);
        const Pub& p = ring_[rev % 4];
        if (p.rev == rev && rev != 0)
            sc = p.sc;
        else {
            // an older revision than the ring keeps (or none yet): the newest scene is the right picture
            std::uint64_t best = 0;
            for (const Pub& q : ring_)
                if (q.rev >= best) {
                    best = q.rev;
                    sc = q.sc;
                }
        }
    }
    std::scoped_lock alk(art_mu_);
    FetchArt();
    const auto t0 = std::chrono::steady_clock::now();
    const Window win = ExtractWindow(sc.hx, sc.hy, sc.zoom);
    const auto t1 = std::chrono::steady_clock::now();
    Render(win, sc, &art_, rgba);
    const auto t2 = std::chrono::steady_clock::now();
    w = kImgW;
    h = kImgH;
    ++renders_;
    // the cost per picture, logged every 30 s (Step)
    const auto us = [](auto a, auto b) { return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(b - a).count()); };
    const std::uint64_t total = us(t0, t2);
    rs_n_.fetch_add(1);
    rs_sum_.fetch_add(total);
    rs_win_.fetch_add(us(t0, t1));
    std::uint64_t m = rs_max_.load();
    while (total > m && !rs_max_.compare_exchange_weak(m, total)) {
    }
    return true;
}

// The render time line (every 30 s, and when the zoom changes), with the zoom the pictures were drawn at.
void View::LogRender() {
    const std::uint64_t n = rs_n_.exchange(0), sum = rs_sum_.exchange(0), win = rs_win_.exchange(0), mx = rs_max_.exchange(0);
    if (!n && tick_ % 1800 != 2)
        return;
    char b[240];
    std::snprintf(b, sizeof b, "render (zoom %s): %llu pictures in the last 30 s, %.2f ms each on average (of which the window %.2f ms), worst %.2f ms", kZoomName[zoom_], static_cast<unsigned long long>(n),
                  n ? sum / 1000.0 / static_cast<double>(n) : 0.0, n ? win / 1000.0 / static_cast<double>(n) : 0.0, mx / 1000.0);
    Log(b);
}

void View::Step(std::uint64_t tick, u64 pawn, const std::function<u64()>& world_of) {
    tick_ = tick;
    reads_tick_ = 0;
    const char* page = host_ && host_->get_text ? host_->get_text(host_->userdata, "__page") : nullptr;
    page_known_ = page != nullptr;
    shown_ = page_known_ && std::strcmp(page, "map") == 0;
    if (!shown_ || !pawn)
        return; // the map tab is not on screen: no read at all
    ++shown_ticks_;
    // the zoom level is the page's persisted flag (not a game read). A change redraws at once; zooming out also starts the whole-layer reveal pass now, since the picture shows far more than the
    // near window around the hero keeps current. Nothing already read is read again.
    if (host_ && host_->get_i64) {
        const int z = ClampZoom(host_->get_i64(host_->userdata, kZoomFlagKey, kZoomDefault));
        if (z != zoom_) {
            LogRender();
            Log(std::string("zoom ") + kZoomName[zoom_] + " -> " + kZoomName[z]);
            if (z < zoom_)
                fog_full_tick_ = 0;
            zoom_ = z;
            dirty_ = true;
        }
    }
    int budget = McdRates::kMapSliceReads;
    const bool base = tick % period_ == 3;
    const bool ident_now = base || (!gp_ && tick % 20 == 5);
    if (ident_now)
        Identity(tick, pawn, world_of);
    // the hero read (2 reads, every 6th tick) waits one tick when the identity pass (7 reads at a level's start) runs on the same tick: they met every third level start (tick = 43 mod 60) and
    // with the terrain slice made 15 reads in one tick where every other start made 11 or 13
    if (hero_deferred_ || tick % McdRates::kMapHeroEvery == 1) {
        if (ident_now) {
            hero_deferred_ = true;
        } else {
            hero_deferred_ = false;
            ReadHero(pawn);
        }
    }
    if (gp_ && McdUe::PlausiblePtr(grid_) && no_rows_ && tick >= retry_tick_) { // every 5 s for the first minute, then every 15 s
        ++retries_;
        retry_tick_ = tick + (retries_ < 12 ? 300 : 900);
        StartLevel(true);
        if (no_rows_ && (retries_ == 1 || retries_ % 6 == 0))
            ProbeGrid("retry");
    }
    if (gp_ && McdUe::PlausiblePtr(grid_)) {
        if (loading_ && !complete_) {
            TerrainStep(budget);
            bool pending = false;
            for (const Row& r : rt_)
                pending = pending || !r.done;
            for (const Row& r : rh_)
                pending = pending || !r.done;
            if (!pending && budget >= 3)
                VerifyStep(budget);
        } else if (complete_ && tick >= verify_tick_ + McdRates::kMapVerifyEvery && tick % 4 == 0)
            VerifyStep(budget);
        // fog: near the hero about every second when the hero's coarse cell changed, the whole layer every 15 s
        if (complete_ || rows_done_ > 0) {
            if (fog_.active)
                FogStep(budget);
            else if (tick >= fog_full_tick_ + McdRates::kMapFogFullEvery) {
                fog_full_tick_ = tick;
                FogStart(true);
                FogStep(budget);
            } else if (tick >= fog_near_tick_ + McdRates::kMapFogNearEvery && hero_.ok &&
                       (static_cast<s32>(std::floor(hero_.x / 200.0f)) != fog_cx_ || static_cast<s32>(std::floor(hero_.y / 200.0f)) != fog_cy_ || tick < fog_near_tick_ + 2 * McdRates::kMapFogNearEvery)) {
                fog_near_tick_ = tick;
                FogStart(false);
                FogStep(budget);
            }
        }
        if (tick % McdRates::kMapListsEvery == 17)
            ReadLists();
        if (tick % McdRates::kMapListsEvery == 47)
            ReadStat();
        if (tick % McdRates::kMapListsEvery == 77)
            ReadPlayers(world_of ? world_of() : 0);
        // the game's pins: the registry list every kMapPinsEvery ticks, then kPinsPerTick components a tick until the list is done
        if (!pin_active_ && tick % McdRates::kMapPinsEvery == 31)
            PinStart(world_ptr_);
        if (pin_active_)
            PinStep();
        else
            PinMovers();
    }
    if (zoom_ == 0 && tick % 30 == 9) { // the fit of WHOLE follows the revealed area: redraw when it picks another scale
        std::scoped_lock lk(mu_);
        if (EffectiveZoom() != scene_zoom_)
            dirty_ = true;
    }
    StatFind();
    ObjStep();
    (complete_ ? reads_max_steady_ : reads_max_load_) = std::max(complete_ ? reads_max_steady_ : reads_max_load_, reads_tick_);
    if (tick % 1800 == 2)
        LogRender();
    if (tick % 900 == 2)
        Log("status " + diag_ + " | " + (status_.empty() ? std::string("ok") : status_) + " | " + counts_);
    if (tick % 6 == 2) {
        Status();
        Publish();
    }
}
} // namespace McdMapView
