// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
// Runtime art for the Rescue Team DX module: every game image is read from the player's own
// romfs (Data/StreamingAssets/ab/*.ab) when a page asks for it. Nothing game-derived ships.
//
// Keys (after "module:"):
//   p/<texture>        40x40 portrait from ui.ab; "p/<texture>@N" resamples it to exactly N x N
//   t/<Type>           64x64 type icon from ui.ab
//   ui/CampBg          camp list backdrop from ui.ab
//   cb/<bgNNN>         camp painting, centre crop to the page's 1240:1080 shape
//   ci/<bgNNN>/on|off  112x112 rounded camp icon (off = faded); "@N" after on/off draws it N x N
//   cs/<texture>@F     camp sprite frame F in a 250x250 canvas (see sprite_render)
//   hm/0  rw/0  bl/0  mw/0  cf/<bgNNN>  st/<bgNNN>   soft page backdrops and the exploring-bar strip
//   mi/0 mi/1          Wonder Mail icon / its completed version from ui.ab; "@N" resamples to N x N
//   wb/<bgNNN>         1240x400 home banner, bottom edge fading out
//   tl/<bgNNN>         560x240 rounded tile picture
#include "rtdx_art.h"

#include "rtdx_art_recipe.h"
#include "rtdx_spr_recipe.h"
#include "rtdx_item_recipe.h"
#include "rtdx_font_recipe.h"
#include "rtdx_wm_recipe.h"
#include "rtdx_bg_recipe.h"
#include "rtdx_mail_recipe.h"

#define ROMFS_DIR "Data/StreamingAssets/ab/"
#define MAX_BLOCKS 8192
#define BLK_MAX 0x40000

static EdenDsmodHostExtensions g_ext;
static int g_have_ext;
int g_art_ok, g_art_fail, g_art_last_err;

void art_configure(const EdenDsmodHostExtensions* ext) {
    if (ext && ext->struct_size >= sizeof(EdenDsmodHostExtensions) && ext->decode_astc) {
        g_ext = *ext;
        g_have_ext = 1;
    }
}

