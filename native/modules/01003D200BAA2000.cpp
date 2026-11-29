// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
// Rescue Team DX (01003D200BAA2000) live module for Eden Duo.
// Freestanding C: no libc, no allocation. Build 9DDA1EFEEF70DE46821AEA8429CA22CF only.
//
// Publishes (every sample):
//   rtdx.live            1 while the module runs (enforce gate)
//   rtdx.pins            1 when every code pin matched
//   dng.ok dng.idx dng.floor dng.end    current dungeon (dng.ok = in a dungeon)
//   page contents and navigation: ui.c
//   camp.ok camp.count   owned camps
//   lc<id>               1 for each owned camp (setting set.camp)
//   rec.ok rec.count     recruited species
//   rcset<ci>            1 for each recruited species (setting set.rec)

#include <string.h>

#include "rtdx_art.h"
#include "rtdx_db.h"
#include "rtdx_ui.h"

#define EXPORT __attribute__((visibility("default")))

static const EdenDsmodHostApi* H;
static const EdenDsmodHostApi* g_fhost;  // for decode_font, which the host calls without a host pointer

static int rd(u64 a, void* o, size_t n) {
    if (a < 0x1000) return 0;
    return H->read_memory(H->userdata, a, o, n) != 0;
}
static int rd64(u64 a, u64* v) { return rd(a, v, 8); }
static int rd32(u64 a, u32* v) { return rd(a, v, 4); }

