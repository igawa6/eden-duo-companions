// SPDX-FileCopyrightText: Copyright 2026 Shimirus
// SPDX-License-Identifier: GPL-3.0-or-later

// Don't Starve (Switch 1.0.10) live reader for the second screen. It never calls write_memory: it reads the
// game's Lua tables (what is carried, what is known, the recipes) and the explored flags of the ground grid, and takes
// the icons from the player's own romfs when they are drawn. No game file is part of the package.
#include "dstarve_luajit.h"
#include "core/mods/dsmod_module_extensions.h"
using namespace lj;
namespace {
constexpr u64 TID = 0x0100751007ADA000ull;
constexpr u8 BUILD[8] = {0x56, 0x49, 0x32, 0x5a, 0xfa, 0x6f, 0x4f, 0x47};
constexpr u64 O_GAME = 0x5480C8, VT_TRANSFORM = 0x516EF8, VT_MAP = 0x5143E0, VT_MINI = 0x510688;
constexpr int MAXREC = 640, MAXROW = 60, MAXG = 640;
// ---- small text helpers
struct Out {
    char *b;
    u32 cap, n = 0;
    Out(char *p, u32 c) : b(p), cap(c) { b[0] = 0; }
    void s(const char *t) {
        while (*t && n + 1 < cap)
            b[n++] = *t++;
        b[n] = 0;
    }
    void i(s64 v) {
        char t[24];
        int k = 0;
        if (v < 0) {
            s("-");
            v = -v;
        }
        do
            t[k++] = (char)('0' + v % 10);
        while (v /= 10);
        while (k && n + 1 < cap)
            b[n++] = t[--k];
        b[n] = 0;
    }
};
template <int N> struct Name {
    char b[N];
    operator const char *() const { return b; }
};
Name<24> nm(const char *p, int i, const char *q) {
    Name<24> r;
    Out o(r.b, 24);
    o.s(p);
    o.i(i);
    o.s(q);
    return r;
}
bool same(const char *a, const char *b) {
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}
void upper(const char *s, char *d, u32 cap) {
    u32 n = 0;
    for (; *s && n + 1 < cap; s++)
        d[n++] = *s >= 'a' && *s <= 'z' ? *s - 32 : *s;
    d[n] = 0;
}
s32 ceili(double v) {
    s32 i = (s32)v;
    return i < v ? i + 1 : i;
}
s32 floori(double v) {
    s32 i = (s32)v;
    return i > v ? i - 1 : i;
}
double sn(double x) {
    constexpr double P = 3.14159265358979323846;
    while (x > P)
        x -= 2 * P;
    while (x < -P)
        x += 2 * P;
    double t = x, r = x;
    for (int k = 1; k < 12; k++) {
        t *= -x * x / ((2 * k) * (2 * k + 1));
        r += t;
    }
    return r;
}
// ---- the game's state
TV table_of(u64 p) { return ((u64)(u32)T_TAB << 47) | p; }
struct Root {
    u64 L = 0;
    TV G = NIL, player = NIL;
};
bool isent(Host *h, TV e) { return istab(e) && istab(gets(h, e, "components")); }
TV entity(Host *h, TV G, const char *fn) {
    TV f = gets(h, G, fn);
    for (int i = 0; i < 4; i++) {
        TV u = upv(h, f, i);
        if (isent(h, u)) return u;
    }
    return NIL;
}
bool root(Host *h, Root &r) {
    u64 g = get<u64>(h, h->main_base + O_GAME);
    if (!g || get<u8>(h, g + 0xD8, 1) == 1) return false;
    u64 sim = get<u64>(h, g + 0x28);
    if (!sim) return false;
    r.L = get<u64>(h, sim + 0x50);
    if (!r.L || get<u64>(h, get<u64>(h, r.L + 0x10) + 0xC8) != r.L) return false;
    r.G = table_of(get<u64>(h, r.L + 0x48));
    if (tag(gets(h, r.G, "TheSim")) == T_NIL) return false;
    return true;
}
// The C++ component behind a Lua userdata, checked by its vtable; the engine's own staleness rule first.
u64 comp(Host *h, TV u, u64 vt) {
    if (tag(u) != T_UD) return 0;
    u64 p = get<u64>(h, ptr(u) + 0x30);
    struct {
        u64 c, m;
        u32 guid, gen;
    } d;
    if (!p || !rd(h, p, &d, sizeof d)) return 0;
    vt += h->main_base;
    if (d.c && d.m && get<u32>(h, d.m + 0x30, ~0u) <= d.gen && get<u64>(h, d.c) == vt) return d.c;
    if (!d.m) return 0;
    u64 es = get<u64>(h, d.m + 0x28);
    if (!es) return 0;
    u64 a = get<u64>(h, es + 0x90), b = get<u64>(h, es + 0x98);
    if (b < a || b - a > (1u << 24)) return 0;
    u64 lo = 0, hi = (b - a) / 8;
    while (lo < hi) {
        u64 m = (lo + hi) / 2, e = get<u64>(h, a + 8 * m);
        u32 g = get<u32>(h, e + 8);
        if (g == d.guid) {
            u64 x = get<u64>(h, e + 0x78), y = get<u64>(h, e + 0x80);
            if (y < x || y - x > 8 * 64) return 0;
            for (; x < y; x += 8) {
                u64 c = get<u64>(h, x);
                if (get<u64>(h, c) == vt) return c;
            }
            return 0;
        }
        if (g < d.guid)
            lo = m + 1;
        else
            hi = m;
    }
    return 0;
}
bool where(Host *h, TV ent, float &x, float &z) {
    u64 c = comp(h, gets(h, ent, "Transform"), VT_TRANSFORM);
    float p[3];
    if (!c || !rd(h, c + 0x3C, p, 12) || !(p[0] > -1e5f && p[0] < 1e5f && p[2] > -1e5f && p[2] < 1e5f)) return false;
    x = p[0];
    z = p[2];
    return true;
}
// ---- names and icons
void label_of(Host *h, TV names, const char *prefab, char *o, u32 cap) {
    char u[64];
    upper(prefab, u, 64);
    TV v = gets(h, names, u);
    if (istab(v)) v = first(h, v);
    if (!text(h, v, o, cap)) {
        Out t(o, cap);
        t.s(prefab);
    }
    if (same(prefab, "hammer") && same(o, "D\xC3\xA9truire")) Out(o, cap).s("Marteau");
} // the French text of the game gives the tool the name of its action
void icon_key(char *o, u32 cap, const char *atlas, const char *img) {
    Out t(o, cap);
    t.s("module:i:");
    t.s(atlas);
    t.s("|");
    t.s(img);
}
// ---- what is carried
struct Slot {
    bool on;
    u32 guid;
    char src[136], name[56], cnt[12], pct[12];
    s32 n;
    s32 cls;
    char prefab[40];
};
struct Bag {
    char p[40];
    double n;
};
struct Carried {
    Slot inv[16], eq[3], bag[16], hand;
    int ninv, nbag;
    Bag tot[96];
    int nt;
};
void add(Carried &c, const char *p, double n) {
    for (int i = 0; i < c.nt; i++)
        if (same(c.tot[i].p, p)) {
            c.tot[i].n += n;
            return;
        }
    if (c.nt < 96) {
        Out o(c.tot[c.nt].p, 40);
        o.s(p);
        c.tot[c.nt++].n = n;
    }
}
double have(const Carried &c, const char *p) {
    for (int i = 0; i < c.nt; i++)
        if (same(c.tot[i].p, p)) return c.tot[i].n;
    return 0;
}
void item(Host *h, TV names, TV e, Slot &s) {
    s = {};
    if (!istab(e) || !text(h, geto(h, e, "prefab"), s.prefab, 40)) return;
    s.on = true;
    s.guid = (u32)num(geto(h, e, "GUID"));
    TV c = gets(h, e, "components"), v = gets(h, c, "stackable");
    s.n = istab(v) ? (s32)num(geto(h, v, "stacksize"), 1) : 1;
    char a[64], im[48];
    v = gets(h, c, "inventoryitem");
    text(h, geto(h, v, "atlasname"), a, 64);
    if (!text(h, geto(h, v, "imagename"), im, 44)) {
        Out o(im, 44);
        o.s(s.prefab);
    }
    Out(im + strlen(im), (u32)(48 - strlen(im))).s(".tex");
    icon_key(s.src, 136, a, im);
    label_of(h, names, s.prefab, s.name, 56);
    {
        Out o(s.cnt, 12);
        if (istab(v) && istab(gets(h, c, "stackable"))) {
            o.s("x");
            o.i(s.n);
        }
    }
    static const char *const W[4][3] = {{"finiteuses", "current", "total"},
                                        {"fueled", "currentfuel", "maxfuel"},
                                        {"armor", "condition", "maxcondition"},
                                        {"perishable", "perishremainingtime", "perishtime"}};
    for (auto &w : W) {
        TV k = gets(h, c, w[0]);
        if (!istab(k)) continue;
        double m = num(geto(h, k, w[2])), q = num(geto(h, k, w[1]), m);
        if (m <= 0) continue;
        q = q / m;
        if (q > 1) q = 1;
        if (q < 0) q = 0;
        Out o(s.pct, 12);
        o.i(ceili(q * 100 - 1e-6));
        o.s("%");
        s.cls = q > .5 ? 1 : q > .2 ? 2 : 3;
        break;
    }
}
void count(Host *h, Carried &c, TV e) {
    char p[40];
    if (!istab(e) || !text(h, geto(h, e, "prefab"), p, 40)) return;
    TV s = path(h, e, "components", "stackable");
    add(c, p, istab(s) ? num(geto(h, s, "stacksize"), 1) : 1);
}
void container(Host *h, Carried &c, TV e, TV names, Slot *sl, int *n) {
    TV k = path(h, e, "components", "container");
    if (!istab(k)) return;
    if (n) {
        *n = (int)num(geto(h, k, "numslots"), 8);
        if (*n < 0) *n = 0;
        if (*n > 16) *n = 16;
    }
    bool craft = !truthy(gets(h, k, "excludefromcrafting"));
    It it(h, geto(h, k, "slots"));
    TV i, v;
    for (int g = 0; g < 64 && it.next(i, v); g++) {
        int x = (int)num(i, -1);
        if (sl && x >= 1 && x <= 16) item(h, names, v, sl[x - 1]);
        if (craft) count(h, c, v);
    }
}
bool carried(Host *h, const Root &r, TV names, Carried &c) {
    memset(&c, 0, sizeof c);
    TV inv = path(h, r.player, "components", "inventory");
    if (!istab(inv)) return false;
    c.ninv = (int)num(geto(h, inv, "maxslots"), 15);
    if (c.ninv < 0) c.ninv = 0;
    if (c.ninv > 16) c.ninv = 16;
    {
        It it(h, geto(h, inv, "itemslots"));
        TV i, v;
        for (int g = 0; g < 64 && it.next(i, v); g++) {
            int x = (int)num(i, -1);
            if (x >= 1 && x <= 16) item(h, names, v, c.inv[x - 1]);
            count(h, c, v);
        }
    }
    TV q = geto(h, inv, "equipslots");
    static const char *const E[3] = {"hands", "body", "head"};
    for (int i = 0; i < 3; i++)
        item(h, names, gets(h, q, E[i]), c.eq[i]);
    TV a = geto(h, inv, "activeitem");
    if (istab(a)) {
        item(h, names, a, c.hand);
        count(h, c, a);
    }
    TV o = geto(h, inv, "overflow");
    if (istab(o)) container(h, c, o, names, c.bag, &c.nbag);
    {
        It it(h, geto(h, inv, "opencontainers"));
        TV k, v;
        for (int g = 0; g < 16 && it.next(k, v); g++)
            if (istab(k) && ptr(k) != ptr(o) && truthy(v)) container(h, c, k, names, nullptr, nullptr);
    }
    return true;
}
// ---- recipes: read a few per tick into the back copy, then swapped
struct Ing {
    char type[40], src[136];
    double amount;
};
constexpr int MAXCAT = 24;
struct Cat {
    char str[24], name[40], src[136];
    double sort;
};
struct Rec {
    s8 cat;
    char name[40], label[56], src[136];
    double sort;
    int tab;
    bool nounlock;
    int nlev;
    struct {
        char k[16];
        double v;
    } lev[6];
    int ning;
    Ing ing[6];
};
struct Book {
    Rec r[MAXREC];
    int n;
    Cat c[MAXCAT];
    int nc;
};
Book book[2];
int front = 0;
bool ready = false;
u64 bookL = 0, bookT = 0, bat = 0;
u32 bsz = 0;
void recipe(Host *h, TV names, TV v, Rec &r) {
    r.ning = 0;
    r.nlev = 0;
    text(h, geto(h, v, "name"), r.name, 40);
    label_of(h, names, r.name, r.label, 56);
    char a[64], im[48];
    text(h, geto(h, v, "atlas"), a, 64);
    if (!text(h, geto(h, v, "image"), im, 48)) {
        Out o(im, 48);
        o.s(r.name);
        o.s(".tex");
    }
    icon_key(r.src, 136, a, im);
    r.sort = num(geto(h, v, "sortkey"), 9999);
    r.tab = (int)num(path(h, v, "tab", "sort"), 50);
    r.nounlock = truthy(geto(h, v, "nounlock"));
    {
        It it(h, geto(h, v, "level"));
        TV k, x;
        for (int g = 0; g < 16 && r.nlev < 6 && it.next(k, x); g++)
            if (num(x) > 0) {
                text(h, k, r.lev[r.nlev].k, 16);
                r.lev[r.nlev++].v = num(x);
            }
    }
    {
        It it(h, geto(h, v, "ingredients"));
        TV k, x;
        for (int g = 0; g < 16 && r.ning < 6 && it.next(k, x); g++) {
            Ing &y = r.ing[r.ning];
            if (!text(h, geto(h, x, "type"), y.type, 40)) continue;
            y.amount = num(geto(h, x, "amount"), 1);
            text(h, geto(h, x, "atlas"), a, 64);
            Out o(im, 48);
            o.s(y.type);
            o.s(".tex");
            icon_key(y.src, 136, a, im);
            r.ning++;
        }
    }
}
// The game's own crafting categories, in its order.
s8 category(Host *h, const Root &r, Book &b, TV t) {
    char q[24];
    if (!istab(t) || !text(h, gets(h, t, "str"), q, 24)) return -1;
    if (truthy(gets(h, t, "isReno"))) {
        t = gets(h, gets(h, r.G, "RECIPETABS"), "HOME");
        if (!text(h, gets(h, t, "str"), q, 24)) return -1;
    } // house renovation goes with the home tab, as in the game
    for (int i = 0; i < b.nc; i++)
        if (same(b.c[i].str, q)) return (s8)i;
    if (b.nc == MAXCAT) return -1;
    Cat &c = b.c[b.nc];
    Out(c.str, 24).s(q);
    c.sort = num(gets(h, t, "sort"), 50) + num(gets(h, t, "priority")) / 100;
    TV v = gets(h, path(h, r.G, "STRINGS", "TABS"), q);
    if (istab(v)) v = first(h, v);
    if (!text(h, v, c.name, 40)) Out(c.name, 40).s(q);
    char a[64], im[48];
    text(h, gets(h, t, "icon_atlas"), a, 64);
    if (!a[0]) Out(a, 64).s("images/hud.xml");
    c.src[0] = 0;
    if (text(h, gets(h, t, "icon"), im, 48)) icon_key(c.src, 136, a, im);
    return (s8)b.nc++;
}
bool books(Host *h, const Root &r, TV names) {
    TV t = gets(h, r.G, "Recipes");
    Tab o;
    if (!tab(h, t, o)) return false;
    bool sw = false;
    Book &b = book[1 - front];
    if (bookL != r.L || bookT != o.node || bsz != o.hmask) {
        if (bookL != r.L) ready = false;
        bookL = r.L;
        bookT = o.node;
        bsz = o.hmask;
        bat = 0;
        b.n = b.nc = 0;
    }
    It it(h, t, bat);
    TV k, v;
    int lim = ready ? 1 : 12;
    while (lim--) {
        if (!it.next(k, v)) {
            if (it.ok && b.n) {
                front = 1 - front;
                ready = sw = true;
            }
            book[1 - front].n = book[1 - front].nc = 0;
            bat = 0;
            return sw;
        }
        if (istab(v) && b.n < MAXREC) {
            recipe(h, names, v, b.r[b.n]);
            if (b.r[b.n].name[0]) {
                b.r[b.n].cat = category(h, r, b, geto(h, v, "tab"));
                b.n++;
            }
        }
    }
    bat = it.at;
    return sw;
}
// ---- what can be made
struct Row {
    s16 r;
    s8 state;
}; // 0 known, 1 paid already (only to be placed), 2 new, at the machine nearby
struct Lists {
    Row can[MAXREC], miss[MAXREC];
    int nc, nm;
    double mod;
    bool free;
};
u32 known[1024];
int nknown;
bool knows(u32 hs) {
    for (int i = 0; i < nknown; i++)
        if (known[i] == hs) return true;
    return false;
}
s32 need(const Lists &l, const Ing &g) {
    s32 n = ceili(g.amount * l.mod - 1e-9);
    return n < 1 ? 1 : n;
}
void sorted(Row *a, int n, const Book &b) {
    for (int i = 1; i < n; i++) {
        Row x = a[i];
        const Rec &p = b.r[x.r];
        int j = i;
        for (; j; j--) {
            const Rec &q = b.r[a[j - 1].r];
            if (q.tab < p.tab || (q.tab == p.tab && q.sort <= p.sort)) break;
            a[j] = a[j - 1];
        }
        a[j] = x;
    }
}
void lists(Host *h, const Root &r, const Carried &c, Lists &l) {
    l.nc = l.nm = 0;
    TV b = path(h, r.player, "components", "builder");
    if (!istab(b) || !ready) return;
    const Book &k = book[front];
    l.mod = num(geto(h, b, "ingredientmod"), 1);
    l.free = truthy(geto(h, b, "freebuildmode"));
    nknown = 0;
    {
        It it(h, geto(h, b, "recipes"));
        TV i, v;
        for (int g = 0; g < 4096 && nknown < 1024 && it.next(i, v); g++)
            if (isstr(v)) known[nknown++] = get<u32>(h, ptr(v) + 0xC);
    }
    TV acc = geto(h, b, "accessible_tech_trees"), buf = geto(h, b, "buffered_builds");
    struct {
        char k[16];
        double bonus, near;
    } L[16];
    int nl = 0;
    for (int i = 0; i < k.n; i++) {
        const Rec &q = k.r[i];
        bool kn = true, pr = true;
        for (int j = 0; j < q.nlev; j++) {
            int x = 0;
            while (x < nl && !same(L[x].k, q.lev[j].k))
                x++;
            if (x == nl) {
                if (nl == 16) {
                    kn = pr = false;
                    break;
                }
                Out(L[x].k, 16).s(q.lev[j].k);
                char f[32];
                Out o(f, 32);
                for (const char *s = q.lev[j].k; *s; s++) {
                    char z[2] = {(char)(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s), 0};
                    o.s(z);
                }
                o.s("_bonus");
                L[x].bonus = num(geto(h, b, f));
                L[x].near = num(gets(h, acc, q.lev[j].k));
                nl++;
            }
            if (q.lev[j].v > L[x].bonus) kn = false;
            if (q.lev[j].v > L[x].near) pr = false;
        }
        if (!kn) kn = l.free || knows(hash(q.name, (u32)strlen(q.name)));
        bool bf = truthy(gets(h, buf, q.name));
        if (!kn && !pr && !bf) continue;
        bool en = true;
        if (!l.free)
            for (int j = 0; j < q.ning; j++)
                if (have(c, q.ing[j].type) < need(l, q.ing[j])) en = false;
        Row w{(s16)i, (s8)(bf ? 1 : kn ? 0 : 2)};
        if (en || bf)
            l.can[l.nc++] = w;
        else
            l.miss[l.nm++] = w;
    }
    sorted(l.can, l.nc, k);
    sorted(l.miss, l.nm, k);
}
u64 T = 0, lastok = 0;
// ---- map: parameters are chosen on the tick thread, the picture is painted on the asset worker
struct View {
    u64 seq;
    u64 grid;
    int w, h;
    double cx, cz, span, co, si;
}; // screen right = (-si,co), down = (co,si) in (x,z)
struct Grid {
    s32 w, h;
    u64 tiles;
    u64 pad;
    float size;
};
#include "dstarve_map.inc"
void mapreset() {
    mapon = false;
    {
        Lock l;
        nic[0] = nic[1] = 0;
    }
    iat = rat = rnode = 0;
    rdone = false;
    __atomic_store_n(&nrp, 0, __ATOMIC_RELEASE);
    for (int i = 0; i < 4; i++)
        qid[i] = qsig[i] = qT[i] = 0;
}
// ---- icons out of the player's romfs: KTEX, linear DXT1/DXT5, rows stored bottom-up; positions from the atlas XML
char xml[600000];
u32 xn = 0;
char xpath[96];
u8 row4[64 * 1024];
u32 rom(Host *h, const char *p, u64 at, void *o, size_t n) {
    return h->read_romfs ? (u32)h->read_romfs(h->userdata, p, at, o, n) : 0;
}
double dec(const char *s) {
    double v = 0, f = 1;
    bool d = false, neg = false;
    if (*s == '-') {
        neg = true;
        s++;
    }
    for (;; s++) {
        if (*s == '.' && !d) {
            d = true;
            continue;
        }
        if (*s < '0' || *s > '9') break;
        if (d)
            v += (*s - '0') * (f /= 10);
        else
            v = v * 10 + (*s - '0');
    }
    return neg ? -v : v;
}
bool attr(const char *e, const char *end, const char *k, double &v) {
    u32 n = (u32)strlen(k);
    for (; e + n + 2 < end; e++)
        if (e[0] == ' ' && !memcmp(e + 1, k, n) && e[n + 1] == '=') {
            v = dec(e + n + 3);
            return true;
        }
    return false;
}
bool loadxml(Host *h, const char *p) {
    if (xn && same(p, xpath)) return true;
    u32 n = rom(h, p, 0, nullptr, 0);
    if (!n || n >= sizeof xml) return false;
    if (rom(h, p, 0, xml, n) != n) return false;
    xn = n;
    xml[n] = 0;
    Out(xpath, 96).s(p);
    return true;
}
#include "dstarve_textures.inc"
#include "dstarve_font.inc"
EdenDsmodBool Image(void *, Host *h, const char *key, void *rc, EdenDsmodImageSink sink) {
    if (!key || strlen(key) > 200 || memcmp(key, "module:", 7)) return 0;
    const char *k = key + 7;
    if (same(k, "font")) return fontimage(rc, sink);
    if (k[0] == 'q' && k[1] == ':') {
        u64 q = 0;
        for (k += 2; *k >= '0' && *k <= '9'; k++)
            q = q * 10 + (u64)(*k - '0');
        return paint(h, q, rc, sink);
    }
    if (k[0] == 'i' && k[1] == ':') {
        char a[96];
        Out o(a, 96);
        k += 2;
        while (*k && *k != '|') {
            char z[2] = {*k++, 0};
            o.s(z);
        }
        if (*k != '|') return 0;
        k++;
        for (auto p : ROOTS) {
            if (a[0]) {
                char f[128];
                Out q(f, 96);
                q.s(p);
                q.s(a);
                if (cut(h, f, k, rc, sink)) return 1;
            }
        }
        for (auto p : ITEMS)
            if (cut(h, p, k, rc, sink)) return 1;
        return 0;
    }
    return 0;
}
Carried car;
Lists li;
bool havecar = false;
Root R;
float px_ = 0, pz_ = 0;
bool pos = false;
// ---- asking the game: a short Lua text goes into the mailbox, the guest helper runs it on the game's thread
// (native/helper/dstarve_guest_helper.c)
#include "dstarve_agent.inc"
constexpr u32 MAGIC = 0x31435344u, M_BEAT = 4, M_REQ = 8, M_LEN = 12, M_DONE = 16, M_STAT = 20, M_L = 32, M_ERR = 40,
              M_TEXT = 256;
constexpr s64 AGENT = 130;
EdenDsmodHostExtensions X;
bool haveX = false, armed = false, agent = false;
u32 beat = 0, lastreq = 0;
u64 beatT = 0, tries = 0;
char Q[6][128];
int qn = 0;
u64 menuT = 0;
u32 mguid = 0;
bool mopen = false;
Slot mslot;
s64 cseq = -1;
int toast = 0;
u64 toastT = 0;
s64 potst = 0;
TV AG = NIL;
bool m32(u32 o, u32 &v) { return haveX && X.load_u32 && X.load_u32(X.userdata, o, &v); }
bool w32(u32 o, u32 v) { return haveX && X.store_u32 && X.store_u32(X.userdata, o, v); }
bool idle() {
    u32 a, b;
    return m32(M_REQ, a) && m32(M_DONE, b) && a == b;
}
bool post(const char *t, u32 n, u64 L) {
    if (!idle() || n > X.mailbox_size - M_TEXT) return false;
    for (u32 i = 0; i < n; i += 8) {
        u64 v = 0;
        memcpy(&v, t + i, n - i < 8 ? n - i : 8);
        if (!X.store_u64(X.userdata, M_TEXT + i, v)) return false;
    }
    u32 q = 0;
    m32(M_REQ, q);
    if (!w32(M_LEN, n) || !X.store_u64(X.userdata, M_L, L)) return false;
    lastreq = q + 1;
    return w32(M_REQ, q + 1);
}
void ask(const char *fn, s64 a, s64 b = -1, const char *str = nullptr) {
    if (qn >= 6 || !agent) return;
    Out o(Q[qn++], 128);
    o.s("DSCompanion.");
    o.s(fn);
    o.s("(");
    if (str) {
        o.s("\"");
        o.s(str);
        o.s("\"");
    } else
        o.i(a);
    if (b >= 0) {
        o.s(",");
        o.i(b);
    }
    o.s(")");
}
bool plain(const char *s) {
    if (!*s) return false;
    for (; *s; s++)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '_'))
            return false;
    return true;
}
bool alive() { return armed && T - beatT < 90; }
void talk(Host *h, const Root &r, bool ok, bool potpage) {
    if (!haveX) return;
    if (!armed) armed = w32(0, MAGIC);
    u32 b = 0;
    if (m32(M_BEAT, b) && b != beat) {
        beat = b;
        beatT = T;
    }
    if (!ok) {
        qn = 0;
        agent = false;
        AG = NIL;
        mopen = false;
        return;
    }
    AG = gets(h, r.G, "DSCompanion");
    agent = istab(AG) && num(gets(h, AG, "v")) == AGENT;
    if (!alive() || !idle()) return;
    u32 st = 0;
    if (lastreq && m32(M_STAT, st) && st) {
        char e[232];
        Out o(e, 16);
        o.s("companion: ");
        u64 v;
        u32 at = 11;
        for (u32 i = 0; i < 216; i += 8) {
            if (!X.load_u64(X.userdata, M_ERR + i, &v)) break;
            memcpy(e + at + i, &v, 8);
        }
        e[at + 216] = 0;
        if (tries < 40) {
            h->log(h->userdata, EDEN_DSMOD_LOG_WARNING, e);
            tries++;
        }
        lastreq = 0;
    }
    if (!agent) {
        if (T % 30 == 5) post(AGENT_LUA, sizeof AGENT_LUA - 1, r.L);
        return;
    }
    if (qn) {
        if (post(Q[0], (u32)strlen(Q[0]), r.L)) {
            for (int i = 1; i < qn; i++)
                memcpy(Q[i - 1], Q[i], 128);
            qn--;
        }
        return;
    }
    if (potpage ? T % 2 == 0 : T % 60 == 7) {
        const char *t = potpage ? "DSCompanion.tick(true)" : "DSCompanion.tick(false)";
        post(t, (u32)strlen(t), r.L);
    }
}
const Slot *slotat(s64 k) {
    return k >= 0 && k < 16    ? &car.inv[k]
           : k >= 20 && k < 23 ? &car.eq[k - 20]
           : k == 23           ? &car.hand
           : k >= 30 && k < 46 ? &car.bag[k - 30]
                               : nullptr;
}
bool carries(u32 g) {
    for (int k = 0; k < 46; k++) {
        const Slot *s = slotat(k);
        if (s && s->on && s->guid == g) return true;
    }
    return false;
}
void ptext(Host *h, TV t, const char *k, const char *name) {
    char b[160];
    text(h, gets(h, t, k), b, 160);
    h->publish_text(h->userdata, name, b);
}
TV at(Host *h, TV t, int i) {
    Tab o;
    return tab(h, t, o) && (u32)i < o.asize ? get<TV>(h, o.array + 8 * (u64)i, NIL) : NIL;
}
char dish[32][40];
int ndish = 0;
void stat(Host *h, TV e, const char *k, const char *name) {
    double v = num(gets(h, e, k));
    char b[24];
    Out o(b, 24);
    if (v < 0) {
        o.s("-");
        v = -v;
    } else if (v > 0)
        o.s("+");
    s64 t = (s64)(v * 10 + .5);
    o.i(t / 10);
    if (t % 10) {
        o.s(".");
        o.i(t % 10);
    }
    h->publish_text(h->userdata, name, b);
}
void answers(Host *h, const char *pg) {
    void *u = h->userdata;
    bool can = agent && alive();
    h->publish_i64(u, "act", can);
    if (can) {
        s64 q = (s64)num(gets(h, AG, "cseq"));
        if (cseq >= 0 && q != cseq && q > 0) {
            toast = (int)num(gets(h, AG, "code"));
            toastT = T;
        }
        cseq = q;
        potst = (s64)num(gets(h, AG, "pot"));
    } else {
        cseq = -1;
        potst = 0;
    }
    if (toast && T - toastT > 170) toast = 0;
    h->publish_i64(u, "toast", toast);
    h->publish_i64(u, "pot.st", potst);
    h->publish_i64(u, "pot.on", potst > 0);
    if (mopen && (!can || !same(pg, "objets") || !carries(mguid))) mopen = false;
    bool got = mopen && (u32)num(gets(h, AG, "item")) == mguid && (u64)num(gets(h, AG, "seq")) == menuT;
    h->publish_i64(u, "menu.on", mopen);
    h->publish_i64(u, "menu.got", got);
    if (mopen) {
        h->publish_text(u, "menu.src", mslot.src);
        h->publish_text(u, "menu.name", mslot.name);
        h->publish_text(u, "menu.cnt", mslot.cnt);
        int n = got ? (int)num(gets(h, AG, "n")) : 0;
        if (n > 12) n = 12;
        h->publish_i64(u, "menu.n", n);
        h->publish_i64(u, "menu.many", got && num(gets(h, AG, "many")) > 0);
        TV o = gets(h, AG, "opt");
        for (int i = 0; i < n; i++) {
            TV e = at(h, o, i + 1);
            ptext(h, e, "s", nm("o", i, ".s"));
            ptext(h, e, "t", nm("o", i, ".t"));
        }
    }
    if (same(pg, "marmite") && can) {
        h->publish_i64(u, "pot.left", (s64)num(gets(h, AG, "left")));
        ptext(h, AG, "pname", "pot.name");
        TV d = gets(h, AG, "dish");
        int n = (int)num(gets(h, AG, "dn"));
        if (n > 32) n = 32;
        if (n < 0 || potst == 0) n = 0;
        ndish = 0;
        for (int i = 0; i < n; i++) {
            TV e = at(h, d, i + 1);
            if (!text(h, gets(h, e, "id"), dish[i], 40)) break;
            ndish++;
            char im[48], k[136];
            Out o(im, 48);
            o.s(dish[i]);
            o.s(".tex");
            icon_key(k, 136, "", im);
            h->publish_text(u, nm("d", i, ".src"), k);
            ptext(h, e, "name", nm("d", i, ".name"));
            ptext(h, e, "txt", nm("d", i, ".txt"));
            h->publish_i64(u, nm("d", i, ".pct"), (s64)num(gets(h, e, "pct")));
            stat(h, e, "hp", nm("d", i, ".hp"));
            stat(h, e, "hu", nm("d", i, ".hu"));
            stat(h, e, "sa", nm("d", i, ".sa"));
        }
        h->publish_i64(u, "d.n", ndish);
        h->publish_i64(u, "d.h", ndish * 170);
        h->publish_i64(u, "d.none", ndish == 0 && potst > 0 && num(gets(h, AG, "dseq")) > 0);
    }
}
char csel[24] = "", cstr[16][24];
int nstrip = 0;
Row vis[MAXREC];
int nvis = 0;
bool viscan = false;
EdenDsmodBool Act(void *, const char *a, s64 v) {
    if (a && same(a, "cat")) {
        if (v < 0)
            csel[0] = 0;
        else if (v < nstrip)
            Out(csel, 24).s(cstr[v]);
        else
            return 0;
        return 1;
    }
    if (!a || !havecar || !agent || !alive()) return 0;
    if (same(a, "it")) {
        const Slot *s = slotat(v);
        if (!s || !s->on || !s->guid) return 0;
        mslot = *s;
        mguid = s->guid;
        mopen = true;
        menuT = T;
        ask("look", mguid, (s64)menuT);
        return 1;
    }
    if (same(a, "close")) {
        mopen = false;
        return 1;
    }
    if (same(a, "op") && mopen) {
        ask("act", mguid, v + 1);
        mopen = false;
        return 1;
    }
    if ((same(a, "drop1") || same(a, "dropall")) && mopen) {
        if (qn >= 6) return 0;
        Out o(Q[qn++], 128);
        o.s("DSCompanion.drop(");
        o.i(mguid);
        o.s(same(a, "dropall") ? ",true)" : ",false)");
        mopen = false;
        return 1;
    }
    if (same(a, "mk") && ready && viscan && v >= 0 && v < nvis && vis[v].r < book[front].n) {
        const char *n = book[front].r[vis[v].r].name;
        if (!plain(n)) return 0;
        ask("craft", 0, -1, n);
        return 1;
    }
    if (same(a, "cook") && v >= 0 && v < ndish && plain(dish[v])) {
        ask("cook", 0, -1, dish[v]);
        return 1;
    }
    if (same(a, "take")) {
        if (qn < 6) {
            Out(Q[qn++], 128).s("DSCompanion.take()");
            return 1;
        }
    }
    return 0;
}
void Conf(void *, const EdenDsmodHostExtensions *e) {
    haveX = e && e->abi_hash == EDEN_DSMOD_EXT_HASH && e->store_u64 && e->store_u32 && e->load_u32 && e->load_u64 &&
            e->mailbox_address && e->mailbox_size >= 32768;
    if (haveX) X = *e;
    armed = false;
}
// ---- publishing: everything again each tick, from the last good reading
void slot(Host *h, const char *p, int i, const Slot &s) {
    void *u = h->userdata;
    h->publish_i64(u, nm(p, i, ".on"), s.on);
    if (!s.on) return;
    h->publish_text(u, nm(p, i, ".src"), s.src);
    h->publish_text(u, nm(p, i, ".name"), s.name);
    h->publish_text(u, nm(p, i, ".cnt"), s.cnt[0] == 'x' && s.cnt[1] == '1' && !s.cnt[2] ? "" : s.cnt);
    h->publish_text(u, nm(p, i, ".pct"), s.pct);
    h->publish_i64(u, nm(p, i, ".cls"), s.cls);
}
// The category strip and what the chosen one holds.
void strip(Host *h, bool can) {
    void *u = h->userdata;
    const Book &b = book[front];
    const Row *a = can ? li.can : li.miss;
    int n = can ? li.nc : li.nm, cnt[MAXCAT], all[MAXCAT], od[MAXCAT], m = 0;
    memset(cnt, 0, sizeof cnt);
    memset(all, 0, sizeof all);
    for (int k = 0; k < 2; k++) {
        const Row *q = k ? li.miss : li.can;
        int z = k ? li.nm : li.nc;
        for (int i = 0; i < z; i++) {
            if (q[i].r >= b.n) continue;
            int c = b.r[q[i].r].cat;
            if (c < 0 || c >= b.nc) continue;
            all[c]++;
            if ((k == 0) == can) cnt[c]++;
        }
    }
    for (int i = 0; i < b.nc; i++)
        if (all[i]) {
            int j = m++;
            for (; j && b.c[od[j - 1]].sort > b.c[i].sort; j--)
                od[j] = od[j - 1];
            od[j] = i;
        }
    if (m > 13) m = 13;
    int pick = -1;
    for (int i = 0; i < m; i++)
        if (same(b.c[od[i]].str, csel)) pick = od[i];
    nstrip = m;
    bool few = m <= 11;
    auto two = [&](const char *p, const char *q, bool on, int k) {
        h->publish_i64(u, p, !on ? 0 : m < k ? m : k);
        h->publish_i64(u, q, on && m > k ? m - k : 0);
    };
    two("c.r1", "c.r2", few, 5);
    two("c.r3", "c.r4", !few, 6);
    h->publish_i64(u, "c.few", few);
    h->publish_i64(u, "c.many", !few);
    h->publish_i64(u, "c.af", few && pick < 0);
    h->publish_i64(u, "c.am", !few && pick < 0);
    for (int i = 0; i < m; i++) {
        const Cat &c = b.c[od[i]];
        Out(cstr[i], 24).s(c.str);
        int k = cnt[od[i]];
        h->publish_text(u, nm("c", i, ".a"), k ? c.name : "");
        h->publish_text(u, nm("c", i, ".z"), k ? "" : c.name);
        h->publish_i64(u, nm("c", i, ".on"), od[i] == pick);
    }
    nvis = 0;
    viscan = can;
    for (int i = 0; i < n; i++)
        if (a[i].r < b.n && (pick < 0 || b.r[a[i].r].cat == pick)) vis[nvis++] = a[i];
    h->publish_i64(u, "r.h", (nvis > MAXROW ? MAXROW : nvis) * 176);
    h->publish_i64(u, can ? "none.can" : "none.miss", havecar && ready && !nvis);
}
void rows(Host *h, const Row *a, int n) {
    void *u = h->userdata;
    const Book &b = book[front];
    h->publish_i64(u, "r.n", n > MAXROW ? MAXROW : n);
    for (int i = 0; i < n && i < MAXROW; i++) {
        if (a[i].r >= b.n) continue;
        const Rec &q = b.r[a[i].r];
        h->publish_text(u, nm("r", i, ".src"), q.src);
        h->publish_text(u, nm("r", i, ".name"), q.label);
        h->publish_i64(u, nm("r", i, ".st"), a[i].state);
        h->publish_i64(u, nm("r", i, ".g"), q.ning > 4 ? 4 : q.ning);
        for (int j = 0; j < 4; j++) {
            char g[8];
            Out o(g, 8);
            o.s(".");
            o.i(j);
            bool on = j < q.ning;
            h->publish_text(u, nm("r", i, (Out(g + 2, 4).s("s"), g)), on ? q.ing[j].src : "");
            if (!on) {
                h->publish_text(u, nm("r", i, (Out(g + 2, 4).s("t"), g)), "");
                continue;
            }
            char t[48];
            Out x(t, 48);
            s32 hv = (s32)have(car, q.ing[j].type), nd = need(li, q.ing[j]);
            x.s(hv >= nd ? "{c:#FF9CCB7A}" : "{c:#FFF0786A}");
            x.i(hv);
            x.s("{/c}/");
            x.i(nd);
            h->publish_text(u, nm("r", i, (Out(g + 2, 4).s("t"), g)), t);
        }
    }
}
void Sample(void *, Host *h) {
    T++;
    if (!fstate && T % 60 == 30) fontprep(h);
    h->publish_i64(h->userdata, "__font_epoch", fstate);
    Root r;
    bool ok = root(h, r);
    if (ok) {
        if (T % 10 == 1 || r.L != R.L || !istab(R.player))
            r.player = entity(h, r.G, "GetPlayer");
        else
            r.player = R.player;
        ok = istab(r.player);
    }
    if (ok && r.L != R.L) {
        havecar = false;
        mapreset();
        li.nc = li.nm = 0;
    }
    if (ok) {
        R = r;
        lastok = T;
    } else if (T - lastok > 120 || r.L != R.L) {
        havecar = mapon = false;
        li.nc = li.nm = 0;
        R = Root();
    }
    const char *pg = h->get_text ? h->get_text(h->userdata, "__page") : nullptr;
    if (!pg) pg = "";
    bool pc = same(pg, "dispo") || same(pg, "manque"), pm = same(pg, "carte");
    if (ok) {
        TV names = path(h, r.G, "STRINGS", "NAMES");
        bool sw = books(h, r, names);
        if (T % 15 == 2 || !havecar) {
            static Carried t;
            if (carried(h, r, names, t)) {
                car = t;
                havecar = true;
            }
        }
        if ((sw || T % 30 == 3) && havecar) lists(h, r, car, li);
        if (T % 60 == 4 || (pm && (!mapon || !qid[0]) && T % 10 == 0)) mapview(h, r, pm);
        if (mapon && (pm || T % 4 == 0)) {
            icons(h, r);
            roads(h, r);
        }
        pos = where(h, r.player, px_, pz_);
    }
    void *u = h->userdata;
    h->publish_i64(u, "live", havecar);
    h->publish_i64(u, "map.on", mapon && havecar);
    h->publish_i64(u, "n.can", li.nc);
    h->publish_i64(u, "n.miss", li.nm);
    talk(h, R, ok && havecar, same(pg, "marmite"));
    answers(h, pg);
    if (!havecar) return;
    if (same(pg, "objets")) {
        h->publish_i64(u, "inv.n", car.ninv);
        h->publish_i64(u, "bag.n", car.nbag);
        h->publish_i64(u, "ob.h", car.nbag ? 538 + (car.nbag + 4) / 5 * 158 : 474);
        for (int i = 0; i < car.ninv; i++)
            slot(h, "v", i, car.inv[i]);
        for (int i = 0; i < 3; i++)
            slot(h, "e", i, car.eq[i]);
        slot(h, "e", 3, car.hand);
        for (int i = 0; i < car.nbag; i++)
            slot(h, "b", i, car.bag[i]);
    } else if (pc) {
        strip(h, same(pg, "dispo"));
        rows(h, vis, nvis);
    } else if (pm && mapon) {
        for (int q = 0; q < 4; q++)
            if (qid[q]) {
                char k[40];
                Out o(k, 40);
                o.s("module:q:");
                o.i((s64)qid[q]);
                h->publish_text(u, nm("map.q", q, ""), k);
            }
        double a, b;
        if (pos) {
            place(cur, px_, pz_, a, b);
            h->publish_f64(u, "map.x", a);
            h->publish_f64(u, "map.y", 1000 - b);
        }
    }
}
void Tick(void *, Host *) {}
int inst;
EdenDsmodBool Supports(const char *b) {
    static const char X[] = "5649325afa6f4f47abf8da03ff7ba678";
    if (!b) return 0;
    for (int i = 0; i < 16; i++) {
        char c = b[i];
        if (c >= 'A' && c <= 'F') c += 32;
        if (c != X[i]) return 0;
    }
    return 1;
}
void *Create(Host *h, const char *) {
    if (!h || h->abi_hash != EDEN_DSMOD_MODULE_ABI_HASH || h->title_id != TID || memcmp(h->build_id, BUILD, 8) ||
        !h->read_memory || !h->publish_i64 || !h->publish_f64 || !h->publish_text)
        return nullptr;
    R = Root();
    T = lastok = 0;
    havecar = mapon = ready = false;
    bookL = 0;
    xn = 0;
    li.nc = li.nm = 0;
    mapreset();
    armed = agent = mopen = false;
    qn = 0;
    cseq = -1;
    toast = 0;
    AG = NIL;
    beatT = 0;
    ftry = 0;
    fontprep(h);
    return &inst;
}
void Destroy(void *) {}
const EdenDsmodModuleApi API{EDEN_DSMOD_MODULE_ABI_VERSION,
                             sizeof(EdenDsmodModuleApi),
                             0,
                             EDEN_DSMOD_MODULE_ABI_HASH,
                             TID,
                             "Don't Starve live",
                             EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ,
                             &Supports,
                             &Create,
                             &Destroy,
                             &Sample,
                             &Tick};
