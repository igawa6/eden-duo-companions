// SPDX-FileCopyrightText: Copyright 2026 Shimirus
// SPDX-License-Identifier: GPL-3.0-or-later

// Read-only walker for the LuaJIT 2.1.0-beta2 (64-bit, GC64) heap of the game. Every read goes through the host's
// checked read_memory; every loop is bounded.
#pragma once
#include "core/mods/dsmod_module_abi.h"
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int16_t s16;
typedef int8_t s8;
typedef int32_t s32;
typedef int64_t s64;
typedef const EdenDsmodHostApi Host;
#include <cstring>
namespace lj {
typedef u64 TV;
constexpr TV NIL = ~(TV)0;
constexpr u64 PTR = 0x7fffffffffffull;
enum { T_NIL = -1, T_FALSE = -2, T_TRUE = -3, T_STR = -5, T_FUNC = -9, T_TAB = -12, T_UD = -13, T_INT = -14 };
inline int tag(TV v) { return (int)((s64)v >> 47); }
inline u64 ptr(TV v) { return v & PTR; }
inline bool istab(TV v) { return tag(v) == T_TAB; }
inline bool isstr(TV v) { return tag(v) == T_STR; }
inline bool isnum(TV v) { return (u32)tag(v) <= (u32)T_INT; }
inline double num(TV v, double d = 0) {
    if (tag(v) == T_INT) return (s32)(u32)v;
    if (!isnum(v)) return d;
    double r;
    memcpy(&r, &v, 8);
    return r == r && r < 1e15 && r > -1e15 ? r : d;
}
inline bool truthy(TV v) { return tag(v) != T_NIL && tag(v) != T_FALSE; }
inline bool rd(Host *h, u64 a, void *o, size_t n) { return a >= 0x1000 && h->read_memory(h->userdata, a, o, n) != 0; }
template <class T> inline T get(Host *h, u64 a, T d = T()) {
    T v;
    return rd(h, a, &v, sizeof v) ? v : d;
}
inline u32 rol(u32 x, int n) { return x << n | x >> (32 - n); }
inline u32 u32at(const char *p) {
    u32 v;
    memcpy(&v, p, 4);
    return v;
}
inline u32 hash(const char *s, u32 len) {
    u32 a, b, h = len;
    if (len >= 4) {
        a = u32at(s);
        h ^= u32at(s + len - 4);
        b = u32at(s + (len >> 1) - 2);
        h ^= b;
        h -= rol(b, 14);
        b += u32at(s + (len >> 2) - 1);
    } else if (len) {
        a = (u8)s[0];
        h ^= (u8)s[len - 1];
        b = (u8)s[len >> 1];
        h ^= b;
        h -= rol(b, 14);
    } else
        return 0;
    a ^= h;
    a -= rol(h, 11);
    b ^= a;
    b -= rol(a, 25);
    h ^= b;
    h -= rol(b, 16);
    return h;
}
struct Str {
    u64 next;
    u8 marked, gct;
    u16 r;
    u32 hash, len, pad;
}; // 0x18, text follows
struct Tab {
    u64 next;
    u8 marked, gct, nomm, colo;
    u32 pad;
    u64 array, gclist, meta, node;
    u32 asize, hmask;
}; // 0x38
struct Node {
    TV v, k;
    u64 next;
};
static_assert(sizeof(Str) == 0x18 && sizeof(Tab) == 0x38 && sizeof(Node) == 0x18, "layout");
inline bool tab(Host *h, TV t, Tab &o) {
    return istab(t) && rd(h, ptr(t), &o, sizeof o) && o.gct == 11 && o.hmask < (1u << 20) && o.asize < (1u << 22) &&
           !(o.hmask & (o.hmask + 1));
}
inline bool eq(Host *h, TV k, const char *s, u32 len, u32 hs) {
    Str x;
    if (!isstr(k) || !rd(h, ptr(k), &x, sizeof x) || x.len != len || x.hash != hs) return false;
    char b[64];
    for (u32 i = 0; i < len; i += 64) {
        u32 n = len - i < 64 ? len - i : 64;
        if (!rd(h, ptr(k) + 0x18 + i, b, n) || memcmp(b, s + i, n)) return false;
    }
    return true;
}
inline TV gets(Host *h, TV t, const char *s) {
    Tab o;
    if (!tab(h, t, o)) return NIL;
    u32 len = (u32)strlen(s), hs = hash(s, len);
    u64 n = o.node + (u64)(hs & o.hmask) * 0x18;
    for (int i = 0; i < 256 && n; i++) {
        Node d;
        if (!rd(h, n, &d, sizeof d)) return NIL;
        if (eq(h, d.k, s, len, hs)) return d.v;
        n = d.next;
    }
    return NIL;
}
inline TV path(Host *h, TV t, const char *a, const char *b, const char *c = nullptr) {
    t = gets(h, gets(h, t, a), b);
    return c ? gets(h, t, c) : t;
}
inline u32 text(Host *h, TV v, char *o, u32 cap) {
    o[0] = 0;
    Str x;
    if (!isstr(v) || !rd(h, ptr(v), &x, sizeof x)) return 0;
    u32 n = x.len < cap - 1 ? x.len : cap - 1;
    while (n < x.len && n) {
        u8 c = get<u8>(h, ptr(v) + 0x18 + n);
        if ((c & 0xC0) != 0x80) break;
        n--;
    }
    if (n && !rd(h, ptr(v) + 0x18, o, n)) n = 0;
    o[n] = 0;
    return n;
}
// A class property the game keeps in obj._[key][1] instead of obj[key].
inline TV first(Host *h, TV t) {
    Tab o;
    if (!tab(h, t, o)) return NIL;
    return o.asize > 1 ? get<TV>(h, o.array + 8, NIL) : NIL;
}
inline TV geto(Host *h, TV t, const char *s) {
    TV v = gets(h, t, s);
    if (tag(v) != T_NIL) return v;
    TV u = gets(h, t, "_");
    return istab(u) ? first(h, gets(h, u, s)) : NIL;
}
// Walk of the non-nil pairs, array part first. `at` can be kept between calls while the table address and sizes stay
// the same.
struct It {
    Host *h;
    Tab t{};
    bool ok;
    u64 at;
    u64 end;
    Node buf[32];
    TV arr[32];
    u64 b0 = ~0ull;
    bool barr = false;
    It(Host *h_, TV v, u64 from = 0) : h(h_), at(from) {
        ok = tab(h, v, t);
        end = ok ? (u64)t.asize + t.hmask + 1 : 0;
    }
    bool next(TV &k, TV &v) {
        while (ok && at < end) {
            u64 i = at++;
            if (i < t.asize) {
                u64 c = i & ~31ull;
                if (b0 != c || !barr) {
                    u64 n = t.asize - c < 32 ? t.asize - c : 32;
                    if (!rd(h, t.array + c * 8, arr, n * 8)) return ok = false;
                    b0 = c;
                    barr = true;
                }
                v = arr[i - c];
                if (tag(v) == T_NIL) continue;
                k = ((u64)(u32)T_INT << 47) | (u32)i;
                return true;
            }
            u64 j = i - t.asize, c = j & ~31ull;
            if (b0 != c || barr) {
                u64 n = (u64)t.hmask + 1 - c;
                if (n > 32) n = 32;
                if (!rd(h, t.node + c * 0x18, buf, n * 0x18)) return ok = false;
                b0 = c;
                barr = false;
            }
            v = buf[j - c].v;
            k = buf[j - c].k;
            if (tag(v) == T_NIL || tag(k) == T_NIL) continue;
            return true;
        }
        return false;
    }
};
// Upvalue `i` of a Lua function (closed or open).
inline TV upv(Host *h, TV f, int i) {
    if (tag(f) != T_FUNC) return NIL;
    u8 hd[2];
    if (!rd(h, ptr(f) + 0xA, hd, 2) || hd[0] != 0 || i >= hd[1]) return NIL;
    u64 uv = get<u64>(h, ptr(f) + 0x28 + 8 * i);
    u64 p = uv ? get<u64>(h, uv + 0x20) : 0;
    return p ? get<TV>(h, p, NIL) : NIL;
}
} // namespace lj