static int str_eq(const char* a, const char* b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
static int starts(const char* s, const char* p) {
    while (*p) if (*s++ != *p++) return 0;
    return 1;
}

// ---------------------------------------------------------------- LZ4 block
static int lz4(const u8* src, u32 n, u8* dst, u32 cap, u32 want) {
    u32 i = 0, o = 0;
    while (i < n) {
        u32 tok = src[i++], ll = tok >> 4;
        if (ll == 15) {
            u8 b;
            do { if (i >= n) return 0; b = src[i++]; ll += b; } while (b == 255);
        }
        if (ll > n - i || ll > cap - o) return 0;
        for (u32 k = 0; k < ll; k++) dst[o++] = src[i++];
        if (i >= n) break;
        if (n - i < 2) return 0;
        u32 off = src[i] | (src[i + 1] << 8);
        i += 2;
        if (off == 0 || off > o) return 0;
        u32 ml = tok & 15;
        if (ml == 15) {
            u8 b;
            do { if (i >= n) return 0; b = src[i++]; ml += b; } while (b == 255);
        }
        ml += 4;
        if (ml > cap - o) return 0;
        for (u32 k = 0; k < ml; k++, o++) dst[o] = dst[o - off];
    }
    return o == want;
}

static u32 be32(const u8* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }

// ---------------------------------------------------------------- bundle block tables
typedef struct {
    char name[32];
    u32 n;
    u64 data_start;
    u32 usz[MAX_BLOCKS], csz[MAX_BLOCKS];
    u16 flg[MAX_BLOCKS];
} Table;
static Table g_tab[2];  // [0] ui.ab, [1] the last camp bundle
static u8 g_comp[BLK_MAX], g_blk[BLK_MAX];

static size_t romfs(const EdenDsmodHostApi* h, const char* bundle, u64 off, void* out, size_t n) {
    char path[96];
    u32 k = 0;
    for (const char* s = ROMFS_DIR; *s; s++) path[k++] = *s;
    for (const char* s = bundle; *s && k < sizeof(path) - 1; s++) path[k++] = *s;
    path[k] = 0;
    return h->read_romfs(h->userdata, path, off, out, n);
}

static Table* table_for(const EdenDsmodHostApi* h, const char* bundle) {
    Table* t = str_eq(bundle, "ui.ab") ? &g_tab[0] : &g_tab[1];
    if (t->n && str_eq(t->name, bundle)) return t;
    t->n = 0;
    u8 hd[256];
    size_t total = romfs(h, bundle, 0, 0, 0);
    if (total < 64 || romfs(h, bundle, 0, hd, sizeof(hd)) != sizeof(hd)) { g_art_last_err = 1; return 0; }
    static const char sig[] = "UnityFS";
    for (int i = 0; i < 8; i++) if ((u8)hd[i] != (u8)sig[i]) { g_art_last_err = 2; return 0; }
    u32 p = 8, ver = be32(hd + p);
    p += 4;
    for (int s = 0; s < 2; s++) { while (p < 200 && hd[p]) p++; p++; }
    if (p + 20 > sizeof(hd)) return 0;
    u32 csz = be32(hd + p + 8), usz = be32(hd + p + 12), flags = be32(hd + p + 16);
    p += 20;
    if (ver >= 7) p = (p + 15) & ~15u;
    if (csz > BLK_MAX || usz > BLK_MAX) { g_art_last_err = 3; return 0; }
    u64 info_at = (flags & 0x80) ? total - csz : p;
    if (romfs(h, bundle, info_at, g_comp, csz) != csz) { g_art_last_err = 4; return 0; }
    const u8* info;
    u32 c = flags & 0x3f;
    if (c == 0) info = g_comp;
    else if ((c == 2 || c == 3) && lz4(g_comp, csz, g_blk, BLK_MAX, usz)) info = g_blk;
    else { g_art_last_err = 5; return 0; }
    u64 start = p + ((flags & 0x80) ? 0 : csz);
    if (flags & 0x200) start = (start + 15) & ~(u64)15;
    u32 nb = be32(info + 16);
    if (nb == 0 || nb > MAX_BLOCKS || 20 + nb * 10ull > usz) { g_art_last_err = 6; return 0; }
    for (u32 i = 0; i < nb; i++) {
        const u8* e = info + 20 + i * 10;
        t->usz[i] = be32(e);
        t->csz[i] = be32(e + 4);
        t->flg[i] = (u16)(e[8] << 8 | e[9]);
        if (t->usz[i] > BLK_MAX || t->csz[i] > BLK_MAX) { g_art_last_err = 7; return 0; }
    }
    {
        u32 k = 0;
        for (; bundle[k] && k < sizeof(t->name) - 1; k++) t->name[k] = bundle[k];
        t->name[k] = 0;
    }
    t->data_start = start;
    t->n = nb;
    return t;
}

// Copies [off, off+n) of the bundle's uncompressed stream into out.
static int read_stream(const EdenDsmodHostApi* h, const char* bundle, u64 off, u8* out, u32 n) {
    Table* t = table_for(h, bundle);
    if (!t) return 0;
    u64 uo = 0, co = t->data_start, end = off + n;
    for (u32 i = 0; i < t->n && uo < end; i++) {
        u64 ue = uo + t->usz[i];
        if (ue > off) {
            u32 c = t->flg[i] & 0x3f;
            if (romfs(h, bundle, co, g_comp, t->csz[i]) != t->csz[i]) { g_art_last_err = 8; return 0; }
            const u8* src;
            if (c == 0) src = g_comp;
            else if ((c == 2 || c == 3) && lz4(g_comp, t->csz[i], g_blk, BLK_MAX, t->usz[i])) src = g_blk;
            else { g_art_last_err = 9; return 0; }
            u64 a = off > uo ? off : uo, b = end < ue ? end : ue;
            for (u64 k = a; k < b; k++) out[k - off] = src[k - uo];
        }
        uo = ue;
        co += t->csz[i];
    }
    return uo >= end;
}

// ---------------------------------------------------------------- pixels
static u8 g_astc[2 * 1024 * 1024];
static u8 g_rgba[1500 * 850 * 4];
static u8 g_out[1240 * 1080 * 4];

static u64 fnv(const u8* p, u32 n) {
    u64 h = 0xcbf29ce484222325ull;
    for (u32 i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}

// Decodes one recipe entry into g_rgba, top row first.
static const ArtEntry* decode_ent(const EdenDsmodHostApi* h, const ArtEntry* e);
static const ArtEntry* decode_entry(const EdenDsmodHostApi* h, const char* key) {
    const ArtEntry* e = 0;
    for (u32 i = 0; i < sizeof(kArt) / sizeof(kArt[0]); i++)
        if (str_eq(kArt[i].key, key)) { e = &kArt[i]; break; }
    if (!e) { g_art_last_err = 10; return 0; }
    return decode_ent(h, e);
}
static const ArtEntry* decode_ent(const EdenDsmodHostApi* h, const ArtEntry* e) {
    if (e->size > sizeof(g_astc) || (u64)e->w * e->h * 4 > sizeof(g_rgba)) { g_art_last_err = 11; return 0; }
    if (!read_stream(h, e->bundle, e->off, g_astc, e->size)) return 0;
    if (fnv(g_astc, e->size) != e->fnv) { g_art_last_err = 12; return 0; }  // other game version
    static u8 tmp[1500 * 850 * 4];
    u32 n = (u32)e->w * e->h * 4;
    if (!g_ext.decode_astc(g_ext.userdata, e->w, e->h, 4, 4, g_astc, e->size, tmp, n)) { g_art_last_err = 13; return 0; }
    u32 row = (u32)e->w * 4;
    for (u32 y = 0; y < e->h; y++) {  // Unity stores textures bottom row first
        const u8* s = tmp + (u64)(e->h - 1 - y) * row;
        u8* d = g_rgba + (u64)y * row;
        for (u32 x = 0; x < row; x++) d[x] = s[x];
    }
    return e;
}

// Area-average resample of a w x h window at (x0, y0) of g_rgba (stride sw) into dw x dh.
static void resample(u32 sw, u32 x0, u32 y0, u32 w, u32 h, u8* dst, u32 dw, u32 dh) {
    for (u32 y = 0; y < dh; y++) {
        u32 ya = y0 + y * h / dh, yb = y0 + (y + 1) * h / dh;
        if (yb <= ya) yb = ya + 1;
        for (u32 x = 0; x < dw; x++) {
            u32 xa = x0 + x * w / dw, xb = x0 + (x + 1) * w / dw;
            if (xb <= xa) xb = xa + 1;
            u32 acc[4] = {0, 0, 0, 0}, cnt = 0;
            for (u32 yy = ya; yy < yb; yy++)
                for (u32 xx = xa; xx < xb; xx++) {
                    const u8* s = g_rgba + ((u64)yy * sw + xx) * 4;
                    acc[0] += s[0]; acc[1] += s[1]; acc[2] += s[2]; acc[3] += s[3];
                    cnt++;
                }
            u8* d = dst + ((u64)y * dw + x) * 4;
            for (int c = 0; c < 4; c++) d[c] = (u8)(acc[c] / cnt);
        }
    }
}

// Catmull-Rom cubic kernel in Q10: t and the result are fixed point (1024 = 1.0).
static s32 cubic_w(s32 t) {
    if (t < 0) t = -t;
    s32 t2 = (t * t) >> 10, t3 = (t2 * t) >> 10;
    if (t < 1024) return (3 * t3 - 5 * t2) / 2 + 1024;
    if (t < 2048) return (-t3 + 5 * t2 - 8 * t) / 2 + 2048;
    return 0;
}

// Resamples the sw x sh image in g_rgba to dw x dh into g_out with a bicubic filter (the kernel
// widens when shrinking so nothing aliases). Colour is filtered premultiplied, so transparent
// edges neither darken nor halo.
#define RS_MAXD 360
#define RS_MAXS 64
static s32 g_rs_tmp[RS_MAXD * RS_MAXS * 4];
static int resample_cubic(u32 sw, u32 sh, u32 dw, u32 dh) {
    if (!sw || !sh || !dw || !dh || dw > RS_MAXD || dh > RS_MAXD || sw > RS_MAXD || sh > RS_MAXS) return 0;
    // horizontal pass: sw x sh -> dw x sh (premultiplied, 8.10 fixed)
    for (int pass = 0; pass < 2; pass++) {
        u32 sn = pass ? sh : sw, dn = pass ? dh : dw, lines = pass ? dw : sh;
        s32 f = dn < sn ? (s32)((u64)dn * 1024 / sn) : 1024;  // kernel scale (<1024 when shrinking)
        s32 rad = (2048 * 1024 + f - 1) / f;                    // support radius in source px, Q10
        for (u32 d = 0; d < dn; d++) {
            s32 centre = (s32)((((u64)2 * d + 1) * sn * 1024) / ((u64)2 * dn)) - 512;
            s32 i0 = (centre - rad + 1023) >> 10, i1 = (centre + rad) >> 10;
            s32 wgt[40];
            s32 n = i1 - i0 + 1, sum = 0;
            if (n > 40) return 0;
            for (s32 k = 0; k < n; k++) {
                wgt[k] = cubic_w((s32)(((s64)((i0 + k) * 1024 - centre) * f) >> 10));
                sum += wgt[k];
            }
            if (!sum) sum = 1;
            for (u32 l = 0; l < lines; l++) {
                s64 acc[4] = {0, 0, 0, 0};
                for (s32 k = 0; k < n; k++) {
                    s32 i = i0 + k;
                    if (i < 0) i = 0;
                    if (i >= (s32)sn) i = (s32)sn - 1;
                    s32 v[4];
                    if (!pass) {
                        const u8* px = g_rgba + ((u64)l * sw + i) * 4;
                        for (int c = 0; c < 3; c++) v[c] = px[c] * px[3] * 4;  // premultiplied, Q10-ish (x255*4)
                        v[3] = px[3] * 1020;
                    } else {
                        const s32* px = g_rs_tmp + ((u64)i * dw + l) * 4;
                        for (int c = 0; c < 4; c++) v[c] = px[c];
                    }
                    for (int c = 0; c < 4; c++) acc[c] += (s64)v[c] * wgt[k];
                }
                if (!pass) {
                    s32* o = g_rs_tmp + ((u64)l * dw + d) * 4;
                    for (int c = 0; c < 4; c++) o[c] = (s32)(acc[c] / sum);
                } else {
                    // premultiplied -> straight, back to 8 bit
                    s64 a = acc[3] / sum;  // alpha scaled by 1020
                    u8* o = g_out + ((u64)d * dw + l) * 4;
                    if (a <= 1020 / 255) { o[0] = o[1] = o[2] = o[3] = 0; continue; }
                    for (int c = 0; c < 3; c++) {
                        // premult carries c*alpha*4, alpha carries alpha*1020: colour = premult * 255 / alpha
                        s64 v = (acc[c] / sum) * 255 / a;
                        o[c] = (u8)(v < 0 ? 0 : v > 255 ? 255 : v);
                    }
                    s64 al = a / 1020;
                    o[3] = (u8)(al < 0 ? 0 : al > 255 ? 255 : al);
                }
            }
        }
    }
    return 1;
}

// EPX 2x pixel-art scaler: src w x h RGBA -> dst 2w x 2h. Edge pixels clamp.
static void epx2(const u8* src, u32 w, u32 h, u8* dst) {
    const u32* S = (const u32*)src;
    u32* D = (u32*)dst;
    for (u32 y = 0; y < h; y++) {
        for (u32 x = 0; x < w; x++) {
            u32 P = S[y * w + x];
            u32 A = S[(y ? y - 1 : y) * w + x];
            u32 D4 = S[(y + 1 < h ? y + 1 : y) * w + x];
            u32 C = S[y * w + (x ? x - 1 : x)];
            u32 B = S[y * w + (x + 1 < w ? x + 1 : x)];
            u32 a = (C == A && C != D4 && A != B) ? A : P;
            u32 b = (A == B && A != C && B != D4) ? B : P;
            u32 c = (D4 == C && D4 != B && C != A) ? C : P;
            u32 d = (B == D4 && B != A && D4 != C) ? D4 : P;
            D[(2 * y) * (2 * w) + 2 * x] = a;
            D[(2 * y) * (2 * w) + 2 * x + 1] = b;
            D[(2 * y + 1) * (2 * w) + 2 * x] = c;
            D[(2 * y + 1) * (2 * w) + 2 * x + 1] = d;
        }
    }
}

// Parses an optional trailing "@N" off key into *want (0 when absent); copies the key without it.
static void split_size(const char* key, char* out, u32 cap, u32* want) {
    u32 n = 0;
    *want = 0;
    for (const char* q = key; *q && n < cap - 1; q++) {
        if (*q == '@') {
            for (q++; *q >= '0' && *q <= '9'; q++) *want = *want * 10 + (u32)(*q - '0');
            break;
        }
        out[n++] = *q;
    }
    out[n] = 0;
}

// Coverage (0..255) of a rounded square (side s, corner radius r, shrunk by inset) at pixel
// (x, y), 4x4 supersampled; coordinates are in eighths of a pixel.
static u32 rr_cover(u32 x, u32 y, u32 s, u32 r, u32 inset) {
    u32 hit = 0;
    for (u32 sy = 0; sy < 4; sy++)
        for (u32 sx = 0; sx < 4; sx++) {
            s32 px = (s32)(x * 4 + sx) * 2 + 1, py = (s32)(y * 4 + sy) * 2 + 1;  // eighths
            s32 lo = (s32)(inset * 8), hi = (s32)((s - inset) * 8), rr = (s32)((r > inset ? r - inset : 0) * 8);
            if (px < lo || py < lo || px >= hi || py >= hi) continue;
            s32 cx = px < lo + rr ? lo + rr : (px > hi - rr ? hi - rr : px);
            s32 cy = py < lo + rr ? lo + rr : (py > hi - rr ? hi - rr : py);
            s32 dx = px - cx, dy = py - cy;
            if (dx * dx + dy * dy <= rr * rr) hit++;
        }
    return hit * 255 / 16;
}

// Coverage of a w x h rounded rectangle with corner radius r at pixel (x, y), 4x4 supersampled.
static u32 rr_cover_rect(u32 x, u32 y, u32 w, u32 h, u32 r) {
    u32 hit = 0;
    for (u32 sy = 0; sy < 4; sy++)
        for (u32 sx = 0; sx < 4; sx++) {
            s32 px = (s32)(x * 4 + sx) * 2 + 1, py = (s32)(y * 4 + sy) * 2 + 1;
            s32 W = (s32)w * 8, Hh = (s32)h * 8, R = (s32)r * 8;
            s32 cx = px < R ? R : (px > W - R ? W - R : px);
            s32 cy = py < R ? R : (py > Hh - R ? Hh - R : py);
            s32 dx = px - cx, dy = py - cy;
            if (dx * dx + dy * dy <= R * R) hit++;
        }
    return hit * 255 / 16;
}


// ---------------------------------------------------------------- camp sprites
// "cs/<texture>@F": frame F of the game's pixel-art camp sprite, cleaned up and drawn into a
// 250 x 250 canvas (centred on the sprite's whole animation so it does not jump between frames).
// Cleanup: smooth silhouette, black inner lines recoloured from the body, translucent white
// band, thin drop shadow and a thin outer edge tinted from the body colours.
#define SPW 256
#define SPN (SPW * SPW)
static u8 sp_al[SPN], sp_wh[SPN], sp_bk[SPN], sp_s[SPN], sp_a[SPN], sp_b[SPN], sp_bd[SPN];
static u16 sp_lab[SPN];
static u32 sp_near[SPN], sp_stk[SPN];
static u8 sp_fb[SPN * 4];

static void sp_dil(const u8* s, u8* d, int cross) {
    for (int y = 1; y < SPW - 1; y++)
        for (int x = 1; x < SPW - 1; x++) {
            int i = y * SPW + x, v = s[i] | s[i - 1] | s[i + 1] | s[i - SPW] | s[i + SPW];
            if (!cross) v |= s[i - SPW - 1] | s[i - SPW + 1] | s[i + SPW - 1] | s[i + SPW + 1];
            d[i] = (u8)v;
        }
}
static void sp_ero3(const u8* s, u8* d) {
    for (int y = 1; y < SPW - 1; y++)
        for (int x = 1; x < SPW - 1; x++) {
            int i = y * SPW + x;
            d[i] = s[i] & s[i - 1] & s[i + 1] & s[i - SPW] & s[i + SPW] & s[i - SPW - 1] & s[i - SPW + 1] & s[i + SPW - 1] & s[i + SPW + 1];
        }
}
// Fills holes: everything not reachable from the border through zeros becomes 1.
static void sp_fill(u8* a) {
    u8* seen = (u8*)sp_lab;  // reuse as a byte map (SPN bytes fit in the u16 array)
    for (u32 i = 0; i < SPN; i++) seen[i] = 0;
    u32 sp = 0;
    sp_stk[sp++] = 0; seen[0] = 1;
    while (sp) {
        u32 i = sp_stk[--sp]; int x = (int)(i % SPW), y = (int)(i / SPW);
        static const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        for (int k = 0; k < 4; k++) {
            int nx = x + dx[k], ny = y + dy[k];
            if (nx < 0 || ny < 0 || nx >= SPW || ny >= SPW) continue;
            u32 j = (u32)(ny * SPW + nx);
            if (seen[j] || a[j]) continue;
            seen[j] = 1; sp_stk[sp++] = j;
        }
    }
    for (u32 i = 0; i < SPN; i++) a[i] = (u8)(a[i] | !seen[i]);
}
static void sp_largest(u8* a) {
    for (u32 i = 0; i < SPN; i++) sp_lab[i] = 0;
    u32 best = 0, bestn = 0, lab = 0;
    for (u32 s0 = 0; s0 < SPN; s0++) {
        if (!a[s0] || sp_lab[s0]) continue;
        lab++;
        if (lab > 60000) return;
        u32 sp = 0, n = 0;
        sp_stk[sp++] = s0; sp_lab[s0] = (u16)lab;
        while (sp) {
            u32 i = sp_stk[--sp]; n++;
            int x = (int)(i % SPW), y = (int)(i / SPW);
            static const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; k++) {
                int nx = x + dx[k], ny = y + dy[k];
                if (nx < 0 || ny < 0 || nx >= SPW || ny >= SPW) continue;
                u32 j = (u32)(ny * SPW + nx);
                if (!a[j] || sp_lab[j]) continue;
                sp_lab[j] = (u16)lab; sp_stk[sp++] = j;
            }
        }
        if (n > bestn) { bestn = n; best = lab; }
    }
    for (u32 i = 0; i < SPN; i++) a[i] = (u8)(a[i] && sp_lab[i] == best);
}
static u32 sp_d2(u32 i, u32 j) {
    s32 dx = (s32)(i % SPW) - (s32)(j % SPW), dy = (s32)(i / SPW) - (s32)(j / SPW);
    return (u32)(dx * dx + dy * dy);
}
static void sp_nearest(void) {
    for (u32 i = 0; i < SPN; i++) sp_near[i] = sp_bd[i] ? i : 0xFFFFFFFFu;
    for (int pass = 0; pass < 2; pass++)
        for (int yy = 1; yy < SPW - 1; yy++)
            for (int xx = 1; xx < SPW - 1; xx++) {
                int y = pass ? SPW - 1 - yy : yy, x = pass ? SPW - 1 - xx : xx;
                u32 i = (u32)(y * SPW + x);
                int o[4][2];
                if (!pass) { o[0][0] = -1; o[0][1] = 0; o[1][0] = 0; o[1][1] = -1; o[2][0] = -1; o[2][1] = -1; o[3][0] = 1; o[3][1] = -1; }
                else { o[0][0] = 1; o[0][1] = 0; o[1][0] = 0; o[1][1] = 1; o[2][0] = 1; o[2][1] = 1; o[3][0] = -1; o[3][1] = 1; }
                for (int k = 0; k < 4; k++) {
                    u32 j = sp_near[(y + o[k][1]) * SPW + x + o[k][0]];
                    if (j == 0xFFFFFFFFu) continue;
                    if (sp_near[i] == 0xFFFFFFFFu || sp_d2(i, j) < sp_d2(i, sp_near[i])) sp_near[i] = j;
                }
            }
}

// variant 0: 250 canvas at full size; 1: 150 canvas at 60% (home team row); 2: 180 canvas at 70% (big team box)
static int g_spr_canvas = 250;
static int sprite_render(const EdenDsmodHostApi* h, const SprEntry* e, u32 frame, u32 variant) {
    static const s32 kCv[3] = {250, 150, 180}, kPct[3] = {100, 60, 70};
    if (variant > 2) variant = 0;
    g_spr_canvas = kCv[variant];
    if (e->size > sizeof(g_astc) || (u64)e->w * e->h * 4 > sizeof(g_rgba)) { g_art_last_err = 20; return 0; }
    if (!read_stream(h, e->bundle, e->off, g_astc, e->size)) return 0;
    if (fnv(g_astc, e->size) != e->fnv) { g_art_last_err = 21; return 0; }
    if (!g_ext.decode_astc(g_ext.userdata, e->w, e->h, 4, 4, g_astc, e->size, g_rgba, (u32)e->w * e->h * 4)) { g_art_last_err = 22; return 0; }
    const u16* fr = e->fr[frame % e->nf];
    const int fx = fr[0], fy = fr[1], fw = fr[2], fh = fr[3], PAD = 14;
    if (fw + 2 * PAD > SPW || fh + 2 * PAD > SPW) { g_art_last_err = 23; return 0; }
    for (u32 i = 0; i < SPN; i++) sp_al[i] = sp_wh[i] = sp_bk[i] = sp_s[i] = sp_a[i] = sp_b[i] = sp_bd[i] = 0;
    for (u32 i = 0; i < SPN * 4; i++) sp_fb[i] = 0;
    // 1 pixel of sp_* per atlas pixel of the frame, offset by the padding
    for (int ly = 0; ly < fh; ly++)
        for (int lx = 0; lx < fw; lx++) {
            const u8* p = g_rgba + ((u64)(fy + fh - 1 - ly) * e->w + fx + lx) * 4;
            u32 i = (u32)((ly + PAD) * SPW + lx + PAD);
            sp_al[i] = p[3] > 0;
            u32 mn = p[0] < p[1] ? p[0] : p[1]; if (p[2] < mn) mn = p[2];
            sp_wh[i] = sp_al[i] && mn > 225;
            sp_bk[i] = sp_al[i] && (u32)p[0] + p[1] + p[2] < 60;
        }
    // silhouette: fill_holes(dilate(white)) & alpha, open 2x2 | erode 3x3, close 3x3, fill, largest
    sp_dil(sp_wh, sp_a, 1);
    sp_fill(sp_a);
    for (u32 i = 0; i < SPN; i++) sp_a[i] &= sp_al[i];
    for (u32 i = 0; i < SPN; i++) sp_b[i] = 0;
    for (int y = 0; y < SPW - 1; y++)
        for (int x = 0; x < SPW - 1; x++) {
            u32 i = (u32)(y * SPW + x);
            if (sp_a[i] & sp_a[i + 1] & sp_a[i + SPW] & sp_a[i + SPW + 1])
                sp_b[i] = sp_b[i + 1] = sp_b[i + SPW] = sp_b[i + SPW + 1] = 1;
        }
    sp_ero3(sp_a, sp_s);
    for (u32 i = 0; i < SPN; i++) sp_s[i] |= sp_b[i];
    sp_dil(sp_s, sp_a, 0); sp_ero3(sp_a, sp_s);   // closing 3x3
    sp_fill(sp_s);
    sp_largest(sp_s);
    // body pixels and the nearest body colour for everything else
    for (u32 i = 0; i < SPN; i++) sp_bd[i] = sp_s[i] && !sp_wh[i] && !sp_bk[i] && sp_al[i];
    sp_nearest();
    sp_dil(sp_s, sp_a, 0);  // sp_a = outer ring candidates (dilated silhouette)
    for (int y = 0; y < SPW; y++)
        for (int x = 0; x < SPW; x++) {
            u32 i = (u32)(y * SPW + x);
            u8* o = sp_fb + (u64)i * 4;
            int S = sp_s[i];
            int sh = !S && x >= 3 && y >= 3 && sp_s[i - 3 * SPW - 3];
            int ring = !S && sp_a[i];
            u32 nr = 0, ng = 0, nb = 0;
            if (sp_near[i] != 0xFFFFFFFFu) {
                u32 j = sp_near[i]; int jx = (int)(j % SPW) - PAD, jy = (int)(j / SPW) - PAD;
                const u8* p = g_rgba + ((u64)(fy + fh - 1 - jy) * e->w + fx + jx) * 4;
                nr = p[0]; ng = p[1]; nb = p[2];
            }
            if (S) {
                int lx = x - PAD, ly = y - PAD, inner = sp_bk[i];
                if (sp_wh[i] || (!sp_bd[i] && !inner)) { o[0] = 255; o[1] = 250; o[2] = 242; o[3] = 120; }
                else if (inner) { o[0] = (u8)(nr * 42 / 100); o[1] = (u8)(ng * 42 / 100); o[2] = (u8)(nb * 42 / 100); o[3] = 255; }
                else {
                    const u8* p = g_rgba + ((u64)(fy + fh - 1 - ly) * e->w + fx + lx) * 4;
                    o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; o[3] = 255;
                }
            } else if (ring) {
                if (sh) { o[0] = o[1] = o[2] = 0; o[3] = 120; }
                else { o[0] = (u8)(nr * 38 / 100); o[1] = (u8)(ng * 38 / 100); o[2] = (u8)(nb * 38 / 100); o[3] = 190; }
            } else if (sh) { o[0] = o[1] = o[2] = 0; o[3] = 80; }
        }
    // nearest-neighbour scale into the canvas, centred on the animation's centre
    const s32 sc = e->scale * kPct[variant] / 100, C = kCv[variant];
    for (s32 oy = 0; oy < C; oy++)
        for (s32 ox = 0; ox < C; ox++) {
            u8* d = g_out + ((u64)oy * C + ox) * 4;
            s32 nx = (2 * ox + 1 - C) * 100 + sc * e->cx2, ny = (2 * oy + 1 - C) * 100 + sc * e->cy2;
            d[0] = d[1] = d[2] = d[3] = 0;
            if (nx < 0 || ny < 0) continue;
            s32 px = nx / (2 * sc), py = ny / (2 * sc);
            if (px >= SPW || py >= SPW) continue;
            const u8* s = sp_fb + ((u64)py * SPW + px) * 4;
            d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3];
        }
    return 1;
}

