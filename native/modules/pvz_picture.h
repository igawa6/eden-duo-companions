// SPDX-License-Identifier: GPL-3.0-or-later
// Draws the game's own zombies while the game runs, from the player's own copy: finds a character's Spine skeleton,
// atlas and picture in a Unity bundle, poses the skeleton and paints it. No library is used and no memory is asked for.
//
//   Bundle::open -> list blocks and files; Bundle::read unpacks what is asked for (LZ4 blocks of 128 KiB)
//   Rig::load    -> skeleton (Spine 4.2 binary), atlas text, and where the picture lies
//   Rig::draw    -> one frame, straight RGBA
//
// Not covered, as the walks do not need it: deformed meshes, path / transform / physics constraints, blend modes.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace live {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t; using i32 = int32_t; using i64 = int64_t;

inline void copy(void* to, const void* from, size_t n) {
    auto* d = static_cast<u8*>(to); auto* s = static_cast<const u8*>(from);
    for (; n >= 8; n -= 8, d += 8, s += 8) { u64 v; __builtin_memcpy(&v, s, 8); __builtin_memcpy(d, &v, 8); }
    while (n--) *d++ = *s++;
}
inline void clear(void* to, size_t n) { auto* d = static_cast<u8*>(to); while (n--) { *d++ = 0; __asm__ volatile("" : : : "memory"); } }
template <class T> T at(const u8* p) { T v; __builtin_memcpy(&v, p, sizeof v); return v; }
inline u16 be16(const u8* p) { return u16(p[0] << 8 | p[1]); }
inline u32 be32(const u8* p) { return u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | p[3]; }
inline u64 be64(const u8* p) { return u64(be32(p)) << 32 | be32(p + 4); }
inline int length(const char* s) { int n = 0; while (s[n]) ++n; return n; }

// ---- arithmetic ----
constexpr float Pi = 3.14159265358979f;
inline float root(float v) { return __builtin_sqrtf(v); }
inline float absf(float v) { return v < 0 ? -v : v; }
inline int floori(float v) { const int i = int(v); return i - (v < float(i)); }
inline float sine(float r) {
    const float k = r * (1 / (2 * Pi));
    r -= float(floori(k + 0.5f)) * 2 * Pi;             // -pi..pi
    if (r > Pi / 2) r = Pi - r; else if (r < -Pi / 2) r = -Pi - r;
    const float q = r * r;
    return r * (1 + q * (-1.6666667e-1f + q * (8.3333310e-3f + q * (-1.9840874e-4f + q * 2.7525562e-6f))));
}
inline float cosine(float r) { return sine(r + Pi / 2); }
inline float arctan2(float y, float x) {
    if (x == 0 && y == 0) return 0;
    const float ax = absf(x), ay = absf(y);
    const bool steep = ay > ax;
    float z = steep ? ax / ay : ay / ax, add = 0;
    if (z > 0.41421356f) { z = (z - 1) / (z + 1); add = Pi / 4; }
    const float q = z * z;
    float a = add + z * (1 + q * (-3.33329491e-1f + q * (1.99777106e-1f + q * (-1.38776856e-1f + q * 8.05374449e-2f))));
    if (steep) a = Pi / 2 - a;
    if (x < 0) a = Pi - a;
    return y < 0 ? -a : a;
}
inline float arccos(float v) { return arctan2(root(v >= 1 || v <= -1 ? 0 : 1 - v * v), v); }

// ---- a Unity bundle ----
using ReadFn = bool (*)(void* ctx, u64 offset, void* out, size_t n);

inline bool lz4(const u8* s, size_t n, u8* out, size_t want) {
    const u8 *const end = s + n; u8 *d = out, *const stop = out + want;
    while (s < end) {
        const u8 token = *s++;
        size_t lit = token >> 4;
        if (lit == 15) { u8 b; do { if (s >= end) return false; b = *s++; lit += b; } while (b == 255); }
        if (lit > size_t(end - s) || lit > size_t(stop - d)) return false;
        copy(d, s, lit); d += lit; s += lit;
        if (s >= end) break;
        if (end - s < 2) return false;
        const size_t back = s[0] | s[1] << 8; s += 2;
        size_t len = (token & 15) + 4;
        if ((token & 15) == 15) { u8 b; do { if (s >= end) return false; b = *s++; len += b; } while (b == 255); }
        if (!back || back > size_t(d - out) || len > size_t(stop - d)) return false;
        const u8* m = d - back;
        if (back >= 8) { copy(d, m, len); d += len; }
        else while (len--) *d++ = *m++;
    }
    return d == stop;
}

struct Bundle {
    static constexpr u32 MaxBlocks = 32768, BlockSize = 131072;
    ReadFn fetch; void* ctx;
    struct { u64 from, to; u32 size, packed; } block[MaxBlocks];
    u32 blocks, held;
    u64 files[2], sizes[2];                            // the serialized file, and the pictures' bytes beside it
    u8 in[BlockSize + 1024], out[BlockSize];

    bool open(ReadFn f, void* c, u8* scratch, size_t room) {
        fetch = f; ctx = c; blocks = 0; held = ~0u;
        u8 h[96];
        if (!fetch(ctx, 0, h, sizeof h) || h[0] != 'U' || h[5] != 'F' || h[6] != 'S') return false;
        size_t p = 8; const u32 version = be32(h + p); p += 4;
        for (int i = 0; i < 2; ++i) { while (p < 60 && h[p]) ++p; ++p; }
        const u64 size = be64(h + p); const u32 packed = be32(h + p + 8), plain = be32(h + p + 12), flags = be32(h + p + 16); p += 20;
        if (version >= 7) p = (p + 15) & ~size_t(15);
        if (size_t(packed) + plain > room || (flags & 63) < 2 || (flags & 63) > 3) return false;
        if (!fetch(ctx, flags & 0x80 ? size - packed : p, scratch, packed)) return false;
        u8* info = scratch + packed;
        if (!lz4(scratch, packed, info, plain)) return false;
        u64 from = flags & 0x80 ? p : p + packed, to = 0;
        if (flags & 0x200) from = (from + 15) & ~u64(15);
        size_t q = 16; const u32 n = be32(info + q); q += 4;
        if (n > MaxBlocks || q + n * 10ull + 4 > plain) return false;
        for (u32 i = 0; i < n; ++i, q += 10) {
            const u32 s = be32(info + q), k = be32(info + q + 4); const u16 fl = be16(info + q + 8) & 63;
            if (s > BlockSize || k > sizeof in || (fl != 0 && fl != 2 && fl != 3) || (i + 1 < n && s != BlockSize)) return false;
            block[i] = {from, to, s, k}; from += k; to += s;
        }
        blocks = n;
        const u32 names = be32(info + q); q += 4;
        files[0] = files[1] = sizes[0] = sizes[1] = 0;
        for (u32 i = 0; i < names && i < 2 && q + 21 <= plain; ++i) { files[i] = be64(info + q); sizes[i] = be64(info + q + 8); q += 20; while (q < plain && info[q]) ++q; ++q; }
        return names >= 1;
    }
    bool read(u64 where, void* to, size_t n) {
        auto* d = static_cast<u8*>(to);
        while (n) {
            const u32 i = u32(where / BlockSize);
            if (i >= blocks) return false;
            const auto& b = block[i];
            if (held != i) {
                held = ~0u;
                if (!fetch(ctx, b.from, in, b.packed)) return false;
                if (b.packed == b.size) copy(out, in, b.size); else if (!lz4(in, b.packed, out, b.size)) return false;
                held = i;
            }
            const size_t skip = size_t(where - b.to), some = n < b.size - skip ? n : b.size - skip;
            if (skip >= b.size) return false;
            copy(d, out + skip, some); d += some; where += some; n -= some;
        }
        return true;
    }
};

