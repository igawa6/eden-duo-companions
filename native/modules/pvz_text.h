// SPDX-License-Identifier: GPL-3.0-or-later
// The level's name and the achievements' texts in the game's own font, words from the player's own language file.
struct Font { u8 data[64 << 10]; bool ready; u32 glyf, loca, hmtx, cmap; int unit, wide, metrics, glyphs; } inline font;
inline u8 words[600 << 10];
inline int word_bytes;
constexpr int Fine = 4;                                // each pixel in 4 x 4
inline u8 ink[2][480 * Fine * 144 * Fine];
struct Edge { float x0, y0, x1, y1; };
inline Edge edges[6000];
inline int edge_count;

inline bool read_font() {
    if (font.ready) return true;
    live::Bundle* b = open(FontAt.bundle);
    if (!b || FontAt.size > int(sizeof font.data) || !b->read(b->files[0] + FontAt.at, font.data, size_t(FontAt.size))) return false;
    const u8* d = font.data; const int tables = live::be16(d + 4); u32 head = 0, hhea = 0, maxp = 0, cm = 0;
    for (int i = 0; i < tables; ++i) {
        const u8* t = d + 12 + i * 16; const u32 n = live::be32(t), at = live::be32(t + 8);
        if (at + 54 > u32(FontAt.size)) continue;
        if (n == 0x68656164) head = at; if (n == 0x68686561) hhea = at; if (n == 0x6d617870) maxp = at; if (n == 0x636d6170) cm = at;
        if (n == 0x676c7966) font.glyf = at; if (n == 0x6c6f6361) font.loca = at; if (n == 0x686d7478) font.hmtx = at;
    }
    if (!head || !hhea || !maxp || !cm || !font.glyf || !font.loca || !font.hmtx) return false;
    font.unit = live::be16(d + head + 18); font.wide = live::be16(d + head + 50); font.metrics = live::be16(d + hhea + 34); font.glyphs = live::be16(d + maxp + 4);
    for (int i = 0, n = live::be16(d + cm + 2); i < n; ++i) { const u32 at = cm + live::be32(d + cm + 8 + i * 8); if (at + 16 < u32(FontAt.size) && live::be16(d + at) == 4) font.cmap = at; }
    return font.ready = font.cmap && font.unit && font.metrics;
}
inline int glyph(u32 c) {
    const u8* t = font.data + font.cmap; const int n = live::be16(t + 6) / 2;
    for (int i = 0; i < n; ++i) if (c <= live::be16(t + 14 + i * 2)) {
        const u32 from = live::be16(t + 16 + n * 2 + i * 2), delta = live::be16(t + 16 + n * 4 + i * 2); const u8* r = t + 16 + n * 6 + i * 2; const u32 range = live::be16(r);
        if (c < from) return 0;
        if (!range) return int((c + delta) & 0xFFFF);
        const u8* g = r + range + (c - from) * 2;
        if (g + 2 > font.data + FontAt.size) return 0;
        const u32 v = live::be16(g);
        return v ? int((v + delta) & 0xFFFF) : 0;
    }
    return 0;
}
inline float advance(u32 c, float size) { const int g = glyph(c); return float(int(float(live::be16(font.data + font.hmtx + (g < font.metrics ? g : font.metrics - 1) * 4)) / float(font.unit) * size + 0.5f)); }
inline void line(float x0, float y0, float x1, float y1) { if (edge_count < 6000 && y0 != y1) edges[edge_count++] = {x0, y0, x1, y1}; }
inline void outline(int g, float x, float y, float k, int depth) {           // y is the foot of the line
    if (g < 0 || g >= font.glyphs || depth > 3) return;
    const u8 *d = font.data, *l = d + font.loca;
    const u32 from = font.wide ? live::be32(l + g * 4) : live::be16(l + g * 2) * 2u, to = font.wide ? live::be32(l + g * 4 + 4) : live::be16(l + g * 2 + 2) * 2u;
    if (to <= from || font.glyf + to > u32(FontAt.size)) return;
    const u8* p = d + font.glyf + from; const auto s16 = [](const u8* q) { return int(short(live::be16(q))); };
    const int rings = s16(p); p += 10;
    if (rings < 0) {
        for (int fl = 32; fl & 32;) {
            fl = live::be16(p); const int part = live::be16(p + 2); p += 4; int a, b;
            if (fl & 1) a = s16(p), b = s16(p + 2), p += 4; else a = int(static_cast<signed char>(p[0])), b = int(static_cast<signed char>(p[1])), p += 2;
            if (fl & 8) p += 2; else if (fl & 64) p += 4; else if (fl & 128) p += 8;
            outline(part, x + float(a) * k, y - float(b) * k, k, depth + 1);
        }
        return;
    }
    const u8* ends = p; const int points = rings ? live::be16(ends + rings * 2 - 2) + 1 : 0; p += rings * 2; p += 2 + live::be16(p);
    static u8 flag[1024]; static float px[1024], py[1024];
    if (points > 1024) return;
    for (int i = 0; i < points;) { const u8 f = *p++; int n = f & 8 ? *p++ + 1 : 1; while (n-- && i < points) flag[i++] = f; }
    int v = 0;
    for (int i = 0; i < points; ++i) { if (flag[i] & 2) v += flag[i] & 16 ? *p : -*p, ++p; else if (!(flag[i] & 16)) v += s16(p), p += 2; px[i] = x + float(v) * k; }
    v = 0;
    for (int i = 0; i < points; ++i) { if (flag[i] & 4) v += flag[i] & 32 ? *p : -*p, ++p; else if (!(flag[i] & 32)) v += s16(p), p += 2; py[i] = y - float(v) * k; }
    for (int r = 0, a = 0; r < rings; ++r) {
        const int z = live::be16(ends + r * 2), n = z - a + 1;
        if (n > 1) {
            int s = 0; while (s < n && !(flag[a + s] & 1)) ++s;
            float cx, cy; bool all_off = s == n;
            if (all_off) s = 0, cx = (px[a] + px[z]) / 2, cy = (py[a] + py[z]) / 2; else cx = px[a + s], cy = py[a + s];
            const float bx = cx, by = cy; bool pending = false; float qx = 0, qy = 0;
            const auto bend = [&](float ex, float ey) { float ox = cx, oy = cy; for (int i = 1; i <= 8; ++i) { const float t = float(i) / 8, u = 1 - t, nx = u * u * cx + 2 * u * t * qx + t * t * ex, ny = u * u * cy + 2 * u * t * qy + t * t * ey; line(ox, oy, nx, ny); ox = nx; oy = ny; } cx = ex; cy = ey; };
            for (int i = all_off ? 0 : 1; i < n; ++i) {
                const int j = a + (s + i) % n;
                if (flag[j] & 1) { if (pending) bend(px[j], py[j]); else line(cx, cy, px[j], py[j]), cx = px[j], cy = py[j]; pending = false; }
                else { if (pending) bend((qx + px[j]) / 2, (qy + py[j]) / 2); qx = px[j]; qy = py[j]; pending = true; }
            }
            if (pending) bend(bx, by); else line(cx, cy, bx, by);
        }
        a = z + 1;
    }
}
// Writes a line of letters, `edge` pixels of rim in one colour under the letters in another
inline void write(const char* s, int n, float x, float y, float size, float rim, u32 fill, u32 dark, int w, int h) {
    const int W = w * Fine, H = h * Fine; edge_count = 0;
    for (int i = 0; i < n; ++i) { const u32 c = u8(s[i]); outline(glyph(c), x * Fine, y * Fine, size * Fine / float(font.unit), 0); x += advance(c, size); }
    u8 *in = ink[0], *out = ink[1];
    for (int i = 0; i < W * H; ++i) in[i] = 0;
    for (int r = 0; r < H; ++r) {                      // what lies inside: the outlines' turns are counted
        const float at = float(r) + 0.5f; static float cut[128]; static int way[128]; int k = 0;
        for (int i = 0; i < edge_count && k < 128; ++i) { const Edge& e = edges[i]; if ((e.y0 <= at) == (e.y1 <= at)) continue; const float c = e.x0 + (at - e.y0) * (e.x1 - e.x0) / (e.y1 - e.y0); const int q = e.y1 > e.y0 ? 1 : -1; int j = k++; for (; j && cut[j - 1] > c; --j) cut[j] = cut[j - 1], way[j] = way[j - 1]; cut[j] = c; way[j] = q; }
        for (int i = 0, turns = 0; i + 1 < k; ++i) { turns += way[i]; if (!turns) continue; int a = int(cut[i] + 0.5f), z = int(cut[i + 1] + 0.5f); a = a < 0 ? 0 : a; z = z > W ? W : z; for (; a < z; ++a) in[r * W + a] = 1; }
    }
    const float R = rim * Fine; const int reach = int(R);
    for (int i = 0; i < W * H; ++i) out[i] = in[i];
    for (int r = 0; rim > 0 && r < H; ++r) for (int a = 0; a < W;) {
        if (!in[r * W + a]) { ++a; continue; }
        int z = a; while (z < W && in[r * W + z]) ++z;
        for (int q = -reach; q <= reach; ++q) { const int t = r + q, o = int(live::root(R * R - float(q * q))); if (t < 0 || t >= H) continue; const int f = a - o < 0 ? 0 : a - o, l = z + o > W ? W : z + o; for (int c = f; c < l; ++c) out[t * W + c] = 1; }
        a = z;
    }
    for (int pass = rim > 0 ? 0 : 1; pass < 2; ++pass) for (int r = 0; r < h; ++r) for (int c = 0; c < w; ++c) {
        int sum = 0; const u8* q = (pass ? in : out) + size_t(r) * Fine * W + c * Fine;
        for (int j = 0; j < Fine; ++j) for (int i = 0; i < Fine; ++i) sum += q[j * W + i];
        if (!sum) continue;
        const u32 a = u32(sum) * 255 / (Fine * Fine), col = pass ? fill : dark, m = dot(col & 255, col >> 8 & 255, col >> 16 & 255, a); u32& o = canvas()[size_t(r) * w + c]; u32 v = 0;
        for (int k = 0; k < 32; k += 8) { const u32 t = (m >> k & 255) + ((o >> k & 255) * (255 - a) + 127) / 255; v |= (t > 255 ? 255 : t) << k; }
        o = v;
    }
}
inline float width(const char* s, int n, float size) { float w = 0; for (int i = 0; i < n; ++i) w += advance(u8(s[i]), size); return w; }
// The text behind a key of the game's language file: length, key, length, text, each filled up to four bytes
inline live::Str phrase(const char* key) {
    if (!word_bytes) { live::Bundle* b = open(WordsAt.bundle); if (!b || WordsAt.size > int(sizeof words) || !b->read(b->files[0] + WordsAt.at, words, size_t(WordsAt.size))) return {nullptr, 0}; word_bytes = WordsAt.size; }
    const int n = live::length(key);
    for (int i = 4; i + n + 8 < word_bytes; i += 4) {
        if (words[i] != u8(key[0]) || live::at<int>(words + i - 4) != n) continue;
        int q = 0; while (q < n && words[i + q] == u8(key[q])) ++q;
        if (q < n) continue;
        const int t = i + ((n + 3) & ~3), len = live::at<int>(words + t);
        if (len > 0 && len < 200 && t + 4 + len <= word_bytes) return {reinterpret_cast<const char*>(words + t + 4), len};
    }
    return {nullptr, 0};
}
inline bool lettering(const char* key, int& w, int& h) {
    int kind = 0, n = 0; const char* q = key;
    for (const char* t = "lv"; *q == *t; ++q, ++t) if (!t[1]) { kind = 1; ++q; break; }
    if (!kind) { q = key; for (const char* t = "achtx"; *q == *t; ++q, ++t) if (!t[1]) { kind = 2; ++q; break; } }
    if (!kind || !*q) return false;
    for (; *q; ++q) { if (*q < '0' || *q > '9' || n > 99) return false; n = n * 10 + *q - '0'; }
    if (!read_font()) return false;
    w = kind == 1 ? 420 : 460; h = kind == 1 ? 78 : 138;
    for (int i = 0; i < w * h; ++i) canvas()[i] = 0;
    if (kind == 1) {
        if (n < 1 || n > 50) return false;
        char s[12] = "Level "; int k = 6; s[k++] = char('1' + (n - 1) / 10); s[k++] = '-'; const int part = (n - 1) % 10 + 1; if (part == 10) s[k++] = '1', s[k++] = '0'; else s[k++] = char('0' + part);
        write(s, k, 210 - width(s, k, 56) / 2, LevelFoot, 56, 4, 0xE2F6FA, 0x101418, w, h);
        return true;
    }
    for (const Entry& e : Entries) if (e.kind == n) {
        const live::Str title = phrase(e.title), text = phrase(e.text);
        if (!title.n || !text.n) return false;
        write(title.s, title.n, 19, TitleFoot, 40.5f, 1, 0x2DAA4B, 0x0A2814, w, h);
        float y = TextFoot;
        for (int a = 0; a < text.n; y += 26) {         // as many words as fit
            int z = a, fit = a;
            while (z < text.n) { int e2 = z; while (e2 < text.n && text.s[e2] != ' ') ++e2; if (fit > a && width(text.s + a, e2 - a, 33.6f) > TextWide) break; fit = e2; z = e2 + 1; }
            write(text.s + a, fit - a, 19, y, 33.6f, 0, 0xFFFFFF, 0, w, h);
            a = fit + 1;
        }
        return true;
    }
    return false;
}