u32 art_spr_frames(const char* tex) {
    for (u32 i = 0; i < sizeof(kSpr) / sizeof(kSpr[0]); i++)
        if (str_eq(kSpr[i].key, tex)) return kSpr[i].nf;
    return 1;
}

// Item picture (it/<symbol>@S): the 320x320 painting from item_image_<symbol>.ab, area-averaged down to S x S.
static int item_render(const EdenDsmodHostApi* h, const ItemEntry* e, u32 S) {
    static u8 tmp[320 * 320 * 4];
    if (e->w != 320 || e->h != 320 || e->size > sizeof(g_astc) || S < 8 || S > 320) { g_art_last_err = 30; return 0; }
    if (!read_stream(h, e->bundle, e->off, g_astc, e->size)) return 0;
    if (fnv(g_astc, e->size) != e->fnv) { g_art_last_err = 31; return 0; }
    if (!g_ext.decode_astc(g_ext.userdata, 320, 320, 4, 4, g_astc, e->size, tmp, sizeof(tmp))) { g_art_last_err = 32; return 0; }
    for (u32 y = 0; y < 320; y++) {  // Unity stores textures bottom row first
        const u8* sr = tmp + (u64)(319 - y) * 1280;
        u8* d = g_rgba + (u64)y * 1280;
        for (u32 x = 0; x < 1280; x++) d[x] = sr[x];
    }
    resample(320, 0, 0, 320, 320, g_out, S, S);
    return 1;
}


