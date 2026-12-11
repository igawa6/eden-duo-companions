#include "mcd_mapview.h"

#include <algorithm>
#include <chrono>
#include <cmath>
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

// ---- the look: ALL the style constants are here. 0.0.23: like the game's own map overlay (device run 19b, s1-main.png): the area the hero has seen but does not see now (reveal level 1, FogPercent 55)
// is an OUTLINE only on the dark ground, no fill at all; the lit area (reveal level 2 and up) is a filled blue shape with a light outline, shaded by height class inside; the hero is a white marker.
// Colours are this package's own, close to the game's, not copied.
struct Rgb {
    int r, g, b;
};
constexpr Rgb kBg = {0x0D, 0x0E, 0x11};
constexpr Rgb kLitFill[4] = {{0, 0, 0}, {0x2A, 0x42, 0x70}, {0x3C, 0x5C, 0x92}, {0x5A, 0x7C, 0xB4}}; // by height class: lower, level, higher (index 0 unused)
constexpr Rgb kLitOutline = {0xE6, 0xEE, 0xFB};   // the edge of the lit area
constexpr Rgb kDimOutline = {0x7A, 0x84, 0x96};   // the edge of the seen but dim area (a thin line on the dark ground)
constexpr Rgb kHeroC = {0xFF, 0xFF, 0xFF}, kObjC = {0x62, 0xE0, 0x7A}, kRewC = {0xC9, 0x7B, 0xF0}, kPlayerC = {0x3F, 0xD0, 0xD6}, kEdgeC = {0xFF, 0xFF, 0xFF};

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
    // 0.0.24: at every zoom a cell is `ppc` pixels (1, 2, 4 or 8) and a pixel is `cmpp` cm; markers, outlines and text keep their pixel size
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
    // 0.0.22: the picture is turned like the game's own map (see GridToScreen). Every output pixel is mapped back to the grid (nearest cell); the cells' drawn state is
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
        // 0.0.24: at one and two pixels a cell, pixel centres on the diagonal through the hero land exactly on a cell boundary (grid offset 0): a tiny bias, far above the stepping's rounding error, makes that tie the same everywhere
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
                // 0.0.24: the outline stays one pixel, but at the whole level and far zooms a cell is 1 or 2 pixels, so a 1 px outline would hide the fill of every thin part:
                // there an outline pixel of a lit cell is the outline colour mixed half and half with the cell's fill, so the height class stays visible
                if (ol && ppc <= 2)
                    Put(out, X, Y, Rgb{(kLitOutline.r + fill.r) / 2, (kLitOutline.g + fill.g) / 2, (kLitOutline.b + fill.b) / 2});
                else
                    Put(out, X, Y, ol ? kLitOutline : fill);
            } else if (l == 1 && ol)
                Put(out, X, Y, kDimOutline);
        }
    }
    // markers
    for (const Pt& m : sc.marks) {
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
            if (m.kind != kMarkPlayer) { // 0.0.22: the distance under an on-picture marker too
                const std::string t = Num(static_cast<long long>(std::lround(e.metres))) + "m";
                const int tw = static_cast<int>(t.size()) * 8;
                Text(out, static_cast<int>(std::clamp(e.x - static_cast<float>(tw) / 2, 2.0f, static_cast<float>(kImgW - tw - 2))), static_cast<int>(std::clamp(e.y + 16.0f, 2.0f, static_cast<float>(kImgH - 14))), t, 2, kEdgeC);
            }
        } else if (m.kind != kMarkPlayer) {
            Arrow(out, e.x, e.y, e.ang, 14.0f, 9.0f, col, kEdgeC);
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
    Log("on: reads only, writes nothing; build 13f573e3; map 0.0.24");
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
        rows_done_ = rows_total_ = passes_ = 0;
        fog_ = FogJob{};
        fog_cx_ = fog_cy_ = -1000000;
        fog_near_tick_ = fog_full_tick_ = 0;
        dirty_ = true;
    }
    Log("level dropped: " + why);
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
    // 0.0.22: the registry is a sparse set: element 0 can be an empty slot (data 0, num 0) while the GameBP sits in element 1 (device run 17 and 18c). Every element is looked at.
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
    if (last_pawn_ && pawn != last_pawn_) {
        DropLevel("the player's pawn changed");
        gp_ = grid_ = 0;
        fallback_gp_ = false;
        ResetStat();
        world_name_.clear();
        hero_.ok = false;
        objectives_.clear();
        rewards_.clear();
        for (bool& b : stat_have_)
            b = false;
    }
    last_pawn_ = pawn;
    u64 gp = 0;
    if (FindGameBp(gp)) {
        if (gp != gp_) {
            Log("GameBP " + Hex(gp) + " from the registry");
            gp_ = gp;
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
        if (w && (w != world_ptr_)) {
            world_ptr_ = w;
            world_name_ = McdUe::DiagSafe(ue_.ObjectName(w), 40);
            camp_ = world_name_.find("Lobby") != std::string::npos;
            Log("world " + Hex(w) + " '" + world_name_ + "'" + (camp_ ? " (camp: no fog)" : ""));
            ResetStat();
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
        Log("GameBP +0x63c " + Num(state_seen_ ? state63c_ : -1) + " -> " + Num(state) + " (" + Num(static_cast<long long>(tick_ - level_tick_)) + " ticks after the grid appeared)");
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
        if (McdUe::PlausiblePtr(grid))
            StartLevel();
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
        l.ok = l.end >= l.begin && (l.end - l.begin) % 24 == 0 && (l.end - l.begin) / 24 <= static_cast<u64>(kMaxRows) && (l.end == l.begin || Addr(l.begin));
        l.rows = l.ok ? static_cast<s32>((l.end - l.begin) / 24) : 0;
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
    if (!Rd(lay_[layer].begin + 24ull * static_cast<u64>(lo), hdr.data(), hdr.size() * 8))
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

void View::StartLevel() {
    if (!ReadLayers()) {
        Expect("grid", false, "the grid object " + Hex(grid_) + " cannot be read");
        grid_ = 0;
        return;
    }
    const Lay &lt = lay_[Layout::kType], &lh = lay_[Layout::kHeight];
    if (!lt.ok || !lh.ok || lt.rows == 0 || lh.rows == 0) {
        Log("grid " + Hex(grid_) + ": no terrain rows (type " + Num(lt.rows) + ", height " + Num(lh.rows) + ")");
        status_ = "No map here";
        return;
    }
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
    if (!tmp.empty() && (tmp.size() > kMaxRead || !Rd(row.b + es * static_cast<u64>(c0), tmp.data(), tmp.size()))) {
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
    {
        std::scoped_lock lk(mu_);
        lay_[Layout::kReveal].begin = b;
        lay_[Layout::kReveal].end = e;
        lay_[Layout::kReveal].rows = rows;
        if (static_cast<s32>(v_.size()) != rows) {
            v_.resize(static_cast<std::size_t>(rows));
            v_known_.resize(static_cast<std::size_t>(rows), 0);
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
            if (!v_[static_cast<std::size_t>(r)].empty())
                dirty_ = true;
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
    const bool moved = !hero_.ok || std::fabs(p[0] - hero_.x) >= ZoomCmPerPx(zoom_) || std::fabs(p[1] - hero_.y) >= ZoomCmPerPx(zoom_) || std::floor(p[2] * 0.01f) != std::floor(hero_.z * 0.01f) ||
                       std::fabs(yaw - hero_.yaw) >= 4.0f;
    if (moved) {
        hero_ = Hero{p[0], p[1], p[2], yaw, true};
        dirty_ = true;
    }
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
        // 0.0.23: the actor is created with the level, right after the GameBP in the object array (run 18c: the sweep found both 34 ms apart, about 64 slots), but the newest-first pass needed 45 s
        // (run 19b: 40000 slots) to come down to them. With the GameBP known, the pass starts just above its slot and goes down; only when that window has nothing does it continue from the newest.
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
Scene View::MakeScene() {
    Scene s;
    s.hx = hero_.x;
    s.hy = hero_.y;
    s.hz = hero_.z;
    s.zoom = zoom_;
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
    s.chests_open = stats_[0];
    s.chests = stats_[1];
    s.secrets_found = stats_[2];
    s.secrets = stats_[3];
    return s;
}

void View::Status() {
    std::string st;
    if (!gp_)
        st = "WAITING FOR A MISSION";
    else if (!McdUe::PlausiblePtr(grid_))
        st = "NO MAP HERE";
    else if (lay_[Layout::kType].rows == 0)
        st = "NO MAP HERE";
    else if (!complete_)
        st = "LOADING THE MAP " + Num(rows_total_ ? 100LL * rows_done_ / rows_total_ : 0) + "%";
    if (st != status_) {
        status_ = st;
        dirty_ = true;
    }
    std::string c;
    if (stat_actor_ || stat_have_[0] || stat_have_[1] || stat_have_[2] || stat_have_[3])
        c = "CHESTS " + Num(stats_[0]) + "/" + Num(stats_[1]) + "  SECRETS " + Num(stats_[2]) + "/" + Num(stats_[3]);
    counts_ = c;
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
    // 0.0.24: clipped to the level where the cells outside it are not drawn anyway (the far zoom's window would be 760 cells wide; a level is about 230 rows): rows 0..rt_.size(), columns 0..the longest row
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

// 0.0.22: the three marker pictures. The first version asked once and never again: a miss (the art index not ready, a read that failed) left the drawn shapes for the whole run, and the
// reward picture was asked for under a wrong path (it lives in UI/Materials/Map/, not in Pins/). Now a failed one is asked again every few seconds, and the reason is kept for the diagnostics.
bool View::FetchArt() {
    if (!art_fn_)
        return false;
    struct Spec {
        const char* name;
        const char* path;
        int w, h;
        Sprite Art::*sprite;
    };
    static const Spec kSpecs[3] = {{"objective", "UI/Materials/Map/Pins/questmarker", 28, 28, &Art::objective},
                                   {"reward", "UI/Materials/Map/treasuremarker", 28, 28, &Art::reward},
                                   {"player", "UI/Materials/Map/Pins/player_dot", 16, 16, &Art::player}};
    const long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    bool changed = false;
    for (int i = 0; i < 3; ++i) {
        if (art_state_[i] == 1 || (art_state_[i] == 2 && (art_fails_[i] >= 20 || now < art_next_ms_[i])))
            continue;
        std::string why;
        Sprite sp;
        const bool ok = art_fn_(kSpecs[i].path, kSpecs[i].w, kSpecs[i].h, sp, &why) && sp.Valid();
        if (ok) {
            art_.*(kSpecs[i].sprite) = std::move(sp);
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
        for (int i = 0; i < 3; ++i)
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
    // 0.0.23: the cost per picture, logged every 30 s (Step)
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
    // 0.0.24: the zoom level is the page's persisted flag (not a game read). A change redraws at once; zooming out also starts the whole-layer reveal pass now, since the picture shows far more than the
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
    if (base || (!gp_ && tick % 20 == 5))
        Identity(tick, pawn, world_of);
    if (tick % McdRates::kMapHeroEvery == 1)
        ReadHero(pawn);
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
    }
    StatFind();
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