const EdenDsmodFontExtensions FEXT{EDEN_DSMOD_FONT_EXT_VERSION, sizeof(EdenDsmodFontExtensions),
                                   EDEN_DSMOD_FONT_EXT_HASH, &Font};
const EdenDsmodModuleExtensions EXT{
    EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, &Conf, &Act, &Image};
} // namespace
extern "C" __attribute__((visibility("default"))) const EdenDsmodModuleApi *eden_dsmod_get_module(uint32_t v,
                                                                                                  uint64_t h) {
    return v == EDEN_DSMOD_MODULE_ABI_VERSION && h == EDEN_DSMOD_MODULE_ABI_HASH ? &API : nullptr;
}
extern "C" __attribute__((visibility("default"))) const EdenDsmodModuleExtensions *
eden_dsmod_get_extensions(uint32_t v, uint64_t h) {
    return v == EDEN_DSMOD_EXT_VERSION && h == EDEN_DSMOD_EXT_HASH ? &EXT : nullptr;
}
extern "C" __attribute__((visibility("default"))) const EdenDsmodFontExtensions *
eden_dsmod_get_font_extensions(uint32_t v, uint64_t h) {
    return v == EDEN_DSMOD_FONT_EXT_VERSION && h == EDEN_DSMOD_FONT_EXT_HASH ? &FEXT : nullptr;
}
