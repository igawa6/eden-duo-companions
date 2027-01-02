// SPDX-FileCopyrightText: Copyright 2026 Shimirus
// SPDX-License-Identifier: GPL-3.0-or-later

// Don't Starve 1.0.10 guest helper: once per frame, on the game's own thread, it runs the short Lua text the module
// left in the mailbox. Built to plain position-relative code; mkplan.py turns its relocations into the load plan.
typedef unsigned int u32;
typedef unsigned long long u64;
struct Mail {
    u32 magic, beat, req, len, done, status, pad[2];
    u64 L;
    char err[216];
    char text[];
};
extern __attribute__((visibility("hidden"))) volatile struct Mail mailbox;
extern __attribute__((visibility("hidden"))) u64 game_ptr;
extern int g_loadbuffer(void *, const char *, u64, const char *);
extern int g_pcall(void *, int, int, int);
extern int g_gettop(void *);
extern void g_settop(void *, int);
extern const char *g_tolstring(void *, int, u64 *);
static const char chunk[] = "=companion";
// cGame::Update, main+0x10A10: x0 = cGame, s0 = dt. The first instruction (str d8,[sp,#-0x30]!) was replaced by the
// branch here.
__asm__(".text\n.global companion_entry\ncompanion_entry:\n sub sp,sp,#0x20\n stp x29,x30,[sp]\n str x0,[sp,#0x10]\n "
        "str d0,[sp,#0x18]\n mov x29,sp\n bl companion_tick\n ldp x29,x30,[sp]\n ldr x0,[sp,#0x10]\n ldr "
        "d0,[sp,#0x18]\n add sp,sp,#0x20\n str d8,[sp,#-0x30]!\n b g_resume\n");
__attribute__((used, noinline)) void companion_tick(void) {
    volatile struct Mail *m = &mailbox;
    if (m->magic != 0x31435344u) return;
    m->beat++;
    u32 r = __atomic_load_n(&m->req, __ATOMIC_ACQUIRE);
    if (r == m->done) return;
    u64 g = *(volatile u64 *)&game_ptr;
    if (!g || *(volatile unsigned char *)(g + 0xD8) != 0) return;
    u64 sim = *(volatile u64 *)(g + 0x28);
    if (!sim) return;
    void *L = *(void *volatile *)(sim + 0x50);
    if (!L) return;
    u32 s = 99, n = m->len;
    if ((u64)L == m->L && n && n <= TEXTMAX) {
        int top = g_gettop(L);
        s = (u32)g_loadbuffer(L, (const char *)m->text, n, chunk);
        if (!s) s = (u32)g_pcall(L, 0, 0, 0);
        if (s) {
            u64 k = 0;
            const char *e = g_tolstring(L, -1, &k);
            u32 i = 0;
            if (e)
                for (; i < 215 && i < k; i++)
                    m->err[i] = e[i];
            m->err[i] = 0;
        }
        g_settop(L, top);
    }
    m->status = s;
    __atomic_store_n(&m->done, r, __ATOMIC_RELEASE);
}