// ---- the skeleton ----
struct Arena {
    u8* base; size_t size, used;
    template <class T> T* make(size_t n) {
        used = (used + 7) & ~size_t(7);
        if (n > (size - used) / sizeof(T)) return nullptr;
        T* p = reinterpret_cast<T*>(base + used); used += n * sizeof(T);
        clear(p, n * sizeof(T));
        return p;
    }
};

struct Str { const char* s; int n; bool is(const char* o) const { for (int i = 0; i < n; ++i) if (o[i] != s[i] || !o[i]) return false; return s && !o[n]; } bool same(Str o) const { if (n != o.n || !s || !o.s) return false; for (int i = 0; i < n; ++i) if (s[i] != o.s[i]) return false; return true; } };

struct Input {
    const u8 *p, *end; Str* strings; int count; bool bad;
    u8 byte() { if (p >= end) { bad = true; return 0; } return *p++; }
    void skip(size_t n) { if (n > size_t(end - p)) bad = true, p = end; else p += n; }
    u32 word() { if (end - p < 4) { bad = true; p = end; return 0; } p += 4; return be32(p - 4); }
    float real() { const u32 v = word(); float f; __builtin_memcpy(&f, &v, 4); return f; }
    int num() { u32 r = 0; for (int s = 0; s < 35; s += 7) { const u8 b = byte(); r |= u32(b & 127) << (s & 31); if (!(b & 128)) break; } return int(r); }
    int many() { const int n = num(); if (n < 0 || n > (1 << 20)) { bad = true; return 0; } return bad ? 0 : n; }
    Str str() { const int n = num(); if (n <= 0) return {nullptr, 0}; const char* s = reinterpret_cast<const char*>(p); skip(size_t(n - 1)); return {bad ? nullptr : s, n - 1}; }
    Str ref() { const int i = num(); if (i > count) bad = true; return i <= 0 || i > count ? Str{nullptr, 0} : strings[i - 1]; }
};

struct Track { int frames, channels; float* data; };   // a frame: time, values, kind of curve (0 straight, 1 step, 2 bezier), 4 numbers a value
struct Affine { float a, b, c, d, x, y; };

struct Rig {
    static constexpr int MaxBones = 160, MaxSlots = 160, MaxIk = 24, MaxParts = 200, MaxPoints = 512, Kinds = 11;
    struct Bone { Str name; int parent; float v[7], length; int inherit; Track track[Kinds]; };
    struct Swap { float t; Str name; };
    struct Slot { Str name; int bone; u32 color; Str att; int swaps; Swap* swap; Track color4, color3, alpha; bool hidden; };
    struct Ik { int order, bones, bone[2], target, bend; float mix; Track track; };
    struct Weight { int bone; float x, y, k; };
    struct Attachment { int slot; Str key; int kind; Str path; float rot, x, y, sx, sy, w, h; int points; int* first; Weight* weight; float* uv; int corners; int* tri; int parent_skin; Str parent; bool worn; int skin; };
    struct Part { Str name; int x, y, w, h, left, bottom, ow, oh; bool turned; int kx, ky, kw, kh; };      // k: what there is of it in the picture we draw from
    struct Order { float t; int n; int* pair; };

    Arena mem; Input r;
    bool extra; float dur; int skin_count;
    int bones, slots, iks, parts, attachments, orders;
    Bone bone[MaxBones]; Slot slot[MaxSlots]; Ik ik[MaxIk]; Part part[MaxParts]; Attachment* att; int room; Order* order;
    u64 picture; int width, height, gobs; u32 format;  // where the picture's bytes are
    // the pose
    float local[MaxBones][7]; Affine world[MaxBones];
    int from = 0, until = 1000;                        // only these slots are drawn
    int sx[MaxParts], sy[MaxParts];                    // where the parts lie in the game's picture
    int painted;                                       // triangles, for the curious

