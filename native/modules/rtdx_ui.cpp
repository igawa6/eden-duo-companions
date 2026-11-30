// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
// Page contents for the Rescue Team DX companion. The manifest only has template pages; this
// publishes what they show from g_db (the player's own game data) and handles their taps.
//
// Navigation and ticks go through short "pulses": a value published for one sample that the
// manifest's enforce rules turn into a page change or a flag change (flags are what persist).
#include "rtdx_ui.h"

#include "rtdx_db.h"

static const EdenDsmodHostApi* H;
int g_ui_cur_dng, g_ui_cur_floor;
static int g_bpage;  // full bag page (unused: the page scrolls now)
static int g_bfilter, g_bag_list[96], g_bag_nl;  // bag filter 0 = all, else category + 1  // set by the live reader: guide id of the dungeon you're in

// ---------------------------------------------------------------- text helpers
typedef struct { char b[512]; u32 n; } Sb;
static void sb0(Sb* s) { s->n = 0; s->b[0] = 0; }
static void sbs(Sb* s, const char* t) { while (t && *t && s->n + 1 < sizeof(s->b)) s->b[s->n++] = *t++; s->b[s->n] = 0; }
static void sbi(Sb* s, s64 v, int group) {
    char t[32];
    int k = 0, d = 0;
    u64 u = v < 0 ? (u64)(-v) : (u64)v;
    do {
        if (group && d && d % 3 == 0) t[k++] = ',';
        t[k++] = (char)('0' + u % 10);
        u /= 10;
        d++;
    } while (u);
    if (v < 0) t[k++] = '-';
    while (k && s->n + 1 < sizeof(s->b)) s->b[s->n++] = t[--k];
    s->b[s->n] = 0;
}
static const char* nm(const char* a, s64 n, const char* b) {  // "a<n>b"
    static Sb s;
    sb0(&s);
    sbs(&s, a);
    sbi(&s, n, 0);
    sbs(&s, b);
    return s.b;
}
static void pi(const char* name, s64 v) { H->publish_i64(H->userdata, name, v); }
static void pt(const char* name, const char* v) { H->publish_text(H->userdata, name, v ? v : ""); }
static const char* nm_k(const char* p, int k) { static char b[4]; b[0] = '.'; b[1] = p[1]; b[2] = (char)('0' + k); b[3] = 0; return b; }
static const char* wck(char c, int k) { static char b[8]; b[0] = 'w'; b[1] = 'c'; b[2] = '.'; b[3] = c; b[4] = (char)('0' + k); b[5] = 0; return b; }
static void pin(const char* a, s64 n, const char* b, s64 v) { pi(nm(a, n, b), v); }
static void ptn(const char* a, s64 n, const char* b, const char* v) { pt(nm(a, n, b), v); }
// Titles use the game's banner face: its glyphs sit 0x2400 above their normal code points in the font atlas.
static void ptb(const char* name, const char* v) {
    char o[640]; u32 n = 0;
    for (const u8* p = (const u8*)(v ? v : ""); *p && n + 4 < sizeof(o);) {
        u32 cp = *p++;
        if (cp >= 0xC2 && cp < 0xE0 && *p) cp = ((cp & 0x1f) << 6) | (*p++ & 0x3f);
        if (cp >= 0x20 && cp < 0x180) cp += 0x2400;
        if (cp < 0x80) o[n++] = (char)cp;
        else if (cp < 0x800) { o[n++] = (char)(0xC0 | cp >> 6); o[n++] = (char)(0x80 | (cp & 63)); }
        else { o[n++] = (char)(0xE0 | cp >> 12); o[n++] = (char)(0x80 | ((cp >> 6) & 63)); o[n++] = (char)(0x80 | (cp & 63)); }
    }
    o[n] = 0;
    pt(name, o);
}

// ---------------------------------------------------------------- state
enum { NAV_DNG, NAV_DNGI, NAV_CAMP, NAV_DLIST, NAV_CLIST = NAV_DLIST + 5, NAV_MON = NAV_CLIST + 5, NAV_MON2, NAV_CAMPR, NAV_HOME, NAV_RLOG, NAV_ITEM, NAV_WMC, NAV_N };
static int g_dsel = -1, g_dpage, g_csel = -1;  // dungeon / camp being shown (list position)
static u8 g_nav[NAV_N];
typedef struct { u8 kind; u16 id; u8 left; s8 val; } Pulse;  // kind 0 recruit, 1 camp
static Pulse g_pulse[32];
static int g_npulse;
static int g_tap_row = -1, g_tap_kind = -1, g_tap_camp;
static u8 g_rec[DB_MAXCI], g_own[DB_NCAMP], g_resident[DB_MAXCI];
// Pokemon card (hold a Pokemon on a dungeon or camp page): which species, where it came from, and
// the dungeon rows it appears in (rebuilt each sample so it follows the data as it finishes loading).
static int g_card_ci, g_card_from, g_card_page;  // from: 0 dungeon page, 1 camp page, 2 home (party), 3 recruit log
// Recruit Log: every species that lives at a camp, in dex order, filtered All / Recruited / Missing
static int g_isel, g_item_dirty, g_item_nd;
static struct { int pos, fl, tot; } g_item_d[12];
static int g_rl_gen;  // recruit log generation tab: 0 all, 1..3, 4 = Gen 4+
static int g_rl_filter, g_rl_all[DB_MAXCI], g_rl_nall, g_rl_list[DB_MAXCI], g_rl_n;
typedef struct { u8 dng; u16 row; } CardHit;
#define CARD_PER 10
#define CARD_MAX 160
static CardHit g_card_hit[CARD_MAX];
static int g_card_n;

// Wonder Mail page: filter 0 all, 1 to claim, 2 claimed; list = indexes into g_mail
static int g_wfilter, g_wsel = -1, g_wl[DB_NMAIL], g_wnl;
static u8 g_wcl[DB_NMAIL];

#define DNG_PER 14
#define CAMP_PER 12
#define ROWS 7
#define CROWS 18

static int camp_nav(void);
static void nav(int k) { if (k >= 0 && k < NAV_N) g_nav[k] = 1; }  // one sample: enforce reads the same tick
static int dng_pos_of(int guide_id) {
    for (int i = 0; i < g_db.ndng; i++) if (g_db.dng[i].id == guide_id) return i;
    return -1;
}
static void pulse(int kind, int id, int val) {
    if (g_npulse < 32) g_pulse[g_npulse++] = (Pulse){(u8)kind, (u16)id, 1, (s8)val};
}

void ui_enter_dungeon(int guide_id) {
    int p = dng_pos_of(guide_id);
    if (p < 0) return;
    g_dsel = p;
    g_dpage = 0;
    nav(NAV_DNG);
}

