// SPDX-FileCopyrightText: Copyright 2026 jadesigns.
// SPDX-License-Identifier: GPL-3.0-or-later
// HK Simplified Chinese font: so2r_font_zhcn (TMP SDF, 4096x4096 Alpha8).
// 2x downsampled glyphs, packed into 1024x1024 RGBA pages loaded on demand.
constexpr uint32_t kFontFirst = 0, kFontLast = 0xFFFF, kFontN = 0x10000;
constexpr uint32_t kFontPageW = 1024, kFontPageH = 1024, kFontPagesMax = 16;

struct FontState {
    bool tried, ok, uniform; int err;
    uint32_t line, found, pages;
    EdenDsmodFontGlyph g[kFontN];
};
FontState g_font;

struct FontGlyph {
    bool have;
    float bx, by, adv;
    int32_t x, y, w, h;                    // source rect (bottom-left origin)
};
struct FontSrc { uint16_t x, y, w, h; };
FontGlyph g_fglyph[16384];
uint16_t g_fcp[0x10000];                   // codepoint -> glyph index
FontSrc g_fsrc[0x10000];
uint8_t g_fpage[kFontPageW * kFontPageH * 4];
uint8_t g_fdata[16 + kFontN * sizeof(EdenDsmodFontGlyph)];

// under g_file_lock
bool FontBuild(const EdenDsmodHostApi* h) {
    FontState& F = g_font;
    if (F.ok) return true;
    if (!IndexLoad(h)) { F.err = 60 + g_ix.err; return false; }
    const IdxFont& f = g_ix.f;
    if (!f.ok || f.gn > 16384 || f.g_st < 40 || f.c_st < 12) { F.err = 70; return false; }
    OpenBundle* ob = Open(h, f.bundle);
    const IdxTex* t = FindTex(f.tex);
    if (!ob || !t || t->fmt != 1) { F.err = 71; return false; }

    memset(g_fcp, 0xFF, sizeof g_fcp);
    uint8_t buf[4096];
    for (uint64_t i = 0; i < f.cn;) {
        const uint64_t per = sizeof buf / f.c_st, n = f.cn - i < per ? f.cn - i : per;
        if (!StreamRead(h, ob, f.obj + f.c_at + i * f.c_st, buf, n * f.c_st)) { F.err = 72; return false; }
        for (uint64_t k = 0; k < n; ++k) {
            uint32_t u, gi; memcpy(&u, buf + k * f.c_st + 4, 4); memcpy(&gi, buf + k * f.c_st + 8, 4);
            if (u < kFontN && gi < 16384) g_fcp[u] = static_cast<uint16_t>(gi);
        }
        i += n;
    }
    memset(g_fglyph, 0, sizeof g_fglyph);
    for (uint64_t i = 0; i < f.gn;) {
        const uint64_t per = sizeof buf / f.g_st, n = f.gn - i < per ? f.gn - i : per;
        if (!StreamRead(h, ob, f.obj + f.g_at + i * f.g_st, buf, n * f.g_st)) { F.err = 73; return false; }
        for (uint64_t k = 0; k < n; ++k) {
            const uint8_t* r = buf + k * f.g_st;
            uint32_t idx; memcpy(&idx, r, 4);
            if (idx >= 16384) continue;
            FontGlyph& q = g_fglyph[idx];
            q.have = true;
            memcpy(&q.bx, r + 12, 4); memcpy(&q.by, r + 16, 4); memcpy(&q.adv, r + 20, 4);
            memcpy(&q.x, r + 24, 4); memcpy(&q.y, r + 28, 4);
            memcpy(&q.w, r + 32, 4); memcpy(&q.h, r + 36, 4);
        }
        i += n;
    }

    memset(F.g, 0, sizeof F.g);
    memset(g_fsrc, 0, sizeof g_fsrc);
    uint32_t page = 0, px = 0, py = 0, rowh = 0, found = 0;
    for (uint32_t cp = 0; cp < kFontN; ++cp) {
        const uint16_t gi = g_fcp[cp];
        if (gi == 0xFFFF || !g_fglyph[gi].have) continue;
        const FontGlyph& q = g_fglyph[gi];
        ++found;
        EdenDsmodFontGlyph& o = F.g[cp];
        o.advance = static_cast<uint16_t>(q.adv > 0 ? RoundF(q.adv / 2.0f) : 0);
        if (q.w <= 0 || q.h <= 0) continue;
        const uint32_t dw = static_cast<uint32_t>((q.w + 1) / 2), dh = static_cast<uint32_t>((q.h + 1) / 2);
        if (dw > 128 || dh > 128) { F.err = 74; return false; }
        if (px + dw > kFontPageW) { px = 0; py += rowh + 1; rowh = 0; }
        if (py + dh > kFontPageH) {
            if (++page >= kFontPagesMax) { F.err = 75; return false; }
            px = py = rowh = 0;
        }
        o.x = static_cast<uint16_t>(px);
        o.y = static_cast<uint16_t>(page * kFontPageH + py);
        o.w = static_cast<uint16_t>(dw);
        o.h = static_cast<uint16_t>(dh);
        o.bearing_x = static_cast<int16_t>(RoundF(q.bx / 2.0f));
        o.bearing_y = static_cast<int16_t>(RoundF(q.by / 2.0f));
        g_fsrc[cp] = FontSrc{static_cast<uint16_t>(q.x), static_cast<uint16_t>(q.y),
                             static_cast<uint16_t>(q.w), static_cast<uint16_t>(q.h)};
        px += dw + 1;
        if (dh > rowh) rowh = dh;
    }
    if (found < 4) { F.err = 77; return false; }
    F.pages = page + 1;
    F.found = found;
    F.uniform = false;
    F.line = static_cast<uint32_t>(RoundF(static_cast<float>(f.ascent100) / 200.0f));
    if (F.line < 8) F.line = 13;
    F.ok = true;
    F.err = 0;
    return true;
}