    // ---- reading ----
    Track track(int n, int channels, bool bytes) {
        Track t{n, channels, nullptr};
        const int stride = 2 + channels * 5;
        t.data = n > 0 ? mem.make<float>(size_t(n) * stride) : nullptr;
        if (!t.data) { if (n) r.bad = true; return {0, 0, nullptr}; }
        const auto values = [&](float* f) { f[0] = r.real(); for (int i = 0; i < channels; ++i) f[1 + i] = bytes ? r.byte() / 255.0f : r.real(); };
        values(t.data);
        for (int i = 0; i + 1 < n; ++i) {
            float* f = t.data + i * stride;
            values(f + stride);
            const int k = r.byte();
            f[1 + channels] = float(k);
            if (k == 2) for (int j = 0; j < channels * 4; ++j) f[2 + channels + j] = r.real();
        }
        if (t.data[(n - 1) * stride] > dur) dur = t.data[(n - 1) * stride];
        return t;
    }
    void points(Attachment* a, int n, bool weighted) {
        Weight* w = nullptr; int* first = nullptr;
        if (a) { a->points = n; first = a->first = mem.make<int>(size_t(n) + 1); if (!first) { r.bad = true; return; } }
        int total = 0;
        if (weighted) {                                // count first
            const Input was = r;
            for (int i = 0; i < n && !r.bad; ++i) { const int k = r.many(); total += k; for (int j = 0; j < k && !r.bad; ++j) r.num(), r.skip(12); }
            if (!a || r.bad) return;
            r = was;
        } else total = n;
        if (a) { w = a->weight = mem.make<Weight>(size_t(total)); if (!w && total) { r.bad = true; return; } }
        int at = 0;
        for (int i = 0; i < n && !r.bad; ++i) {
            const int k = weighted ? r.many() : 1;
            if (a) first[i] = at;
            for (int j = 0; j < k; ++j) {
                Weight q{-1, 0, 0, 1};
                if (weighted) q.bone = r.num();
                q.x = r.real(); q.y = r.real();
                if (weighted) q.k = r.real();
                if (q.bone >= bones) r.bad = true;
                if (a && at < total) w[at] = q;
                ++at;
            }
        }
        if (a) first[n] = at;
    }
    void skin(int index, bool worn, int n) {
        for (int i = 0; i < n && !r.bad; ++i) {
            const int s = r.num();
            for (int k = r.many(); k > 0 && !r.bad; --k) {
                if (attachments >= room || s < 0 || s >= slots) { r.bad = true; return; }
                Attachment& a = att[attachments++];
                a.slot = s; a.key = r.ref(); a.worn = worn; a.skin = index;
                const int fl = r.byte(), kind = a.kind = fl & 7;
                a.path = fl & 8 ? r.ref() : a.key;
                if (kind == 0 || kind == 2 || kind == 3) {
                    if (fl & 16) a.path = r.ref();
                    if (fl & 32) r.word();
                    if (fl & 64) for (int q = 0; q < 4; ++q) r.num();
                }
                if (kind == 0) {
                    a.rot = fl & 128 ? r.real() : 0; a.x = r.real(); a.y = r.real(); a.sx = r.real(); a.sy = r.real(); a.w = r.real(); a.h = r.real();
                } else if (kind == 1) { points(nullptr, r.many(), fl & 16); if (extra) r.word(); }
                else if (kind == 2) {
                    const int hull = r.num(), count = r.many();
                    if (count > MaxPoints) { r.bad = true; return; }
                    points(&a, count, fl & 128);
                    a.uv = mem.make<float>(size_t(count) * 2); a.corners = (count * 2 - hull - 2) * 3;
                    if (a.corners < 0 || a.corners > MaxPoints * 6) { r.bad = true; return; }
                    a.tri = mem.make<int>(size_t(a.corners));
                    if ((!a.uv && count) || (!a.tri && a.corners)) { r.bad = true; return; }
                    for (int q = 0; q < count * 2; ++q) a.uv[q] = r.real();
                    for (int q = 0; q < a.corners; ++q) { a.tri[q] = r.num(); if (a.tri[q] < 0 || a.tri[q] >= count) { r.bad = true; return; } }
                    if (extra) { for (int q = r.many(); q > 0; --q) r.num(); r.skip(8); }
                } else if (kind == 3) { a.parent_skin = r.num(); a.parent = r.ref(); if (extra) r.skip(8); }
                else if (kind == 4) { const int c = r.many(); points(nullptr, c, fl & 64); r.skip(size_t(c * 2 / 6) * 4); if (extra) r.word(); }
                else if (kind == 5) { r.skip(12); if (extra) r.word(); }
                else if (kind == 6) { r.num(); points(nullptr, r.many(), fl & 16); if (extra) r.word(); }
                else r.bad = true;
            }
        }
    }
    void curves(int n, int channels) {                 // read past
        r.skip(4 + 4 * size_t(channels));
        for (int i = 0; i + 1 < n && !r.bad; ++i) { r.skip(4 + 4 * size_t(channels)); if (r.byte() == 2) r.skip(16 * size_t(channels)); }
    }
    void animation(bool keep, const u8* sounds) {
        const size_t mark = mem.used;
        static Track none[1];
        r.num();
        dur = 0;
        for (int i = r.many(); i > 0 && !r.bad; --i) {
            const int s = r.num();
            if (s < 0 || s >= slots) { r.bad = true; return; }
            for (int k = r.many(); k > 0 && !r.bad; --k) {
                const int t = r.byte(), n = r.many();
                if (t == 0) {
                    Swap* w = mem.make<Swap>(size_t(n));
                    if (!w && n) { r.bad = true; return; }
                    for (int j = 0; j < n; ++j) { w[j].t = r.real(); w[j].name = r.ref(); if (w[j].t > dur) dur = w[j].t; }
                    if (keep) slot[s].swap = w, slot[s].swaps = n;
                } else {
                    r.num();
                    constexpr int channels[] = {0, 4, 3, 7, 6, 1};
                    if (t > 5) { r.bad = true; return; }
                    const Track c = track(n, channels[t], true);
                    if (keep && t == 1) slot[s].color4 = c;
                    if (keep && t == 2) slot[s].color3 = c;
                    if (keep && t == 5) slot[s].alpha = c;
                }
            }
        }
        for (int i = r.many(); i > 0 && !r.bad; --i) {
            const int b = r.num();
            if (b < 0 || b >= bones) { r.bad = true; return; }
            for (int k = r.many(); k > 0 && !r.bad; --k) {
                const int t = r.byte(), n = r.many();
                if (t == 10) { r.skip(size_t(n) * 5); continue; }
                if (t > 10) { r.bad = true; return; }
                r.num();
                (keep ? bone[b].track[t] : none[0]) = track(n, t == 1 || t == 4 || t == 7 ? 2 : 1, false);
            }
        }
        for (int i = r.many(); i > 0 && !r.bad; --i) {
            const int which = r.num(), n = r.many();
            r.num();
            if (which < 0 || which >= iks || n < 1) { r.bad = true; return; }
            constexpr int Stride = 12;                 // time, mix, bend, kind of curve, 4 numbers for the mix
            float* f = mem.make<float>(size_t(n) * Stride);
            if (!f) { r.bad = true; return; }
            const auto head = [&](float* q) { const int fl = r.byte(); q[0] = r.real(); q[1] = fl & 1 ? (fl & 2 ? r.real() : 1) : 0; if (fl & 4) r.real(); q[2] = fl & 8 ? 1.0f : -1.0f; return fl; };
            head(f);
            for (int j = 0; j + 1 < n; ++j) {
                const int fl = head(f + (j + 1) * Stride);
                float* q = f + j * Stride;
                if (fl & 64) q[3] = 1;
                else if (fl & 128) { q[3] = 2; for (int c = 0; c < 4; ++c) q[4 + c] = r.real(); r.skip(16); }
            }
            if (f[(n - 1) * Stride] > dur) dur = f[(n - 1) * Stride];
            if (keep) ik[which].track = {n, 2, f};
        }
        for (int i = r.many(); i > 0 && !r.bad; --i) { r.num(); const int n = r.many(); r.num(); curves(n, 6); }
        for (int i = r.many(); i > 0 && !r.bad; --i) { r.num(); for (int k = r.many(); k > 0 && !r.bad; --k) { const int t = r.byte(), n = r.many(); r.num(); curves(n, t == 2 ? 3 : 1); } }
        for (int i = r.many(); i > 0 && !r.bad; --i) { r.num(); for (int k = r.many(); k > 0 && !r.bad; --k) { const int t = r.byte(), n = r.many(); if (t == 8) { r.skip(size_t(n) * 4); continue; } r.num(); curves(n, 1); } }
        for (int i = r.many(); i > 0 && !r.bad; --i) {
            r.num();
            for (int s = r.many(); s > 0 && !r.bad; --s) {
                r.num();
                for (int k = r.many(); k > 0 && !r.bad; --k) {
                    r.num();
                    const int t = r.byte(), n = r.many();
                    if (t == 1) { r.skip(size_t(n) * 12); continue; }
                    r.num(); r.skip(4);
                    for (int q = 0; q < n && !r.bad; ++q) {
                        const int c = r.many();
                        if (c) r.num(), r.skip(size_t(c) * 4);
                        if (q == n - 1) break;
                        r.skip(4);
                        if (r.byte() == 2) r.skip(16);
                    }
                }
            }
        }
        const int many = r.many();
        Order* o = mem.make<Order>(size_t(many));
        if (!o && many) { r.bad = true; return; }
        for (int i = 0; i < many && !r.bad; ++i) {
            o[i].t = r.real(); o[i].n = r.many();
            o[i].pair = mem.make<int>(size_t(o[i].n) * 2);
            if (!o[i].pair && o[i].n) { r.bad = true; return; }
            for (int q = 0; q < o[i].n * 2; ++q) o[i].pair[q] = r.num();
        }
        if (keep) order = o, orders = many;
        for (int i = r.many(); i > 0 && !r.bad; --i) { r.skip(4); const int e = r.num(); r.num(); r.skip(4); r.str(); if (e >= 0 && sounds[e & 255]) r.skip(8); }
        if (!keep) mem.used = mark;
    }