static int streq(const char* a, const char* b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

// ---------------------------------------------------------------- actions (tick thread)
int ui_action(const char* a, s64 arg) {
    if (g_db.stage < 1) return 0;
    #define IS(x) streq(a, x)
    if (IS("od")) {  // open dungeon at list position
        if (arg < 0 || arg >= g_db.ndng) return 0;
        g_dsel = (int)arg; g_dpage = 0; nav(NAV_DNG);
        return 1;
    }
    if (IS("oc")) {
        if (arg < 0 || arg >= g_db.ncamp) return 0;
        g_csel = (int)arg; nav(camp_nav());
        return 1;
    }
    if (IS("ocur")) {
        int p = dng_pos_of(g_ui_cur_dng);
        if (p < 0) return 0;
        g_dsel = p; g_dpage = 0; nav(NAV_DNG);
        return 1;
    }
    if (IS("dp")) {  // dungeon page step
        if (g_dsel < 0) return 0;
        int n = g_db.dng[g_dsel].nrows, pages = n ? (n + ROWS - 1) / ROWS : 1, np = g_dpage + (int)arg;
        if (np < 0 || np >= pages) return 0;
        g_dpage = np;
        return 1;
    }
    if (IS("hr") || IS("hc")) {  // hold a dungeon row / camp row: open that Pokemon's card
        int ci = -1, camp = a[1] == 'c';
        if (!camp && g_dsel >= 0) {
            const DbDng* d = &g_db.dng[g_dsel];
            int r = g_dpage * ROWS + (int)arg;
            if (arg >= 0 && r < d->nrows) ci = d->rows[r].ci;
        } else if (camp && g_csel >= 0) {
            const DbCamp* c = &g_db.camp[g_csel];
            if (arg >= 0 && arg < c->nres) ci = c->res[arg];
        }
        if (ci <= 0 || !g_db.mon[ci].name) return 0;
        g_card_ci = ci; g_card_from = camp; g_card_page = 0;
        nav(NAV_MON);
        return 1;
    }
    if (IS("tp")) {  // tap a party member on the home screen: open that Pokemon's card
        if (arg < 0 || arg >= 6 || arg >= g_tb.team_n) return 0;
        int ci = g_tb.team_ci[arg];
        if (ci <= 0 || ci >= DB_MAXCI || !g_db.mon[ci].name) return 0;
        g_card_ci = ci; g_card_from = 2; g_card_page = 0;
        nav(NAV_MON);
        return 1;
    }
    if (IS("mp")) {  // card appearance list page step
        int pages = g_card_n ? (g_card_n + CARD_PER - 1) / CARD_PER : 1, np = g_card_page + (int)arg;
        if (np < 0 || np >= pages) return 0;
        g_card_page = np;
        return 1;
    }
    if (IS("back_m")) { nav(g_card_from == 3 ? NAV_RLOG : g_card_from == 2 ? NAV_HOME : g_card_from ? camp_nav() : NAV_DNG); return 1; }
    if (IS("rg")) { g_rl_gen = arg < 0 ? 0 : arg > 4 ? 4 : (int)arg; return 1; }  // recruit log generation tab
    if (IS("bi")) {  // tap a bag row: open that item's page
        if (arg < 0 || arg >= g_bag_nl) return 0;
        g_isel = g_tb.bag_id[g_bag_list[arg]]; g_item_dirty = 1;
        nav(NAV_ITEM);
        return 1;
    }
    if (IS("io")) {  // tap a dungeon on the item page
        if (arg < 0 || arg >= g_item_nd) return 0;
        g_dsel = g_item_d[arg].pos; g_dpage = 0; nav(NAV_DNG);
        return 1;
    }
    if (IS("rf")) { g_rl_filter = arg < 0 ? 0 : arg > 2 ? 2 : (int)arg; return 1; }  // recruit log filter
    if (IS("rc")) {  // tap a recruit log cell: open that Pokemon's card
        if (arg < 0 || arg >= g_rl_n) return 0;
        g_card_ci = g_rl_list[arg]; g_card_from = 3; g_card_page = 0;
        nav(NAV_MON);
        return 1;
    }
    if (IS("ms")) { if (g_card_ci <= 0) return 0; nav(NAV_MON2); return 1; }  // card -> stats & moves
    if (IS("back_m2")) { nav(NAV_MON); return 1; }
    if (IS("mo")) {  // tap an appearance: open that dungeon
        int k = g_card_page * CARD_PER + (int)arg;
        if (arg < 0 || k >= g_card_n) return 0;
        g_dsel = g_card_hit[k].dng; g_dpage = 0; nav(NAV_DNG);
        return 1;
    }
    if (IS("tm")) { g_tap_kind = 2; g_tap_row = 0; return 1; }  // card recruit pill
    if (IS("tab")) { nav(arg ? NAV_DNGI : NAV_DNG); return 1; }
    if (IS("back_d")) { nav(NAV_DLIST + (g_dsel < 0 ? 0 : g_dsel / DNG_PER)); return 1; }
    if (IS("back_c")) { nav(NAV_CLIST + (g_csel < 0 ? 0 : g_csel / CAMP_PER)); return 1; }
    if (IS("tr")) { g_tap_kind = 0; g_tap_row = (int)arg; return 1; }  // dungeon row
    if (IS("tc")) { g_tap_kind = 1; g_tap_row = (int)arg; return 1; }  // camp page row
    if (IS("bf")) { g_bfilter = arg < 0 ? 0 : arg > 7 ? 7 : (int)arg; return 1; }  // bag filter chip
    if (IS("wf")) { g_wfilter = arg < 0 ? 0 : arg > 2 ? 2 : (int)arg; return 1; }  // Wonder Mail filter tab
    if (IS("wo")) {  // open a mail from the list
        if (arg < 0 || arg >= g_wnl) return 0;
        g_wsel = g_wl[arg]; nav(NAV_WMC);
        return 1;
    }
    if (IS("wt")) {  // tick / untick the open mail
        if (g_wsel < 0 || g_wsel >= g_nmail) return 0;
        pulse(2, g_mail[g_wsel].num, g_wcl[g_wsel] ? 0 : 1);
        return 1;
    }
    if (IS("bagp")) { g_bpage += (int)arg; if (g_bpage < 0) g_bpage = 0; return 1; }
    if (IS("tco")) { g_tap_camp = 1; return 1; }                      // camp owned pill
    return 0;
    #undef IS
}

// ---------------------------------------------------------------- publishing (each sample)
static void read_flags(void) {
    for (int i = 0; i < g_db.ncamp; i++) {
        const DbCamp* c = &g_db.camp[i];
        g_own[c->id] = H->get_i64(H->userdata, nm("@flag:c", c->id, ""), 0) != 0;
        for (int r = 0; r < c->nres; r++) {
            g_resident[c->res[r]] = 1;
            g_rec[c->res[r]] = H->get_i64(H->userdata, nm("@flag:m", c->res[r], ""), 0) != 0;
        }
    }
}

static void resolve_taps(void) {
    if (g_tap_row >= 0) {
        int ci = -1;
        if (g_tap_kind == 2) ci = g_card_ci;
        else if (g_tap_kind == 0 && g_dsel >= 0) {
            const DbDng* d = &g_db.dng[g_dsel];
            int r = g_dpage * ROWS + g_tap_row;
            if (r < d->nrows) ci = d->rows[r].ci;
        } else if (g_tap_kind == 1 && g_csel >= 0) {
            const DbCamp* c = &g_db.camp[g_csel];
            if (g_tap_row < c->nres) ci = c->res[g_tap_row];
        }
        if (ci > 0 && g_resident[ci]) pulse(0, ci, g_rec[ci] ? 0 : 1);
        g_tap_row = -1;
    }
    if (g_tap_camp && g_csel >= 0) {
        int id = g_db.camp[g_csel].id;
        pulse(1, id, g_own[id] ? 0 : 1);
    }
    g_tap_camp = 0;
}

static void publish_pulses(void) {
    for (int k = 0; k < NAV_N; k++)
        if (g_nav[k]) { pin("navp", k, "", 1); g_nav[k]--; }
    int w = 0;
    for (int i = 0; i < g_npulse; i++) {
        Pulse* p = &g_pulse[i];
        const char* pre = p->kind == 2 ? (p->val ? "wmon" : "wmoff") : p->kind ? (p->val ? "con" : "coff") : (p->val ? "ton" : "toff");
        pin(pre, p->id, "", p->val);
        if (--p->left) g_pulse[w++] = *p;
    }
    g_npulse = w;
}

static int dng_rec_counts(const DbDng* d, int* total) {
    int n = 0, t = 0;
    for (int r = 0; r < d->nrows; r++) {
        u16 ci = d->rows[r].ci;
        if (g_resident[ci]) { t++; n += g_rec[ci]; }
    }
    *total = t;
    return n;
}

static void camp_tag(const DbCamp* c, Sb* s) {
    sb0(s);
    if (c->price > 0) { sbi(s, c->price, 1); sbs(s, " Pok\xC3\xA9"); return; }
    int first = 0;
    for (const char* u = c->unlock; *u; u++) if (u[0] == 'F' && u[1] == 'I' && u[2] == 'R' && u[3] == 'S' && u[4] == 'T') first = 1;
    sbs(s, c->legendary || !c->unlock[0] ? "Legendary" : first ? "Free" : "Story");
}
static int unlock_first(const DbCamp* c) {
    for (const char* u = c->unlock; *u; u++) if (u[0] == 'F' && u[1] == 'I' && u[2] == 'R' && u[3] == 'S' && u[4] == 'T') return 1;
    return 0;
}

static void publish_lists(void) {
    Sb s;
    int co = 0, mt = 0, mtn = 0;
    for (int ci = 1; ci < DB_MAXCI; ci++) if (g_resident[ci]) { mtn++; mt += g_rec[ci]; }
    for (int i = 0; i < g_db.ncamp; i++) {
        const DbCamp* c = &g_db.camp[i];
        int cc = 0;
        for (int r = 0; r < c->nres; r++) cc += g_rec[c->res[r]];
        co += g_own[c->id];
        pin("cl", i, ".on", 1);
        ptn("cl", i, ".name", c->name);
        pin("cl", i, ".cc", cc);
        pin("cl", i, ".n", c->nres);
        pin("cl", i, ".own", g_own[c->id]);
        camp_tag(c, &s);
        ptn("cl", i, ".tag", g_own[c->id] ? "Owned" : s.b);
        sb0(&s); sbs(&s, "module:ci/"); sbs(&s, c->bg); sbs(&s, g_own[c->id] ? "/on@108" : "/off@108");
        ptn("cl", i, ".icon", s.b);
    }
    pi("co", co); pi("co.n", g_db.ncamp);
    pi("mt", mt); pi("mt.n", mtn);
    { Sb t; sb0(&t); sbi(&t, co, 0); sbs(&t, " / "); sbi(&t, g_db.ncamp, 0); ptb("hm.co", t.b);
      sb0(&t); sbi(&t, mt, 0); sbs(&t, " / "); sbi(&t, mtn, 0); ptb("hm.mt", t.b); }
    for (int i = 0; i < g_db.ndng; i++) {
        const DbDng* d = &g_db.dng[i];
        pin("dl", i, ".on", 1);
        ptn("dl", i, ".name", d->name);
        if (d->parsed == 1) {
            int t, n = dng_rec_counts(d, &t);
            sb0(&s); sbi(&s, d->floors, 0); sbs(&s, " floors");
            ptn("dl", i, ".fl", s.b);
            pin("dl", i, ".dc", n);
            pin("dl", i, ".rn", t);
            pin("dl", i, ".has", t > 0);
        }
    }
}

// Dungeons have no painting of their own, so each borrows the camp painting that looks most like it
// (dungeon guide id -> camp painting number). Anything not listed keeps its theme watercolour.
static const u8 kDngBg[][2] = {
    {1, 44}, {49, 44}, {2, 31}, {50, 31}, {3, 24}, {42, 32}, {4, 39}, {5, 25}, {6, 1}, {7, 21}, {8, 34}, {14, 3}, {15, 9},
    {9, 11}, {10, 9}, {11, 57}, {16, 36}, {12, 12}, {13, 29}, {17, 28}, {43, 7}, {18, 19}, {19, 51}, {20, 33}, {21, 7},
    {22, 5}, {23, 14}, {24, 15}, {25, 47}, {26, 16}, {27, 6}, {28, 34}, {29, 10}, {30, 2}, {31, 9}, {32, 22}, {33, 32},
    {34, 23}, {35, 53}, {36, 31}, {37, 29}, {38, 37}, {39, 25}, {40, 49}, {41, 3}, {44, 48}, {45, 35},
    {51, 52}, {52, 12}, {53, 14}, {54, 47}, {55, 1}, {56, 57}, {57, 24}, {58, 19}, {59, 29}, {60, 22}, {61, 41}, {62, 39},
    {63, 3}, {64, 25}, {65, 33}, {66, 25}, {67, 43}, {68, 56},
    {69, 24}, {70, 20}, {71, 34}, {72, 47}, {73, 28}, {74, 31}, {75, 55}, {76, 21}, {77, 43}, {78, 27}, {79, 53},
    {81, 54}, {82, 19}, {83, 45}, {84, 46}, {85, 23}, {86, 22}, {87, 57}, {88, 38}, {89, 35}, {90, 32}, {91, 55},
    {92, 52}, {93, 26}, {94, 25}, {95, 34}, {96, 21}, {97, 16}, {98, 56}, {99, 54},
};

static int dng_bg_num(u32 id) {
    for (u32 k = 0; k < sizeof(kDngBg) / sizeof(kDngBg[0]); k++)
        if (kDngBg[k][0] == id) return kDngBg[k][1];
    return 0;
}

static void publish_dungeon(void) {
    if (g_dsel < 0 || g_dsel >= g_db.ndng) return;
    DbDng* d = &g_db.dng[g_dsel];
    if (d->parsed == 0) db_parse_dungeon(H, d);
    if (d->parsed != 1) return;
    Sb s;
    pi("dd.ok", 1);
    ptb("dd.name", d->name);
    pin("dd.th", d->theme, "", 1);
    pi("dd.hasbg", 0);
    for (u32 k = 0; k < sizeof(kDngBg) / sizeof(kDngBg[0]); k++)
        if (kDngBg[k][0] == d->id) {
            sb0(&s); sbs(&s, "module:cb/bg0"); sbi(&s, kDngBg[k][1] / 10, 0); sbi(&s, kDngBg[k][1] % 10, 0);
            pt("dd.bg", s.b);
            pi("dd.hasbg", 1);
            break;
        }
    sb0(&s); sbi(&s, d->floors, 0); sbs(&s, " floors");
    if (d->nboss) {
        sbs(&s, " \xC2\xB7 Boss on ");
        for (int b = 0; b < d->nboss; b++) { if (b) sbs(&s, ", "); sbi(&s, d->boss[b], 0); sbs(&s, "F"); }
    }
    if (d->kecleon) sbs(&s, " \xC2\xB7 Kecleon Shops");
    if (d->max_team && d->max_team < 3) { sbs(&s, " \xC2\xB7 Team of "); sbi(&s, d->max_team, 0); }
    pt("dd.sub", s.b);
    int t, n = dng_rec_counts(d, &t);
    pi("dd.dc", n); pi("dd.rn", t); pi("dd.has", t > 0);
    int here = g_ui_cur_dng == d->id;
    pi("dd.here", here);
    int pages = d->nrows ? (d->nrows + ROWS - 1) / ROWS : 1;
    if (g_dpage >= pages) g_dpage = pages - 1;
    pi("dd.empty", d->nrows == 0);
    pi("dd.prev", g_dpage > 0);
    pi("dd.next", g_dpage + 1 < pages);
    pi("dd.multi", pages > 1);
    sb0(&s); sbs(&s, "Page "); sbi(&s, g_dpage + 1, 0); sbs(&s, " of "); sbi(&s, pages, 0);
    pt("dd.pg", s.b);
    for (int i = 0; i < ROWS; i++) {
        int r = g_dpage * ROWS + i;
        if (r >= d->nrows) break;
        const DbRow* row = &d->rows[r];
        const DbMon* m = &g_db.mon[row->ci];
        pin("dr", i, ".on", 1);
        ptn("dr", i, ".name", m->name);
        char ft[96];
        floors_text(&row->fl, ft, sizeof(ft), d->up);
        sb0(&s); sbs(&s, ft); sbs(&s, " \xC2\xB7 Lv "); sbi(&s, row->lvmin, 0);
        if (row->lvmax != row->lvmin) { sbs(&s, "\xE2\x80\x93"); sbi(&s, row->lvmax, 0); }
        ptn("dr", i, ".sub", s.b);
        if (m->tex) { sb0(&s); sbs(&s, "module:p/"); sbs(&s, m->tex); sbs(&s, "@80"); ptn("dr", i, ".img", s.b); }
        int f = g_ui_cur_floor;
        int on_floor = here && f >= 1 && f <= 128 && (f <= 64 ? (row->fl.lo >> (f - 1)) & 1 : (row->fl.hi >> (f - 65)) & 1);
        pin("dr", i, ".here", on_floor);
        int can = g_resident[row->ci] && m->camp >= 0;
        pin("dr", i, ".cant", !can);
        if (can) {
            const DbCamp* c = 0;
            for (int k = 0; k < g_db.ncamp; k++) if (g_db.camp[k].id == m->camp) c = &g_db.camp[k];
            int own = g_own[m->camp];
            pin("dr", i, ".cown", own);
            pin("dr", i, ".cneed", !own);
            ptn("dr", i, ".camp", c ? c->name : "");
            pin("dr", i, ".rec", g_rec[row->ci]);
            pin("dr", i, ".nrec", !g_rec[row->ci]);
        }
    }
    for (int i = 0; i < d->nitems && i < DB_MAXITEMS; i++) {
        const DbItem* it = &d->items[i];
        pin("di", i, ".on", 1);
        ptn("di", i, ".name", it->name);
        char ft[96];
        floors_text(&it->fl, ft, sizeof(ft), d->up);
        ptn("di", i, ".fl", ft);
        int tag = it->pct10 >= 50 ? 0 : it->pct10 >= 15 ? 1 : 2;
        pin("di", i, tag == 0 ? ".tc" : tag == 1 ? ".tu" : ".tr", 1);
    }
    pi("dd.noitems", d->nitems == 0);
    pt("dd.inote", d->kecleon ? "Floor items only, most common first. Kecleon Shops can appear here."
                              : "Floor items only, most common first.");
}

// the roomy ten-row layout fits most camps; larger ones use the compact one
static int camp_nav(void) {
    return g_csel >= 0 && g_csel < g_db.ncamp && g_db.camp[g_csel].nres <= 10 ? NAV_CAMPR : NAV_CAMP;
}

static void publish_camp(void) {
    if (g_csel < 0 || g_csel >= g_db.ncamp) return;
    const DbCamp* c = &g_db.camp[g_csel];
    Sb s;
    pi("cd.ok", 1);
    ptb("cd.name", c->name);
    pin("cd.th", c->theme, "", 1);
    sb0(&s); sbs(&s, "module:cb/"); sbs(&s, c->bg);
    pt("cd.bg", s.b);
    sb0(&s);
    if (c->price > 0) {
        sbs(&s, "Wigglytuff's Camp Corner \xC2\xB7 "); sbi(&s, c->price, 1); sbs(&s, " Pok\xC3\xA9");
        if (c->unlock[0] && !unlock_first(c)) sbs(&s, " \xC2\xB7 after a story event");
    } else if (c->unlock[0] && unlock_first(c)) sbs(&s, "Yours from the start of the story");
    else if (c->unlock[0]) sbs(&s, "Opens through the story");
    else sbs(&s, "Legendary camp \xC2\xB7 comes with its Pok\xC3\xA9mon");
    pt("cd.sub", s.b);
    pi("cd.own", g_own[c->id]);
    pi("cd.nown", !g_own[c->id]);
    int cc = 0;
    for (int r = 0; r < c->nres; r++) cc += g_rec[c->res[r]];
    pi("cd.cc", cc); pi("cd.n", c->nres);
    for (int i = 0; i < c->nres && i < CROWS; i++) {
        u16 ci = c->res[i];
        const DbMon* m = &g_db.mon[ci];
        pin("cr", i, ".on", 1);
        ptn("cr", i, ".name", m->name);
        if (m->tex) { sb0(&s); sbs(&s, "module:p/"); sbs(&s, m->tex); sbs(&s, "@80"); ptn("cr", i, ".img", s.b); }
        pin("cr", i, ".rec", g_rec[ci]);
        pin("cr", i, ".nrec", !g_rec[ci]);
        u8 ts[2] = {m->t1, m->t2};
        int slot = 1;
        for (int k = 0; k < 2; k++) {
            const char* tn = ts[k] < 32 ? g_db.type_name[ts[k]] : 0;
            if (!ts[k] || !tn) continue;
            ptn("cr", i, slot == 1 ? ".t1" : ".t2", tn);
            sb0(&s); sbs(&s, "module:t/"); sbs(&s, g_db.type_key[ts[k]]); sbs(&s, "@26");
            ptn("cr", i, slot == 1 ? ".t1i" : ".t2i", s.b);
            slot++;
        }
    }
}

// Evolution, base stats and level-up moves for the species on the card.
static void publish_card2(const DbMon* m, int ci) {
    Sb s;
    int hasf = m->evfrom > 0 && m->evfrom < DB_MAXCI && g_db.mon[m->evfrom].name;
    if (hasf) {
        pt("mc.evf", g_db.mon[m->evfrom].name);
        pi("mc.hasevf", 1);
    }
    DbEvo ev[8];
    int nto = db_evo(ci, ev, 8);
    for (int i = 0; i < nto; i++) {
        pin("e", i, ".on", 1);
        ptn("e", i, ".name", g_db.mon[ev[i].to].name);
        sb0(&s);
        if (ev[i].flags & 1) { sbs(&s, "Lv "); sbi(&s, ev[i].lv, 0); }
        if ((ev[i].flags & 3) == 3) sbs(&s, " + ");
        if (ev[i].flags & 2) {
            sbs(&s, ev[i].item ? ev[i].item : "item");
            if (ev[i].count > 1) { sbs(&s, " x"); sbi(&s, ev[i].count, 0); }
        }
        ptn("e", i, ".req", s.b);
    }
    if (nto) pi("mc.hasevt", 1);
    pi("mc.noev", !nto && !hasf);
    pi("mc.base", nto && !hasf);
    for (int k = 0; k < 6; k++) pin("mc.s", k, "", m->st[k]);
    pi("mc.smax0", g_db.stat_max[0] > 0 ? g_db.stat_max[0] : 1);
    pi("mc.smax1", g_db.stat_max[1] > 0 ? g_db.stat_max[1] : 1);
    u16 mv[26];
    u8 lv[26];
    int n = db_levelup(ci, mv, lv);
    pi("mc.nomoves", n == 0);
    // three columns of nine, filled down each column; the template repeats row by row
    for (int i = 0; i < 27; i++) {
        int k = (i % 3) * 9 + i / 3;
        if (k >= n) continue;
        pin("ml", i, ".on", 1);
        ptn("ml", i, ".name", g_db.waza[mv[k]] ? g_db.waza[mv[k]] : "?");
        pin("ml", i, ".lv", lv[k]);
    }
}

static u32 g_anim;
static int str_same(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }

// frame of a camp sprite's loop: 60 Hz samples -> the game's 8 frames per second (still frame 0 when switched off)
static int use_sprites(void) { return H->get_i64(H->userdata, "@flag:set.sprites", 1) != 0; }

static u32 anim_frame(const char* tex) {
    u32 nf = art_spr_frames(tex);
    if (nf > 1 && H->get_i64(H->userdata, "@flag:set.anim", 1)) return (g_anim * 8 / 60) % nf;
    return 0;
}

static void publish_card(void) {
    int ci = g_card_ci;
    if (ci <= 0 || ci >= DB_MAXCI || !g_db.mon[ci].name) return;
    const DbMon* m = &g_db.mon[ci];
    Sb s;
    pi("mc.ok", 1);
    ptb("mc.name", m->name);
    sb0(&s); sbs(&s, "No. ");
    if (m->dex < 100) sbs(&s, "0");
    if (m->dex < 10) sbs(&s, "0");
    sbi(&s, m->dex, 0);
    pt("mc.no", s.b);
    if (m->tex) {
        // the game's pixel-art camp sprite; the frame advances every few samples while animating
        u32 f = anim_frame(m->tex);
        sb0(&s); sbs(&s, "module:cs/"); sbs(&s, m->tex); sbs(&s, "@"); sbi(&s, (s64)f, 0);
        pt("mc.spr", s.b);
        sb0(&s); sbs(&s, "module:p/"); sbs(&s, m->tex); sbs(&s, "@160");
        pt("mc.img", s.b);
    }
    pi("mc.us", use_sprites());
    pi("mc.ui", !use_sprites());
    u8 ts[2] = {m->t1, m->t2};
    int slot = 1;
    for (int k = 0; k < 2; k++) {
        const char* tn = ts[k] < 32 ? g_db.type_name[ts[k]] : 0;
        if (!ts[k] || !tn) continue;
        pt(slot == 1 ? "mc.t1" : "mc.t2", tn);
        sb0(&s); sbs(&s, "module:t/"); sbs(&s, g_db.type_key[ts[k]]); sbs(&s, "@52");
        pt(slot == 1 ? "mc.t1i" : "mc.t2i", s.b);
        slot++;
    }
    int can = g_resident[ci] && m->camp >= 0;
    pi("mc.cant", !can);
    pi("mc.can", can);
    if (can) {
        const DbCamp* c = 0;
        for (int k = 0; k < g_db.ncamp; k++) if (g_db.camp[k].id == m->camp) c = &g_db.camp[k];
        int own = g_own[m->camp];
        pt("mc.camp", c ? c->name : "");
        pi("mc.cown", own);
        pi("mc.cneed", !own);
        pi("mc.rec", g_rec[ci]);
        pi("mc.nrec", !g_rec[ci]);
    }
    publish_card2(m, ci);
    // every dungeon row that has this species, in the game's dungeon order
    g_card_n = 0;
    for (int di = 0; di < g_db.ndng; di++) {
        const DbDng* d = &g_db.dng[di];
        if (d->parsed != 1) continue;
        for (int r = 0; r < d->nrows && g_card_n < CARD_MAX; r++)
            if (d->rows[r].ci == ci) g_card_hit[g_card_n++] = (CardHit){(u8)di, (u16)r};
    }
    int pages = g_card_n ? (g_card_n + CARD_PER - 1) / CARD_PER : 1;
    if (g_card_page >= pages) g_card_page = pages - 1;
    {
        // panel tint by the first type
        static const char* const kTy[18] = {"Normal", "Fire", "Water", "Grass", "Electric", "Ice", "Fighting", "Poison", "Ground",
                                            "Flying", "Psychic", "Bug", "Rock", "Ghost", "Dragon", "Dark", "Steel", "Fairy"};
        const char* k1 = m->t1 < 32 ? g_db.type_key[m->t1] : 0;
        int ty = 0;
        for (int k = 0; k < 18 && k1; k++) if (str_same(k1, kTy[k])) { ty = k; break; }
        pin("mc.ty", ty, "", 1);
        // background: the camp's painting once recruited, otherwise the first dungeon's theme
        int camp_bg = g_rec[ci] && can;
        const DbCamp* bc = 0;
        if (camp_bg) for (int k = 0; k < g_db.ncamp; k++) if (g_db.camp[k].id == m->camp) bc = &g_db.camp[k];
        if (g_card_from == 3) {
            // opened from the Recruit Log (the Pokedex): the same soft blue paper as that page
            sb0(&s); sbs(&s, "module:bl/0");
            pt("mc.bg", s.b);
            pi("mc.hasbg", 1);
            if (g_card_n > 0) pin("mc.th", g_db.dng[g_card_hit[0].dng].theme, "", 1);
        } else if (bc && bc->bg[0]) {
            sb0(&s); sbs(&s, "module:cb/"); sbs(&s, bc->bg);
            pt("mc.bg", s.b);
            pi("mc.hasbg", 1);
            pin("mc.th", bc->theme, "", 1);
        } else if (g_card_n > 0) {
            // not recruited yet: a painting from the first dungeon it appears in
            int n = dng_bg_num(g_db.dng[g_card_hit[0].dng].id);
            if (n) {
                sb0(&s); sbs(&s, "module:cb/bg0"); sbi(&s, n / 10, 0); sbi(&s, n % 10, 0);
                pt("mc.bg", s.b);
                pi("mc.hasbg", 1);
            }
            pin("mc.th", g_db.dng[g_card_hit[0].dng].theme, "", 1);
        }
    }
    pi("mc.reading", g_db.stage < 2);
    pi("mc.none", g_card_n == 0 && g_db.stage >= 2);
    pi("mc.prev", g_card_page > 0);
    pi("mc.next", g_card_page + 1 < pages);
    pi("mc.multi", pages > 1);
    sb0(&s); sbs(&s, "Page "); sbi(&s, g_card_page + 1, 0); sbs(&s, " of "); sbi(&s, pages, 0);
    pt("mc.pg", s.b);
    sb0(&s); sbi(&s, g_card_n, 0); sbs(&s, g_card_n == 1 ? " place" : " places");
    pt("mc.found", s.b);
    for (int i = 0; i < CARD_PER; i++) {
        int k = g_card_page * CARD_PER + i;
        if (k >= g_card_n) break;
        const DbDng* d = &g_db.dng[g_card_hit[k].dng];
        const DbRow* row = &d->rows[g_card_hit[k].row];
        pin("mr", i, ".on", 1);
        ptn("mr", i, ".name", d->name);
        char ft[96];
        floors_text(&row->fl, ft, sizeof(ft), d->up);
        sb0(&s); sbs(&s, ft); sbs(&s, " \xC2\xB7 Lv "); sbi(&s, row->lvmin, 0);
        if (row->lvmax != row->lvmin) { sbs(&s, "\xE2\x80\x93"); sbi(&s, row->lvmax, 0); }
        ptn("mr", i, ".sub", s.b);
        pin("mr", i, ".here", g_ui_cur_dng == d->id);
    }
}


// ---------------------------------------------------------------- team and bag (home + full bag page)
#define BAG_HOME 12
#define BAG_PER 30
static const char* bag_label(int id, Sb* s) {
    const char* n = db_item_name((u32)id);
    if (n && *n) return n;
    sb0(s); sbs(s, "Item "); sbi(s, id, 0);
    return s->b;
}
static void publish_tb(void) {
    Sb s, t;
    // two home layouts (exploring / not); the manifest can gate a widget on only one bind, so publish both variants
    int ex = g_ui_cur_dng && dng_pos_of(g_ui_cur_dng) >= 0, sp = use_sprites();
    pi("tm.ok", g_tb.team_ok);
    pi("tm.no1", !g_tb.team_ok && ex);
    pi("tm.no2", !g_tb.team_ok && !ex);
    pi("bg.ok", g_tb.bag_ok);
    if (g_tb.team_ok) {
        pi("tm.n", g_tb.team_n);
        pi("tm.preset", g_tb.preset);
        sb0(&s); sbi(&s, g_tb.team_n, 0); sbs(&s, " member"); if (g_tb.team_n != 1) sbs(&s, "s");
        pt("tm.cnt", s.b);
        for (int i = 0; i < 6; i++) {
            int on = i < g_tb.team_n && g_tb.team_ci[i] > 0 && g_tb.team_ci[i] < DB_MAXCI && g_db.mon[g_tb.team_ci[i]].name;
            pin("tm", i, ".on", on);
            pin("tm", i, ".o1", on && ex);
            pin("tm", i, ".o2", on && !ex);
            if (!on) continue;
            const DbMon* m = &g_db.mon[g_tb.team_ci[i]];
            ptn("tm", i, ".name", m->name);
            if (m->tex) {
                u32 f = anim_frame(m->tex);
                sb0(&s); sbs(&s, "module:cs/"); sbs(&s, m->tex); sbs(&s, "@"); sbi(&s, (s64)(100 + f), 0); ptn("tm", i, ".sp1", s.b);
                sb0(&s); sbs(&s, "module:cs/"); sbs(&s, m->tex); sbs(&s, "@"); sbi(&s, (s64)(200 + f), 0); ptn("tm", i, ".sp2", s.b);
                sb0(&s); sbs(&s, "module:p/"); sbs(&s, m->tex); sbs(&s, "@80"); ptn("tm", i, ".ic1", s.b);
                sb0(&s); sbs(&s, "module:p/"); sbs(&s, m->tex); sbs(&s, "@160"); ptn("tm", i, ".ic2", s.b);
            }
            pin("tm", i, ".s1", on && ex && sp);
            pin("tm", i, ".i1", on && ex && !sp);
            pin("tm", i, ".s2", on && !ex && sp);
            pin("tm", i, ".i2", on && !ex && !sp);
        }
    } else {
        for (int i = 0; i < 6; i++) { pin("tm", i, ".on", 0); pin("tm", i, ".o1", 0); pin("tm", i, ".o2", 0); pin("tm", i, ".s1", 0); pin("tm", i, ".i1", 0); pin("tm", i, ".s2", 0); pin("tm", i, ".i2", 0); }
    }
    if (!g_tb.bag_ok) {
        for (int i = 0; i < BAG_HOME; i++) pin("bg", i, ".on", 0);
        pi("bp.n", 0);
        return;
    }
    int n = g_tb.bag_n;
    pi("bg.n", n);
    pi("bg.capv", g_tb.bag_cap);
    pi("bg.empty", n == 0);
    sb0(&s); sbi(&s, g_tb.bag_slots, 0); sbs(&s, " / "); sbi(&s, g_tb.bag_cap, 0);
    pt("bg.cnt", s.b);
    int shown = n <= BAG_HOME ? n : BAG_HOME - 1;
    for (int i = 0; i < BAG_HOME; i++) {
        int on = i < shown;
        pin("bg", i, ".on", on);
        if (!on) continue;
        ptn("bg", i, ".name", bag_label(g_tb.bag_id[i], &t));
        sb0(&s); sbs(&s, "x"); sbi(&s, g_tb.bag_num[i], 0);
        ptn("bg", i, ".n", g_tb.bag_num[i] > 0 ? s.b : "");
        { char k[72]; db_item_key((u32)g_tb.bag_id[i], k, sizeof(k)); sb0(&s); sbs(&s, "module:it/"); sbs(&s, k); sbs(&s, "@40"); ptn("bg", i, ".img", s.b); }
    }
    pi("bg.more", n > BAG_HOME);
    if (n > BAG_HOME) { sb0(&s); sbs(&s, "+"); sbi(&s, n - shown, 0); sbs(&s, " more"); pt("bg.moretxt", s.b); }
    // full bag page: a scrolling list, filtered by category
    static const char* const kCat[7] = {"Food & seeds", "Orbs", "Wands", "Held", "Ammo", "TM", "Other"};
    g_bag_nl = 0;
    for (int i = 0; i < n && i < 96; i++) {
        char k[72];
        int c = db_item_key((u32)g_tb.bag_id[i], k, sizeof(k));
        if (g_bfilter == 0 || g_bfilter == c + 1) g_bag_list[g_bag_nl++] = i;
    }
    pi("bp.n", g_bag_nl); pi("bp.key", g_bfilter);
    pi("bp.empty", g_bag_nl == 0);
    for (int f = 0; f < 8; f++) { pin("bp.f", f, "", g_bfilter == f); pin("bp.nf", f, "", g_bfilter != f); }
    pi("bp.capv", g_tb.bag_cap);
    static int last_nl;
    for (int j = g_bag_nl; j < last_nl; j++) pin("bp", j, ".on", 0);
    last_nl = g_bag_nl;
    for (int j = 0; j < g_bag_nl; j++) {
        int i = g_bag_list[j];
        char k[72];
        int c = db_item_key((u32)g_tb.bag_id[i], k, sizeof(k));
        pin("bp", j, ".on", 1);
        ptn("bp", j, ".name", bag_label(g_tb.bag_id[i], &t));
        sb0(&s); sbs(&s, "x"); sbi(&s, g_tb.bag_num[i], 0);
        ptn("bp", j, ".n", g_tb.bag_num[i] > 0 ? s.b : "");
        ptn("bp", j, ".cat", kCat[c]);
        sb0(&s); sbs(&s, "module:it/"); sbs(&s, k); sbs(&s, "@96");
        ptn("bp", j, ".img", s.b);
    }
    // debug: the first items as the module resolves them
    sb0(&s);
    for (int i = 0; i < 6 && i < n; i++) {
        sbi(&s, g_tb.bag_id[i], 0); sbs(&s, "="); sbs(&s, bag_label(g_tb.bag_id[i], &t));
        sbs(&s, " x"); sbi(&s, g_tb.bag_num[i], 0); sbs(&s, "; ");
    }
    pt("dbg.bagitems", s.b);
}


// ---------------------------------------------------------------- item page (opened from the bag)
static int pop64(u64 v) { int c = 0; while (v) { v &= v - 1; c++; } return c; }
static int str_eq(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static void publish_item(void) {
    Sb s, t;
    if (g_isel <= 0) return;
    const char* nmx = bag_label(g_isel, &t);
    pt("it.name", nmx);
    char k[72];
    static const char* const kCat[7] = {"Food & seeds", "Orbs", "Wands", "Held", "Ammo", "TM", "Other"};
    int c = db_item_key((u32)g_isel, k, sizeof(k));
    pt("it.cat", kCat[c]);
    { const char* ds = db_item_desc((u32)g_isel); pt("it.desc", ds && *ds ? ds : "The guild has no notes on this one yet."); }
    sb0(&s); sbs(&s, "module:it/"); sbs(&s, k); sbs(&s, "@96"); pt("it.img", s.b);
    int have = 0;
    for (int i = 0; i < g_tb.bag_n; i++) if (g_tb.bag_id[i] == g_isel) have = g_tb.bag_num[i];
    sb0(&s); sbs(&s, "x"); sbi(&s, have, 0); pt("it.have", s.b);
    if (g_item_dirty && g_db.stage >= 1) {  // where it drops: best coverage first
        if (g_db.stage >= 2) g_item_dirty = 0;
        struct { int pos, fl, tot; } all[DB_MAXDNG];
        int na = 0, fl_total = 0;
        for (int d = 0; d < g_db.ndng && na < DB_MAXDNG; d++) {
            const DbDng* dg = &g_db.dng[d];
            if (dg->parsed != 1 || !dg->name) continue;
            int best = 0;
            for (int i = 0; i < dg->nitems; i++)
                if (dg->items[i].name && str_eq(dg->items[i].name, nmx)) { int f = pop64(dg->items[i].fl.lo) + pop64(dg->items[i].fl.hi); if (f > best) best = f; }
            if (!best) continue;
            all[na].pos = d; all[na].fl = best; all[na].tot = dg->floors; na++;
            fl_total += best;
        }
        for (int i = 1; i < na; i++) {  // stable insertion sort, share of floors desc (cross-multiplied)
            int j = i - 1; decltype(all[0]) v = all[i];
            while (j >= 0 && (long)all[j].fl * (v.tot ? v.tot : 1) < (long)v.fl * (all[j].tot ? all[j].tot : 1)) { all[j + 1] = all[j]; j--; }
            all[j + 1] = v;
        }
        g_item_nd = na < 8 ? na : 8;
        for (int i = 0; i < g_item_nd; i++) g_item_d[i].pos = all[i].pos, g_item_d[i].fl = all[i].fl, g_item_d[i].tot = all[i].tot;
        pi("it.nd", na); pi("it.fl", fl_total);
    }
    for (int i = 0; i < 8; i++) {
        pin("it.d", i, ".on", i < g_item_nd);
        if (i >= g_item_nd) continue;
        const DbDng* dg = &g_db.dng[g_item_d[i].pos];
        ptn("it.d", i, ".name", dg->name);
        sb0(&s); sbi(&s, g_item_d[i].fl, 0); sbs(&s, " / "); sbi(&s, g_item_d[i].tot, 0); sbs(&s, " floors");
        ptn("it.d", i, ".cnt", s.b);
    }
    pi("it.none", g_item_nd == 0);
}

// ---------------------------------------------------------------- recruit log
static void publish_rlog(void) {
    if (!g_rl_nall) {  // every camp resident, dex order (stable on the creature index)
        for (int ci = 1; ci < DB_MAXCI; ci++) if (g_resident[ci] && g_db.mon[ci].name) g_rl_all[g_rl_nall++] = ci;
        for (int i = 1; i < g_rl_nall; i++) {
            int v = g_rl_all[i], j = i - 1;
            while (j >= 0 && (g_db.mon[g_rl_all[j]].dex > g_db.mon[v].dex)) { g_rl_all[j + 1] = g_rl_all[j]; j--; }
            g_rl_all[j + 1] = v;
        }
    }
    int got = 0, tot = 0;
    g_rl_n = 0;
    for (int i = 0; i < g_rl_nall; i++) {
        int ci = g_rl_all[i];
        int dx = g_db.mon[ci].dex, gn = dx >= 1 && dx <= 151 ? 1 : dx >= 1 && dx <= 251 ? 2 : dx >= 1 && dx <= 386 ? 3 : 4;
        if (g_rl_gen && gn != g_rl_gen) continue;
        tot++;
        got += g_rec[ci];
        if (g_rl_filter == 0 || (g_rl_filter == 1) == (g_rec[ci] != 0)) g_rl_list[g_rl_n++] = ci;
    }
    pi("rl.ok", g_rl_nall > 0);
    pi("rl.c", got); pi("rl.cn", tot);
    pi("rl.n", g_rl_n); pi("rl.key", g_rl_filter + 3 * g_rl_gen);
    for (int f = 0; f < 5; f++) { pin("rl.g", f, "", g_rl_gen == f); pin("rl.ng", f, "", g_rl_gen != f); }
    pi("rl.empty", g_rl_n == 0 && g_rl_nall > 0);
    for (int f = 0; f < 3; f++) { pin("rl.f", f, "", g_rl_filter == f); pin("rl.nf", f, "", g_rl_filter != f); }
    Sb s;
    for (int i = 0; i < g_rl_n; i++) {
        int ci = g_rl_list[i];
        const DbMon* m = &g_db.mon[ci];
        ptn("rl", i, ".name", m->name);
        pin("rl", i, ".own", g_rec[ci] != 0);
        if (m->tex) { sb0(&s); sbs(&s, "module:p/"); sbs(&s, m->tex); sbs(&s, "@80"); ptn("rl", i, ".img", s.b); }
    }
}


// ---------------------------------------------------------------- Wonder Mail page
static void num3(Sb* s, int n) { sbs(s, "#"); if (n < 100) sbs(s, "0"); if (n < 10) sbs(s, "0"); sbi(s, n, 0); }
static void publish_mail(void) {
    Sb s;
    int n = g_nmail, got = 0;
    for (int i = 0; i < n; i++) {
        g_wcl[i] = H->get_i64(H->userdata, nm("@flag:wm", g_mail[i].num, ""), 0) != 0;
        got += g_wcl[i];
    }
    pi("wm.ok", n > 0);
    sb0(&s); sbi(&s, got, 0); sbs(&s, " / "); sbi(&s, n, 0); pt("wm.cnt", s.b);
    for (int f = 0; f < 3; f++) { pin("wm.f", f, "", g_wfilter == f); pin("wm.nf", f, "", g_wfilter != f); }
    g_wnl = 0;
    for (int i = 0; i < n; i++)
        if (g_wfilter == 0 || (g_wfilter == 1 && !g_wcl[i]) || (g_wfilter == 2 && g_wcl[i])) g_wl[g_wnl++] = i;
    pi("wm.n", g_wnl); pi("wm.key", g_wfilter); pi("wm.empty", n > 0 && g_wnl == 0);
    static int last_nl;
    for (int j = g_wnl; j < last_nl; j++) pin("wl", j, ".on", 0);
    last_nl = g_wnl;
    for (int j = 0; j < g_wnl; j++) {
        const DbMail* m = &g_mail[g_wl[j]];
        int c = g_wcl[g_wl[j]];
        pin("wl", j, ".on", 1);
        ptn("wl", j, ".name", m->title ? m->title : "Wonder Mail");
        ptn("wl", j, ".rw", m->special ? "Special request" : "");
        for (int k = 0; k < 3; k++) {
            int h = !m->special && k < m->nrw;
            pin("wl", j, nm_k(".h", k), h);
            if (!h) continue;
            char key[72]; db_item_key(m->rid[k], key, sizeof(key));
            sb0(&s); sbs(&s, "module:it/"); sbs(&s, key); sbs(&s, "@40"); ptn("wl", j, nm_k(".i", k), s.b);
            sb0(&s); sbs(&s, "x"); sbi(&s, m->rq[k], 0); ptn("wl", j, nm_k(".q", k), s.b);
        }
        sb0(&s); num3(&s, m->num); ptn("wl", j, ".num", s.b);
        pin("wl", j, ".cl", c); pin("wl", j, ".nc", !c);
        ptn("wl", j, ".img", "module:mi/0@62");
    }
    if (g_wsel < 0 || g_wsel >= n) { pi("wc.ok", 0); return; }
    const DbMail* m = &g_mail[g_wsel];
    int c = g_wcl[g_wsel];
    pi("wc.ok", 1);
    ptb("wc.name", m->title ? m->title : "Wonder Mail");
    pt("wc.sub", m->special ? "Special request" : "Gift mail");
    sb0(&s); num3(&s, m->num); pt("wc.num", s.b);
    sb0(&s);
    for (int i = 0; i < 8; i++) { if (i == 4) sbs(&s, " "); char ch[2] = {m->code[i], 0}; sbs(&s, ch); }
    ptb("wc.code", s.b);
    pt("wc.rw", m->special ? "This mail carries a special request." : "");
    for (int k = 0; k < 3; k++) {
        int h = !m->special && k < m->nrw;
        pi(wck('h', k), h);
        if (!h) continue;
        char key[72]; db_item_key(m->rid[k], key, sizeof(key));
        sb0(&s); sbs(&s, "module:it/"); sbs(&s, key); sbs(&s, "@80"); pt(wck('i', k), s.b);
        { const char* in = db_item_name(m->rid[k]); pt(wck('n', k), in ? in : ""); }
        sb0(&s); sbs(&s, "x"); sbi(&s, m->rq[k], 0); pt(wck('q', k), s.b);
    }
    pi("wc.cl", c); pi("wc.nc", !c);
    pt("wc.img", "module:mi/0@112");
}

void ui_sample(const EdenDsmodHostApi* host) {
    H = host;
    pi("db.stage", g_db.stage);
    pi("db.err", g_db.err);
    if (g_db.err) pi("db.fail", 1);
    else if (g_db.stage < 1) pi("db.wait", 1);
    if (g_db.stage < 1) return;
    pi("db.ok", 1);
    g_anim++;
    read_flags();
    resolve_taps();
    publish_pulses();
    publish_lists();
    publish_dungeon();
    publish_camp();
    publish_card();
    publish_tb();
    publish_rlog();
    publish_mail();
    publish_item();
    {   // the bag's backdrop follows where you are: the dungeon's painting, otherwise the bag-screen wallpaper
        Sb b; sb0(&b); sbs(&b, "module:rw/0");
        for (u32 k = 0; g_ui_cur_dng && k < sizeof(kDngBg) / sizeof(kDngBg[0]); k++)
            if (kDngBg[k][0] == g_ui_cur_dng) {
                sb0(&b); sbs(&b, "module:cb/bg0"); sbi(&b, kDngBg[k][1] / 10, 0); sbi(&b, kDngBg[k][1] % 10, 0);
                break;
            }
        pt("bp.bg", b.b);
    }
    if (g_ui_cur_dng) {
        int p = dng_pos_of(g_ui_cur_dng);
        if (p >= 0) {
            pi("cur.ok", 1); pt("cur.name", g_db.dng[p].name);
            { char fb[16]; floor_label(g_db.dng[p].up, g_ui_cur_floor, fb, sizeof(fb)); pt("dng.floort", fb); }
            int n = dng_bg_num(g_ui_cur_dng);
            if (n) {
                Sb b; sb0(&b); sbs(&b, "module:st/bg0"); sbi(&b, n / 10, 0); sbi(&b, n % 10, 0);
                pt("cur.st", b.b);
            }
        }
    }
}