// --- tiny string builder ---
typedef struct {
    char b[1024];
    u32 n;
} Str;
static void s_reset(Str* s) { s->n = 0; s->b[0] = 0; }
static void s_ch(Str* s, char c) {
    if (s->n + 1 < sizeof(s->b)) { s->b[s->n++] = c; s->b[s->n] = 0; }
}
static void s_str(Str* s, const char* t) { while (*t) s_ch(s, *t++); }
static void s_int(Str* s, s64 v) {
    char t[24];
    int k = 0;
    u64 u;
    if (v < 0) { s_ch(s, '-'); u = (u64)(-v); } else u = (u64)v;
    do { t[k++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (k) s_ch(s, t[--k]);
}
static void s_hex(Str* s, u64 v) {
    static const char hx[] = "0123456789ABCDEF";
    int started = 0;
    s_str(s, "0x");
    for (int i = 15; i >= 0; i--) {
        int d = (int)((v >> (i * 4)) & 15);
        if (d || started || i == 0) { s_ch(s, hx[d]); started = 1; }
    }
}

static void pub(const char* name, s64 v) { H->publish_i64(H->userdata, name, v); }
static void pubn(const char* prefix, s64 n, s64 v) {
    char b[48];
    u32 k = 0;
    while (*prefix && k < 30) b[k++] = *prefix++;
    char t[24];
    int m = 0;
    u64 u = (u64)n;
    do { t[m++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (m) b[k++] = t[--m];
    b[k] = 0;
    H->publish_i64(H->userdata, b, v);
}
static s64 flag(const char* name, s64 dflt) { return H->get_i64(H->userdata, name, dflt); }

// --- code pins (offsets in main) ---
typedef struct { u32 off, word; } Pin;
static const Pin kPins[] = {
    // DungeonEngine.get_IsValid: TypeInfo load, static_fields at +0xB8
    {0x20c260, 0xd0024fa8}, {0x20c264, 0xf9410108}, {0x20c268, 0xf9400108}, {0x20c270, 0xf9405d08},
    // PokemonWarehouse.GetHashSetExistIndex: global warehouse
    {0x261836c, 0xb0013457}, {0x2618370, 0xf942eaf7}, {0x2618384, 0xf94002e0},
    // warehouse slot getter: [W + 0x10 + 8*i]
    {0x2631534, 0x8b212c08}, {0x2631538, 0xf9400900},
    // slot flags +2 / +3, status creature index +0xBC
    {0x2631760, 0x39400800}, {0x2631770, 0x39400c00}, {0x2627da0, 0xb940bc00},
    // CampTool.GetCampBuyFlag: byte array global
    {0x2671158, 0x90013188}, {0x267115c, 0xf9464d08}, {0x2671160, 0xf9400108}, {0x2671164, 0x3860c908},
};

static const Pin kPins2[] = {
    {0x261a66c,0xf0013434},{0x261a670,0xf942be94},{0x281aec8,0x90007168},{0x281aecc,0x912e4108},
    {0x281aed0,0xf861d908},{0x281aeec,0x8b080e68},{0x281aef0,0xf9659d00},{0x26c8a90,0xb9401400},
    {0x26c8a20,0xb9401000},{0x26c8f10,0xf9400408},{0x26c8f14,0xf861d900},{0x281efa0,0x528a5c08},
    {0x281efa4,0xb8686800},{0x2817e64,0x9b280028},{0x2817e68,0x528a3009},{0x2817e6c,0x8b090100},
    {0x281ac60,0x52896508},{0x281ac64,0xb8686800},{0x261a8c0,0xb9400808},
};

// Peanuts Native base game 1.0.0 (main build id ca19d069...): the same code, moved
static const Pin kPinsN[] = {{0x7ba1c0,0xb0022368},{0x7ba1c4,0xf9414108},{0x7ba1c8,0xf9400108},{0x7ba1d0,0xf9405d08},{0x261842c,0x90013457},{0x2618430,0xf940aef7},{0x2618444,0xf94002e0},{0x2631584,0x8b212c08},{0x2631588,0xf9400900},{0x26317b0,0x39400800},{0x26317c0,0x39400c00},{0x2627df0,0xb940bc00},{0x26711a8,0xf0013168},{0x26711ac,0xf9441108},{0x26711b0,0xf9400108},{0x26711b4,0x3860c908}};
static const Pin kPins2N[] = {{0x261a6bc,0xd0013434},{0x261a6c0,0xf9408294},{0x281af18,0xf0007768},{0x281af1c,0x9131c108},{0x281af20,0xf861d908},{0x281af3c,0x8b080e68},{0x281af40,0xf9659d00},{0x26c8ae0,0xb9401400},{0x26c8a70,0xb9401000},{0x26c8f60,0xf9400408},{0x26c8f64,0xf861d900},{0x281f240,0x528a5c08},{0x281f244,0xb8686800},{0x2817eb4,0x9b280028},{0x2817eb8,0x528a3009},{0x2817ebc,0x8b090100},{0x281acb0,0x52896508},{0x281acb4,0xb8686800},{0x261a910,0xb9400808}};
static u32 g_nb;  // 1 when running the 1.0.0 build

// ADRP at pc + LDR Xt,[Xn,#imm] at pc+4 -> address the LDR reads
static int adrp_ldr(u64 base, u32 off, u64* out) {
    u32 a, l;
    if (!rd32(base + off, &a) || !rd32(base + off + 4, &l)) return 0;
    if ((a & 0x9f000000u) != 0x90000000u) return 0;
    if ((l & 0xffc00000u) != 0xf9400000u) return 0;
    s64 imm = (s64)((((a >> 5) & 0x7ffff) << 2) | ((a >> 29) & 3));
    if (imm & (1 << 20)) imm -= (1 << 21);
    u64 page = ((base + off) & ~(u64)0xfff) + (u64)(imm << 12);
    *out = page + ((l >> 10) & 0xfff) * 8;
    return 1;
}

#define NCAMP 57
#define MAXCI 1200
#define NSLOT 2000

typedef struct {
    int pins_checked, pins_ok;
    u64 got_dng, got_wh, got_camp, got_mgr;
    int tb_pins;  // team/bag pins matched  // addresses read by the accessors' LDRs
    s32 prev_idx;
    u32 scan_tick;
    u8 seen_a[MAXCI], conf[MAXCI];
    int rec_ok, rec_count;
    Str dbg_rec;
} Inst;

static Inst g_inst;
static int g_live;
static u64 g_build_ok;

static const u8 kBuild[16] = {0x9D, 0xDA, 0x1E, 0xFE, 0xEF, 0x70, 0xDE, 0x46,
                              0x82, 0x1A, 0xEA, 0x84, 0x29, 0xCA, 0x22, 0xCF};

static const u8 kBuildPn[16] = {0xCA, 0x19, 0xD0, 0x69, 0x58, 0x61, 0x14, 0x4B, 0x8A, 0x0F, 0xD0, 0xC4, 0x38, 0x26, 0x4A, 0x76};

static EdenDsmodBool build_is(const char* b, const char* want) {
    for (int i = 0; i < 32; i++)
        if (b[i] != want[i]) return EDEN_DSMOD_FALSE;
    for (int i = 32; b[i]; i++)
        if (b[i] != '0') return EDEN_DSMOD_FALSE;
    return EDEN_DSMOD_TRUE;
}

static EdenDsmodBool supports_build(const char* b) {
    // Eden Duo's build, then the base game 1.0.0 as Peanuts Native reports it
    if (build_is(b, "9DDA1EFEEF70DE46821AEA8429CA22CF")) return EDEN_DSMOD_TRUE;
    if (build_is(b, "CA19D0695861144B8A0FD0C438264A76")) return EDEN_DSMOD_TRUE;
    return EDEN_DSMOD_FALSE;
}

static void* create(const EdenDsmodHostApi* host, const char* cfg) {
    (void)cfg;
    if (!host || host->abi_version != EDEN_DSMOD_MODULE_ABI_VERSION ||
        host->abi_hash != EDEN_DSMOD_MODULE_ABI_HASH)
        return 0;
    {
        int ok_eden = 1, ok_pn = 1;
        for (int i = 0; i < 16; i++) {
            if (host->build_id[i] != kBuild[i]) ok_eden = 0;
            if (host->build_id[i] != kBuildPn[i]) ok_pn = 0;
        }
        if (!ok_eden && !ok_pn) return 0;
        g_nb = ok_pn ? 1u : 0u;
    }
    if (g_live) return 0;
    g_fhost = host;
    memset(&g_inst, 0, sizeof(g_inst));
    g_live = 1;
    g_build_ok = 1;
    return &g_inst;
}
static void destroy(void* p) { (void)p; g_live = 0; }

static void check_pins(Inst* s, u64 base) {
    s->pins_checked = 1;
    s->pins_ok = 0;
    const Pin* pins = g_nb ? kPinsN : kPins;
    size_t np_ = g_nb ? sizeof(kPinsN) / sizeof(kPinsN[0]) : sizeof(kPins) / sizeof(kPins[0]);
    for (size_t i = 0; i < np_; i++) {
        u32 w;
        if (!rd32(base + pins[i].off, &w) || w != pins[i].word) return;
    }
    if (!adrp_ldr(base, g_nb ? 0x7ba1c0 : 0x20c260, &s->got_dng)) return;
    if (!adrp_ldr(base, g_nb ? 0x261842c : 0x261836c, &s->got_wh)) return;
    if (!adrp_ldr(base, g_nb ? 0x26711a8 : 0x2671158, &s->got_camp)) return;
    s->pins_ok = 1;
}

static void check_pins2(Inst* s, u64 base) {
    s->tb_pins = 0;
    const Pin* pins = g_nb ? kPins2N : kPins2;
    size_t np_ = g_nb ? sizeof(kPins2N) / sizeof(kPins2N[0]) : sizeof(kPins2) / sizeof(kPins2[0]);
    for (size_t i = 0; i < np_; i++) {
        u32 w;
        if (!rd32(base + pins[i].off, &w) || w != pins[i].word) return;
    }
    if (!adrp_ldr(base, g_nb ? 0x261a6bc : 0x261a66c, &s->got_mgr)) return;
    s->tb_pins = 1;
}

LiveTB g_tb;

static void do_team_bag(Inst* s, u64 base) {
    Str t, b;
    s_reset(&t);
    s_reset(&b);
    g_tb.team_ok = g_tb.bag_ok = 0;
    u64 gp = 0, mgr = 0;
    if (!s->tb_pins) {
        return;
    }
    if (!rd64(s->got_mgr, &gp) || !rd64(gp, &mgr) || !mgr) {
        s_str(&t, "mgr not readable ");
        s_hex(&t, gp);
        return;
    }
    // ---- team ----
    u32 pre = 0;
    u8 ps[20];
    u64 wp = 0, w = 0;
    s_str(&t, "mgr ");
    s_hex(&t, mgr);
    if (rd32(mgr + 0x52E0, &pre) && pre < 16 && rd(mgr + 0x5180 + 20 * (u64)pre, ps, 20) &&
        rd64(s->got_wh, &wp) && rd64(wp, &w) && w) {
        g_tb.preset = (int)pre;
        int n = 0;
        s_str(&t, " preset ");
        s_int(&t, pre);
        s_str(&t, " ids ");
        for (int k = 0; k < 3; k++) {
            u32 id = (u32)ps[2 * k] | ((u32)ps[2 * k + 1] << 8);
            s_int(&t, id == 0xFFFF ? -1 : (s64)id);
            s_ch(&t, ' ');
            if (id == 0xFFFF || id >= NSLOT) continue;
            u64 ep = 0, st = 0;
            u32 ci = 0;
            if (!rd64(w + 0x10 + 8 * (u64)id, &ep) || !ep || !rd64(ep + 0x18, &st) || !st ||
                !rd32(st + 0xBC, &ci) || ci == 0 || ci >= MAXCI)
                continue;
            g_tb.team_id[n] = (int)id;
            g_tb.team_ci[n] = (int)ci;
            n++;
            if (k == 0) {  // raw words around the status block for finding the level
                s_str(&t, "| st ");
                s_hex(&t, st);
                s_str(&t, " ci ");
                s_int(&t, ci);
                s_str(&t, " w:");
                for (u32 o = 0xB0; o <= 0xD8; o += 4) {
                    u32 v = 0;
                    rd32(st + o, &v);
                    s_ch(&t, ' ');
                    s_int(&t, v);
                }
                s_str(&t, " |");
            }
        }
        g_tb.team_n = n;
        g_tb.team_ok = 1;
    } else {
        s_str(&t, " preset/warehouse not readable");
    }
    // ---- bag ----
    u32 type = 0;
    u64 slotv = 0, bag = 0;
    u32 mapv = 0;
    rd32(mgr + 0x4B28, &type);
    s_str(&b, "type ");
    s_int(&b, type);
    if (type < 4 && rd32(base + (g_nb ? 0x37041dcull : 0x363D000ull + 3900) + 4 * (u64)type, &mapv) &&
        rd64(base + (g_nb ? 0x3709c70ull : 0x3646000ull + 2960) + 8 * (u64)type, &slotv) && slotv < 4 &&
        rd64(mgr + 19256 + 8 * slotv, &bag) && bag) {
        u64 arr = 0;
        u32 cap = 0, cnt = 0;
        s_str(&b, " map ");
        s_int(&b, mapv);
        s_str(&b, " slot ");
        s_int(&b, (s64)slotv);
        s_str(&b, " bag ");
        s_hex(&b, bag);
        if (rd64(bag + 8, &arr) && arr && rd32(bag + 16, &cap) && rd32(bag + 20, &cnt) && cap < 4096 &&
            cnt <= cap) {
            s_str(&b, " cap ");
            s_int(&b, cap);
            s_str(&b, " n ");
            s_int(&b, cnt);
            int n = 0;
            for (u32 i = 0; i < cnt && i < 400; i++) {
                u64 ip = 0;
                u32 wd[8];
                if (!rd64(arr + 8 * (u64)i, &ip) || !ip || !rd(ip + 8, wd, 32)) continue;
                if (n < 4) {  // raw words +8,+12,+16,+20,+24...
                    s_str(&b, " [");
                    for (int k = 0; k < 5; k++) {
                        s_int(&b, wd[k]);
                        if (k < 4) s_ch(&b, ',');
                    }
                    s_ch(&b, ']');
                }
                // each slot holds one item (only stackables carry a count word), so equal ids are summed
                int q = wd[4] > 0 && wd[4] < 1000 ? (int)wd[4] : 1;
                int k = 0;
                while (k < n && g_tb.bag_id[k] != (int)wd[0]) k++;
                if (k < n) g_tb.bag_num[k] += q;
                else if (n < TB_MAXBAG) { g_tb.bag_id[n] = (int)wd[0]; g_tb.bag_num[n] = q; n++; }
            }
            g_tb.bag_n = n;
            g_tb.bag_slots = (int)cnt;
            g_tb.bag_cap = (int)cap;
            g_tb.bag_ok = 1;
        } else {
            s_str(&b, " array/cap unreadable");
        }
    } else {
        s_str(&b, " bag not readable");
    }
}

static void do_dungeon(Inst* s) {
    Str d;
    s_reset(&d);
    u64 slot = 0, klass = 0, statics = 0, eng = 0, prm = 0;
    u32 idx = 0, fl = 0;
    u8 end = 0;
    int ok = rd64(s->got_dng, &slot) && rd64(slot, &klass) && klass &&
             rd64(klass + 0xB8, &statics) && statics && rd64(statics, &eng);
    s_str(&d, "eng ");
    s_hex(&d, eng);
    int in = 0;
    if (ok && eng && rd64(eng + 0x18, &prm) && prm && rd32(prm + 0x14, &idx) &&
        rd32(prm + 0x18, &fl) && rd(eng + 0x84, &end, 1)) {
        u32 idx2 = 0, fl2 = 0;
        rd32(prm + 0x14, &idx2);
        rd32(prm + 0x18, &fl2);
        s_str(&d, "  idx ");
        s_int(&d, (s32)idx);
        s_str(&d, "  floor ");
        s_int(&d, (s32)fl);
        s_str(&d, "  end ");
        s_int(&d, end);
        if (idx == idx2 && fl == fl2 && !end && idx >= 1 && idx < 200 && fl >= 1 && fl < 200) in = 1;
        // The parameter only holds what the run was started with: a resumed adventure leaves it at
        // dungeon 1 / floor 1. The top screen (the banner that draws "Name B2F") holds the live
        // m_dungeonIndex (+0x58) and m_floor (+0xAC); prefer it when it reads sensibly.
        u64 top = 0;
        u32 tidx = 0, tfl = 0;
        if (in && rd64(eng + 0x20, &top) && top && rd32(top + 0x58, &tidx) && rd32(top + 0xAC, &tfl) &&
            tidx >= 1 && tidx < 200 && tfl >= 1 && tfl < 200) {
            s_str(&d, "  top ");
            s_int(&d, (s32)tidx);
            s_str(&d, "/");
            s_int(&d, (s32)tfl);
            idx = tidx;
            fl = tfl;
        }
    }
    pub("dng.ok", in);
    if (!in) {
        s->prev_idx = 0;
        g_ui_cur_dng = g_ui_cur_floor = 0;
        return;
    }
    s32 gid = (s32)idx;
    if (gid == 49) gid = 1;  // first-visit copies
    if (gid == 50) gid = 2;
    pub("dng.idx", gid);
    pub("dng.floor", (s32)fl);
    pub("dng.end", end);
    g_ui_cur_dng = gid;
    g_ui_cur_floor = (s32)fl;
    if (s->prev_idx != (s32)idx && g_db.stage >= 1) {  // just went in: open its guide
        s->prev_idx = (s32)idx;
        if (flag("@flag:set.jump", 1)) ui_enter_dungeon(gid);
    }
}

static void do_camps(Inst* s) {
    Str d;
    s_reset(&d);
    u64 arr = 0;
    u8 b[NCAMP];
    if (!rd64(s->got_camp, &arr) || !rd64(arr, &arr) || !arr || !rd(arr, b, NCAMP)) {
        pub("camp.ok", 0);
        return;
    }
    int on = flag("@flag:set.camp", 1) != 0, n = 0;
    for (int i = 0; i < NCAMP; i++) {
        s_ch(&d, b[i] ? '1' : '0');
        if (i % 10 == 9) s_ch(&d, ' ');
        if (b[i]) {
            n++;
            if (on) pubn("lc", i, 1);
        }
    }
    pub("camp.ok", 1);
    pub("camp.count", n);
}

// Full warehouse scan; every 30 ticks. A species counts after two scans in a row agree.
static void scan_recruits(Inst* s) {
    u64 wp = 0, w = 0;
    static u8 now[MAXCI];
    memset(now, 0, sizeof(now));
    s_reset(&s->dbg_rec);
    if (!rd64(s->got_wh, &wp) || !rd64(wp, &w) || !w) {
        s->rec_ok = 0;
        s_str(&s->dbg_rec, "warehouse not readable");
        return;
    }
    static u64 slots[NSLOT];
    if (!rd(w + 0x10, slots, sizeof(slots))) {
        s->rec_ok = 0;
        s_str(&s->dbg_rec, "slot table not readable");
        return;
    }
    int used = 0, shown = 0, live = 0;
    s_str(&s->dbg_rec, "first: ");
    for (int i = 0; i < NSLOT; i++) {
        if (!slots[i]) continue;
        u8 e[0x20];
        if (!rd(slots[i], e, sizeof(e))) continue;
        if (!e[2] || !e[3]) continue;
        if (++live <= 2) continue;  // the first two entries are your hero and partner, not recruits
        u64 st;
        memcpy(&st, e + 0x18, 8);
        u32 ci;
        if (!st || !rd32(st + 0xBC, &ci) || ci == 0 || ci >= MAXCI) continue;
        used++;
        now[ci] = 1;
        if (shown < 12) {
            s_int(&s->dbg_rec, ci);
            s_ch(&s->dbg_rec, ' ');
            shown++;
        }
    }
    int count = 0;
    for (int i = 0; i < MAXCI; i++) {
        if (now[i] && s->seen_a[i]) s->conf[i] = 1;
        s->seen_a[i] = now[i];
        count += s->conf[i];
    }
    s_str(&s->dbg_rec, " | slots ");
    s_int(&s->dbg_rec, used);
    s->rec_ok = 1;
    s->rec_count = count;
}

static void sample(void* p, const EdenDsmodHostApi* host) {
    Inst* s = (Inst*)p;
    H = host;
    g_fhost = host;
    pub("rtdx.live", 1);
    pub("art.ok", g_art_ok);
    pub("art.fail", g_art_fail);
    pub("art.err", g_art_last_err);
    if (!s->pins_checked || (!s->pins_ok && (s->scan_tick % 120) == 0)) check_pins(s, host->main_base);
    if (!s->tb_pins && (s->scan_tick % 120) == 0) check_pins2(s, host->main_base);
    s->scan_tick++;
    pub("rtdx.pins", s->pins_ok);
    if (g_db.stage < 2) db_step(host);
    if (!s->pins_ok) {
        ui_sample(host);
        return;
    }
    do_dungeon(s);
    do_camps(s);
    if ((s->scan_tick % 4) == 2) do_team_bag(s, host->main_base);
    if ((s->scan_tick % 30) == 1) scan_recruits(s);
    pub("rec.ok", s->rec_ok);
    if (s->rec_ok) {
        pub("rec.count", s->rec_count);
        if (flag("@flag:set.rec", 1))
            for (int i = 1; i < MAXCI; i++)
                if (s->conf[i]) pubn("rcset", i, 1);
    }
    ui_sample(host);
}
static void tick(void* p, const EdenDsmodHostApi* host) { (void)p; (void)host; }

static const EdenDsmodModuleApi kApi = {
    EDEN_DSMOD_MODULE_ABI_VERSION,
    sizeof(EdenDsmodModuleApi),
    0,
    EDEN_DSMOD_MODULE_ABI_HASH,
    0x01003D200BAA2000ull,
    "Rescue Team DX live",
    EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_NO_TICK_WHEN_HIDDEN,
    supports_build,
    create,
    destroy,
    sample,
    tick,
};

static void ext_configure(void* inst, const EdenDsmodHostExtensions* ext) {
    (void)inst;
    art_configure(ext);
}
static EdenDsmodBool ext_on_action(void* inst, const char* action, int64_t arg) {
    (void)inst;
    return ui_action(action, arg) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}
static EdenDsmodBool ext_load_image(void* inst, const EdenDsmodHostApi* host, const char* key, void* recv,
                                    EdenDsmodImageSink sink) {
    (void)inst;
    return art_load(host, key, recv, sink);
}
static const EdenDsmodModuleExtensions kExt = {
    EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH,
    ext_configure, ext_on_action, ext_load_image,
};
extern "C" EXPORT const EdenDsmodModuleExtensions* eden_dsmod_get_extensions(uint32_t v, uint64_t h) {
    if (v != EDEN_DSMOD_EXT_VERSION || h != EDEN_DSMOD_EXT_HASH) return 0;
    return &kExt;
}

// The game's own fonts: the package's font file only has to be non-empty; glyph metrics and pixels come from ui.ab.
static EdenDsmodBool ext_decode_font(void* inst, const uint8_t* bytes, size_t size, void* recv, EdenDsmodFontSink sink) {
    (void)inst; (void)bytes; (void)size;
    if (!g_fhost || !recv || !sink) return EDEN_DSMOD_FALSE;
    return art_font_decode(g_fhost, recv, sink) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}
static const EdenDsmodFontExtensions kFontExt = {
    EDEN_DSMOD_FONT_EXT_VERSION, sizeof(EdenDsmodFontExtensions), EDEN_DSMOD_FONT_EXT_HASH, ext_decode_font,
};
extern "C" EXPORT const EdenDsmodFontExtensions* eden_dsmod_get_font_extensions(uint32_t v, uint64_t h) {
    if (v != EDEN_DSMOD_FONT_EXT_VERSION || h != EDEN_DSMOD_FONT_EXT_HASH) return 0;
    return &kFontExt;
}

extern "C" EXPORT const EdenDsmodModuleApi* eden_dsmod_get_module(uint32_t v, uint64_t h) {
    if (v != EDEN_DSMOD_MODULE_ABI_VERSION || h != EDEN_DSMOD_MODULE_ABI_HASH) return 0;
    return &kApi;
}