    // skins and hidden: lists of names, the last one null. A skin named first wins.
    bool skeleton(const u8* data, size_t n, const char* anim, const char* const* skins, const char* const* hidden) {
        r = {data, data + n, nullptr, 0, false};
        r.skip(8);
        const Str v = r.str();
        if (v.n < 3 || v.s[0] != '4' || v.s[2] != '2') return false;
        r.skip(20);
        extra = r.byte();
        if (extra) { r.skip(4); r.str(); r.str(); }
        const int s = r.many(); Str* names = mem.make<Str>(size_t(s));
        if (!names) return false;
        for (int i = 0; i < s; ++i) names[i] = r.str();
        r.strings = names; r.count = s;
        bones = r.many(); if (bones > MaxBones) return false;
        for (int i = 0; i < bones; ++i) {
            Bone& b = bone[i]; b = Bone{}; b.name = r.str(); b.parent = i ? r.num() : -1;
            if (b.parent >= i) return false;
            for (float& f : b.v) f = r.real();
            b.length = r.real(); b.inherit = r.byte(); r.byte();
            if (extra) { r.word(); r.str(); r.byte(); }
        }
        slots = r.many(); if (slots > MaxSlots) return false;
        for (int i = 0; i < slots; ++i) {
            Slot& q = slot[i]; q = Slot{}; q.name = r.str(); q.bone = r.num(); q.color = r.word(); r.word(); q.att = r.ref(); r.num();
            if (extra) r.byte();
            if (q.bone < 0 || q.bone >= bones) return false;
            for (int k = 0; hidden && hidden[k]; ++k) q.hidden |= q.name.is(hidden[k]);
        }
        iks = r.many(); if (iks > MaxIk) return false;
        for (int i = 0; i < iks; ++i) {
            Ik& c = ik[i]; c = Ik{}; r.str(); c.order = r.num(); c.bones = r.many();
            if (c.bones < 1 || c.bones > 2) return false;
            for (int k = 0; k < c.bones; ++k) { c.bone[k] = r.num(); if (c.bone[k] < 0 || c.bone[k] >= bones) return false; }
            c.target = r.num(); if (c.target < 0 || c.target >= bones) return false;
            const int fl = r.byte();
            c.bend = fl & 2 ? 1 : -1; c.mix = fl & 32 ? (fl & 64 ? r.real() : 1) : 0;
            if (fl & 128) r.real();
        }
        const auto bits = [](int f, int mask) { return size_t(__builtin_popcount(unsigned(f & mask))) * 4; };
        for (int i = r.many(); i > 0 && !r.bad; --i) { r.str(); r.num(); for (int k = r.many(); k > 0; --k) r.num(); r.num(); r.skip(bits(r.byte(), 248)); r.skip(bits(r.byte(), 127)); }
        for (int i = r.many(); i > 0 && !r.bad; --i) { r.str(); r.num(); r.byte(); for (int k = r.many(); k > 0; --k) r.num(); r.num(); r.skip(bits(r.byte(), 128) + 20); }
        for (int i = r.many(); i > 0 && !r.bad; --i) { r.str(); r.num(); r.num(); const int fl = r.byte(); r.skip(bits(fl, 126)); r.byte(); r.skip(20 + bits(fl, 128)); if (r.byte() & 128) r.skip(4); }
        room = 1200; attachments = 0; att = mem.make<Attachment>(size_t(room));
        if (!att || r.bad) return false;
        const int first = r.many();
        skin(first ? 0 : -1, true, first);
        skin_count = first ? 1 : 0;
        for (int i = r.many(); i > 0 && !r.bad; --i) {
            const Str name = r.str(); bool worn = false;
            for (int k = 0; skins && skins[k]; ++k) worn |= name.is(skins[k]);
            if (extra) r.word();
            for (int k = 0; k < 5; ++k) for (int j = r.many(); j > 0; --j) r.num();
            skin(skin_count++, worn, r.many());
        }
        u8 sounds[256] = {};
        const int events = r.many();
        for (int i = 0; i < events && !r.bad; ++i) { r.str(); r.num(); r.skip(4); r.str(); if (r.str().s) { sounds[i & 255] = 1; r.skip(8); } }
        for (int i = r.many(); i > 0 && !r.bad; --i) { const Str name = r.str(); const bool keep = name.is(anim); animation(keep, sounds); if (keep) return !r.bad; }
        return false;
    }

