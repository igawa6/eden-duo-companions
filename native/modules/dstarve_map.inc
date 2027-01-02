// SPDX-FileCopyrightText: Copyright 2026 Shimirus
// SPDX-License-Identifier: GPL-3.0-or-later

constexpr int MAXI = 4000, MAXP = 6000;
struct Icon {
    u32 hash;
    s32 prio;
    float x, z;
};
struct Pt {
    float x, z;
    s16 w;
    bool start;
};
struct Job {
    View v;
    int px, q;
};
Job ring[32];
View cur;
u64 seq = 0, qid[4], qsig[4], qT[4];
bool mapon = false;
u16 cells[MAXG * MAXG];
int gw = 0, gh = 0;
Icon ic[2][MAXI];
int nic[2], icf = 0;
Pt rp[MAXP];
int nrp = 0;
u64 iat = 0, rat = 0, rnode = 0;
bool rdone = false;
volatile bool lk = false;
struct Lock {
    Lock() {
        while (__atomic_test_and_set(&lk, __ATOMIC_ACQUIRE))
            ;
    }
    ~Lock() { __atomic_clear(&lk, __ATOMIC_RELEASE); }
};
bool grid(Host *h, const Root &r, Grid &g, u64 &at) {
    TV w = entity(h, r.G, "GetWorld");
    u64 c = comp(h, gets(h, w, "Map"), VT_MAP);
    if (!c) return false;
    at = get<u64>(h, c + 0x128);
    return at && rd(h, at, &g, sizeof g) && g.w > 8 && g.h > 8 && g.w <= MAXG && g.h <= MAXG && g.size > 3.9f &&
           g.size < 4.1f && g.tiles;
}
bool seen(const u16 *t, int w, int h, double fx, double fy) {
    int x0 = ceili(fx - 3.75), x1 = floori(fx + 3.75), y0 = ceili(fy - 3.75), y1 = floori(fy + 3.75);
    for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < h; y++)
        for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < w; x++)
            if (t[y * w + x] & 0x1000) return true;
    return false;
}
void place(const View &v, double x, double z, double &u, double &d) {
    double a = x - v.cx, b = z - v.cz;
    u = 500 + (-a * v.si + b * v.co) / v.span * 1000;
    d = 500 + (a * v.co + b * v.si) / v.span * 1000;
}
void mix(u64 &s, u64 v) {
    s = (s ^ v) * 1099511628211ull;
    s ^= s >> 29;
}
// Which part of the world the picture covers, and which of its four quarters have changed.
void mapview(Host *h, const Root &r, bool shown) {
    Grid g;
    u64 at = 0;
    if (!grid(h, r, g, at) || !rd(h, g.tiles, cells, (size_t)g.w * g.h * 2)) {
        mapon = false;
        return;
    }
    gw = g.w;
    gh = g.h;
    TV cam = gets(h, r.G, "TheCamera");
    double hd = num(geto(h, cam, "headingtarget"), 45);
    double a = hd * 3.14159265358979323846 / 180, co = sn(a + 1.57079632679489662), si = sn(a), l = 1e9, ri = -1e9,
           t = 1e9, b = -1e9;
    for (int y = 0; y < gh; y++)
        for (int x = 0; x < gw; x++)
            if (cells[y * gw + x] & 0x1000) {
                double X = x * 4 - gw * 2, Z = y * 4 - gh * 2, u = -X * si + Z * co, d = X * co + Z * si;
                if (u < l) l = u;
                if (u > ri) ri = u;
                if (d < t) t = d;
                if (d > b) b = d;
            }
    if (ri < l) {
        mapon = false;
        return;
    }
    const double Q = ri - l < 300 && b - t < 300 ? 32 : 64;
    l = floori((l - 24) / Q) * Q;
    t = floori((t - 24) / Q) * Q;
    ri = ceili((ri + 24) / Q) * Q;
    b = ceili((b + 24) / Q) * Q;
    double sp = ri - l > b - t ? ri - l : b - t;
    if (sp < 192) sp = 192;
    double cu = (l + ri) / 2, cd = (t + b) / 2;
    View v{0, g.tiles, gw, gh, -cu * si + cd * co, cu * co + cd * si, sp, co, si};
    bool nv = !mapon || v.grid != cur.grid || v.cx != cur.cx || v.cz != cur.cz || v.span != cur.span ||
              v.co != cur.co || v.si != cur.si;
    mapon = true;
    if (!shown) {
        if (nv) {
            cur = v;
            for (auto &x : qsig)
                x = 0;
        }
        return;
    }
    u64 s[4];
    for (auto &x : s) {
        x = 1469598103934665603ull;
        mix(x, rdone ? nrp : 0);
    }
    double m = 26 / sp; // a quarter also shows what is just past its edge
    auto each = [&](double u, double d, u64 val) {
        for (int q = 0; q < 4; q++)
            if ((q & 1 ? u > .5 - m : u < .5 + m) && (q & 2 ? d > .5 - m : d < .5 + m)) mix(s[q], val);
    };
    for (int y = 0; y < gh; y++)
        for (int x = 0; x < gw; x++)
            if (cells[y * gw + x] & 0x1000) {
                double X = x * 4 - gw * 2 - v.cx, Z = y * 4 - gh * 2 - v.cz;
                each(.5 + (-X * si + Z * co) / sp, .5 + (X * co + Z * si) / sp,
                     (u64)(y * gw + x) << 8 | (cells[y * gw + x] & 255));
            }
    for (int i = 0; i < nic[icf]; i++) {
        const Icon &c = ic[icf][i];
        double u, d;
        place(v, c.x, c.z, u, d);
        each(u / 1000, d / 1000, (u64)c.hash << 24 ^ (u64)(floori(c.x / 3) * 4096 + floori(c.z / 3)));
    }
    cur = v;
    for (int q = 0; q < 4; q++) {
        if (!nv && (s[q] == qsig[q] || T - qT[q] < 150)) continue;
        qsig[q] = s[q];
        qT[q] = T;
        Job j{v, sp > 800 ? 1280 : 1024, q};
        j.v.seq = seq + 1;
        ring[j.v.seq & 31] = j;
        __atomic_store_n(&seq, j.v.seq, __ATOMIC_RELEASE);
        qid[q] = j.v.seq;
    }
}
// The entities that the game itself puts on its map: their minimap component, a few per tick, only where the map is
// explored.
void icons(Host *h, const Root &r) {
    TV u = gets(h, r.player, "Transform");
    if (tag(u) != T_UD) return;
    struct {
        u64 c, m;
        u32 guid, gen;
    } me;
    u64 p = get<u64>(h, ptr(u) + 0x30);
    if (!p || !rd(h, p, &me, sizeof me) || !me.m) return;
    u64 es = get<u64>(h, me.m + 0x28), v[2];
    if (!es || !rd(h, es + 0x90, v, 16) || v[1] < v[0] || v[1] - v[0] > (1u << 24)) return;
    u64 n = (v[1] - v[0]) / 8;
    int &k = nic[1 - icf];
    if (iat >= n) {
        if (iat) {
            Lock l;
            icf = 1 - icf;
        }
        nic[1 - icf] = 0;
        iat = 0;
        return;
    }
    if (!iat) k = 0;
    u64 e[64];
    u64 c = n - iat < 64 ? n - iat : 64;
    if (!rd(h, v[0] + iat * 8, e, c * 8)) {
        iat = 0;
        return;
    }
    iat += c;
    const u64 vt = h->main_base + VT_MINI;
    for (u64 i = 0; i < c; i++) {
        if (!e[i]) continue;
        u64 cv[2], cs[64];
        if (!rd(h, e[i] + 0x78, cv, 16) || cv[1] <= cv[0] || cv[1] - cv[0] > sizeof cs ||
            !rd(h, cv[0], cs, cv[1] - cv[0]))
            continue;
        for (u64 j = 0; j < (cv[1] - cv[0]) / 8; j++) {
            if (!cs[j] || get<u64>(h, cs[j]) != vt) continue;
            struct {
                s32 prio, z;
                u32 hash, z2;
                u64 name;
                u8 on, z3[3];
                float ox, oz;
                u32 z4;
            } d;
            static_assert(sizeof d == 40, "layout");
            float x[3];
            if (rd(h, cs[j] + 0x20, &d, sizeof d) && d.on == 1 && d.hash && get<u32>(h, e[i] + 8) != me.guid &&
                rd(h, e[i] + 0x110, x, 12) && k < MAXI) {
                float X = x[0] + d.ox, Z = x[2] + d.oz;
                if (X > -1e4f && X < 1e4f && Z > -1e4f && Z < 1e4f &&
                    seen(cells, gw, gh, X / 4 + gw * .5, Z / 4 + gh * .5))
                    ic[1 - icf][k++] = {d.hash, d.prio, X, Z};
            }
            break;
        }
    }
}
// Roads as the game keeps them: {weight,{x,z},{x,z},...}; one per tick.
void roads(Host *h, const Root &r) {
    if (rdone) return;
    TV t = gets(h, r.G, "Roads");
    Tab o;
    if (!tab(h, t, o)) return;
    if (rnode != (o.node ^ o.array)) {
        rnode = o.node ^ o.array;
        rat = 0;
        __atomic_store_n(&nrp, 0, __ATOMIC_RELEASE);
    }
    It it(h, t, rat);
    TV k, v;
    if (!it.next(k, v)) {
        rdone = it.ok && nrp > 0;
        rat = 0;
        if (!nrp && it.ok) rdone = true;
        return;
    }
    rat = it.at;
    static float P[512][2];
    static bool on[512];
    memset(on, 0, sizeof on);
    int w = 3, hi = 0;
    It e(h, v);
    for (int g = 0; g < 600 && e.next(k, v); g++) {
        int i = (int)num(k, -1);
        if (i == 1)
            w = (int)num(v, 3);
        else if (i > 1 && i < 512 && istab(v)) {
            TV a, b;
            int got = 0;
            It q(h, v);
            for (int z = 0; z < 4 && q.next(a, b); z++) {
                int y = (int)num(a, -1);
                if (y == 1 || y == 2) {
                    P[i][y - 1] = (float)num(b);
                    got |= y;
                }
            }
            if (got == 3) {
                on[i] = true;
                if (i > hi) hi = i;
            }
        }
    }
    int n = nrp;
    bool first = true;
    for (int i = 2; i <= hi && n < MAXP; i++)
        if (on[i]) {
            rp[n++] = {P[i][0], P[i][1], (s16)w, first};
            first = false;
        }
    __atomic_store_n(&nrp, n, __ATOMIC_RELEASE);
}
