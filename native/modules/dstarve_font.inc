// SPDX-FileCopyrightText: Copyright 2026 Shimirus
// SPDX-License-Identifier: GPL-3.0-or-later

// ---- lettering: the game's own bitmap font, read from the player's copy (fonts/belisaplumilla100.zip: BMFont XML +
// KTEX). If it cannot be read, the free font embedded below is used.
#include "dstarve_letters.inc"
struct Inf {
    const u8 *in;
    u32 n, at = 0;
    u32 bb = 0;
    int bc = 0;
    u8 *out;
    u32 cap, on = 0;
    bool bad = false;
    int bits(int k) {
        while (bc < k) {
            if (at >= n) {
                bad = true;
                return 0;
            }
            bb |= (u32)in[at++] << bc;
            bc += 8;
        }
        int v = (int)(bb & ((1u << k) - 1));
        bb >>= k;
        bc -= k;
        return v;
    }
};
struct Huf {
    u16 cnt[16], sym[288];
    void make(const u8 *len, int n) {
        memset(cnt, 0, sizeof cnt);
        for (int i = 0; i < n; i++)
            cnt[len[i]]++;
        cnt[0] = 0;
        u16 o[16];
        o[1] = 0;
        for (int i = 1; i < 15; i++)
            o[i + 1] = (u16)(o[i] + cnt[i]);
        for (int i = 0; i < n; i++)
            if (len[i]) sym[o[len[i]]++] = (u16)i;
    }
    int get(Inf &s) const {
        int code = 0, first = 0, ix = 0;
        for (int l = 1; l < 16; l++) {
            code |= s.bits(1);
            if (s.bad) return -1;
            int c = cnt[l];
            if (code - c < first) return sym[ix + code - first];
            ix += c;
            first = (first + c) << 1;
            code <<= 1;
        }
        s.bad = true;
        return -1;
    }
};
u32 inflate(const u8 *in, u32 n, u8 *out, u32 cap) {
    static const u16 LB[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                             31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258},
                     DB[] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                             193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const u8 LX[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0},
                    DX[] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                            6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13},
                    OR[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    Inf s;
    s.in = in;
    s.n = n;
    s.out = out;
    s.cap = cap;
    int last = 0;
    while (!last && !s.bad) {
        last = s.bits(1);
        int t = s.bits(2);
        if (t == 0) {
            s.bb = 0;
            s.bc = 0;
            if (s.at + 4 > n) return 0;
            u32 k = in[s.at] | in[s.at + 1] << 8;
            s.at += 4;
            if (s.at + k > n || s.on + k > cap) return 0;
            memcpy(out + s.on, in + s.at, k);
            s.at += k;
            s.on += k;
            continue;
        }
        if (t == 3) return 0;
        Huf L, D;
        u8 ln[320];
        memset(ln, 0, sizeof ln);
        if (t == 1) {
            for (int i = 0; i < 288; i++)
                ln[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            L.make(ln, 288);
            for (int i = 0; i < 30; i++)
                ln[i] = 5;
            D.make(ln, 30);
        } else {
            int nl = s.bits(5) + 257, nd = s.bits(5) + 1, nc = s.bits(4) + 4;
            if (nl > 286 || nd > 30) return 0;
            for (int i = 0; i < nc; i++)
                ln[OR[i]] = (u8)s.bits(3);
            L.make(ln, 19);
            memset(ln, 0, sizeof ln);
            for (int i = 0; i < nl + nd;) {
                int y = L.get(s);
                if (y < 0) return 0;
                if (y < 16) {
                    ln[i++] = (u8)y;
                    continue;
                }
                u8 p = 0;
                int r;
                if (y == 16) {
                    if (!i) return 0;
                    p = ln[i - 1];
                    r = 3 + s.bits(2);
                } else
                    r = y == 17 ? 3 + s.bits(3) : 11 + s.bits(7);
                if (i + r > nl + nd) return 0;
                while (r--)
                    ln[i++] = p;
            }
            u8 dl[32];
            memcpy(dl, ln + nl, (size_t)nd);
            L.make(ln, nl);
            D.make(dl, nd);
        }
        for (;;) {
            int y = L.get(s);
            if (y < 0) return 0;
            if (y < 256) {
                if (s.on >= cap) return 0;
                out[s.on++] = (u8)y;
                continue;
            }
            if (y == 256) break;
            y -= 257;
            if (y > 28) return 0;
            u32 l = LB[y] + (u32)s.bits(LX[y]);
            int d = D.get(s);
            if (d < 0 || d > 29) return 0;
            u32 b = DB[d] + (u32)s.bits(DX[d]);
            if (s.bad || b > s.on || s.on + l > cap) return 0;
            while (l--) {
                out[s.on] = out[s.on - b];
                s.on++;
            }
        }
    }
    return s.bad ? 0 : s.on;
}
constexpr int FSPACE = 3, FT = 0x2100; // titles use U+2100+c: the game's letters, taller and a little wider; everything
                                       // else the embedded, more readable ones
constexpr int FA = 1024, FN = 0x160;
u8 fzip[640 * 1024], ftex[1500 * 1024], falpha[FA * FA], fpat[FA * 2048], fpix[FA * (FA + 2048) * 4];
char fxml[64 * 1024];
EdenDsmodFontGlyph fgl[FN], fall[FT + FN];
int fstate = 0, ftry = 0;
bool fgame = false;
static_assert(PATW == FA && PATH <= 2048 && sizeof(EdenDsmodFontGlyph) == 14, "layout");
double fat(const char *e, const char *end, const char *k, bool &ok) {
    double v = 0;
    if (!attr(e, end, k, v)) ok = false;
    return v;
}
bool fontread(Host *h) {
    const char *P = "fonts/belisaplumilla100.zip";
    u32 n = rom(h, P, 0, nullptr, 0);
    if (n < 64 || n > sizeof fzip || rom(h, P, 0, fzip, n) != n) return false;
    u32 xs = 0, ts = 0, at = 0;
    for (int g = 0; g < 8 && at + 30 < n; g++) {
        u32 m;
        memcpy(&m, fzip + at, 4);
        if (m != 0x04034b50) break;
        u16 fl, me, nl, el;
        u32 cs;
        memcpy(&fl, fzip + at + 6, 2);
        memcpy(&me, fzip + at + 8, 2);
        memcpy(&cs, fzip + at + 18, 4);
        memcpy(&nl, fzip + at + 26, 2);
        memcpy(&el, fzip + at + 28, 2);
        u32 d = at + 30 + nl + el;
        if (d > n || cs > n - d || (fl & 9) || (me != 0 && me != 8) || nl < 4) return false;
        bool x = !memcmp(fzip + d - el - 4, ".fnt", 4), t = !memcmp(fzip + d - el - 4, ".tex", 4);
        if (x || t) {
            u8 *o = x ? (u8 *)fxml : ftex;
            u32 cap = (u32)(x ? sizeof fxml - 1 : sizeof ftex), r;
            if (me)
                r = inflate(fzip + d, cs, o, cap);
            else {
                if (cs > cap) return false;
                memcpy(o, fzip + d, cs);
                r = cs;
            }
            (x ? xs : ts) = r;
        }
        at = d + cs;
    }
    if (xs < 64 || ts < 128 || memcmp(ftex, "KTEX", 4)) return false;
    fxml[xs] = 0;
    u32 f;
    memcpy(&f, ftex + 4, 4);
    u32 mips = f >> 13 & 31;
    u16 wh[2];
    memcpy(wh, ftex + 8, 4);
    if ((f >> 4 & 31) != 2 || !mips || wh[0] != FA || wh[1] != FA || 8 + 10 * mips + FA * FA > ts) return false;
    const u8 *b = ftex + 8 + 10 * mips;
    for (int by = 0; by < FA / 4; by++)
        for (int bx = 0; bx < FA / 4; bx++, b += 16) {
            u8 p[16][4];
            dxt(b, 2, p);
            for (int i = 0; i < 16; i++)
                falpha[(FA - 1 - (by * 4 + (i >> 2))) * FA + bx * 4 + (i & 3)] = p[i][0];
        } // the shape is in the colour, the alpha adds the game's black outline
    memset(fgl, 0, sizeof fgl);
    int got = 0, base = 0, cap = 0;
    const char *end = fxml + xs;
    for (const char *e = fxml; e + 8 < end; e++) {
        if (*e != '<') continue;
        const char *z = e;
        while (z < end && *z != '>')
            z++;
        bool ok = true;
        if (!memcmp(e, "<common", 7)) {
            base = (int)fat(e, z, "base", ok);
            if (!ok) return false;
        } else if (!memcmp(e, "<char ", 6)) {
            int id = (int)fat(e, z, "id", ok), x = (int)fat(e, z, "x", ok), y = (int)fat(e, z, "y", ok),
                w = (int)fat(e, z, "width", ok), hh = (int)fat(e, z, "height", ok), xo = (int)fat(e, z, "xoffset", ok),
                yo = (int)fat(e, z, "yoffset", ok), ad = (int)fat(e, z, "xadvance", ok);
            if (!ok || id < 0x20 || id >= 0x20 + FN) continue;
            if (x < 0 || y < 0 || w < 0 || hh < 0 || x + w > FA || y + hh > FA || ad < 0 || ad > 400) return false;
            fgl[id - 0x20] = {(u16)x, (u16)y, (u16)w, (u16)hh, (s16)xo, (s16)(base - yo), (u16)(ad + FSPACE)};
            got++;
            if (id == 'H') cap = hh - 8;
        }
        e = z;
    }
    if (got < 150 || cap < 40 || !fgl['a' - 0x20].w || !fgl[0].advance) return false;
    auto same_as = [&](int c, int o) {
        if (!fgl[c - 0x20].advance) fgl[c - 0x20] = fgl[o - 0x20];
    };
    same_as(0xA0, ' ');
    for (auto &g : fgl)
        if (g.w) {
            g.bearing_y = (s16)(g.bearing_y - (cap - PCAP) / 2);
            g.y = (u16)(g.y + PATH);
        } else if (!g.advance)
            g.advance = (u16)(cap / 3);
    return true;
}
void fontprep(Host *h) {
    if (fstate || ftry > 20) return;
    ftry++;
    if (h->read_romfs && fontread(h)) fstate = 1;
}
// `b` is the package's font.bin (MFNT): the readable letters; the title range is replaced by the game's.
EdenDsmodBool Font(void *, const u8 *b, size_t n, void *rc, EdenDsmodFontSink sink) {
    constexpr u32 N = FT + FN;
    fgame = false;
    if (fstate != 1 || n < 0x60 + 14 * (size_t)(N + 1)) return 0;
    memcpy(fall, b + 0x60 + 14, 14 * (size_t)N);
    for (int i = 0; i < FN; i++)
        if (fgl[i].advance) fall[FT + i] = fgl[i];
    fgame = true;
    sink(rc, PCAP, 0x20, fall, N);
    return 1;
}
bool fontimage(void *rc, EdenDsmodImageSink sink) {
    int hh = PATH + (fgame ? FA : 0);
    if (inflate(PATRICK, sizeof PATRICK, fpat, sizeof fpat) != (u32)(PATW * PATH)) return false;
    for (int i = 0; i < FA * hh; i++) {
        fpix[i * 4] = fpix[i * 4 + 1] = fpix[i * 4 + 2] = 255;
        fpix[i * 4 + 3] = i < FA * PATH ? fpat[i] : falpha[i - FA * PATH];
    }
    sink(rc, FA, (u32)hh, fpix, (size_t)FA * hh * 4);
    return true;
}