    void atlas(const char* t, size_t n) {
        const char* const end = t + n;
        parts = 0;
        bool title = true;
        while (t < end) {
            const char* e = t; const char* colon = nullptr;
            while (e < end && *e != '\n' && *e != '\r') { if (*e == ':' && !colon) colon = e; ++e; }
            const Str line{t, int(e - t)};
            if (line.n && !colon) {
                if (title) title = false;              // the picture's name
                else if (parts < MaxParts) { part[parts] = Part{}; part[parts++].name = line; }
            } else if (colon && parts) {
                Part& p = part[parts - 1];
                int v[4] = {}, k = 0;
                for (const char* c = colon + 1; c < e && k < 4;) { while (c < e && (*c < '0' || *c > '9')) ++c; if (c >= e) break; while (c < e && *c >= '0' && *c <= '9') v[k] = v[k] * 10 + (*c++ - '0'); ++k; }
                if (t[0] == 'b') p.x = v[0], p.y = v[1], p.w = v[2], p.h = v[3], p.ow = p.ow ? p.ow : p.w, p.oh = p.oh ? p.oh : p.h;
                if (t[0] == 'o') p.left = v[0], p.bottom = v[1], p.ow = v[2], p.oh = v[3];
                if (t[0] == 'r') p.turned = v[0] == 90 || colon[1] == 't';
            }
            t = e; while (t < end && (*t == '\n' || *t == '\r')) ++t;
        }
        for (int i = 0; i < parts; ++i) { Part& p = part[i]; p.kx = sx[i] = p.x; p.ky = sy[i] = p.y; p.kw = p.turned ? p.h : p.w; p.kh = p.turned ? p.w : p.h; }
    }

    // Finds "<name>.skel", "<name>.atlas" and the picture "<name>" among the bundle's objects.
    bool load(Bundle& b, const char* name, const char* anim, const char* const* skins, const char* const* hidden, u8* memory, size_t size) {
        mem = {memory, size, 0}; picture = 0; bones = slots = iks = parts = attachments = orders = 0; order = nullptr;
        u8 h[48];
        if (!b.read(b.files[0], h, sizeof h) || be32(h + 8) != 22) return false;
        const u32 meta = be32(h + 20); const u64 data = be64(h + 32);
        const size_t mark = mem.used;
        // the table of objects sits at the top of the arena while it is read
        if (size < size_t(meta) + (1u << 20)) return false;
        u8* m = memory + size - meta - 8;
        if (!b.read(b.files[0] + 48, m, meta)) return false;
        size_t p = 0;
        while (p < meta && m[p]) ++p;
        ++p; p += 4;
        const bool trees = m[p++]; const u32 types = at<u32>(m + p); p += 4;
        if (types > 256) return false;
        int kind[256];
        for (u32 i = 0; i < types && p + 32 < meta; ++i) {
            kind[i] = at<i32>(m + p); p += 7;
            if (kind[i] == 114) p += 16;
            p += 16;
            if (trees) { const u32 nodes = at<u32>(m + p), chars = at<u32>(m + p + 4); p += 8 + size_t(nodes) * 32 + chars; p += 4 + size_t(at<u32>(m + p)) * 4; }
        }
        if (p + 4 > meta) return false;
        const u32 count = at<u32>(m + p); p += 4;
        const int len = length(name);
        const u8* skel = nullptr; const char* text = nullptr; size_t skel_n = 0, text_n = 0;
        for (u32 i = 0; i < count; ++i) {
            p = (p + 3) & ~size_t(3);
            if (p + 24 > meta) return false;
            const u64 from = b.files[0] + data + at<u64>(m + p + 8); const u32 bytes = at<u32>(m + p + 16), type = at<u32>(m + p + 20); p += 24;
            if (type >= types || (kind[type] != 49 && kind[type] != 28) || bytes < 8) continue;
            u8 q[260];
            const size_t some = bytes < sizeof q ? bytes : sizeof q;
            if (!b.read(from, q, some)) return false;
            const u32 n = at<u32>(q);
            if (n < u32(len) || n > 100) continue;
            const Str full{reinterpret_cast<const char*>(q + 4), int(n)}, stem{full.s, len};
            if (!stem.is(name)) continue;
            const Str tail{full.s + len, int(n) - len};
            const size_t body = 4 + ((n + 3) & ~3u);
            if (kind[type] == 49 && (tail.is(".skel") || tail.is(".atlas"))) {
                const u32 size_of = at<u32>(q + body);
                if (size_of > bytes || mem.used + size_of + 16 > size - meta - 8) return false;
                u8* d = mem.make<u8>(size_of);
                if (!d || !b.read(from + body + 4, d, size_of)) return false;
                if (tail.is(".skel")) skel = d, skel_n = size_of; else text = reinterpret_cast<const char*>(d), text_n = size_of;
            } else if (kind[type] == 28 && !tail.n) {
                const u8* t = q + body + 4;            // after two flags
                width = at<i32>(t); height = at<i32>(t + 4); format = at<u32>(t + 16);
                u8 e[256]; const size_t last = bytes < sizeof e ? bytes : sizeof e;
                if (!b.read(from + bytes - last, e, last)) return false;
                // at the end: where the bytes lie (offset, size, a path); before that the console's layout
                for (size_t k = last - 20; k > 24; k -= 4) {
                    const u32 path = at<u32>(e + k + 12);
                    if (path < 10 || path > 200 || k + 16 + ((path + 3) & ~3u) != last) continue;
                    picture = b.files[1] + at<u64>(e + k);
                    break;
                }
                gobs = 0;
                for (size_t k = body + 40; k + 104 <= some; k += 4)
                    if (at<u32>(q + k) == 92 && at<u32>(q + k + 12) < 6) { gobs = 1 << at<u32>(q + k + 12); break; }
            }
        }
        if (!skel || !text || !picture || !gobs) { mem.used = mark; return false; }
        atlas(text, text_n);
        return skeleton(skel, skel_n, anim, skins, hidden);
    }

