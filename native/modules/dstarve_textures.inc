// SPDX-FileCopyrightText: Copyright 2026 Shimirus
// SPDX-License-Identifier: GPL-3.0-or-later

#include "dstarve_paths.inc"
void dxt(const u8 *b, int f, u8 out[16][4]) {
    int a[8] = {255, 255, 255, 255, 255, 255, 255, 255};
    u64 ab = 0;
    const u8 *cb = b;
    if (f == 2) {
        a[0] = b[0];
        a[1] = b[1];
        if (a[0] > a[1])
            for (int i = 1; i < 7; i++)
                a[i + 1] = ((7 - i) * a[0] + i * a[1]) / 7;
        else {
            for (int i = 1; i < 5; i++)
                a[i + 1] = ((5 - i) * a[0] + i * a[1]) / 5;
            a[6] = 0;
            a[7] = 255;
        }
        memcpy(&ab, b + 2, 6);
        cb = b + 8;
    }
    u16 c0, c1;
    memcpy(&c0, cb, 2);
    memcpy(&c1, cb + 2, 2);
    u32 ix;
    memcpy(&ix, cb + 4, 4);
    int c[4][3];
    auto ex = [](u16 v, int *o) {
        o[0] = (v >> 11) * 255 / 31;
        o[1] = (v >> 5 & 63) * 255 / 63;
        o[2] = (v & 31) * 255 / 31;
    };
    ex(c0, c[0]);
    ex(c1, c[1]);
    bool three = f == 0 && c0 <= c1;
    for (int z = 0; z < 3; z++) {
        c[2][z] = three ? (c[0][z] + c[1][z]) / 2 : (2 * c[0][z] + c[1][z]) / 3;
        c[3][z] = three ? 0 : (c[0][z] + 2 * c[1][z]) / 3;
    }
    for (int i = 0; i < 16; i++) {
        int k = ix >> (2 * i) & 3, *q = c[k];
        out[i][0] = (u8)q[0];
        out[i][1] = (u8)q[1];
        out[i][2] = (u8)q[2];
        out[i][3] = (u8)(f == 2 ? a[ab >> (3 * i) & 7] : three && k == 3 ? 0 : 255);
    }
}
struct Tex {
    int w, h, f;
    u32 pitch;
    u64 base;
};
// The mip that is `want` wide or less (0: the largest).
bool ktex(Host *h, const char *p, int want, Tex &t) {
    u8 hd[8 + 10 * 16];
    memset(hd, 0, sizeof hd);
    if (rom(h, p, 0, hd, 18) != 18 || memcmp(hd, "KTEX", 4)) return false;
    u32 f;
    memcpy(&f, hd + 4, 4);
    u32 m = f >> 13 & 31;
    t.f = f >> 4 & 31;
    if ((t.f != 2 && t.f != 0) || !m || m > 16) return false;
    if (m > 1 && rom(h, p, 18, hd + 18, (m - 1) * 10) != (m - 1) * 10) return false;
    u64 at = 8 + 10 * (u64)m;
    for (u32 i = 0; i < m; i++) {
        u16 v[3];
        u32 sz;
        memcpy(v, hd + 8 + 10 * i, 6);
        memcpy(&sz, hd + 14 + 10 * i, 4);
        if (!v[0] || !v[1] || v[0] > 4096 || v[1] > 4096) return false;
        if (!want || v[0] <= want || i == m - 1) {
            t.w = v[0];
            t.h = v[1];
            t.pitch = (u32)((v[0] + 3) / 4) * (t.f == 2 ? 16 : 8);
            t.base = at;
            return true;
        }
        at += sz;
    }
    return false;
}
// A rectangle of it as RGBA, turned upright (rows are stored bottom-up).
bool region(Host *h, const char *p, const Tex &t, int x0, int y0, int w, int hh, u8 *out) {
    int bs = t.f == 2 ? 16 : 8, bx = x0 / 4, bn = (x0 + w + 3) / 4 - bx;
    if ((size_t)bn * bs > sizeof row4) return false;
    for (int by = y0 / 4; by < (y0 + hh + 3) / 4; by++) {
        u32 n = (u32)bn * bs;
        if (rom(h, p, t.base + (u64)by * t.pitch + bx * bs, row4, n) != n) return false;
        for (int b = 0; b < bn; b++) {
            u8 px[16][4];
            dxt(row4 + b * bs, t.f, px);
            for (int i = 0; i < 16; i++) {
                int x = (bx + b) * 4 + (i & 3) - x0, y = by * 4 + (i >> 2) - y0;
                if (x < 0 || y < 0 || x >= w || y >= hh) continue;
                memcpy(out + ((hh - 1 - y) * w + x) * 4, px[i], 4);
            }
        }
    }
    return true;
}
void straight(u8 *d, int n) {
    for (; n--; d += 4) {
        int a = d[3];
        if (PREMUL && a && a < 255)
            for (int z = 0; z < 3; z++) {
                int c = d[z] * 255 / a;
                d[z] = (u8)(c > 255 ? 255 : c);
            }
    }
}
void dirof(const char *p, Out &o) {
    u32 l = 0;
    for (u32 i = 0; p[i]; i++)
        if (p[i] == '/') l = i + 1;
    for (u32 i = 0; i < l; i++) {
        char z[2] = {p[i], 0};
        o.s(z);
    }
}
bool texof(Host *h, const char *xp, char *tp, u32 cap, Tex &t) {
    Out o(tp, cap);
    dirof(xp, o);
    const char *f = nullptr;
    for (u32 i = 0; i + 10 < xn && i < 2000; i++)
        if (!memcmp(xml + i, "filename=", 9)) {
            f = xml + i + 10;
            break;
        }
    if (f) {
        while (*f && *f != '"' && *f != '\'') {
            char z[2] = {*f++, 0};
            o.s(z);
        }
        if (ktex(h, tp, 0, t)) return true;
    }
    Out q(tp, cap);
    dirof(xp, q);
    q.s("minimap_atlas.tex");
    return ktex(h, tp, 0, t);
}
bool box(const char *e, const char *end, const Tex &t, int *r) {
    double u1, u2, v1, v2;
    if (!attr(e, end, "u1", u1) || !attr(e, end, "u2", u2) || !attr(e, end, "v1", v1) || !attr(e, end, "v2", v2))
        return false;
    int x0 = floori(u1 * t.w + .01), x1 = ceili(u2 * t.w - .01), y0 = floori((v1 < v2 ? v1 : v2) * t.h + .01),
        y1 = ceili((v1 < v2 ? v2 : v1) * t.h - .01);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > t.w) x1 = t.w;
    if (y1 > t.h) y1 = t.h;
    r[0] = x0;
    r[1] = y0;
    r[2] = x1 - x0;
    r[3] = y1 - y0;
    return r[2] > 0 && r[3] > 0 && r[2] <= 256 && r[3] <= 256;
}
u8 ico[256 * 256 * 4];
bool cut(Host *h, const char *xp, const char *name, void *rc, EdenDsmodImageSink sink) {
    if (!loadxml(h, xp)) return false;
    u32 n = (u32)strlen(name);
    const char *e = nullptr, *end = nullptr;
    for (u32 i = 0; i + n + 2 < xn; i++)
        if (xml[i] == '"' && !memcmp(xml + i + 1, name, n) && xml[i + n + 1] == '"') {
            u32 b = i;
            while (b && xml[b] != '<')
                b--;
            u32 z = i;
            while (z < xn && xml[z] != '>')
                z++;
            e = xml + b;
            end = xml + z;
            if (xml[b + 1] == 'E') break;
            e = nullptr;
        }
    if (!e) return false;
    char tp[128];
    Tex t;
    int r[4];
    if (!texof(h, xp, tp, 128, t) || !box(e, end + 1, t, r) || !region(h, tp, t, r[0], r[1], r[2], r[3], ico))
        return false;
    straight(ico, r[2] * r[3]);
    sink(rc, (u32)r[2], (u32)r[3], ico, (size_t)r[2] * r[3] * 4);
    return true;
}
// ---- the map picture (asset worker only): the game's own minimap textures, icons and roads, painted a quarter at a
// time
struct GT {
    u8 id;
    const char *tex;
};
const GT GTS[] = {{2, "mini_cobblestone_noise"},
                  {8, "mini_marsh_noise"},
                  {3, "mini_rocky_noise"},
                  {5, "mini_grass2_noise"},
                  {6, "mini_grass_noise"},
                  {7, "mini_forest_noise"},
                  {4, "mini_dirt_noise"},
                  {10, "mini_woodfloor_noise"},
                  {11, "mini_carpet_noise"},
                  {12, "mini_checker_noise"},
                  {13, "mini_cave_noise"},
                  {14, "mini_fungus_noise"},
                  {24, "mini_fungus_red_noise"},
                  {25, "mini_fungus_green_noise"},
                  {15, "mini_sinkhole_noise"},
                  {16, "mini_rock_noise"},
                  {17, "mini_mud_noise"},
                  {18, "mini_ruinsbrick_noise"},
                  {19, "mini_ruinsbrick_noise"},
                  {20, "mini_ruinstile_noise"},
                  {21, "mini_ruinstile_noise"},
                  {22, "mini_ruinstrim_noise"},
                  {23, "mini_ruinstrim_noise"},
                  {30, "mini_deciduous_noise"},
                  {31, "mini_desert_dirt_noise"},
                  {35, "noise_snakeskinfloor"},
                  {58, "mini_watershallow_noise"},
                  {55, "mini_watershallow_noise"},
                  {59, "mini_water_coral"},
                  {60, "mini_water_coral"},
                  {56, "mini_watermedium_noise"},
                  {57, "mini_waterdeep_noise"},
                  {62, "mini_water_graveyard"},
                  {63, "mini_water_graveyard"},
                  {52, "mini_water_mangrove"},
                  {61, "mini_water_mangrove"},
                  {45, "mini_beach_noise"},
                  {46, "mini_jungle_noise"},
                  {47, "mini_swamp_noise"},
                  {53, "mini_magmafield_noise"},
                  {54, "mini_tidalmarsh_noise"},
                  {44, "mini_savannah_noise"},
                  {48, "mini_watershallow_noise"},
                  {43, "mini_ground_volcano_noise"},
                  {49, "mini_ground_lava_rock"},
                  {50, "mini_lava_noise"},
                  {51, "mini_ash"},
                  {33, "mini_noise_rainforest"},
                  {26, "mini_noise_jungle_deep"},
                  {27, "mini_fanstone_noise"},
                  {28, "mini_brickroad_noise"},
                  {32, "mini_gasbiome_noise"},
                  {29, "mini_grasslawn_noise"},
                  {36, "mini_noise_farmland"},
                  {37, "mini_noise_mossy_blossom"},
                  {64, "mini_lilypond_noise"},
                  {38, "map_interior/mini_ruins_slab"},
                  {39, "map_interior/mini_ruins_slab"},
                  {41, "mini_plains_noise"},
                  {40, "mini_battlegrounds_noise"},
                  {42, "mini_bog_noise"},
                  {66, "mini_noise_jungle_deep"}};