EdenDsmodBool LoadData(void*, const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodDataSink sink) {
    if (!host || !sink || !eq(key, "module:fontdata")) return EDEN_DSMOD_FALSE;
    Lock lk(&g_file_lock);
    if (!FontBuild(host)) return EDEN_DSMOD_FALSE;
    memcpy(g_fdata, "SO2F", 4);
    const uint32_t hdr[3] = {g_font.line, kFontFirst, kFontN};
    memcpy(g_fdata + 4, hdr, sizeof hdr);
    memcpy(g_fdata + 16, g_font.g, sizeof g_font.g);
    sink(receiver, g_fdata, sizeof g_fdata);
    return EDEN_DSMOD_TRUE;
}

EdenDsmodBool DecodeFont(void*, const uint8_t* bytes, size_t size, void* receiver, EdenDsmodFontSink sink) {
    if (!bytes || !sink || size != sizeof g_fdata || !starts(reinterpret_cast<const char*>(bytes), "SO2F")) return EDEN_DSMOD_FALSE;
    uint32_t hdr[3]; memcpy(hdr, bytes + 4, sizeof hdr);
    if (hdr[1] != kFontFirst || hdr[2] != kFontN) return EDEN_DSMOD_FALSE;
    sink(receiver, hdr[0], hdr[1], reinterpret_cast<const EdenDsmodFontGlyph*>(bytes + 16), hdr[2]);
    return EDEN_DSMOD_TRUE;
}

bool FontPage(const EdenDsmodHostApi* h, uint32_t page, void* receiver, EdenDsmodImageSink sink) {
    Lock lk(&g_file_lock);
    if (!FontBuild(h) || page >= g_font.pages) return false;
    const IdxFont& f = g_ix.f;
    OpenBundle* ob = Open(h, f.bundle);
    const IdxTex* t = FindTex(f.tex);
    if (!ob || !t) return false;
    memset(g_fpage, 0, sizeof g_fpage);
    for (uint32_t cp = 0; cp < kFontN; ++cp) {
        const EdenDsmodFontGlyph& o = g_font.g[cp];
        if (!o.w || !o.h || o.y / kFontPageH != page) continue;
        const FontSrc& s = g_fsrc[cp];
        if (!DecodeRect(h, *t, s.x, s.y, s.w, s.h)) return false;
        const uint32_t px = o.x, py = o.y - page * kFontPageH;
        for (uint32_t r = 0; r < o.h; ++r)
            for (uint32_t c = 0; c < o.w; ++c) {
                int sum = 0, n = 0;
                for (uint32_t dy = 0; dy < 2; ++dy)
                    for (uint32_t dx = 0; dx < 2; ++dx) {
                        const uint32_t sx = c * 2 + dx, sy = r * 2 + dy;
                        if (sx < s.w && sy < s.h) { sum += g_pic[(uint64_t{sy} * s.w + sx) * 4 + 3]; ++n; }
                    }
                int v = n ? sum / n : 0;
                int a = (v - 128) * 6 + 128;
                a = a < 0 ? 0 : a > 255 ? 255 : a;
                uint8_t* d = g_fpage + (uint64_t{py + r} * kFontPageW + px + c) * 4;
                d[0] = d[1] = d[2] = 255; d[3] = static_cast<uint8_t>(a);
            }
    }
    sink(receiver, kFontPageW, kFontPageH, g_fpage, sizeof g_fpage);
    return true;
}

bool FontAtlas(const EdenDsmodHostApi* h, void* receiver, EdenDsmodImageSink sink) {
    return FontPage(h, 0, receiver, sink);
}