    // The picture's blocks (ASTC 4x4, 16 bytes each) in reading order; the console keeps them in columns of 64 bytes.
    bool blocks(Bundle& b, u8* out, u8* scratch) {
        if (format != 48 || width & 3 || height & 3) return false;
        const u32 row = u32(width) / 4 * 16, rows = u32(height) / 4, tall = 8 * u32(gobs);
        const u32 wide = (row + 63) / 64;              // columns
        // one line of columns at a time
        for (u32 y0 = 0; y0 < rows; y0 += tall) {
            const size_t line = size_t(wide) * 64 * tall;
            if (!b.read(picture + u64(y0 / tall) * line, scratch, line)) return false;
            for (u32 y = y0; y < y0 + tall && y < rows; ++y)
                for (u32 c = 0; c < wide; ++c) {
                    const u32 in = y - y0, gob = in / 8, k = in & 7;
                    const u8* s = scratch + (size_t(c) * gobs + gob) * 512;
                    for (u32 q = 0; q < 4; ++q) {      // four pieces of 16 bytes in a line of a gob
                        const u32 x = q * 16, where = (x & 32) << 3 | (k & 6) << 5 | (x & 16) << 1 | (k & 1) << 4;
                        copy(out + size_t(y) * row + c * 64 + x, s + where, 16);
                    }
                }
        }
        return true;
    }

    // ---- posing ----
    static float bezier(float t, float t0, float v0, float t1, float v1, const float* c) {
        float lo = 0, hi = 1, m = 0.5f;
        for (int i = 0; i < 18; ++i) {
            m = (lo + hi) / 2; const float n = 1 - m;
            const float x = n * n * n * t0 + 3 * n * n * m * c[0] + 3 * n * m * m * c[2] + m * m * m * t1;
            if (x < t) lo = m; else hi = m;
        }
        const float n = 1 - m;
        return n * n * n * v0 + 3 * n * n * m * c[1] + 3 * n * m * m * c[3] + m * m * m * v1;
    }
    static bool sample(const Track& k, float t, float* out) {
        if (!k.frames) return false;
        const int stride = 2 + k.channels * 5;
        if (t < k.data[0]) return false;
        int i = k.frames - 1;
        while (i > 0 && t < k.data[i * stride]) --i;
        const float *f = k.data + i * stride, *g = f + stride;
        const int kind = i == k.frames - 1 ? 1 : int(f[1 + k.channels]);
        for (int c = 0; c < k.channels; ++c)
            out[c] = kind == 1 ? f[1 + c] : kind == 2 ? bezier(t, f[0], f[1 + c], g[0], g[1 + c], f + 2 + k.channels + 4 * c) : f[1 + c] + (g[1 + c] - f[1 + c]) * (t - f[0]) / (g[0] - f[0]);
        return true;
    }
    void update() {
        for (int i = 0; i < bones; ++i) {
            const float* v = local[i];
            const float la = (v[0] + v[5]) * (Pi / 180), lb = (v[0] + 90 + v[6]) * (Pi / 180);
            const float a = cosine(la) * v[3], b = cosine(lb) * v[4], c = sine(la) * v[3], d = sine(lb) * v[4];
            if (bone[i].parent < 0) { world[i] = {a, b, c, d, v[1], v[2]}; continue; }
            const Affine& w = world[bone[i].parent];
            float pa = w.a, pb = w.b, pc = w.c, pd = w.d;
            const float x = pa * v[1] + pb * v[2] + w.x, y = pc * v[1] + pd * v[2] + w.y;
            const int mode = bone[i].inherit;
            if (mode == 1) { world[i] = {a, b, c, d, x, y}; continue; }
            const float k = root(pa * pa + pc * pc), one = k ? k : 1;
            if (mode == 3 || mode == 4) { const float s = pa * pd - pb * pc < 0 ? -1.0f : 1.0f; pa /= one; pc /= one; pb = -pc * s; pd = pa * s; }
            else if (mode == 2) { pd = absf(pa * pd - pb * pc) / one; pa = one; pb = pc = 0; }
            world[i] = {pa * a + pb * c, pa * b + pb * d, pc * a + pd * c, pc * b + pd * d, x, y};
        }
    }
    void turn(int i, float radians, float mix) {
        const int p = bone[i].parent;
        float deg = radians * (180 / Pi);
        if (p >= 0 && world[p].a * world[p].d - world[p].b * world[p].c < 0) deg = -deg;
        deg -= float(floori((deg + 180) / 360)) * 360;
        local[i][0] += deg * mix;
    }
    void aim(int i, float x, float y, float mix) { const Affine& w = world[i]; turn(i, arctan2(y - w.y, x - w.x) - arctan2(w.c, w.a), mix); }
    void pose(float t) {
        for (int i = 0; i < bones; ++i) {
            const float* s = bone[i].v; float* v = local[i]; float k[2];
            for (int q = 0; q < 7; ++q) v[q] = s[q];
            const Track* a = bone[i].track;
            if (sample(a[0], t, k)) v[0] += k[0];
            if (sample(a[1], t, k)) v[1] += k[0], v[2] += k[1];
            if (sample(a[2], t, k)) v[1] += k[0];
            if (sample(a[3], t, k)) v[2] += k[0];
            if (sample(a[4], t, k)) v[3] = s[3] * k[0], v[4] = s[4] * k[1];
            if (sample(a[5], t, k)) v[3] = s[3] * k[0];
            if (sample(a[6], t, k)) v[4] = s[4] * k[0];
            if (sample(a[7], t, k)) v[5] += k[0], v[6] += k[1];
            if (sample(a[8], t, k)) v[5] += k[0];
            if (sample(a[9], t, k)) v[6] += k[0];
        }
        update();
        for (int o = 0; o < iks; ++o)
            for (int i = 0; i < iks; ++i) {
                const Ik& c = ik[i];
                if (c.order != o) continue;
                float k[2] = {c.mix, float(c.bend)};
                sample(c.track, t, k);
                if (!(k[0] > 0)) continue;
                const float tx = world[c.target].x, ty = world[c.target].y;
                if (c.bones == 1) { aim(c.bone[0], tx, ty, k[0]); update(); continue; }
                const int p = c.bone[0], q = c.bone[1];
                const Affine wa = world[p], wc = world[q];
                const auto far = [](float x, float y) { return root(x * x + y * y); };
                const float l1 = far(wc.x - wa.x, wc.y - wa.y), l2 = bone[q].length * far(wc.a, wc.c);
                float d = far(tx - wa.x, ty - wa.y);
                d = d > l1 + l2 - 1e-3f ? l1 + l2 - 1e-3f : d; d = d < 1e-4f ? 1e-4f : d;
                float v = (l1 * l1 + d * d - l2 * l2) / (l1 ? 2 * l1 * d : 1);
                v = v > 1 ? 1 : v < -1 ? -1 : v;
                const float ang = arctan2(ty - wa.y, tx - wa.x) - k[1] * arccos(v);
                turn(p, ang - arctan2(wc.y - wa.y, wc.x - wa.x), k[0]);
                update();
                aim(q, tx, ty, k[0]);
                update();
            }
    }

