// SPDX-License-Identifier: GPL-3.0-or-later
// The scenes, the achievements page, the bar and the lettering, put together once from the player's own copy of the game.
// pvz_scenes_gen.inc says which part of which of the game's pictures goes where; no picture is kept here.
// The app asks for "module:art/<name>" through a composite, so these stay out of the 64 MiB store the zombies live in.
#pragma once
#include "pvz_zombies.h"

namespace live_static {
using live::u8; using live::u16; using live::u32; using live::u64; using live::i64;
struct Tex { int bundle; u64 at; int w, h, kind; bool rows; };             // kind: 48 ASTC 4x4, 12 BC3, 4 RGBA, 3 RGB; rows: not cut into GOBs
struct Put { int tex, b[4]; float s[4], d[4]; int clip[4]; u8 flip, gain, pad, grass; int fade[2], hole[2]; };     // from s of the picture (b: what there is of it) to d
struct Picture { const char* name; int w, h, first, count; };
#include "pvz_scenes_gen.inc"
constexpr size_t Source = 2600 * 2200, Canvas = 1500 * 1700;
inline live::Bundle bundles[2];                        // two at a time: they take turns
inline int which[2] = {-1, -1}, turn;
inline const EdenDsmodHostApi* api;
struct Reach { int bundle; } inline reaches[2];
inline bool pull(void* ctx, u64 at, void* out, size_t n) { return api->read_romfs(api->userdata, Bundles[static_cast<Reach*>(ctx)->bundle], at, out, n) == n; }
// The skeletons' pictures lie in the same memory: they are read again when a zombie needs them.
inline u32* source() { return live_zombies::atlas; }
inline u32* packed() { return source() + Source; }
inline u32* middle() { return packed() + Source; }
inline u32* canvas() { return middle() + Source; }
static_assert((Source * 3 + Canvas) * 4 <= sizeof live_zombies::atlas);

inline live::Bundle* open(int b) {
    for (int i = 0; i < 2; ++i) if (which[i] == b) { turn = 1 - i; return &bundles[i]; }
    const int i = turn; turn = 1 - turn; which[i] = -1; reaches[i].bundle = b;
    if (!bundles[i].open(pull, &reaches[i], reinterpret_cast<u8*>(middle()), Source * 4)) return nullptr;
    which[i] = b;
    return &bundles[i];
}
inline u32 dot(u32 r, u32 g, u32 b, u32 a) { return (r * a + 127) / 255 | (g * a + 127) / 255 << 8 | (b * a + 127) / 255 << 16 | a << 24; }
inline void bc3(const u8* s, u32* to, size_t line) {
    u32 a[8] = {s[0], s[1]}, c[4][3];
    for (int i = 2; i < 8; ++i) a[i] = a[0] > a[1] ? (a[0] * (8 - i) + a[1] * (i - 1)) / 7 : i < 6 ? (a[0] * (6 - i) + a[1] * (i - 1)) / 5 : i == 6 ? 0 : 255;
    for (int k = 0; k < 2; ++k) { const u32 v = s[8 + 2 * k] | s[9 + 2 * k] << 8, r = v >> 11, g = v >> 5 & 63, b = v & 31; c[k][0] = r << 3 | r >> 2; c[k][1] = g << 2 | g >> 4; c[k][2] = b << 3 | b >> 2; }
    for (int q = 0; q < 3; ++q) c[2][q] = (2 * c[0][q] + c[1][q]) / 3, c[3][q] = (c[0][q] + 2 * c[1][q]) / 3;
    u64 bits = 0; for (int i = 0; i < 6; ++i) bits |= u64(s[2 + i]) << 8 * i;
    for (int i = 0; i < 16; ++i) { const u32* k = c[s[12 + i / 4] >> 2 * (i & 3) & 3]; to[i / 4 * line + (i & 3)] = k[0] | k[1] << 8 | k[2] << 16 | a[bits >> 3 * i & 7] << 24; }
}
// Blocks x0..x1, y0..y1 of a picture, line by line
inline bool blocks(live::Bundle& b, const Tex& t, int unit, u32 row, int rows, int x0, int x1, int y0, int y1, u8* out) {
    const size_t line = size_t(x1 - x0) * unit;
    if (t.rows) { for (int y = y0; y < y1; ++y) if (!b.read(b.files[1] + t.at + u64(y) * row + x0 * unit, out + (y - y0) * line, line)) return false; return true; }
    static u8 column[64 * 128];
    const u32 from = u32(x0) * unit, to = u32(x1) * unit, wide = (row + 63) / 64; const int tall = 128;
    for (int g = y0 / tall; g * tall < y1 && g * tall < rows; ++g)
        for (u32 c = from / 64; c * 64 < to; ++c) {
            if (!b.read(b.files[1] + t.at + (u64(g) * wide + c) * sizeof column, column, sizeof column)) return false;
            for (int k = 0; k < tall; ++k) {
                const int y = g * tall + k;
                if (y < y0 || y >= y1) continue;
                for (u32 x = 0; x < 64; x += 16) {
                    const u32 at = c * 64 + x, l = k & 7;
                    if (at >= from && at < to) live::copy(out + size_t(y - y0) * line + (at - from), column + k / 8 * 512 + ((x & 32) << 3 | (l & 6) << 5 | (x & 16) << 1 | (l & 1) << 4), 16);
                }
            }
        }
    return true;
}
// What there is of the picture within b (rows counted from the top), premultiplied, into source()
inline bool fetch(const Tex& t, const int* b) {
    live::Bundle* from = open(t.bundle);
    const int w = b[2] - b[0], h = b[3] - b[1];
    if (!from || w < 1 || h < 1 || size_t(w) * h > Source) return false;
    const int low = t.h - b[3], high = t.h - b[1];     // the game's rows go upwards
    u32* to = source(); u8* raw = reinterpret_cast<u8*>(packed());
    if (t.kind == 4 || t.kind == 3) {
        const int unit = t.kind, x0 = t.rows ? b[0] : b[0] & ~3, x1 = t.rows ? b[2] : (b[2] + 3) & ~3;
        if (size_t(x1 - x0) * h > Source || !blocks(*from, t, unit, u32(t.w) * unit, t.h, x0, x1, low, high, raw)) return false;
        for (int y = 0; y < h; ++y) { const u8* s = raw + (size_t(h - 1 - y) * (x1 - x0) + b[0] - x0) * unit; for (int x = 0; x < w; ++x, s += unit) to[size_t(y) * w + x] = dot(s[0], s[1], s[2], unit == 4 ? s[3] : 255); }
        return true;
    }
    const int y0 = low / 4, y1 = (high + 3) / 4;
    u32* flat = middle();
    for (int x = b[0] / 4 * 4; x < b[2]; x += 1024) {  // the decoder takes 2048 at most
        const int end = x + 1024 < b[2] ? x + 1024 : b[2], cols = (end - x + 3) / 4, dw = cols * 4;
        for (int y = y0; y < y1; y += 128) {
            const int n = y1 - y < 128 ? y1 - y : 128; const size_t size = size_t(cols) * n * 16;
            if (!blocks(*from, t, 16, u32(t.w) / 4 * 16, t.h / 4, x / 4, x / 4 + cols, y, y + n, raw)) return false;
            if (t.kind == 12) for (int q = 0; q < n; ++q) for (int c = 0; c < cols; ++c) bc3(raw + (size_t(q) * cols + c) * 16, flat + size_t(q) * 4 * dw + c * 4, size_t(dw));
            else if (!live_zombies::decode || !live_zombies::decode(nullptr, u32(dw), u32(n * 4), 4, 4, raw, size, reinterpret_cast<u8*>(flat), size * 4)) return false;
            for (int q = 0; q < n * 4; ++q) {
                const int r = y * 4 + q, v = high - 1 - r;
                if (r < low || r >= high) continue;
                for (int c = x < b[0] ? b[0] - x : 0; x + c < end; ++c) { const u32 p = flat[size_t(q) * dw + c]; to[size_t(v) * w + x + c - b[0]] = dot(p & 255, p >> 8 & 255, p >> 16 & 255, p >> 24); }
            }
        }
    }
    return true;
}
// ---- scaling: a Lanczos window three pictures' points wide, first along the lines, then down ----
struct Taps { int from, n, at; };
inline Taps taps[2][2048];
inline short weights[2][2048 * 32];
inline float lanczos(float v) {
    v = live::absf(v);
    if (v < 1e-4f) return 1;
    if (v >= 3) return 0;
    const float p = v * live::Pi;
    return 3 * live::sine(p) * live::sine(p / 3) / (p * p);
}
// For each point c0..c1 on the screen, which points of the picture (0..size) make it, and by how much
inline bool window(int axis, float s0, float s1, float d0, float d1, int c0, int c1, int size, bool pad) {
    const float k = (s1 - s0) / (d1 - d0), wide = k > 1 ? k : 1, reach = 3 * wide;
    int used = 0;
    if (c1 - c0 > 2048) return false;
    for (int c = c0; c < c1; ++c) {
        const float mid = s0 + (float(c) + 0.5f - d0) * k;
        int a = int(mid - reach + 1000) - 1000, z = int(mid + reach + 1001) - 1000;
        a = a < 0 ? 0 : a; z = z > size ? size : z;
        Taps& t = taps[axis][c - c0]; t = {a, z > a ? z - a : 0, used};
        if (used + t.n > 2048 * 32) return false;
        float all = 0;
        for (int i = pad ? int(mid - reach) - 1 : a, e = pad ? int(mid + reach) + 2 : z; i < e; ++i) all += lanczos((float(i) + 0.5f - mid) / wide);
        for (int i = a; i < z; ++i) { const float v = all != 0 ? lanczos((float(i) + 0.5f - mid) / wide) / all * 16384 : 0; weights[axis][used++] = short(v < 0 ? v - 0.5f : v + 0.5f); }
    }
    return true;
}
inline u32 clamp(int v) { v = (v + 8192) >> 14; return v < 0 ? 0u : v > 255 ? 255u : u32(v); }
inline bool put(const Picture& pic, const Put& p, int& loaded) {
    if (loaded != int(&p - Puts)) {                    // the same piece of picture as before is still there
        const Put* was = loaded >= 0 ? &Puts[loaded] : nullptr;
        if (!was || was->tex != p.tex || was->b[0] != p.b[0] || was->b[1] != p.b[1] || was->b[2] != p.b[2] || was->b[3] != p.b[3]) if (!fetch(Texes[p.tex], p.b)) return false;
        for (int i = 0; i < p.hole[1]; ++i) {          // what else lies there
            const Hole& o = Holes[p.hole[0] + i];
            for (int y = o.y0; y < o.y1; ++y) for (int x = o.x0; x < o.x1; ++x) if (x >= p.b[0] && x < p.b[2] && y >= p.b[1] && y < p.b[3]) source()[size_t(y - p.b[1]) * (p.b[2] - p.b[0]) + x - p.b[0]] = 0;
        }
        loaded = p.hole[1] ? -1 : int(&p - Puts);
    }
    const int w = p.b[2] - p.b[0], h = p.b[3] - p.b[1];
    const auto up = [](float v) { const int i = int(v); return float(i) < v ? i + 1 : i; };
    int x0 = int(p.d[0] + 4000) - 4000, y0 = int(p.d[1] + 4000) - 4000, x1 = up(p.d[2] - 0.001f), y1 = up(p.d[3] - 0.001f);
    const auto lim = [](int& lo, int& hi, int a, int b) { lo = lo < a ? a : lo; hi = hi > b ? b : hi; };
    lim(x0, x1, p.clip[0], p.clip[2]); lim(y0, y1, p.clip[1], p.clip[3]); lim(x0, x1, 0, pic.w); lim(y0, y1, 0, pic.h);
    if (x1 <= x0 || y1 <= y0) return true;
    float s0 = p.s[0] - float(p.b[0]), s1 = p.s[2] - float(p.b[0]);
    if (p.flip) { const float q = s0; s0 = s1; s1 = q; }                     // k below is negative then
    if (p.flip) {                                      // mirror the piece itself: simpler than a window that runs backwards
        u32* s = source();
        for (int y = 0; y < h; ++y) for (int a = 0, z = w - 1; a < z; ++a, --z) { const u32 q = s[size_t(y) * w + a]; s[size_t(y) * w + a] = s[size_t(y) * w + z]; s[size_t(y) * w + z] = q; }
        const float a = float(w) - s0, b = float(w) - s1; s0 = a; s1 = b; loaded = -1;
    }
    if (!window(0, s0, s1, p.d[0], p.d[2], x0, x1, w, p.pad) || !window(1, p.s[1] - float(p.b[1]), p.s[3] - float(p.b[1]), p.d[1], p.d[3], y0, y1, h, p.pad)) return false;
    int top = h, low = 0;
    for (int y = 0; y < y1 - y0; ++y) if (taps[1][y].n) { const Taps& t = taps[1][y]; top = t.from < top ? t.from : top; low = t.from + t.n > low ? t.from + t.n : low; }
    const int n = x1 - x0;
    if (low <= top) return true;
    if (size_t(n) * (low - top) > Source) return false;
    u32* mid = middle();
    for (int y = top; y < low; ++y) {
        const u32* s = source() + size_t(y) * w; u32* d = mid + size_t(y - top) * n;
        for (int x = 0; x < n; ++x) {
            const Taps& t = taps[0][x]; const short* k = weights[0] + t.at; int v[4] = {};
            for (int i = 0; i < t.n; ++i) { const u32 q = s[t.from + i]; for (int c = 0; c < 4; ++c) v[c] += int(q >> 8 * c & 255) * k[i]; }
            d[x] = clamp(v[0]) | clamp(v[1]) << 8 | clamp(v[2]) << 16 | clamp(v[3]) << 24;
        }
    }
    static int sum[2048 * 4];
    for (int y = y0; y < y1; ++y) {
        const Taps& t = taps[1][y - y0]; const short* k = weights[1] + t.at;
        for (int i = 0; i < n * 4; ++i) sum[i] = 0;
        for (int i = 0; i < t.n; ++i) { const u8* s = reinterpret_cast<const u8*>(mid + size_t(t.from + i - top) * n); const int q = k[i]; for (int x = 0; x < n * 4; ++x) sum[x] += s[x] * q; }
        u32* d = canvas() + size_t(y) * pic.w + x0;
        int gain = p.gain;
        if (p.fade[1] > p.fade[0]) { const int f = (p.fade[1] - y) * 256 / (p.fade[1] - p.fade[0]); gain = gain * (f < 0 ? 0 : f > 256 ? 256 : f) / 256; }
        for (int x = 0; x < n; ++x) {
            u32 r = clamp(sum[x * 4]), g = clamp(sum[x * 4 + 1]), b = clamp(sum[x * 4 + 2]), a = clamp(sum[x * 4 + 3]);
            r = r > a ? a : r; g = g > a ? a : g; b = b > a ? a : b;
            if (!a || (p.grass && g * 100 <= r * 135)) continue;
            if (gain < 255) r = r * gain / 255, g = g * gain / 255, b = b * gain / 255, a = a * gain / 255;
            const u32 o = d[x], q = 255 - a;
            const auto mix = [&](u32 v, int c) { v += ((o >> c & 255) * q + 127) / 255; return (v > 255 ? 255 : v) << c; };
            d[x] = mix(r, 0) | mix(g, 8) | mix(b, 16) | mix(a, 24);
        }
    }
    return true;
}
#include "pvz_text.h"
// "module:art/<name>"
inline bool paint(const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
    for (const char* w = "module:art/"; *w; ++w, ++key) if (*key != *w) return false;
    api = host;
    live_zombies::atlas_used = 0; live_zombies::atlas_count = 0;             // their memory is ours for a moment
    const live::Str name{key, live::length(key)};
    int w = 0, h = 0;
    bool good = false;
    for (const Picture& p : Pictures) if (name.is(p.name)) {
        w = p.w; h = p.h; good = size_t(w) * h <= Canvas;
        for (int i = 0; good && i < w * h; ++i) canvas()[i] = 0;
        int loaded = -1;
        for (int i = 0; good && i < p.count; ++i) good = put(p, Puts[p.first + i], loaded);
        break;
    }
    if (!w) good = lettering(key, w, h);
    if (!good) return false;
    u32* c = canvas();
    for (int i = 0; i < w * h; ++i) if (const u32 a = c[i] >> 24; a && a < 255) { const auto un = [&](int s) { const u32 v = ((c[i] >> s & 255) * 255 + a / 2) / a; return (v > 255 ? 255 : v) << s; }; c[i] = un(0) | un(8) | un(16) | a << 24; }
    sink(receiver, u32(w), u32(h), reinterpret_cast<const u8*>(c), size_t(w) * h * 4);
    return true;
}
}  // namespace live_static
