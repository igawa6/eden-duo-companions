// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
// Runtime game data for the Rescue Team DX module: names, camps, spawn tables and floor items,
// read from the player's own romfs (Data/StreamingAssets/native_data). The package ships only
// ids and text-label hashes (data_recipe.h).
#include "rtdx_db.h"

#include "rtdx_data_recipe.h"

#ifdef DBG
int printf(const char*, ...);
#define dbg_printf printf
#endif
#define ND "Data/StreamingAssets/native_data/"

Db g_db;

// ---------------------------------------------------------------- small helpers
static u32 rd32le(const u8* p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static u16 rd16le(const u8* p) { return (u16)(p[0] | p[1] << 8); }
static u64 rd64le(const u8* p) { return (u64)rd32le(p) | (u64)rd32le(p + 4) << 32; }
static int s_eq(const char* a, const char* b) {
    if (!a || !b) return 0;
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
static u64 fnv(const u8* p, u64 n) {
    u64 h = 0xcbf29ce484222325ull;
    for (u64 i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}

static size_t nd_read(const EdenDsmodHostApi* h, const char* rel, u64 off, void* out, size_t n) {
    char path[128];
    u32 k = 0;
    for (const char* s = ND; *s; s++) path[k++] = *s;
    for (const char* s = rel; *s && k < sizeof(path) - 1; s++) path[k++] = *s;
    path[k] = 0;
    return h->read_romfs(h->userdata, path, off, out, n);
}
// Reads a whole file into buf; returns its size, or 0.
static u32 nd_load(const EdenDsmodHostApi* h, const char* rel, u8* buf, u32 cap) {
    size_t n = nd_read(h, rel, 0, 0, 0);
    if (n == 0 || n > cap) return 0;
    return nd_read(h, rel, 0, buf, n) == n ? (u32)n : 0;
}

// ---------------------------------------------------------------- string pool
static char g_pool[512 * 1024];
static u32 g_pool_n;
static const char* pool_add(const char* s, u32 n) {
    if (g_pool_n + n + 1 > sizeof(g_pool)) return 0;
    char* d = g_pool + g_pool_n;
    for (u32 i = 0; i < n; i++) d[i] = s[i];
    d[n] = 0;
    g_pool_n += n + 1;
    return d;
}

// ---------------------------------------------------------------- messages (FARC of SIR0 tables)
static u8 g_msg[2 * 1024 * 1024 + 65536];
static u32 g_msg_n;
typedef struct { u32 hash, seq, at, end; } MsgRef;
static MsgRef g_ref[65536];
static u32 g_nref;

static int msg_index(void) {
    const u8* d = g_msg;
    if (g_msg_n < 0x40 || d[0] != 'F' || d[1] != 'A' || d[2] != 'R' || d[3] != 'C') return 0;
    u32 n = rd32le(d + 0x20), tbl = rd32le(d + 0x28), base = rd32le(d + 0x2c), seq = 0;
    g_nref = 0;
    for (u32 i = 0; i < n; i++) {
        if (tbl + i * 16 + 16 > g_msg_n) return 0;
        u32 off = base + rd32le(d + tbl + i * 16 + 8), ln = rd32le(d + tbl + i * 16 + 12);
        if (off > g_msg_n || ln > g_msg_n - off || ln < 16) return 0;
        const u8* s = d + off;
        u64 ch = rd64le(s + 8);
        if (ch + 16 > ln) return 0;
        u32 cnt = rd32le(s + ch);
        u64 ptr = rd64le(s + ch + 8);
        if (ptr > ln || cnt > (ln - ptr) / 16) return 0;
        for (u32 j = 0; j < cnt; j++) {
            const u8* e = s + ptr + j * 16;
            u64 sp = rd64le(e);
            if (sp >= ln || g_nref >= sizeof(g_ref) / sizeof(g_ref[0])) return 0;
            u32 end = (u32)sp;
            while (end + 1 < ln && (s[end] | s[end + 1])) end += 2;
            g_ref[g_nref++] = (MsgRef){rd32le(e + 8), seq++, off + (u32)sp, off + end};
        }
    }
    // shell sort by (hash, seq): the first table entry for a hash wins, as in the game's lookup
    static const u32 gaps[] = {10501, 4071, 1750, 701, 301, 132, 57, 23, 10, 4, 1};
    for (u32 g = 0; g < sizeof(gaps) / sizeof(gaps[0]); g++) {
        u32 gap = gaps[g];
        for (u32 i = gap; i < g_nref; i++) {
            MsgRef t = g_ref[i];
            u32 j = i;
            while (j >= gap && (g_ref[j - gap].hash > t.hash ||
                                (g_ref[j - gap].hash == t.hash && g_ref[j - gap].seq > t.seq))) {
                g_ref[j] = g_ref[j - gap];
                j -= gap;
            }
            g_ref[j] = t;
        }
    }
    return 1;
}

// UTF-16LE text for a label hash, as UTF-8 in the pool (plus an optional ASCII suffix).
static const char* msg_text(u32 hash, const char* suffix) {
    u32 lo = 0, hi = g_nref;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        if (g_ref[mid].hash < hash) lo = mid + 1; else hi = mid;
    }
    if (lo >= g_nref || g_ref[lo].hash != hash) return 0;
    char buf[256];
    u32 k = 0;
    for (u32 p = g_ref[lo].at; p + 1 < g_ref[lo].end + 1 && p + 1 < g_msg_n; p += 2) {
        u32 c = g_msg[p] | g_msg[p + 1] << 8;
        if (!c) break;
        if (c >= 0xD800 && c < 0xE000) c = '?';
        if (k + 4 >= sizeof(buf)) break;
        if (c < 0x80) buf[k++] = (char)c;
        else if (c < 0x800) { buf[k++] = (char)(0xC0 | c >> 6); buf[k++] = (char)(0x80 | (c & 63)); }
        else { buf[k++] = (char)(0xE0 | c >> 12); buf[k++] = (char)(0x80 | (c >> 6 & 63)); buf[k++] = (char)(0x80 | (c & 63)); }
    }
    if (k == 0) return 0;
    for (const char* s = suffix; s && *s && k + 1 < sizeof(buf); s++) buf[k++] = *s;
    return pool_add(buf, k);
}

// ---------------------------------------------------------------- Gyu0 (Spike Chunsoft LZ)
static int gyu0(const u8* src, u32 n, u8* dst, u32 cap, u32* out_len) {
    if (n < 8) return 0;
    u32 len = rd32le(src + 4), di = 8, o = 0;
    if (len > cap) return 0;
    for (u32 i = 0; i < len; i++) dst[i] = 0;
    for (;;) {
        if (di >= n) return 0;
        u32 cur = src[di++];
        if (cur < 0x80) {
            if (di >= n) return 0;
            u32 nxt = src[di++];
            if (cur == 0x7F && nxt == 0xFF) { *out_len = len; return 1; }
            u32 off = 0x400 - ((cur & 3) * 0x100 + nxt), cnt = (cur >> 2) + 2;
            if (off > o || o + cnt > len || o - off + cnt > len) return 0;
            u8 tmp[40];
            for (u32 k = 0; k < cnt; k++) tmp[k] = dst[o - off + k];
            for (u32 k = 0; k < cnt; k++) dst[o + k] = tmp[k];
            o += cnt;
            continue;
        }
        u32 op = (cur >> 5) - 4, arg = cur & 0x1F;
        if (op == 0) {
            u32 cnt = arg + 1;
            if (di + cnt > n || o + cnt > len) return 0;
            for (u32 k = 0; k < cnt; k++) dst[o++] = src[di++];
        } else if (op == 1) {
            if (di >= n) return 0;
            u8 sep = src[di++];
            u32 cnt = arg + 2;
            if (di + cnt > n || o + cnt * 2 > len) return 0;
            for (u32 k = 0; k < cnt; k++) { dst[o++] = sep; dst[o++] = src[di++]; }
        } else if (op == 2) {
            if (di >= n) return 0;
            u8 fill = src[di++];
            u32 cnt = arg + 2;
            if (o + cnt > len) return 0;
            for (u32 k = 0; k < cnt; k++) dst[o++] = fill;
        } else {
            u32 cnt;
            if (arg < 0x1F) cnt = arg + 1;
            else { if (di >= n) return 0; cnt = 0x20 + src[di++]; }
            if (o + cnt > len) return 0;
            o += cnt;
        }
    }
}

// ---------------------------------------------------------------- base tables
static u8 g_pdi[256 * 1024], g_hab[8192], g_camp[32768], g_ddi[8192], g_idi[80000];
static u8 g_evo[40960];
static u32 g_evo_n;
static u32 g_pdi_n, g_hab_n, g_camp_n, g_ddi_n, g_idi_n;
static u8 g_bent[1024], g_ient[1024], g_iarr[300 * 1024];
static u32 g_bent_n, g_ient_n, g_iarr_n;

static int check_pins(const EdenDsmodHostApi* h) {
    static u8 tmp[300 * 1024];
    for (u32 i = 0; i < sizeof(kRFile) / sizeof(kRFile[0]); i++) {
        const u8* p;
        u32 n;
        if (s_eq(kRFile[i].path, "message_us.bin")) { p = g_msg; n = g_msg_n; }
        else { n = nd_load(h, kRFile[i].path, tmp, sizeof(tmp)); p = tmp; }
        if (!n || fnv(p, n) != kRFile[i].fnv) return 0;
    }
    return 1;
}

static void sort_camps(void) {
    for (int i = 1; i < g_db.ncamp; i++) {
        DbCamp t = g_db.camp[i];
        int j = i;
        while (j > 0 && (g_db.camp[j - 1].sort > t.sort || (g_db.camp[j - 1].sort == t.sort && g_db.camp[j - 1].id > t.id))) {
            g_db.camp[j] = g_db.camp[j - 1];
            j--;
        }
        g_db.camp[j] = t;
    }
}

const char* db_item_name(u32 idx);
static const char* item_name(u32 idx) {
    static const char* cache[sizeof(kRItem) / sizeof(kRItem[0])];
    static u8 tried[sizeof(kRItem) / sizeof(kRItem[0])];
    u32 lo = 0, hi = sizeof(kRItem) / sizeof(kRItem[0]);
    while (lo < hi) { u32 mid = (lo + hi) / 2; if (kRItem[mid].idx < idx) lo = mid + 1; else hi = mid; }
    if (lo >= sizeof(kRItem) / sizeof(kRItem[0]) || kRItem[lo].idx != idx) return 0;
    if (!tried[lo]) { tried[lo] = 1; cache[lo] = msg_text(kRItem[lo].name, 0); }
    return cache[lo];
}

// pokemon_evolution.bin is a SIR0: sub-header -> (entries offset, count); 16-byte entry per
// species -> (branches offset, branch count); 20-byte branch (target, item, item count, level, flags).
int db_evo(int ci, DbEvo* out, int max) {
    if (ci <= 0 || g_evo_n < 0x20 || g_evo[0] != 'S' || g_evo[1] != 'I' || g_evo[2] != 'R' || g_evo[3] != '0') return 0;
    u64 sub = rd64le(g_evo + 8);
    if (sub + 16 > g_evo_n) return 0;
    u64 idx = rd64le(g_evo + sub), cnt = rd64le(g_evo + sub + 8);
    if ((u64)ci >= cnt || idx + (u64)(ci + 1) * 16 > g_evo_n) return 0;
    const u8* e = g_evo + idx + (u64)ci * 16;
    u64 off = rd64le(e);
    u32 bc = rd32le(e + 8);
    int n = 0;
    for (u32 b = 0; b < bc && n < max; b++) {
        if (off + (u64)(b + 1) * 20 > g_evo_n) break;
        const u8* p = g_evo + off + (u64)b * 20;
        u32 to = rd16le(p + 4);
        if (!to || to >= DB_MAXCI || !g_db.mon[to].name) continue;
        DbEvo* o = &out[n++];
        o->to = (u16)to;
        o->flags = p[0x11] & 3;
        o->lv = p[0x10];
        o->count = (u8)rd16le(p + 8);
        o->item = (o->flags & 2) ? item_name(rd16le(p + 6)) : 0;
    }
    return n;
}

int db_levelup(int ci, u16* move, u8* level) {
    if (ci <= 0 || (u32)(ci + 1) * 0xE0 > g_pdi_n) return 0;
    const u8* e = g_pdi + ci * 0xE0;
    int n = 0;
    for (int i = 0; i < 26; i++) {
        u16 mv = rd16le(e + 0x10 + i * 2);
        if (!mv || mv >= 800) continue;
        move[n] = mv;
        level[n++] = e[0x44 + i];
    }
    return n;
}

static int load_base(const EdenDsmodHostApi* h) {
    g_msg_n = nd_load(h, "message_us.bin", g_msg, sizeof(g_msg));
    if (!g_msg_n) return 1;
    if (!check_pins(h)) return 2;
    if (!msg_index()) return 3;
    g_pdi_n = nd_load(h, "pokemon/pokemon_data_info.bin", g_pdi, sizeof(g_pdi));
    g_hab_n = nd_load(h, "camp/camp_habitat.bin", g_hab, sizeof(g_hab));
    g_camp_n = nd_load(h, "camp/camp.bin", g_camp, sizeof(g_camp));
    g_ddi_n = nd_load(h, "dungeon/dungeon_data_info.bin", g_ddi, sizeof(g_ddi));
    g_idi_n = nd_load(h, "item_data_info.bin", g_idi, sizeof(g_idi));
    g_evo_n = nd_load(h, "pokemon_evolution.bin", g_evo, sizeof(g_evo));  // optional: no branches without it
    g_bent_n = nd_load(h, "dungeon/dungeon_balance.ent", g_bent, sizeof(g_bent));
    g_ient_n = nd_load(h, "dungeon/item_arrange.ent", g_ient, sizeof(g_ient));
    g_iarr_n = nd_load(h, "dungeon/item_arrange.bin", g_iarr, sizeof(g_iarr));
    if (!g_pdi_n || !g_hab_n || !g_camp_n || !g_ddi_n || !g_idi_n || !g_bent_n || !g_ient_n || !g_iarr_n) return 4;
    // species
    for (u32 i = 0; i < sizeof(kRMon) / sizeof(kRMon[0]); i++) {
        u32 ci = kRMon[i].ci;
        if (ci >= DB_MAXCI || (ci + 1) * 0xE0 > g_pdi_n) continue;
        DbMon* m = &g_db.mon[ci];
        m->name = msg_text(kRMon[i].name, kRMon[i].suffix);
        if (!m->name) continue;
        const u8* e = g_pdi + ci * 0xE0;
        m->dex = (s16)rd16le(e + 0x64);
        m->t1 = e[0x93];
        m->t2 = e[0x94];
        s32 c = ci * 4 + 4 <= g_hab_n ? (s32)rd32le(g_hab + ci * 4) : -1;
        m->camp = (s16)(c >= 0 && c < DB_NCAMP ? c : -1);
        m->tex = kRMon[i].tex;
        m->evfrom = (s16)rd16le(e + 0x82);
        for (int k = 0; k < 6; k++) {
            m->st[k] = (s16)rd16le(e + 0x74 + k * 2);
            if (m->st[k] > g_db.stat_max[k != 0]) g_db.stat_max[k != 0] = m->st[k];
        }
    }
    for (u32 i = 0; i < sizeof(kRWaza) / sizeof(kRWaza[0]); i++)
        if (kRWaza[i].idx < 800) g_db.waza[kRWaza[i].idx] = msg_text(kRWaza[i].name, 0);
    for (u32 t = 0; t < sizeof(kTypeName) / sizeof(kTypeName[0]) && t < 32; t++)
    {
        g_db.type_name[t] = kTypeName[t] ? msg_text(kTypeName[t], 0) : 0;
        g_db.type_key[t] = kTypeKey[t];
    }
    // camps
    g_db.ncamp = 0;
    for (u32 i = 0; i < sizeof(kRCamp) / sizeof(kRCamp[0]); i++) {
        u32 v = kRCamp[i].id;
        if ((v + 1) * 0x114 > g_camp_n) return 5;
        const u8* e = g_camp + v * 0x114;
        DbCamp* c = &g_db.camp[g_db.ncamp++];
        c->id = (u16)v;
        c->name = msg_text(kRCamp[i].name, 0);
        c->theme = kRCamp[i].theme;
        c->price = (s32)rd32le(e + 0x84);
        c->sort = (s32)rd32le(e + 0x8c);
        c->legendary = (s16)rd16le(e + 0x82);
        u32 k = 0;
        for (; k < sizeof(c->bg) - 1 && e[0x94 + k] && e[0x94 + k] != '.'; k++) {
            u8 ch = e[0x94 + k];
            c->bg[k] = (char)(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
        }
        c->bg[k] = 0;
        for (k = 0; k < sizeof(c->unlock) - 1 && e[0x42 + k]; k++) c->unlock[k] = (char)e[0x42 + k];
        c->unlock[k] = 0;
        c->nres = 0;
        for (u32 ci = 1; ci < DB_MAXCI; ci++) {
            const DbMon* m = &g_db.mon[ci];
            if (!m->name || m->camp != (s32)v) continue;
            int seen = 0;
            for (u32 r = 0; r < c->nres; r++) if (s_eq(g_db.mon[c->res[r]].name, m->name)) seen = 1;
            if (!seen && c->nres < DB_MAXRES) c->res[c->nres++] = (u16)ci;
        }
        if (!c->name || !c->nres) return 6;
    }
    sort_camps();
    // dungeons
    g_db.ndng = 0;
    for (u32 i = 0; i < sizeof(kRDng) / sizeof(kRDng[0]) && g_db.ndng < DB_MAXDNG; i++) {
        u32 v = kRDng[i].id;
        if ((v + 1) * 0x1c > g_ddi_n) return 7;
        const u8* e = g_ddi + v * 0x1c;
        DbDng* d = &g_db.dng[g_db.ndng++];
        d->id = (u16)v;
        d->name = msg_text(kRDng[i].name, 0);
        d->theme = kRDng[i].theme;
        d->sort = (s32)rd32le(e + 0xc);
        d->up = (u8)(rd32le(e) & 1);  // dungeon feature bit 0: 0 = BxxF, 1 = xxF
        d->balance = e[0x12];
        d->max_team = e[0x15];
        d->parsed = 0;
        if (!d->name) return 8;
    }
    for (int i = 1; i < g_db.ndng; i++) {  // insertion sort: (sort, id)
        static DbDng t;
        t = g_db.dng[i];
        int j = i;
        while (j > 0 && (g_db.dng[j - 1].sort > t.sort || (g_db.dng[j - 1].sort == t.sort && g_db.dng[j - 1].id > t.id))) {
            g_db.dng[j] = g_db.dng[j - 1];
            j--;
        }
        g_db.dng[j] = t;
    }
    return 0;
}

// ---------------------------------------------------------------- dungeon tables
static u8 g_bcomp[600 * 1024], g_bbuf[2 * 1024 * 1024 + 4096], g_ibuf[64 * 1024];

static void fl_set(Floors* f, u32 k) { if (k >= 1 && k <= 64) f->lo |= 1ull << (k - 1); else if (k <= 128) f->hi |= 1ull << (k - 65); }
static int fl_has(const Floors* f, u32 k) { return k >= 1 && k <= 64 ? (int)(f->lo >> (k - 1) & 1) : k <= 128 ? (int)(f->hi >> (k - 65) & 1) : 0; }
static u32 fl_min(const Floors* f) { for (u32 k = 1; k <= 128; k++) if (fl_has(f, k)) return k; return 999; }

typedef struct { const char* name; Floors fl; double pct; } TmpItem;

int db_parse_dungeon(const EdenDsmodHostApi* h, DbDng* d) {
    d->parsed = 2;
    d->nrows = d->nitems = 0;
    d->nboss = 0;
    d->kecleon = 0;
    u32 b = d->balance;
    if ((b + 2) * 4 > g_bent_n) return 0;
    u32 o0 = rd32le(g_bent + b * 4), o1 = rd32le(g_bent + b * 4 + 4);
    if (o1 <= o0 || o1 - o0 > sizeof(g_bcomp)) return 0;
    if (nd_read(h, "dungeon/dungeon_balance.bin", o0, g_bcomp, o1 - o0) != o1 - o0) return 0;
    u32 blen;
    if (!gyu0(g_bcomp, o1 - o0, g_bbuf, sizeof(g_bbuf), &blen)) return 0;
    const u8* buf = g_bbuf;
    u32 sub = rd32le(buf + 8);
    if (sub + 32 > blen) return 0;
    u64 oh = rd64le(buf + sub), ow = rd64le(buf + sub + 8), o3 = rd64le(buf + sub + 16);
    if (oh > ow || ow > blen || o3 > blen) return 0;
    u32 nrec = (u32)((ow - oh) / 98);
    // floors: count up to @END, boss floors
    u32 nf = 0;
    for (u32 i = 0; i < nrec; i++) {
        const u8* f = buf + oh + i * 98;
        s16 idx = (s16)rd16le(f);
        const u8* ev = f + 4;
        if (ev[0] == '@' && ev[1] == 'E' && ev[2] == 'N' && ev[3] == 'D' && ev[4] == 0) { nf = (u32)idx - 1; break; }
    }
    if (nf == 0 || nf > 128) return 0;
    for (u32 i = 0; i < nrec && d->nboss < 8; i++) {
        const u8* f = buf + oh + i * 98;
        const u8* ev = f + 4;
        if (ev[0] == '@' && ev[1] == 'B' && ev[2] == 'O' && ev[3] == 'S' && ev[4] == 'S') d->boss[d->nboss++] = (u8)rd16le(f);
    }
    d->floors = (u8)nf;
    // item sets for this dungeon
    u32 nsets = 0;
    static u64 set_at[256];
    if ((b + 2) * 4 <= g_ient_n) {
        u32 i0 = rd32le(g_ient + b * 4), i1 = rd32le(g_ient + b * 4 + 4);
        u32 ilen;
        if (i1 > i0 && i1 <= g_iarr_n && gyu0(g_iarr + i0, i1 - i0, g_ibuf, sizeof(g_ibuf), &ilen)) {
            u32 isub = rd32le(g_ibuf + 8);
            if (isub + 8 <= ilen) {
                u64 n = rd64le(g_ibuf + isub);
                for (u64 i = 0; i < n && i < 256 && isub + (i + 2) * 8 <= ilen; i++) set_at[nsets++] = rd64le(g_ibuf + isub + (i + 1) * 8);
            }
        }
    }
    // wild table
    const u8* w = 0;
    u32 wlen = 0, wsub = 0, cnt = 0, fc = 0;
    if (o3 > ow) {
        w = buf + ow;
        wlen = (u32)(o3 - ow);
        wsub = rd32le(w + 8);
        if (wsub + 0x18 > wlen) return 0;
        cnt = rd32le(w + wsub);
        fc = rd32le(w + wsub + 0x10);
    }
    const char* kecleon_name = g_db.mon[CI_KECLEON].name;
    static TmpItem items[512];
    u32 nitems = 0;
    for (u32 k = 1; k <= nf; k++) {
        const u8* hdr = 0;
        for (u32 i = 0; i < nrec; i++)
            if ((s16)rd16le(buf + oh + i * 98) == (s16)k) { hdr = buf + oh + i * 98; break; }
        if (hdr && hdr[0x48]) d->kecleon = 1;
        // spawns
        if (w && k - 1 < fc) {
            u64 p = rd64le(w + wsub + 0x18 + (k - 1) * 8);
            const char* seen[64];
            u32 nseen = 0;
            for (u32 j = 0; j < cnt; j++) {
                if (p + (j + 1) * 16 > wlen) return 0;
                const u8* e = w + p + j * 16;
                s16 poke = (s16)rd16le(e);
                u8 spawn = e[2], lv = e[0x0A];
                if (!spawn || poke <= 0 || poke >= DB_MAXCI) continue;
                const DbMon* m = &g_db.mon[poke];
                if (!m->name || s_eq(m->name, "Outlaw Level")) continue;
                if (lv == 66 && s_eq(m->name, kecleon_name)) continue;
                int dup = 0;
                for (u32 s = 0; s < nseen; s++) if (s_eq(seen[s], m->name)) dup = 1;
                if (dup) continue;
                if (nseen < 64) seen[nseen++] = m->name;
                DbRow* r = 0;
                for (u32 q = 0; q < d->nrows; q++) if (d->rows[q].ci == (u16)poke) r = &d->rows[q];
                if (!r) {
                    if (d->nrows >= DB_MAXROWS) continue;
                    r = &d->rows[d->nrows++];
                    r->ci = (u16)poke;
                    r->fl.lo = r->fl.hi = 0;
                    r->lvmin = 255;
                    r->lvmax = 0;
                }
                fl_set(&r->fl, k);
                if (lv < r->lvmin) r->lvmin = lv;
                if (lv > r->lvmax) r->lvmax = lv;
            }
        }
        // floor items
#ifdef DBG
        if (k==1) dbg_printf("dng %d bal %d nsets %u set %d\n", d->id, b, nsets, hdr?hdr[0x3A]:-1);
#endif
        if (hdr && hdr[0x3A] < nsets) {
            u64 sp = set_at[hdr[0x3A]];
            if (sp + 0x24 > sizeof(g_ibuf)) continue;
            const u8* s = g_ibuf + sp;
            u32 kinds[18], ktot = 0;
            for (int q = 0; q < 18; q++) { kinds[q] = rd16le(s + q * 2); ktot += kinds[q]; }
            if (!ktot) ktot = 1;
            // group totals by item kind
            u32 ktotal[256];
            for (int q = 0; q < 256; q++) ktotal[q] = 0;
            u32 nent = 0;
            while (sp + 0x24 + 8 * (nent + 1) <= sizeof(g_ibuf) && rd16le(s + 0x24 + 8 * nent) != 0xFFFF && nent < 2000) {
                u32 idx = rd16le(s + 0x24 + 8 * nent), wt = rd16le(s + 0x24 + 8 * nent + 2);
                u32 kd = (idx + 1) * 0x64 <= g_idi_n ? g_idi[idx * 0x64 + 0x16] : 0;
                if (wt) ktotal[kd] += wt;
                nent++;
            }
            for (u32 j = 0; j < nent; j++) {
                u32 idx = rd16le(s + 0x24 + 8 * j), wt = rd16le(s + 0x24 + 8 * j + 2);
                if (!wt) continue;
                u32 kd = (idx + 1) * 0x64 <= g_idi_n ? g_idi[idx * 0x64 + 0x16] : 0;
                double pr = kd < 18 ? (double)kinds[kd] / ktot * wt / ktotal[kd] : 0.0;
                if (pr <= 0) continue;
                const char* nm = 0;
                u32 lo = 0, hi = sizeof(kRItem) / sizeof(kRItem[0]);
                while (lo < hi) { u32 mid = (lo + hi) / 2; if (kRItem[mid].idx < idx) lo = mid + 1; else hi = mid; }
                if (lo < sizeof(kRItem) / sizeof(kRItem[0]) && kRItem[lo].idx == idx) {
                    static const char* cache[sizeof(kRItem) / sizeof(kRItem[0])];
                    static u8 tried[sizeof(kRItem) / sizeof(kRItem[0])];
                    if (!tried[lo]) { tried[lo] = 1; cache[lo] = msg_text(kRItem[lo].name, 0); }
                    nm = cache[lo];
                }
                if (!nm || s_eq(nm, "Poké")) continue;
                double pct = pr * 100.0;
                TmpItem* it = 0;
                for (u32 q = 0; q < nitems; q++) if (s_eq(items[q].name, nm)) { it = &items[q]; break; }
                if (!it) {
                    if (nitems >= 512) continue;
                    it = &items[nitems++];
                    it->name = nm;
                    it->fl.lo = it->fl.hi = 0;
                    it->pct = 0;
                }
                fl_set(&it->fl, k);
                // the reference rounds each floor's chance to 0.1 before taking the maximum
                double r = (double)(s64)(pct * 10.0 + 0.5) / 10.0;
                if (r > it->pct) it->pct = r;
            }
        }
    }
    // rows: by first floor, then Pokédex number (stable)
    for (u32 i = 1; i < d->nrows; i++) {
        DbRow t = d->rows[i];
        u32 j = i, tf = fl_min(&t.fl);
        while (j > 0) {
            u32 pf = fl_min(&d->rows[j - 1].fl);
            if (pf < tf || (pf == tf && g_db.mon[d->rows[j - 1].ci].dex <= g_db.mon[t.ci].dex)) break;
            d->rows[j] = d->rows[j - 1];
            j--;
        }
        d->rows[j] = t;
    }
    // items: most likely first (stable), keep the first DB_MAXITEMS
    for (u32 i = 1; i < nitems; i++) {
        TmpItem t = items[i];
        u32 j = i;
        while (j > 0 && items[j - 1].pct < t.pct) { items[j] = items[j - 1]; j--; }
        items[j] = t;
    }
    for (u32 i = 0; i < nitems && i < DB_MAXITEMS; i++) {
        d->items[i].name = items[i].name;
        d->items[i].fl = items[i].fl;
        d->items[i].pct10 = (u16)(items[i].pct * 10.0 + 0.5);
    }
    d->nitems = (u16)(nitems < DB_MAXITEMS ? nitems : DB_MAXITEMS);
    d->parsed = 1;
    return 1;
}


// ---------------------------------------------------------------- Wonder Mail
// wonder_mail.bin: 74 records of 32 bytes at 0x12a0: [ptr to the 8-char UTF-16 code] [ptr to "MAIL_PRESENT_NNN"]
// [low u32 = title label hash, high u32 != 0 for the special-request mails] [mail number].
// reward.bin: 48-byte rows indexed by mail number: three item ids, then quantity at 3 + 2k.
DbMail g_mail[DB_NMAIL];
int g_nmail;
static u8 g_wmb[8192], g_rwb[16384];

static void cat_s(char* b, u32* k, u32 cap, const char* s) { while (s && *s && *k + 1 < cap) b[(*k)++] = *s++; b[*k] = 0; }
static void cat_i(char* b, u32* k, u32 cap, u32 v) {
    char t[12]; int n = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n && *k + 1 < cap) b[(*k)++] = t[--n];
    b[*k] = 0;
}

static int mail_load(const EdenDsmodHostApi* h) {
    g_nmail = 0;
    u32 wn = nd_load(h, "wonder_mail.bin", g_wmb, sizeof(g_wmb)), rn = nd_load(h, "reward.bin", g_rwb, sizeof(g_rwb));
    if (!wn || !rn) return 1;
    static const char pre[] = "MAIL_PRESENT_";
    for (u32 k = 0; k < DB_NMAIL; k++) {
        u32 o = 0x12a0 + k * 32;
        if (o + 32 > wn) return 2;
        u64 cp = rd64le(g_wmb + o), ip = rd64le(g_wmb + o + 8), f = rd64le(g_wmb + o + 16), num = rd64le(g_wmb + o + 24);
        if (cp + 16 > wn || ip + 26 > wn || num < 1 || num > 255 || (num + 1) * 48 > rn) return 3;
        for (u32 i = 0; pre[i]; i++) if (g_wmb[ip + i * 2] != (u8)pre[i] || g_wmb[ip + i * 2 + 1]) return 4;
        DbMail* m = &g_mail[k];
        m->num = (u8)num;
        m->nrw = 0;
        m->special = (f >> 32) != 0;
        for (u32 i = 0; i < 8; i++) {
            u32 c = rd16le(g_wmb + cp + i * 2);
            m->code[i] = (char)(c > 32 && c < 127 ? c : '?');
        }
        m->code[8] = 0;
        m->title = msg_text((u32)f, 0);
        char buf[200];
        u32 n = 0;
        buf[0] = 0;
        if (!m->special) {
            const u8* r = g_rwb + num * 48;
            for (u32 j = 0; j < 3; j++) {
                u32 id = rd32le(r + j * 4), q = rd32le(r + (3 + 2 * j) * 4);
                if (!id || !q) continue;
                const char* nmx = item_name(id);
                if (!nmx) continue;
                if (m->nrw < 3) { m->rid[m->nrw] = id; m->rq[m->nrw] = (u16)(q > 65535 ? 65535 : q); m->nrw++; }
                if (n) cat_s(buf, &n, sizeof(buf), ", ");
                cat_s(buf, &n, sizeof(buf), nmx);
                cat_s(buf, &n, sizeof(buf), " x");
                cat_i(buf, &n, sizeof(buf), q);
            }
        }
        m->reward = pool_add(buf, n);
    }
    for (int i = 1; i < DB_NMAIL; i++) {  // by mail number
        DbMail t = g_mail[i];
        int j = i;
        while (j > 0 && g_mail[j - 1].num > t.num) { g_mail[j] = g_mail[j - 1]; j--; }
        g_mail[j] = t;
    }
    g_nmail = DB_NMAIL;
    return 0;
}

void db_step(const EdenDsmodHostApi* h) {
    if (g_db.err) return;
    if (g_db.stage == 0) {
        int r = load_base(h);
        if (r) { g_db.err = r; return; }
        g_db.stage = 1;
        g_db.next_parse = 0;
        mail_load(h);  // optional page: a failure just leaves it empty
        return;
    }
    if (g_db.stage == 1) {
        if (g_db.next_parse < g_db.ndng) {
            DbDng* d = &g_db.dng[g_db.next_parse++];
            if (!d->parsed) db_parse_dungeon(h, d);
        }
        if (g_db.next_parse >= g_db.ndng) g_db.stage = 2;
    }
}

void floors_text(const Floors* f, char* out, u32 cap, int up) {
    u32 k = 0, parts = 0;
    out[0] = 0;
    for (u32 a = 1; a <= 128; a++) {
        if (!fl_has(f, a)) continue;
        u32 b = a;
        while (b + 1 <= 128 && fl_has(f, b + 1)) b++;
        if (parts == 3) {
            const char* el = ", \xE2\x80\xA6";
            while (*el && k + 1 < cap) out[k++] = *el++;
            break;
        }
        if (parts && k + 2 < cap) { out[k++] = ','; out[k++] = ' '; }
        char num[8];
        int n = 0;
        u32 v = a;
        if (!up && k + 1 < cap) out[k++] = 'B';
        do { num[n++] = (char)('0' + v % 10); v /= 10; } while (v);
        while (n && k + 1 < cap) out[k++] = num[--n];
        if (b != a) {
            const char* dash = "\xE2\x80\x93";
            while (*dash && k + 1 < cap) out[k++] = *dash++;
            if (!up && k + 1 < cap) out[k++] = 'B';
            v = b; n = 0;
            do { num[n++] = (char)('0' + v % 10); v /= 10; } while (v);
            while (n && k + 1 < cap) out[k++] = num[--n];
        }
        if (k + 1 < cap) out[k++] = 'F';
        parts++;
        a = b;
    }
    out[k < cap ? k : cap - 1] = 0;
}

const char* db_item_name(u32 idx) { return item_name(idx); }
// ---------------------------------------------------------------- item descriptions
// The explanation text is UTF-16 with control codes: header (BD03 id B100) and footer (B101), colour start/end (C106/C10F),
// name references (CA00 key CB00, resolved through kRDict), numbers (E4xx value 1) and a few icons. Sentences that still hold
// something we cannot show are dropped, the rest is joined back together.
static int ref_find(u32 hash) {
    u32 lo = 0, hi = g_nref;
    while (lo < hi) { u32 mid = (lo + hi) / 2; if (g_ref[mid].hash < hash) lo = mid + 1; else hi = mid; }
    return lo < g_nref && g_ref[lo].hash == hash ? (int)lo : -1;
}
static void put_utf8(char* o, u32* k, u32 cap, u32 c) {
    if (c >= 0x2018 && c <= 0x2019) c = '\'';
    if (c == 0x2013 || c == 0x2014) c = '-';
    if (c < 0x80) { if (*k + 1 < cap) o[(*k)++] = (char)c; }
    else if (c < 0x800) { if (*k + 2 < cap) { o[(*k)++] = (char)(0xC0 | c >> 6); o[(*k)++] = (char)(0x80 | (c & 63)); } }
}
const char* db_item_desc(u32 idx) {
    static u32 last = 0xFFFFFFFFu;
    static const char* last_r;
    if (idx == last) return last_r;
    last = idx; last_r = 0;
    u32 lo = 0, hi = sizeof(kRExpl) / sizeof(kRExpl[0]);
    while (lo < hi) { u32 mid = (lo + hi) / 2; if (kRExpl[mid].idx < idx) lo = mid + 1; else hi = mid; }
    if (lo >= sizeof(kRExpl) / sizeof(kRExpl[0]) || kRExpl[lo].idx != idx) return 0;
    int r = ref_find(kRExpl[lo].text);
    if (r < 0) return 0;
    u16 u[400];
    u32 n = 0;
    for (u32 p = g_ref[r].at; p + 1 < g_ref[r].end + 1 && p + 1 < g_msg_n && n < 399; p += 2) {
        u32 c = g_msg[p] | g_msg[p + 1] << 8;
        if (!c) break;
        u[n++] = (u16)c;
    }
    char o[560];
    u32 k = 0, ss = 0, i = 0;
    int bad = 0;
    if (n > 3 && u[0] == 0xBD03 && u[2] == 0xB100) i = 3;
    for (; i < n; i++) {
        u32 c = u[i];
        if (c == 0xB101 || c == 0xC106 || c == 0xC10F) continue;
        if (c == 0xEA00) { const char* w = "Toolbox"; while (*w) put_utf8(o, &k, sizeof(o), (u8)*w++); continue; }
        if (c == 0xCA00) {
            u32 e = i + 1, m = 0;
            while (e < n && u[e] != 0xCB00 && m < 4) { e++; m++; }
            const char* t = 0;
            if (e < n && u[e] == 0xCB00 && m == 2) {
                u32 key = ((u32)(u[i + 2] - 1u) << 16) | (u32)(u[i + 1] - 1u);
                u32 a = 0, b = sizeof(kRDict) / sizeof(kRDict[0]);
                while (a < b) { u32 mid = (a + b) / 2; if (kRDict[mid].key < key) a = mid + 1; else b = mid; }
                if (a < sizeof(kRDict) / sizeof(kRDict[0]) && kRDict[a].key == key) t = msg_text(kRDict[a].text, 0);
            }
            if (t) while (*t) put_utf8(o, &k, sizeof(o), (u8)*t++); else bad = 1;
            i = e;
            continue;
        }
        if (c >= 0xE400 && c < 0xE500 && i + 2 < n) {  // number: value + 1, then a 1
            u32 v = (u32)u[i + 1] - 1u;
            char nb[6]; int d = 0;
            if (v > 9999) bad = 1; else { do { nb[d++] = (char)('0' + v % 10); v /= 10; } while (v); while (d) put_utf8(o, &k, sizeof(o), (u8)nb[--d]); }
            i += 2;
            continue;
        }
        if (c == '\n') c = ' ';
        if (c >= 0x2000 && c != 0x2018 && c != 0x2019 && c != 0x2013 && c != 0x2014) { bad = 1; continue; }
        if (c < 0x20 || c == 0xFFFD) { if (c != ' ') { bad = 1; continue; } }
        put_utf8(o, &k, sizeof(o), c);
        if ((c == '.' || c == '!' || c == '?') && (i + 1 >= n || u[i + 1] == ' ' || u[i + 1] == '\n' || u[i + 1] == 0xB101)) {
            if (bad) k = ss; else { if (k + 1 < sizeof(o)) o[k++] = ' '; ss = k; }
            bad = 0;
            while (i + 1 < n && (u[i + 1] == ' ' || u[i + 1] == '\n')) i++;
        }
    }
    if (bad) k = ss;
    while (k && o[k - 1] == ' ') k--;
    if (!k) return 0;
    last_r = pool_add(o, k);
    return last_r;
}

// item_data_info record (0x64 bytes): the symbol (e.g. SEED_OREN) sits at +0x22. Lower-cased for the picture key, and
// the prefix gives the bag category: 0 food & seeds, 1 orbs, 2 wands, 3 held items, 4 ammo, 5 TMs, 6 other.
static int sym_is(const char* s, const char* p) { while (*p) { if (*s++ != *p++) return 0; } return 1; }
int db_item_key(u32 idx, char* out, int cap) {
    out[0] = 0;
    if ((idx + 1) * 0x64 > g_idi_n) return 6;
    const char* s = (const char*)g_idi + idx * 0x64 + 0x22;
    int n = 0;
    while (n < cap - 1 && n < 0x42 && s[n]) { char c = s[n]; out[n] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c); n++; }
    out[n] = 0;
    if (sym_is(s, "FOOD") || sym_is(s, "SEED") || sym_is(s, "PARAMETER") || sym_is(s, "PP_") || sym_is(s, "EVOLUTION")) return 0;
    if (sym_is(s, "ORB")) return 1;
    if (sym_is(s, "WAND")) return 2;
    if (sym_is(s, "EQUIP")) return 3;
    if (sym_is(s, "ARROW") || sym_is(s, "STONE")) return 4;
    if (sym_is(s, "WAZAMACHINE")) return 5;
    return 6;
}

void floor_label(int up, int f, char* out, u32 cap) {
    u32 k = 0;
    char num[8];
    int n = 0;
    if (!up && k + 1 < cap) out[k++] = 'B';
    u32 v = f < 0 ? 0 : (u32)f;
    do { num[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n && k + 1 < cap) out[k++] = num[--n];
    if (k + 1 < cap) out[k++] = 'F';
    out[k] = 0;
}