    // ---- painting: all colours multiplied by their alpha ----
    struct Canvas { u32* px; int w, h; const u32* tex; int tw, th; };
    struct Cell { int x0, y0, x1, y1; } clip;       // painted only within this part of the picture
    int left[4096], right[4096];                       // what has been painted on, line by line
    static constexpr u64 Lanes = 0x00FF00FF00FF00FF;    // a colour's four parts, 16 bits each
    static u64 wide(u32 v) { return (u64(v) & 0xFF00FF00u) << 24 | (v & 0x00FF00FFu); }
    static u32 thin(u64 v) { return u32(v) | u32(v >> 24); }
    static u64 between(u64 a, u64 b, u32 k) { return ((a * (256 - k) + b * k) >> 8) & Lanes; }
    // p: three corners in the picture, 1/256 pixels; s: the same in the atlas
    void triangle(const Canvas& c, const i32 (*p)[2], const float (*s)[2], const Part& q, u32 alpha) {
        const float x0 = float(p[0][0]) / 256, y0 = float(p[0][1]) / 256, x1 = float(p[1][0]) / 256 - x0, y1 = float(p[1][1]) / 256 - y0, x2 = float(p[2][0]) / 256 - x0, y2 = float(p[2][1]) / 256 - y0;
        const float det = x1 * y2 - x2 * y1;
        if (absf(det) < 1e-3f) return;
        ++painted;
        float g[2][3];
        for (int k = 0; k < 2; ++k) {
            const float b = s[1][k] - s[0][k], d = s[2][k] - s[0][k];
            g[k][0] = (b * y2 - d * y1) / det; g[k][1] = (d * x1 - b * x2) / det; g[k][2] = s[0][k] - g[k][0] * x0 - g[k][1] * y0;
        }
        int top = p[0][1], low = top;
        for (int i = 1; i < 3; ++i) { top = p[i][1] < top ? p[i][1] : top; low = p[i][1] > low ? p[i][1] : low; }
        int ya = (top + 127) >> 8, yb = (low + 127) >> 8;   // rows whose middle lies in it
        ya = ya < clip.y0 ? clip.y0 : ya; yb = yb > c.h ? c.h : yb; yb = yb > clip.y1 ? clip.y1 : yb;
        const i32 u0 = q.kx << 16, u1 = (q.kx + q.kw - 1) << 16, v0 = q.ky << 16, v1 = (q.ky + q.kh - 1) << 16;
        for (int y = ya; y < yb; ++y) {
            const i64 cy = (i64(y) << 8) + 128;
            i64 from = i64(1) << 40, to = -from;
            for (int i = 0; i < 3; ++i) {
                const i32 *a = p[i], *b = p[(i + 1) % 3];
                if (a[1] > b[1]) { const i32* o = a; a = b; b = o; }
                if (cy < a[1] || cy >= b[1]) continue;
                const i64 n = (cy - a[1]) * (b[0] - a[0]), d = b[1] - a[1];
                i64 f = n / d; if (n % d < 0) --f;     // the same for both triangles along an edge
                const i64 x = a[0] + f;
                from = x < from ? x : from; to = x > to ? x : to;
            }
            i64 xa = (from + 127) >> 8, xb = (to + 127) >> 8;
            xa = xa < clip.x0 ? clip.x0 : xa; xb = xb > c.w ? c.w : xb; xb = xb > clip.x1 ? clip.x1 : xb;
            if (xa >= xb) continue;
            const float fx = float(xa) + 0.5f, fy = float(y) + 0.5f;
            i32 u = i32((g[0][0] * fx + g[0][1] * fy + g[0][2] - 0.5f) * 65536), v = i32((g[1][0] * fx + g[1][1] * fy + g[1][2] - 0.5f) * 65536);
            const i32 du = i32(g[0][0] * 65536), dv = i32(g[1][0] * 65536);
#ifdef PROF_SPAN
            PROF_SPAN(xb - xa, du, dv);
#endif
            left[y] = int(xa) < left[y] ? int(xa) : left[y]; right[y] = int(xb) > right[y] ? int(xb) : right[y];
            u32* d = c.px + size_t(y) * c.w + xa;
            // from front to back: what is covered already is passed over
            for (u32* const e = d + (xb - xa); d < e; ++d, u += du, v += dv) {
                const u32 under = *d, have = under >> 24;
                if (have == 255) continue;
                const i32 a = u < u0 ? u0 : u > u1 ? u1 : u, b = v < v0 ? v0 : v > v1 ? v1 : v;
                const u32* t = c.tex + size_t(c.th - 1 - (b >> 16)) * c.tw + (a >> 16);      // the picture's rows go upwards
                const int next = a < u1, down = b < v1 ? -c.tw : 0;
                const u32 t0 = t[0], t1 = t[next], t2 = t[down], t3 = t[down + next];
                if (!(t0 | t1 | t2 | t3)) continue;
                const u32 ka = u32(a >> 8) & 255, kb = u32(b >> 8) & 255;
                u64 px = between(between(wide(t0), wide(t1), ka), between(wide(t2), wide(t3), ka), kb);
                if (alpha < 256) px = between(0, px, alpha);
                *d = have ? under + thin(between(px, 0, have + (have >> 7))) : thin(px);
            }
        }
    }
    const Attachment* find(int s, Str name) const {
        const Attachment* best = nullptr;
        for (int i = attachments - 1; i >= 0; --i) {   // a worn skin goes before the default one
            const Attachment& a = att[i];
            if (a.slot == s && a.worn && a.key.same(name) && (!best || a.skin > 0)) best = &a;
        }
        return best;
    }
    // One frame at time t, the skeleton's origin at (ox, oy). px gets w * h straight RGBA.
    void draw(float t, u32* px, int w, int h, float ox, float oy, float scale, const u32* tex, bool mirror = false, int layer = 3) {      // layer: 1 the first (in front), 2 the last
        
        if (layer & 1) for (size_t i = 0, n = size_t(w) * h; i < n; ++i) { px[i] = 0; }
        pose(t);
        painted = 0;
        if (layer & 1) for (int y = 0; y < h && y < 4096; ++y) left[y] = w, right[y] = 0;
        int row[MaxSlots];
        for (int i = 0; i < slots; ++i) row[i] = i;
        for (int i = orders - 1; i >= 0; --i) {
            if (t < order[i].t) continue;
            int out[MaxSlots], rest[MaxSlots], left = 0, orig = 0;
            for (int k = 0; k < slots; ++k) out[k] = -1;
            for (int k = 0; k < order[i].n; ++k) {
                const int s = order[i].pair[2 * k], to = s + order[i].pair[2 * k + 1];
                while (orig < s && orig < slots) rest[left++] = orig++;
                if (to >= 0 && to < slots && orig < slots) out[to] = orig;
                ++orig;
            }
            while (orig < slots) rest[left++] = orig++;
            for (int k = slots - 1; k >= 0; --k) if (out[k] < 0 && left) out[k] = rest[--left];
            for (int k = 0; k < slots; ++k) row[k] = out[k] < 0 ? k : out[k];
            break;
        }
        const Canvas c{px, w, h, tex, width, height};
        for (int k = slots - 1; k >= 0; --k) {
            const Slot& s = slot[row[k]];
            if (s.hidden || row[k] < from || row[k] >= until) continue;
            Str name = s.att;
            for (int i = 0; i < s.swaps; ++i) if (t >= s.swap[i].t) name = s.swap[i].name;
            const Attachment* a = name.s ? find(row[k], name) : nullptr;
            if (!a) continue;
            float alpha = float(s.color & 255) / 255, v[4];
            if (sample(s.color4, t, v)) alpha = v[3];
            if (sample(s.alpha, t, v)) alpha = v[0];
            if (!(alpha > 0)) continue;
            const Str path = a->path;
            if (a->kind == 3) {
                const Attachment* m = nullptr;
                for (int i = 0; i < attachments; ++i) if (att[i].skin == a->parent_skin && att[i].slot == row[k] && att[i].key.same(a->parent)) m = &att[i];
                a = m;
            }
            if (!a || (a->kind != 0 && a->kind != 2)) continue;
            const Part* q = nullptr;
            for (int i = 0; i < parts && !q; ++i) if (part[i].name.same(path)) q = &part[i];
            if (!q) continue;
            static constexpr float Quad[4][2] = {{-.5f, -.5f}, {-.5f, .5f}, {.5f, .5f}, {.5f, -.5f}}, Uv[8] = {0, 1, 0, 0, 1, 0, 1, 1};
            static constexpr int Two[6] = {0, 1, 2, 2, 3, 0};
            i32 at_[MaxPoints][2]; float in[MaxPoints][2];
            const int n = a->kind == 0 ? 4 : a->points;
            const float *uv = a->kind == 0 ? Uv : a->uv, rc = cosine(a->rot * (Pi / 180)), rs = sine(a->rot * (Pi / 180));
            const Affine& own = world[s.bone];
            for (int i = 0; i < n; ++i) {
                float x = 0, y = 0;
                if (a->kind == 0) {
                    const float lx = Quad[i][0] * a->w * a->sx, ly = Quad[i][1] * a->h * a->sy, qx = lx * rc - ly * rs + a->x, qy = lx * rs + ly * rc + a->y;
                    x = own.a * qx + own.b * qy + own.x; y = own.c * qx + own.d * qy + own.y;
                } else for (int j = a->first[i]; j < a->first[i + 1]; ++j) {
                    const Weight& e = a->weight[j]; const Affine& m = e.bone < 0 ? own : world[e.bone];
                    x += (m.a * e.x + m.b * e.y + m.x) * e.k; y += (m.c * e.x + m.d * e.y + m.y) * e.k;
                }
                at_[i][0] = floori((ox + (mirror ? -x : x) * scale) * 256 + 0.5f); at_[i][1] = floori((oy - y * scale) * 256 + 0.5f);
                const float pu = uv[2 * i] * float(q->ow) - float(q->left), pv = uv[2 * i + 1] * float(q->oh) - float(q->oh - q->bottom - q->h);
                in[i][0] = float(q->x) + (q->turned ? pv : pu); in[i][1] = float(q->y) + (q->turned ? float(q->w) - pu : pv);
            }
            const int corners = a->kind == 0 ? 6 : a->corners; const int* tri = a->kind == 0 ? Two : a->tri;
            const u32 strength = alpha >= 1 ? 256 : u32(alpha * 256);
            for (int i = corners - 3; i >= 0; i -= 3) {
                const i32 p[3][2] = {{at_[tri[i]][0], at_[tri[i]][1]}, {at_[tri[i + 1]][0], at_[tri[i + 1]][1]}, {at_[tri[i + 2]][0], at_[tri[i + 2]][1]}};
                const float f[3][2] = {{in[tri[i]][0], in[tri[i]][1]}, {in[tri[i + 1]][0], in[tri[i + 1]][1]}, {in[tri[i + 2]][0], in[tri[i + 2]][1]}};
                triangle(c, p, f, *q, strength);
            }
        }
        if (!(layer & 2)) return;
        for (int y = 0; y < h; ++y) for (u32 *d = px + size_t(y) * w + left[y], *const e = px + size_t(y) * w + right[y]; d < e; ++d) {      // the alpha taken out again
            const u32 v = *d, o = v >> 24;
            if (o == 0 || o == 255) continue;
            const u32 k = (255u << 16) / o, r1 = ((v & 255) * k + 32768) >> 16, g1 = ((v >> 8 & 255) * k + 32768) >> 16, b1 = ((v >> 16 & 255) * k + 32768) >> 16;
            *d = o << 24 | (b1 > 255 ? 255 : b1) << 16 | (g1 > 255 ? 255 : g1) << 8 | (r1 > 255 ? 255 : r1);
        }
    }
    static void premultiply(u32* px, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            const u32 v = px[i], a = v >> 24;
            if (a == 255) continue;
            px[i] = a << 24 | ((v >> 16 & 255) * a + 127) / 255 << 16 | ((v >> 8 & 255) * a + 127) / 255 << 8 | ((v & 255) * a + 127) / 255;
        }
    }
};
}  // namespace live