constexpr int NG = sizeof GTS / sizeof *GTS;
u8 gtex[NG][128 * 128 * 3];
s8 gst[NG];
s8 gof[256];
bool ginit = false; // 0 not read yet, 1 ready, -1 not there
bool water(int t) { return (t >= 55 && t <= 63) || t == 52 || t == 48 || t == 64; }
u32 plaincol(int t) {
    switch (t) {
    case 2:
        return 0xCCCCCC;
    case 3:
        return 0xC0BFB9;
    case 4:
        return 0xF0F0E8;
    case 5:
        return 0xC2A95C;
    case 6:
        return 0xC6E590;
    case 7:
        return 0x729578;
    case 8:
        return 0x7B7183;
    case 45:
        return 0xF2D9C8;
    case 46:
        return 0x54774E;
    case 17:
        return 0x846747;
    case 55:
    case 58:
    case 48:
        return 0x62A6A9;
    case 56:
        return 0x4F8EA1;
    case 57:
        return 0x3E6E7F;
    case 59:
    case 60:
        return 0x4BAFB5;
    case 52:
    case 61:
        return 0x90C584;
    case 62:
    case 63:
        return 0x30495B;
    case 64:
        return 0x357287;
    case 1:
    case 0:
    case 255:
        return 0x15181F;
    default:
        return 0x857A5C;
    }
}
const u8 *groundtex(Host *h, int t) {
    if (!ginit) {
        memset(gof, -1, sizeof gof);
        for (int i = 0; i < NG; i++)
            gof[GTS[i].id] = (s8)i;
        ginit = true;
    }
    int g = gof[t & 255];
    if (g < 0) return nullptr;
    if (!gst[g]) {
        gst[g] = -1;
        for (auto p : ROOTS) {
            char f[128];
            Out o(f, 128);
            o.s(p);
            o.s("levels/textures/");
            o.s(GTS[g].tex);
            o.s(".tex");
            Tex x;
            if (!ktex(h, f, 128, x) || x.w > 256 || x.h > 256 || !region(h, f, x, 0, 0, x.w, x.h, ico)) continue;
            for (int j = 0; j < 128; j++)
                for (int i = 0; i < 128; i++)
                    memcpy(gtex[g] + (j * 128 + i) * 3, ico + ((j * x.h / 128) * x.w + i * x.w / 128) * 4, 3);
            gst[g] = 1;
            break;
        }
    }
    return gst[g] > 0 ? gtex[g] : nullptr;
}
// Which atlas element an icon hash means (the engine's hash of its file name).
struct Ent {
    u32 hash;
    u16 x, y, w, h;
    u8 a;
};
Ent ents[2048];
int nent = 0;
bool gix = false;
struct Atl {
    char p[128];
    Tex t;
};
Atl atl[4];
int natl = 0;
void index(Host *h) {
    if (gix) return;
    gix = true;
    nent = natl = 0;
    for (auto p : MINIS) {
        if (!loadxml(h, p) || !texof(h, p, atl[natl].p, 128, atl[natl].t)) continue;
        for (u32 i = 0; i + 9 < xn && nent < 2048; i++) {
            if (memcmp(xml + i, "<Element", 8)) continue;
            u32 z = i;
            while (z < xn && xml[z] != '>')
                z++;
            u32 j = i;
            while (j + 6 < z && memcmp(xml + j, "name=\"", 6))
                j++;
            if (j + 6 >= z) continue;
            u32 hs = 0;
            for (j += 6; j < z && xml[j] != '"'; j++)
                hs = hs * 0x1003F + (u32)(xml[j] >= 'A' && xml[j] <= 'Z' ? xml[j] + 32 : xml[j]);
            int r[4];
            if (!box(xml + i, xml + z + 1, atl[natl].t, r)) continue;
            bool dup = false;
            for (int k = 0; k < nent; k++)
                if (ents[k].hash == hs) dup = true;
            if (!dup) ents[nent++] = {hs, (u16)r[0], (u16)r[1], (u16)r[2], (u16)r[3], (u8)natl};
        }
        natl++;
    }
}
constexpr int IMX = 1536;
u8 pix[IMX * IMX * 4];
u16 wc[MAXG * MAXG];
Icon wi[MAXI];
u8 pool[6 << 20];
struct Sm {
    u32 hash;
    s16 s;
    u32 at;
};
Sm sm[512];
u32 lat(int x, int y) {
    u32 h = (u32)x * 374761393u + (u32)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (h ^ (h >> 16)) & 255;
}
double wob(double x, double y) {
    int i = floori(x), j = floori(y);
    double a = x - i, b = y - j;
    a = a * a * (3 - 2 * a);
    b = b * b * (3 - 2 * b);
    return ((lat(i, j) * (1 - a) + lat(i + 1, j) * a) * (1 - b) +
            (lat(i, j + 1) * (1 - a) + lat(i + 1, j + 1) * a) * b) /
               255 -
           .5;
}
constexpr int FM = 196;
u8 fog[FM * FM];
double sq(double v) {
    if (v <= 0) return 0;
    double r = v > 1 ? v : 1;
    for (int i = 0; i < 30; i++)
        r = (r + v / r) / 2;
    return r;
}
void dab(int px, double x, double y, double w, u32 c, int al) {
    int x0 = floori(x - w - 1), x1 = ceili(x + w + 1), y0 = floori(y - w - 1), y1 = ceili(y + w + 1);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= px) x1 = px - 1;
    if (y1 >= px) y1 = px - 1;
    for (int j = y0; j <= y1; j++)
        for (int i = x0; i <= x1; i++) {
            double d = (i - x) * (i - x) + (j - y) * (j - y);
            if (d > w * w) continue;
            u8 *p = pix + (j * px + i) * 4;
            for (int z = 0; z < 3; z++)
                p[z] = (u8)((p[z] * (255 - al) + (int)(c >> (16 - 8 * z) & 255) * al) / 255);
        }
}
bool paint(Host *h, u64 q, void *rc, EdenDsmodImageSink sink) {
    Job jb = ring[q & 31];
    const View &v = jb.v;
    int px = jb.px;
    if (v.seq != q || v.w < 1 || v.h < 1 || v.w > MAXG || v.h > MAXG || px < 256 || px > IMX ||
        !rd(h, v.grid, wc, (size_t)v.w * v.h * 2))
        return false;
    index(h);
    double k = v.span / 2 / px / 4, oj = jb.q & 2 ? 0 : -px,
           oi = jb.q & 1 ? 0 : -px; // tiles per pixel; u right, d down, from the view's centre
    // how explored: soft round edge around every explored tile, on a coarse grid
    double fk = (double)(px + 16) / (FM - 4);
    for (int j = 0; j < FM; j++)
        for (int i = 0; i < FM; i++) {
            double u = ((i - 2) * fk - 8 + oi) * k, d = ((j - 2) * fk - 8 + oj) * k,
                   fx = v.cx / 4 - u * v.si + d * v.co + v.w * .5, fy = v.cz / 4 + u * v.co + d * v.si + v.h * .5,
                   best = 99;
            int x0 = ceili(fx - 5), x1 = floori(fx + 5), y0 = ceili(fy - 5), y1 = floori(fy + 5);
            for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < v.h; y++)
                for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < v.w; x++)
                    if (wc[y * v.w + x] & 0x1000) {
                        double e = (x - fx) * (x - fx) + (y - fy) * (y - fy);
                        if (e < best) best = e;
                    }
            double r = (4.4 - sq(best)) / .9;
            fog[j * FM + i] = (u8)(r <= 0 ? 0 : r >= 1 ? 255 : r * 255);
        }
    static u8 kind[IMX * 2];
    memset(kind, 0, sizeof kind);
    double tk = k * 4 * 2; // ground texture texels per pixel: 128 for 64 world units
    for (int j = 0; j < px; j++) {
        u8 *up = kind + ((j + 1) & 1) * IMX, *cr = kind + (j & 1) * IMX;
        double d = (j + .5 + oj) * k;
        for (int i = 0; i < px; i++) {
            u8 *p = pix + (j * px + i) * 4;
            double gx = (i + 8) / fk + 2, gy = (j + 8) / fk + 2;
            int gi = (int)gx, gj = (int)gy;
            double a = gx - gi, b = gy - gj;
            int al = (int)((fog[gj * FM + gi] * (1 - a) + fog[gj * FM + gi + 1] * a) * (1 - b) +
                           (fog[gj * FM + FM + gi] * (1 - a) + fog[gj * FM + FM + gi + 1] * a) * b);
            if (al < 4) {
                cr[i] = 0;
                p[0] = p[1] = p[2] = p[3] = 0;
                continue;
            }
            double u = (i + .5 + oi) * k, fx = v.cx / 4 - u * v.si + d * v.co + v.w * .5,
                   fy = v.cz / 4 + u * v.co + d * v.si + v.h * .5, w1 = wob(fx * 1.7, fy * 1.7),
                   w2 = wob(fx * 1.7 + 31.7, fy * 1.7 + 11.3);
            int tx = floori(fx + .5 + w1 * .62), ty = floori(fy + .5 + w2 * .62);
            int t = tx >= 0 && ty >= 0 && tx < v.w && ty < v.h ? wc[ty * v.w + tx] & 255 : 1;
            if (t == 0 || t == 255) t = 1;
            const u8 *g = groundtex(h, t);
            int c[3];
            if (g) {
                int m = (floori(fx * 8) & 127), n = (floori(fy * 8) & 127);
                const u8 *e = g + (n * 128 + m) * 3;
                if (tk < .8) {
                    double ax = fx * 8 - floori(fx * 8), ay = fy * 8 - floori(fy * 8);
                    const u8 *e1 = g + (n * 128 + ((m + 1) & 127)) * 3, *e2 = g + (((n + 1) & 127) * 128 + m) * 3,
                             *e3 = g + (((n + 1) & 127) * 128 + ((m + 1) & 127)) * 3;
                    for (int z = 0; z < 3; z++)
                        c[z] = (int)((e[z] * (1 - ax) + e1[z] * ax) * (1 - ay) + (e2[z] * (1 - ax) + e3[z] * ax) * ay);
                } else
                    for (int z = 0; z < 3; z++)
                        c[z] = e[z];
            } else {
                u32 f = plaincol(t);
                for (int z = 0; z < 3; z++)
                    c[z] = (int)(f >> (16 - 8 * z) & 255);
            }
            cr[i] = (u8)t;
            u8 pl = i ? cr[i - 1] : 0, pu = j ? up[i] : 0;
            int e = 100;
            for (int y = 0; y < 2; y++)
                if (int o = y ? pu : pl; o && o != t)
                    e = water(o) && water(t) ? 92 : water(o) != water(t) || o == 1 || t == 1 ? 58 : 80;
            for (int z = 0; z < 3; z++)
                p[z] = (u8)(c[z] * e / 100);
            p[3] = (u8)al;
        }
    }
    double S = px / (v.span / 2);
    auto scr = [&](double x, double z, double &X, double &Y) {
        double a = x - v.cx, b = z - v.cz;
        X = (-a * v.si + b * v.co) * S - oi;
        Y = (a * v.co + b * v.si) * S - oj;
    };
    int nr = __atomic_load_n(&nrp, __ATOMIC_ACQUIRE);
    for (int pass = 0; pass < 2; pass++)
        for (int i = 1; i < nr; i++) {
            if (rp[i].start) continue;
            double X, Y, x2, y2;
            scr(rp[i - 1].x, rp[i - 1].z, X, Y);
            scr(rp[i].x, rp[i].z, x2, y2);
            if ((X < -20 && x2 < -20) || (Y < -20 && y2 < -20) || (X > px + 20 && x2 > px + 20) ||
                (Y > px + 20 && y2 > px + 20))
                continue;
            bool big = rp[i].w == 3;
            double r = (big ? 1.5 : 1.1) * S;
            if (!pass && !big) continue;
            if (!pass) r += .6 * S;
            if (r < .8) r = .8;
            double L = sq((x2 - X) * (x2 - X) + (y2 - Y) * (y2 - Y));
            if (L > 4000) continue;
            int n = ceili(L / (r * .5)) + 1;
            if (pass && !big) n = ceili(L / (r * 1.1)) + 1;
            for (int s = 0; s < n; s++)
                dab(px, X + (x2 - X) * s / n, Y + (y2 - Y) * s / n, r,
                    !pass ? 0x5E5344
                    : big ? 0xBFB59C
                          : 0x6B5B45,
                    big ? 255 : 110);
        }
    int n;
    {
        Lock l;
        n = nic[icf];
        memcpy(wi, ic[icf], sizeof(Icon) * (size_t)n);
    }
    auto key = [&](const Icon &c) { return (double)c.prio * 1e6 + ((c.x - v.cx) * v.co + (c.z - v.cz) * v.si); };
    for (int g = n / 2; g; g /= 2)
        for (int i = g; i < n; i++) {
            Icon t = wi[i];
            double tk2 = key(t);
            int j = i;
            for (; j >= g && key(wi[j - g]) > tk2; j -= g)
                wi[j] = wi[j - g];
            wi[j] = t;
        }
    int ns = 0;
    u32 used = 0;
    for (int i = 0; i < n; i++) {
        double X, Y;
        scr(wi[i].x, wi[i].z, X, Y);
        if (X < -80 || Y < -80 || X > px + 80 || Y > px + 80) continue;
        int m = 0;
        while (m < ns && sm[m].hash != wi[i].hash)
            m++;
        if (m == ns) {
            if (ns == 512) continue;
            Sm &o = sm[ns++];
            o = {wi[i].hash, 0, used};
            int e = 0;
            while (e < nent && ents[e].hash != o.hash)
                e++;
            if (e == nent) continue;
            const Ent &E = ents[e];
            int sd = (int)(.15625 * E.w * S + .5);
            if (sd < 9) sd = 9;
            if (sd > 128) sd = 128;
            if (used + (u32)sd * sd * 4 > sizeof pool || !region(h, atl[E.a].p, atl[E.a].t, E.x, E.y, E.w, E.h, ico))
                continue;
            u8 *D = pool + used; // premultiplied averages
            for (int y = 0; y < sd; y++)
                for (int x = 0; x < sd; x++) {
                    int x0 = x * E.w / sd, x1 = (x + 1) * E.w / sd, y0 = y * E.h / sd, y1 = (y + 1) * E.h / sd;
                    if (x1 <= x0) x1 = x0 + 1;
                    if (y1 <= y0) y1 = y0 + 1;
                    u32 a[4] = {0, 0, 0, 0}, c = 0;
                    for (int yy = y0; yy < y1; yy++)
                        for (int xx = x0; xx < x1; xx++) {
                            const u8 *f = ico + (yy * E.w + xx) * 4;
                            for (int z = 0; z < 4; z++)
                                a[z] += f[z];
                            c++;
                        }
                    for (int z = 0; z < 4; z++)
                        D[(y * sd + x) * 4 + z] = (u8)(a[z] / c);
                }
            o.s = (s16)sd;
            used += (u32)sd * sd * 4;
        }
        int sd = sm[m].s;
        if (!sd) continue;
        const u8 *D = pool + sm[m].at;
        int X0 = floori(X - sd * .5 + .5), Y0 = floori(Y - sd * .5 + .5);
        for (int y = 0; y < sd; y++) {
            int Yy = Y0 + y;
            if (Yy < 0 || Yy >= px) continue;
            for (int x = 0; x < sd; x++) {
                int Xx = X0 + x;
                if (Xx < 0 || Xx >= px) continue;
                const u8 *f = D + (y * sd + x) * 4;
                if (!f[3]) continue;
                u8 *p = pix + (Yy * px + Xx) * 4;
                for (int z = 0; z < 3; z++) {
                    int c = f[z] + p[z] * (255 - f[3]) / 255;
                    p[z] = (u8)(c > 255 ? 255 : c);
                }
            }
        }
    }
    sink(rc, (u32)px, (u32)px, pix, (size_t)px * px * 4);
    return true;
}
