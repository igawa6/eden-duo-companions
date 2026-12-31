// SPDX-License-Identifier: GPL-3.0-or-later
// Zomboss and his balls of fire and ice, painted like the zombies: 12 (the balls 10) pictures a second.
// His picture in the game is 8192 x 8192: only the corners that are ever on the page are read, one with each picture asked for (`warm`).
#pragma once
#include "pvz_scenes.h"

namespace live_boss {
namespace Z = live_zombies;
#include "pvz_boss_gen.inc"
constexpr int ActorCount = 8, W = 1240, H = 985, BallW = 1100, BallH = 1095, Steps = ActorCount + CornerCount;
enum { Enter, Idle, Fire, Ice, Leave, FireBall, IceBall };
inline live::Rig actors[ActorCount];
inline live_static::Tex stored[4];
alignas(16) inline live::u32 kept[KeptW * KeptH], page[W * H > BallW * BallH ? W * H : BallW * BallH];
inline int ready;                                      // steps done; -1: cannot
inline int steps() { return __atomic_load_n(&ready, __ATOMIC_ACQUIRE); }

inline bool actor(int i) {
    const Actor& a = Actors[i]; live::Rig& r = actors[i];
    const size_t from = (Z::pool_used + 15) & ~size_t(15);
    if (from >= sizeof Z::pool || !r.load(Z::bundle, a.name, a.anim, a.skins, nullptr, Z::pool + from, sizeof Z::pool - from) || r.gobs != 16) return false;
    Z::pool_used = from + r.mem.used;
    stored[a.rig] = {0, r.picture - Z::bundle.files[1], r.width, r.height, int(r.format), false};
    r.width = KeptW; r.height = KeptH;
    int n = 0;                                         // of its parts, those we keep
    for (int k = 0; k < r.parts; ++k) for (const Corner& c : Corners) if (c.rig == a.rig && r.part[k].name.is(c.part)) {
        live::Rig::Part q = r.part[k];
        q.kx = c.at_x; q.ky = c.at_y; q.kw = c.w; q.kh = c.h; q.x = c.at_x - c.x; q.y = c.at_y - c.y;
        r.sx[n] = r.sx[k]; r.sy[n] = r.sy[k]; r.part[n++] = q;
        break;
    }
    r.parts = n;
    return n > 0;
}
inline bool corner(int i) {
    const Corner& c = Corners[i]; const live_static::Tex& t = stored[c.rig];
    int px = -1, py = 0;                               // where the part lies in the game's picture, from the top
    for (int a = 0; a < ActorCount && px < 0; ++a) if (Actors[a].rig == c.rig) for (int k = 0; k < actors[a].parts; ++k) if (actors[a].part[k].name.is(c.part)) px = actors[a].sx[k], py = actors[a].sy[k];
    if (px < 0 || t.kind != 48) return false;
    const int x0 = px + c.x, x1 = x0 + c.w, low = t.h - (py + c.y + c.h), high = low + c.h;                // rows go upwards
    if (x0 < 0 || low < 0 || x1 > t.w || high > t.h) return false;
    for (int y = low / 4 * 4; y < high; y += 512) for (int x = x0 / 4 * 4; x < x1; x += 1024) {
        const int ey = y + 512 < high ? y + 512 : (high + 3) / 4 * 4, ex = x + 1024 < x1 ? x + 1024 : (x1 + 3) / 4 * 4, w = ex - x, h = ey - y; const size_t n = size_t(w) * h;
        if (!live_static::blocks(Z::bundle, t, 16, live::u32(t.w) / 4 * 16, t.h / 4, x / 4, ex / 4, y / 4, ey / 4, Z::raw)) return false;
        if (!Z::decode(nullptr, live::u32(w), live::u32(h), 4, 4, Z::raw, n, reinterpret_cast<live::u8*>(Z::wide), n * 4)) return false;
        live::Rig::premultiply(Z::wide, n);
        for (int r = y < low ? low : y; r < ey && r < high; ++r) for (int k = x < x0 ? x0 : x; k < ex && k < x1; ++k)
            kept[size_t(KeptH - 1 - (c.at_y + high - 1 - r)) * KeptW + c.at_x + k - x0] = Z::wide[size_t(r - y) * w + k - x];
    }
    return true;
}
inline bool step() {                                   // one more thing read
    const int s = ready;
    if (s < 0 || s >= Steps) return s >= Steps;
    const bool good = s < ActorCount ? actor(s) : corner(s - ActorCount);
    __atomic_store_n(&ready, good ? s + 1 : -1, __ATOMIC_RELEASE);
    return good;
}
inline float ease(float u) { u = u < 0 ? 0 : u > 1 ? 1 : u; return u * u * (3 - 2 * u); }
inline float power(float v, int fifths) {              // v ^ (fifths / 5), 0..1
    if (v <= 0) return 0;
    float r = v; for (int i = 0; i < 24; ++i) { const float r4 = r * r * r * r; r = r - (r4 * r - v) / (5 * r4); }              // the fifth root
    float o = 1; for (int i = 0; i < fifths; ++i) o *= r;
    return o;
}
inline bool head(float& x, float& y, const live::Rig& r) { for (int i = 0; i < r.bones; ++i) if (r.bone[i].name.is("Boss_head")) { x = r.world[i].x; y = r.world[i].y; return true; } return false; }
inline void paint(int show, int f, live::u32* to) {
    using live::Rig;
    if (show >= FireBall) {
        Rig& r = actors[show == FireBall ? 6 : 7]; r.clip = Rig::Cell{0, 0, BallW, BallH};
        r.draw(r.dur / 2 * float(f) / float(Z::BossShows[show].frames), to, BallW, BallH, 550, 945, 0.85f, kept);
        return;
    }
    static float rest[2]; static bool rested;
    if (!rested) actors[1].pose(0), rested = head(rest[0], rest[1], actors[1]);
    float t = float(f) / 12, S = 1.17f, ox = 1955, oy = 1622, dt = 0;
    int who = show == Enter ? 0 : show == Idle ? 1 : show == Leave ? 4 : show == Fire ? 2 : 3;
    const float turn = actors[5].dur;
    const bool spit = show == Fire || show == Ice; const float at = t;
    if (show == Enter) t = 2.5f + 2.167f * float(f) / 26;
    if (show == Idle) t = 1.333f * float(f) / 16;
    if (show == Leave) t = 0.667f * float(f) / 8;
    if (spit) {
        const float z = ease((t - 0.3f) / 0.8f) * (1 - ease((t - 3) / 0.65f));
        S += (0.85f - S) * z; ox += (1523 - ox) * z; oy += (1133 - oy) * z;
    }
    dt = show == Idle ? turn * 2 * float(f) / 16 : t;
    while (dt >= turn) dt -= turn;
    if (spit && t >= 3.25f) { who = 1; t -= 3.25f; while (t >= 1.333f) t -= 1.333f; }
    Rig& r = actors[who];
    r.pose(t);
    float x = 0, y = 0; head(x, y, r); const float dx = x - rest[0], dy = y - rest[1];
    // from front to back: the driver, the robot's jaw and face, the ball, what lies behind it
    Rig& d = actors[5]; d.clip = r.clip = Rig::Cell{0, 0, W, H};
    d.draw(dt, to, W, H, ox + (-1075 + dx) * S, oy - (925 + dy) * S, S * 1.09f, kept, false, 1);
    const float u = (at - 1.2f) / 1.3f;
    if (spit && u >= 0 && u < 1) {
        r.from = JawSlot; r.draw(t, to, W, H, ox, oy, S, kept, false, 0);
        const float mx = ox + (-1010 + dx * 0.5f) * S, my = oy - 505 * S, c = u < 0.35f ? 0 : (u - 0.35f) / 0.65f, s = 0.85f * (0.12f + 0.88f * u);
        Rig& b = actors[show == Fire ? 6 : 7]; b.clip = Rig::Cell{0, 0, W, H};
        const float c15 = c * live::root(c);
        b.draw(0, to, W, H, mx + (260 - mx) * power(c, 7), my + (950 - 412 * 0.85f - my) * c15 + 412 * s, s, kept, false, 0);
        r.from = 0; r.until = JawSlot; r.draw(t, to, W, H, ox, oy, S, kept, false, 2); r.until = 1000;
    } else r.draw(t, to, W, H, ox, oy, S, kept, false, 2);
}
}  // namespace live_boss

namespace live_boss {
// "module:<show>/<frame>" with a show after the zombies' sheets, "module:warm/<n>": reads a bit more of his picture
inline bool named(const char* key, const char* w) { while (*w && *key == *w) ++key, ++w; return !*w; }
inline bool load(const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
    if (named(key, "module:warm/")) {
        if (!Z::open(host) || !step()) { ready = -1; return false; }
        const live::u32 none = 0;
        sink(receiver, 1, 1, reinterpret_cast<const live::u8*>(&none), 4);
        return true;
    }
    int v[2];
    if (!Z::numbers(key, v) || v[0] < Z::PartCount || v[0] >= Z::PartCount + Z::ShowCount || v[1] >= Z::frames_of(v[0]) || !Z::open(host)) return false;
    while (ready < Steps) if (!step()) return false;
    const live::i64 t = Z::micros();
    paint(v[0] - Z::PartCount, v[1], page);
    sink(receiver, live::u32(Z::BossShows[v[0] - Z::PartCount].w), live::u32(Z::BossShows[v[0] - Z::PartCount].h), reinterpret_cast<const live::u8*>(page), size_t(Z::bytes(v[0])));
    Z::done(host, v[0], v[1], int(Z::micros() - t));
    return true;
}
}  // namespace live_boss