// The game's own menu and banner fonts (TextMeshPro signed-distance atlases in ui.ab), re-drawn as one white-on-alpha
// atlas. The glyph table (where each glyph sits and how it is spaced) is read from the player's own ui.ab too.
#define FA_W 2048
#define FA_HMAX 768
#define FA_BOFF 0x2400
#define FA_MAXCP 0x2642
#define FA_PAD 5
static const u32 kFaStep[2] = {54613, 58514};  // 65536 / S (S = 1.2, 1.12): source px per output px, 16.16
static u8 g_fsrc[4096 * 2048];
static u8 g_fgt[36 * 4096];
static u8 g_fa[FA_W * FA_HMAX * 4];
static EdenDsmodFontGlyph g_fg[FA_MAXCP - 0x20 + 1];
static u32 g_fa_h, g_fg_n;
static int g_fa_done;

static float f32(const u8* p) { union { u32 u; float f; } v; v.u = (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; return v.f; }
static s32 i32(const u8* p) { return (s32)((u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24); }
static s32 iround(float v) { return (s32)(v < 0 ? v - 0.5f : v + 0.5f); }

// 0..255 alpha of output pixel (ox, oy) of a glyph whose source tile starts at 16.16 position (fx, fy).
static u32 fa_alpha(s64 fx, s64 fy, u32 step, s32 ox, s32 oy) {
    s64 sy = fy + (s64)oy * step, sx = fx + (s64)ox * step;
    s32 y0 = (s32)(sy >> 16), wy = (s32)(sy & 0xffff), x0 = (s32)(sx >> 16), wx = (s32)(sx & 0xffff);
    s32 xa = x0 < 0 ? 0 : x0 > 4095 ? 4095 : x0, xb = x0 + 1 < 0 ? 0 : x0 + 1 > 4095 ? 4095 : x0 + 1;
    s32 ya = y0 < 0 ? 0 : y0 > 2047 ? 2047 : y0, yb = y0 + 1 < 0 ? 0 : y0 + 1 > 2047 ? 2047 : y0 + 1;
    s64 v00 = g_fsrc[(u32)(2047 - ya) * 4096 + xa], v10 = g_fsrc[(u32)(2047 - ya) * 4096 + xb];
    s64 v01 = g_fsrc[(u32)(2047 - yb) * 4096 + xa], v11 = g_fsrc[(u32)(2047 - yb) * 4096 + xb];
    s64 top = v00 * (65536 - wx) + v10 * wx, bot = v01 * (65536 - wx) + v11 * wx;
    s64 al = 7 * ((top * (65536 - wy) + bot * wy) >> 32) - 765;
    return (u32)(al < 0 ? 0 : al > 255 ? 255 : al);
}

static int font_render(const EdenDsmodHostApi* h) {
    if (g_fa_done) return 1;
    if (!h) return 0;
    for (u32 i = 0; i < FA_W * FA_HMAX * 4; i++) g_fa[i] = 0;
    for (u32 i = 0; i < FA_MAXCP - 0x20 + 1; i++) {
        g_fg[i].x = g_fg[i].y = g_fg[i].w = g_fg[i].h = 0;
        g_fg[i].bearing_x = g_fg[i].bearing_y = 0;
        g_fg[i].advance = 16;
    }
    u32 px = 0, py = 0, rowh = 0, maxcp = 0x7e;
    for (int f = 0; f < 2; f++) {
        const FaFont* ff = &kFaFont[f];
        const int banner = f == 1;
        const u32 step = kFaStep[f];
        const float S = 65536.0f / (float)step;
        if (ff->glyph_count > 4096) { g_art_last_err = 42; return 0; }
        if (!read_stream(h, "ui.ab", ff->glyph_off, g_fgt, 36 * ff->glyph_count)) return 0;
        if (fnv(g_fgt, 36 * ff->glyph_count) != ff->glyph_fnv) { g_art_last_err = 41; return 0; }  // other game version
        if (!read_stream(h, "ui.ab", ff->atlas_off, g_fsrc, ff->atlas_size)) return 0;
        if (fnv(g_fsrc, ff->atlas_size) != ff->atlas_fnv) { g_art_last_err = 40; return 0; }
        for (u32 cp = 0x20; cp < 0x180 || (!banner && (cp == 0x2013 || cp == 0x2026 || cp == 0x2640 || cp == 0x2642));
             cp = cp < 0x17f ? cp + 1 : cp == 0x17f ? 0x2013 : cp == 0x2013 ? 0x2026 : cp == 0x2026 ? 0x2640 : cp == 0x2640 ? 0x2642 : 0xffff) {
            // glyph ids are sorted: binary search
            s32 lo = 0, hi = (s32)ff->glyph_count - 1, at = -1;
            while (lo <= hi) {
                s32 mid = (lo + hi) / 2, id = i32(g_fgt + 36 * mid);
                if (id == (s32)cp) { at = mid; break; }
                if (id < (s32)cp) lo = mid + 1; else hi = mid - 1;
            }
            if (at < 0) continue;
            const u8* g = g_fgt + 36 * at;
            float gx = f32(g + 4), gy = f32(g + 8), gw = f32(g + 12), gh = f32(g + 16), xo = f32(g + 20), yo = f32(g + 24), xadv = f32(g + 28);
            u32 outcp = cp + (banner ? FA_BOFF : 0);
            if (outcp > FA_MAXCP && !banner) continue;
            if (outcp > maxcp) maxcp = outcp;
            EdenDsmodFontGlyph* r = &g_fg[outcp - 0x20];
            float adv = xadv * S;
            r->advance = (u16)iround(adv);
            if (cp == 0x20 || gw <= 0) continue;
            s32 sx0 = (s32)gx - FA_PAD, sy0 = (s32)gy - FA_PAD;
            s32 w = iround(gw) + 2 * FA_PAD, hh = iround(gh) + 2 * FA_PAD;
            s32 w2 = (s32)(w * S + 0.5f), h2 = (s32)(hh * S + 0.5f);
            if (w2 < 1) w2 = 1;
            if (h2 < 1) h2 = 1;
            // source position of output pixel (0,0): pixel centres line up on the crop's own corner
            s64 bx = (s64)sx0 * 65536 + (s64)((0.5f / S - 0.5f) * 65536.0f), by = (s64)sy0 * 65536 + (s64)((0.5f / S - 0.5f) * 65536.0f);
            s32 bx0 = w2, bx1 = -1, by0 = h2, by1 = -1;
            for (s32 j = 0; j < h2; j++)
                for (s32 i = 0; i < w2; i++)
                    if (fa_alpha(bx, by, step, i, j) > 5) {
                        if (i < bx0) bx0 = i;
                        if (i > bx1) bx1 = i;
                        if (j < by0) by0 = j;
                        if (j > by1) by1 = j;
                    }
            if (bx1 < 0) continue;
            u32 tw = (u32)(bx1 - bx0 + 1) + 2, th = (u32)(by1 - by0 + 1) + 2;
            if (px + tw > FA_W) { px = 0; py += rowh + 1; rowh = 0; }
            if (py + th > FA_HMAX) { g_art_last_err = 43; return 0; }
            for (u32 j = 0; j < th; j++)
                for (u32 i = 0; i < tw; i++) {
                    u8* d = g_fa + ((u64)(py + j) * FA_W + px + i) * 4;
                    d[0] = d[1] = d[2] = 255;
                    d[3] = (u8)fa_alpha(bx, by, step, bx0 - 1 + (s32)i, by0 - 1 + (s32)j);
                }
            float left = (xo - FA_PAD) * S + (float)bx0, topb = -((yo + FA_PAD) * S) + (float)by0;
            r->x = (u16)px; r->y = (u16)py; r->w = (u16)tw; r->h = (u16)th;
            r->bearing_x = (s16)(iround(left) - 1);
            r->bearing_y = (s16)(-(iround(topb) - 1));
            px += tw + 1;
            if (th > rowh) rowh = th;
        }
    }
    g_fa_h = py + rowh + 1;
    g_fg_n = maxcp - 0x20 + 1;
    g_fa_done = 1;
    return 1;
}

int art_font_decode(const EdenDsmodHostApi* h, void* recv, EdenDsmodFontSink sink) {
    if (!font_render(h)) return 0;
    sink(recv, 51, 0x20, g_fg, g_fg_n);
    return 1;
}


// ---- soft backdrops: blur + a pale wash so the cards on top stay readable
static u16 g_bl_tmp[2048];
static void box_blur(u8* p, u32 w, u32 h, u32 r) {
    if (!r) return;
    for (int pass = 0; pass < 2; pass++) {
        for (int dir = 0; dir < 2; dir++) {
            u32 len = dir ? h : w, lines = dir ? w : h;
            for (u32 l = 0; l < lines; l++) {
                for (int c = 0; c < 3; c++) {
                    u32 sum = 0;
                    for (s32 i = -(s32)r; i <= (s32)r; i++) {
                        s32 j = i < 0 ? 0 : i >= (s32)len ? (s32)len - 1 : i;
                        sum += p[(dir ? ((u64)j * w + l) : ((u64)l * w + j)) * 4 + c];
                    }
                    for (u32 i = 0; i < len; i++) {
                        g_bl_tmp[i] = (u16)(sum / (2 * r + 1));
                        s32 a = (s32)i - (s32)r, b = (s32)i + (s32)r + 1;
                        a = a < 0 ? 0 : a; b = b >= (s32)len ? (s32)len - 1 : b;
                        sum += p[(dir ? ((u64)b * w + l) : ((u64)l * w + b)) * 4 + c];
                        sum -= p[(dir ? ((u64)a * w + l) : ((u64)l * w + a)) * 4 + c];
                    }
                    for (u32 i = 0; i < len; i++) p[(dir ? ((u64)i * w + l) : ((u64)l * w + i)) * 4 + c] = (u8)g_bl_tmp[i];
                }
            }
        }
    }
}
static void wash(u8* p, u32 n, u32 pct) {  // blend toward the page's pale paper colour
    for (u32 i = 0; i < n; i++) {
        p[i * 4 + 0] = (u8)((p[i * 4 + 0] * (100 - pct) + 238 * pct) / 100);
        p[i * 4 + 1] = (u8)((p[i * 4 + 1] * (100 - pct) + 240 * pct) / 100);
        p[i * 4 + 2] = (u8)((p[i * 4 + 2] * (100 - pct) + 232 * pct) / 100);
        p[i * 4 + 3] = 255;
    }
}
// uniform browse-page look: blur, then wash until the mean brightness reaches the target, then cap saturation
static void normalize(u8* p, u32 n) {
    u64 sum = 0;
    for (u32 i = 0; i < n; i += 7) sum += (p[i * 4] * 77 + p[i * 4 + 1] * 150 + p[i * 4 + 2] * 29) >> 8;
    u32 cnt = (n + 6) / 7, mean = (u32)(sum / cnt), pct = 0;
    const u32 target = 172;
    if (mean < target) {  // wash lifts luminance toward ~238: mean' = mean + (238-mean)*pct
        pct = (target - mean) * 100 / (238 - mean);
        if (pct > 90) pct = 90;
    }
    if (pct) wash(p, n, pct);
    // saturation cap 0.42 (of 256: 107): pull channels toward luma where they spread further than allowed
    for (u32 i = 0; i < n; i++) {
        int r = p[i * 4], g = p[i * 4 + 1], b = p[i * 4 + 2];
        int mx = r > g ? (r > b ? r : b) : (g > b ? g : b), mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
        if (mx > 0 && (mx - mn) * 256 > 107 * mx) {
            int y = (r * 77 + g * 150 + b * 29) >> 8;
            int f = 107 * mx / (mx - mn);  // keep factor over 256
            f = f * 256 / 256;
            p[i * 4] = (u8)(y + (r - y) * f / 256); p[i * 4 + 1] = (u8)(y + (g - y) * f / 256); p[i * 4 + 2] = (u8)(y + (b - y) * f / 256);
        }
    }
}
// centre-crop g_rgba (sw x sh) to the page's 1240:1080 shape into g_out, resampled to 620x540 then
// softened (the page stretches it), returns width via *ow
static void page_crop(u32 sw, u32 sh, u32 blur, u32 pct, u32* ow, u32* oh) {
    u32 cw = sh * 1240 / 1080;
    if (cw > sw) cw = sw;
    u32 x0 = (sw - cw) / 2;
    for (u32 y = 0; y < sh; y++)
        for (u32 x = 0; x < cw * 4; x++) g_out[(u64)y * cw * 4 + x] = g_rgba[((u64)y * sw + x0) * 4 + x];
    box_blur(g_out, cw, sh, blur);
    if (pct == 255) normalize(g_out, cw * sh);
    else wash(g_out, cw * sh, pct);
    *ow = cw; *oh = sh;
}
// BC1 (DXT1) 4x4 blocks, top row first after the same bottom-row flip as the other textures
static int decode_dxt1(const EdenDsmodHostApi* h, const ArtEntry* e) {
    if (e->size > sizeof(g_astc) || (u64)e->w * e->h * 4 > sizeof(g_rgba)) { g_art_last_err = 11; return 0; }
    if (!read_stream(h, e->bundle, e->off, g_astc, e->size)) return 0;
    if (fnv(g_astc, e->size) != e->fnv) { g_art_last_err = 12; return 0; }
    u32 bw = e->w / 4, bh = e->h / 4;
    for (u32 by = 0; by < bh; by++)
        for (u32 bx = 0; bx < bw; bx++) {
            const u8* b = g_astc + ((u64)by * bw + bx) * 8;
            u32 c0 = b[0] | b[1] << 8, c1 = b[2] | b[3] << 8, bits = b[4] | b[5] << 8 | b[6] << 16 | (u32)b[7] << 24;
            u8 pal[4][3];
            for (int k = 0; k < 2; k++) {
                u32 c = k ? c1 : c0;
                pal[k][0] = (u8)(((c >> 11) & 31) * 255 / 31); pal[k][1] = (u8)(((c >> 5) & 63) * 255 / 63); pal[k][2] = (u8)((c & 31) * 255 / 31);
            }
            for (int c = 0; c < 3; c++) {
                if (c0 > c1) { pal[2][c] = (u8)((2 * pal[0][c] + pal[1][c]) / 3); pal[3][c] = (u8)((pal[0][c] + 2 * pal[1][c]) / 3); }
                else { pal[2][c] = (u8)((pal[0][c] + pal[1][c]) / 2); pal[3][c] = 0; }
            }
            for (u32 i = 0; i < 16; i++) {
                u32 idx = (bits >> (2 * i)) & 3, x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                u32 ty = e->h - 1 - y;  // bottom row first -> top row first
                u8* d = g_rgba + ((u64)ty * e->w + x) * 4;
                d[0] = pal[idx][0]; d[1] = pal[idx][1]; d[2] = pal[idx][2]; d[3] = 255;
            }
        }
    return 1;
}

EdenDsmodBool art_load(const EdenDsmodHostApi* h, const char* key, void* recv, EdenDsmodImageSink sink) {
    if (!g_have_ext || !h || !key || !sink) return EDEN_DSMOD_FALSE;
    if (starts(key, "module:")) key += 7;
    const ArtEntry* e;
    char kbuf[64];
    u32 want;
    split_size(key, kbuf, sizeof(kbuf), &want);
    key = kbuf;
    if (starts(key, "fa/")) {
        if (!font_render(h)) goto fail;
        sink(recv, FA_W, g_fa_h, g_fa, (size_t)FA_W * g_fa_h * 4);
        g_art_ok++;
        return EDEN_DSMOD_TRUE;
    }
    if (starts(key, "hm/") || starts(key, "rw/")) {
        // hm/: the world map behind Home (blurred and washed); rw/: the bag screen's backdrop
        int map = key[0] == 'h';
        if (!(e = decode_ent(h, map ? &kWm : &kRw))) goto fail;
        u32 ow, oh;
        if (map) page_crop(e->w, e->h, 5, 255, &ow, &oh);
        else page_crop(e->w, e->h, 0, 40, &ow, &oh);  // bag: keep the toolbox art sharp
        sink(recv, ow, oh, g_out, (size_t)ow * oh * 4);
        g_art_ok++;
        return EDEN_DSMOD_TRUE;
    }
    if (starts(key, "mw/")) {
        // the Wonder Mail wallpaper, softened like the other browse-page backdrops
        if (!decode_ent(h, &kMw)) goto fail;
        u32 ow, oh;
        page_crop(kMw.w, kMw.h, 5, 255, &ow, &oh);
        sink(recv, ow, oh, g_out, (size_t)ow * oh * 4);
        g_art_ok++;
        return EDEN_DSMOD_TRUE;
    }
    if (starts(key, "mi/")) {
        u32 k = (u32)(key[3] - '0');
        if (k > 1 || key[4]) { g_art_last_err = 30; goto fail; }
        if (!(e = decode_ent(h, &kMi[k]))) goto fail;
        if (want && want != e->w) {
            if (!resample_cubic(e->w, e->h, want, want)) { g_art_last_err = 17; goto fail; }
            sink(recv, want, want, g_out, (size_t)want * want * 4);
        } else {
            sink(recv, e->w, e->h, g_rgba, (size_t)e->w * e->h * 4);
        }
        g_art_ok++;
        return EDEN_DSMOD_TRUE;
    }
    if (starts(key, "bl/")) {
        // soft blue paper behind the Recruit Log
        if (!decode_dxt1(h, &kBl)) goto fail;
        u32 ow, oh;
        page_crop(kBl.w, kBl.h, 0, 30, &ow, &oh);
        sink(recv, ow, oh, g_out, (size_t)ow * oh * 4);
        g_art_ok++;
        return EDEN_DSMOD_TRUE;
    }
    if (starts(key, "cf/")) {
        // a camp painting, softened, as a calm page backdrop
        char rk[32] = "bg/";
        u32 k = 3;
        for (const char* q = key + 3; *q && k < sizeof(rk) - 1; q++) rk[k++] = *q;
        rk[k] = 0;
        if (!(e = decode_entry(h, rk))) goto fail;
        u32 ow, oh;
        page_crop(e->w, e->h, 5, 255, &ow, &oh);
        sink(recv, ow, oh, g_out, (size_t)ow * oh * 4);
        g_art_ok++;
        return EDEN_DSMOD_TRUE;
    }
    if (starts(key, "st/")) {
        // the exploring bar: a strip of the painting under a pale wash that thickens toward the text
        char rk[32] = "bg/";
        u32 k = 3;
        for (const char* q = key + 3; *q && k < sizeof(rk) - 1; q++) rk[k++] = *q;
        rk[k] = 0;
        if (!(e = decode_entry(h, rk))) goto fail;
        const u32 dw = 1160, dh = 120;
        u32 sw = e->w, sh = (u32)((u64)e->w * dh / dw);
        if (sh > e->h) { sh = e->h; sw = (u32)((u64)e->h * dw / dh); }
        u32 y0 = (e->h - sh) / 2 + (u32)((u64)40 * sw / dw);
        if (y0 + sh > e->h) y0 = e->h - sh;
        resample(e->w, (e->w - sw) / 2, y0, sw, sh, g_out, dw, dh);
        for (u32 y = 0; y < dh; y++)
            for (u32 x = 0; x < dw; x++) {
                u8* d = g_out + ((u64)y * dw + x) * 4;
                u32 a = x < dw * 4 / 5 ? 224 - 140 * x / dw : 102;  // 0.88 -> ~0.33 of cream
                for (int c = 0; c < 3; c++) d[c] = (u8)((d[c] * (255 - a) + (c == 0 ? 255 : c == 1 ? 252 : 243) * a) / 255);
                d[3] = (u8)(rr_cover_rect(x, y, dw, dh, 28));
            }
        sink(recv, dw, dh, g_out, (size_t)dw * dh * 4);
        g_art_ok++;
        return EDEN_DSMOD_TRUE;
    }
    if (starts(key, "it/")) {
        const ItemEntry* ie = 0;
        for (u32 i = 0; i < sizeof(kItem) / sizeof(kItem[0]); i++)
            if (str_eq(kItem[i].key, key + 3)) { ie = &kItem[i]; break; }
        if (!ie) { g_art_last_err = 29; goto fail; }
        if (!item_render(h, ie, want ? want : 96)) goto fail;
        sink(recv, want ? want : 96, want ? want : 96, g_out, (size_t)(want ? want : 96) * (want ? want : 96) * 4);
        g_art_ok++;
        return EDEN_DSMOD_TRUE;
    }
    if (starts(key, "cs/")) {
        const SprEntry* se = 0;
        for (u32 i = 0; i < sizeof(kSpr) / sizeof(kSpr[0]); i++)
            if (str_eq(kSpr[i].key, key + 3)) { se = &kSpr[i]; break; }
        if (!se) { g_art_last_err = 19; goto fail; }
        if (!sprite_render(h, se, want % 100, want / 100)) goto fail;
        sink(recv, g_spr_canvas, g_spr_canvas, g_out, (size_t)g_spr_canvas * g_spr_canvas * 4);
        g_art_ok++;
        return EDEN_DSMOD_TRUE;
    }
    if (starts(key, "p/") || starts(key, "t/") || starts(key, "ui/")) {
        if (!(e = decode_entry(h, key))) goto fail;
        if (starts(key, "p/") && (want == 80 || want == 160) && e->w == 40 && e->h == 40) {
            epx2(g_rgba, 40, 40, g_out);
            if (want == 160) {
                epx2(g_out, 80, 80, g_rgba);
                sink(recv, 160, 160, g_rgba, (size_t)160 * 160 * 4);
            } else {
                sink(recv, 80, 80, g_out, (size_t)80 * 80 * 4);
            }
            g_art_ok++;
            return EDEN_DSMOD_TRUE;
        }
        if (want && starts(key, "ui/") == 0) {
            if (!resample_cubic(e->w, e->h, want, want)) { g_art_last_err = 17; goto fail; }
            sink(recv, want, want, g_out, (size_t)want * want * 4);
            g_art_ok++;
            return EDEN_DSMOD_TRUE;
        }
        sink(recv, e->w, e->h, g_rgba, (size_t)e->w * e->h * 4);
        g_art_ok++;
        return EDEN_DSMOD_TRUE;
    }
    if (starts(key, "wb/") || starts(key, "tl/")) {
        char rk[32] = "bg/";
        u32 k = 3;
        for (const char* q = key + 3; *q && k < sizeof(rk) - 1; q++) rk[k++] = *q;
        rk[k] = 0;
        if (!(e = decode_entry(h, rk))) goto fail;
        int banner = key[0] == 'w';
        u32 dw = banner ? 1240 : 560, dh = banner ? 400 : 240;
        // largest window of the painting with the target's shape, centred
        u32 sw = e->w, sh = (u32)((u64)e->w * dh / dw);
        if (sh > e->h) { sh = e->h; sw = (u32)((u64)e->h * dw / dh); }
        resample(e->w, (e->w - sw) / 2, (e->h - sh) / 2, sw, sh, g_out, dw, dh);
        for (u32 y = 0; y < dh; y++)
            for (u32 x = 0; x < dw; x++) {
                u8* d = g_out + ((u64)y * dw + x) * 4;
                if (banner) {
                    const u32 fade = 90;  // soft bottom edge into the page's paper
                    if (y + fade > dh) d[3] = (u8)(d[3] * (dh - y) / fade);
                } else {
                    d[3] = (u8)(d[3] * rr_cover_rect(x, y, dw, dh, 20) / 255);
                }
            }
        sink(recv, dw, dh, g_out, (size_t)dw * dh * 4);
        g_art_ok++;
        return EDEN_DSMOD_TRUE;
    }
    if (starts(key, "cb/") || starts(key, "ci/")) {
        char rk[32] = "bg/";
        u32 k = 3;
        const char* s = key + 3;
        while (*s && *s != '/' && k < sizeof(rk) - 1) rk[k++] = *s++;
        rk[k] = 0;
        int icon = key[1] == 'i', faded = icon && str_eq(s, "/off");
        if (icon && !faded && !str_eq(s, "/on")) { g_art_last_err = 14; goto fail; }
        if (!(e = decode_entry(h, rk))) goto fail;
        if (!icon) {
            // the page is 1240 x 1080; take the centre of the painting at that shape
            u32 cw = (u32)e->h * 1240 / 1080;
            if (cw > e->w) cw = e->w;
            u32 x0 = (e->w - cw) / 2;
            if ((u64)cw * e->h * 4 > sizeof(g_out)) { g_art_last_err = 15; goto fail; }
            for (u32 y = 0; y < e->h; y++)
                for (u32 x = 0; x < cw * 4; x++) g_out[(u64)y * cw * 4 + x] = g_rgba[((u64)y * e->w + x0) * 4 + x];
            sink(recv, cw, e->h, g_out, (size_t)cw * e->h * 4);
        } else {
            const u32 S = want ? want : 112, R = 24 * S / 112, RING = (4 * S + 55) / 112;
            u32 side = e->h < e->w ? e->h : e->w;
            resample(e->w, (e->w - side) / 2, (e->h - side) / 2, side, side, g_out, S, S);
            for (u32 y = 0; y < S; y++)
                for (u32 x = 0; x < S; x++) {
                    u8* d = g_out + ((u64)y * S + x) * 4;
                    if (faded) {
                        u32 l = (d[0] * 77 + d[1] * 150 + d[2] * 29) >> 8;
                        l = (l * 140 + 255 * 115) / 255;
                        d[0] = d[1] = d[2] = (u8)l;
                    }
                    u32 outer = rr_cover(x, y, S, R, 0), inner = rr_cover(x, y, S, R, RING);
                    // white ring between the outer and inner rounded squares
                    for (int c = 0; c < 3; c++) d[c] = (u8)((d[c] * inner + 255 * (255 - inner)) / 255);
                    d[3] = (u8)outer;
                }
            sink(recv, S, S, g_out, (size_t)S * S * 4);
        }
        g_art_ok++;
        return EDEN_DSMOD_TRUE;
    }
    g_art_last_err = 16;
fail:
    g_art_fail++;
    return EDEN_DSMOD_FALSE;
}
