// SPDX-License-Identifier: GPL-3.0-or-later
// All zombies, painted frame by frame from the player's own copy of the game.
// load_image runs on the app's worker; Sample asks for frames ahead of time and shows one only once it has landed.
// The app keeps 64 MiB of such pictures and paints them one after the other: Plan decides how finely everyone moves.
#pragma once
#include "core/mods/dsmod_module_extensions.h"
#include "pvz_picture.h"

namespace live_zombies {
#include "pvz_zombies_gen.inc"
#include "pvz_parts_gen.inc"
constexpr int Asks = 48, Lag = 6, Coarsest = 5, MostAhead = 6, MostKept = 14, MostWalkers = 16, PageWidth = 1240;
constexpr float PerTick = 2.7f;                       // the app fetches at most four finished pictures a tick; three and a bit in practice
constexpr float InTurn = 0.8f, Margin = 25000;          // a picture must be asked for this much earlier: how much of all the others are ahead of it, and us
constexpr live::i64 Budget = 62 << 20;
constexpr live::i64 Crowd = 19 << 20;                  // one picture of everyone out there: three of each must fit
constexpr char Path[] = "romfs:Data/StreamingAssets/aa/Switch/spineassets_assets_assets/art/characters/spine.bundle";
inline live::Bundle bundle;
inline live::Rig rigs[PicCount];
inline int rig_state[PicCount], opened;                // 0 not read yet, 1 ready, 2 cannot
alignas(16) inline live::u8 pool[40 << 20], raw[4 << 20], tile[2 << 20], scratch[2 << 20];
inline size_t pool_used;
alignas(16) inline live::u32 atlas[(112 << 20) / 4], wide[2048 * 1024], px[PiecePixels], sheet[SheetPixels];
inline size_t atlas_used;
inline struct { const char* rig; live::u32* at; } atlases[PicCount];
inline int atlas_count;
inline EdenDsmodAstcDecoder decode;
// Zomboss comes after the zombies in the same tables: bending down, waiting, spitting fire or ice, leaving; and his two balls
struct Show { int w, h, frames, first; };
constexpr int ShowCount = 7;
constexpr Show BossShows[ShowCount] = {{1240, 985, 26, AllSpots}, {1240, 985, 16, AllSpots + 26}, {1240, 985, 44, AllSpots + 42}, {1240, 985, 44, AllSpots + 86}, {1240, 985, 8, AllSpots + 130}, {1100, 1095, 23, AllSpots + 138}, {1100, 1095, 24, AllSpots + 161}};
constexpr int EverySpot = AllSpots + 185, EveryPart = PartCount + ShowCount;
inline live::i64 landed[EverySpot], used[EverySpot], asked[EverySpot];        // a piece in a frame; ticks, 0 = never
inline int cost[EveryPart];                            // us to paint one, lately
inline int painted, worst, late, shown, coarse_ticks, coarsest;            // for the log
inline live::i64 logged, cutoff;
inline float clock[PicCount];
inline int step = 1, ahead = 2, calm, waiting;

constexpr live::i64 bytes(int k) { return k < PartCount ? live::i64(Parts[k].w) * Parts[k].h * 4 : live::i64(BossShows[k - PartCount].w) * BossShows[k - PartCount].h * 4; }
constexpr int first_of(int k) { return k < PartCount ? Parts[k].first : BossShows[k - PartCount].first; }
constexpr int frames_of(int k) { return k < PartCount ? Pics[Parts[k].pic].frames : BossShows[k - PartCount].frames; }
struct Range { int from[PicCount + 1]; };              // an outfit's pieces lie side by side
constexpr Range ranges() { Range r{}; int k = 0; for (int p = 0; p <= PicCount; ++p) { while (k < PartCount && Parts[k].pic < p) ++k; r.from[p] = k; } r.from[PicCount] = PartCount; return r; }
constexpr Range Of = ranges();

constexpr Range pieces() { Range r{}; int k = 0; for (int p = 0; p <= PicCount; ++p) { while (k < PieceCount && Pieces[k].pic < p) ++k; r.from[p] = k; } r.from[PicCount] = PieceCount; return r; }
constexpr Range PiecesOf = pieces();

inline live::i64 micros() {
#ifdef __aarch64__
    live::u64 t, f;
    __asm__ volatile("isb; mrs %0, cntvct_el0; mrs %1, cntfrq_el0" : "=r"(t), "=r"(f));
    return live::i64(t / (f / 1000000 ? f / 1000000 : 1));
#else
    return 0;
#endif
}
inline live::i64 when(const live::i64& v) { return __atomic_load_n(&v, __ATOMIC_ACQUIRE); }
inline void reset() {                                  // what has been read from the game stays
    painted = worst = late = shown = coarse_ticks = coarsest = calm = waiting = 0; logged = cutoff = 0; step = 1; ahead = 2;
    for (int i = 0; i < EverySpot; ++i) landed[i] = used[i] = asked[i] = 0;
    for (int p = 0; p < PicCount; ++p) { clock[p] = 0; if (rig_state[p] == 2) rig_state[p] = 0; }
    if (opened == 2) opened = 0;
}

// ---- on the worker ----
inline bool pull(void* ctx, live::u64 at, void* out, size_t n) {
    const auto* h = static_cast<const EdenDsmodHostApi*>(ctx);
    return h->read_romfs(h->userdata, Path, at, out, n) == n;
}
inline live::u32* picture(int p) {
    live::Rig& r = rigs[p];
    for (int i = 0; i < atlas_count; ++i) if (live::Str{atlases[i].rig, live::length(atlases[i].rig)}.is(Pics[p].rig)) return atlases[i].at;
    const size_t n = size_t(r.width) * r.height;
    if (r.width < 4 || r.height < 4 || r.width > 4096 || r.height > 2048 || n > sizeof raw || (r.width > 2048 && r.height > 1024)) return nullptr;
    if (atlas_used + n > sizeof atlas / 4 || atlas_count == PicCount) atlas_used = 0, atlas_count = 0;     // full: begin again
    live::u32* to = atlas + atlas_used;
    if (!r.blocks(bundle, raw, scratch)) return nullptr;
    if (r.width <= 2048) { if (!decode(nullptr, r.width, r.height, 4, 4, raw, n, reinterpret_cast<live::u8*>(to), n * 4)) return nullptr; }
    else for (int half = 0, w = r.width / 2; half < 2; ++half) {              // the decoder takes 2048 at most
        for (int y = 0; y < r.height / 4; ++y) live::copy(tile + size_t(y) * w * 4, raw + (size_t(y) * 2 + half) * w * 4, size_t(w) * 4);
        if (!decode(nullptr, w, r.height, 4, 4, tile, n / 2, reinterpret_cast<live::u8*>(wide), n * 2)) return nullptr;
        for (int y = 0; y < r.height; ++y) live::copy(to + size_t(y) * r.width + half * w, wide + size_t(y) * w, size_t(w) * 4);
    }
    live::Rig::premultiply(to, n);
    atlases[atlas_count++] = {Pics[p].rig, to}; atlas_used += n;
    return to;
}
template <class Log> bool prepare(int p, Log log) {
    const live::i64 t = micros();
    const size_t from = (pool_used + 15) & ~size_t(15);
    if (from >= sizeof pool || !rigs[p].load(bundle, Pics[p].rig, Pics[p].anim, Pics[p].skins, Pics[p].hidden, pool + from, sizeof pool - from)) { log("cannot be read", 0); return false; }
    pool_used = from + rigs[p].mem.used;
    if (!picture(p)) { log("has no picture that can be read", 0); return false; }
    log("read from the game's files, us", micros() - t);
    return true;
}
inline bool numbers(const char* key, int* v) {         // "module:<sheet>/<frame>"
    for (const char* w = "module:"; *w; ++w, ++key) if (*key != *w) return false;
    int digits[2] = {}, at = 0; v[0] = v[1] = 0;
    for (; *key; ++key) {
        if (*key == '/' && !at) { at = 1; continue; }
        if (*key < '0' || *key > '9' || ++digits[at] > 3) return false;
        v[at] = v[at] * 10 + *key - '0';
    }
    return digits[0] && digits[1];
}
inline bool open(const EdenDsmodHostApi* host) {
    if (!opened) opened = decode && bundle.open(pull, const_cast<EdenDsmodHostApi*>(host), pool + pool_used, sizeof pool - pool_used) ? 1 : 2;
    bundle.ctx = const_cast<EdenDsmodHostApi*>(host);
    return opened == 1;
}
inline void done(const EdenDsmodHostApi* host, int k, int n, int us) {
    const int was = __atomic_load_n(&cost[k], __ATOMIC_RELAXED);
    __atomic_store_n(&cost[k], was ? (was * 7 + us) / 8 : us, __ATOMIC_RELAXED);
    ++painted; worst = us > worst ? us : worst;
    __atomic_store_n(&landed[first_of(k) + n], live::i64(host->get_tick(host->userdata)) + 1, __ATOMIC_RELEASE);
}
template <class Log> bool paint(const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink, Log say) {
    int v[2];
    if (!numbers(key, v) || v[0] >= PartCount || v[1] >= Pics[Parts[v[0]].pic].frames) return false;
    const Part& part = Parts[v[0]];
    const int p = part.pic, n = v[1];
    const auto log = [&](const char* what, live::i64 v) { say(Pics[p].name, what, v); };
    const bool first = !opened;
    if (!open(host)) { if (first) log("the game's bundle cannot be read", 0); return false; }
    if (!rig_state[p]) rig_state[p] = prepare(p, log) ? 1 : 2;
    const live::u32* tex = rig_state[p] == 1 ? picture(p) : nullptr;
    if (!tex) return false;
    const live::i64 t = micros();
    const Pic& q = Pics[p];
    for (int i = 0; i < part.w * part.h; ++i) sheet[i] = 0;
    const auto within = [](int v) { return v < 0 ? 0 : v; };
    for (int k = PiecesOf.from[p]; k < PiecesOf.from[p + 1]; ++k) {
        const Piece& e = Pieces[k];
        const auto spot = Spots[e.spots + n];
        rigs[p].clip = live::Rig::Cell{within(e.x0 - spot.x), within(e.y0 - spot.y), within(e.x1 - spot.x), within(e.y1 - spot.y)};
        // a picture that walks the other way is painted as in a mirror
        rigs[p].draw(rigs[p].dur * float(n) / float(q.frames), px, e.w, e.h, float((q.flip ? q.w - q.ox : q.ox) - spot.x), float(q.oy - spot.y), q.scale, tex, q.flip);
        for (int y = 0; y < e.h; ++y) live::copy(sheet + size_t(e.sy + y) * part.w + e.sx, px + size_t(y) * e.w, size_t(e.w) * 4);
    }
    sink(receiver, part.w, part.h, reinterpret_cast<const live::u8*>(sheet), size_t(bytes(v[0])));
    done(host, v[0], n, int(micros() - t));
    return true;
}

// ---- on the game's tick ----
struct Need { int k, f; bool keep; };                  // of Zomboss; keep: it is only not to be thrown out yet
struct Walk { int pic; float phase; int ticks; float x; };                  // one that is out there; ticks of its whole walk

// Which pieces does the app still have? It throws out what was not used for longest.
inline void begin(live::i64 now) {
    static live::i64 sum[1024];
    for (auto& s : sum) s = 0;
    // The app paints in the order it was asked. What was asked for before something that has come, and has not come itself, was there all along.
    live::i64 served = 0;
    for (int i = 0; i < EverySpot; ++i) if (asked[i] > served && when(landed[i]) > asked[i]) served = asked[i];
    for (int k = 0; k < EveryPart; ++k)
        for (int i = first_of(k), f = frames_of(k); f > 0; --f, ++i) {
            const live::i64 a = when(landed[i]);
            if (!a) continue;
            if (asked[i] > a && (asked[i] < served || now - asked[i] > (k >= PartCount || rig_state[Parts[k].pic] == 1 ? 15 : 40))) used[i] = asked[i], asked[i] = 0;
            live::i64 last = used[i] > a ? used[i] : a;
            last = asked[i] > last ? asked[i] : last;  // asking for it is using it, if it is there
            const live::i64 age = now - last;
            if (age < 1024) sum[age < 0 ? 0 : age] += bytes(k);
        }
    live::i64 all = 0; int age = 0;
    while (age < 1024 && all + sum[age] <= Budget) all += sum[age++];
    age = age < 3 ? 3 : age;                           // what was used a moment ago is never gone
    cutoff = now - age;                                // used after this: still there
}
inline bool have(int i, live::i64 now) {
    const live::i64 at = when(landed[i]);
    return at && now >= at + 1 && (used[i] > at ? used[i] : at) > cutoff;
}
// Where a piece lies on the page
inline int left(const Walk& w, int k, int f) { return int(w.x) - Pics[w.pic].ox + Spots[Pieces[k].spots + f].x; }
inline int top(int k, int f) { return Pics[Pieces[k].pic].top + Spots[Pieces[k].spots + f].y; }
inline bool piece_on_page(const Walk& w, int k, int f, int margin) { const int x = left(w, k, f); return x < PageWidth + margin && x + Pieces[k].w > -margin; }
inline bool on_page(const Walk& w, int part, int f, int margin) {            // any piece of the sheet
    for (int k = PiecesOf.from[Parts[part].pic]; k < PiecesOf.from[Parts[part].pic + 1]; ++k) if (piece_on_page(w, k, f, margin)) return true;
    return false;
}
// Would one more of this outfit be too much for the app's store? One frame of every kind out there, together.
// `boss`: what he needs of it.
inline bool crowded(const bool* out, int one_more, live::i64 boss = 0) {
    live::i64 sum = 0;
    for (int k = 0; k < PartCount; ++k) if (out[Parts[k].pic] || Parts[k].pic == one_more) sum += bytes(k);
    return !out[one_more] && sum > (boss ? (Budget - boss) * 3 / 10 : Crowd);
}
// How far behind the clock a newcomer walks: as far out of step with everyone else as can be, or close behind one of
// his kind if the app's store has no room for that many different pictures
// (the dancers do dance together: `together`)
inline int lag_for(bool together, int pic, const int* pics, const int* lags, const int* ticks, int n, unsigned seed) {
    live::i64 sum = bytes(Of.from[pic]);
    for (int i = 0; i < n; ++i) sum += bytes(Of.from[pics[i]]);
    const int all = ticks[pic];
    int best = int(seed % unsigned(all)), far = -1;
    if (together || sum > Crowd) for (int i = 0; i < n; ++i) if (pics[i] == pic) {
        int lag = lags[i];
        for (bool taken = true; taken;) { taken = false; for (int q = 0; q < n; ++q) taken |= pics[q] == pic && lags[q] == lag; lag += taken ? Lag : 0; }
        return lag % all;
    }
    for (int c = 0; c < 24; ++c) {
        const int lag = int((seed + unsigned(c * all / 24)) % unsigned(all));
        int near = all;
        for (int i = 0; i < n; ++i) if (ticks[pics[i]] == all) { const int d = lag > lags[i] % all ? lag - lags[i] % all : lags[i] % all - lag, e = d < all - d ? d : all - d; near = e < near ? e : near; }
        if (near > far) far = near, best = lag;
    }
    return best;
}
inline int frame_of(const Walk& w) { return int(w.phase) * Pics[w.pic].frames / w.ticks; }
// The frame to show: the one wanted, or else the last one before it that is there. -1: none yet.
inline int show(const Walk& w, live::i64 now) {
    const int n = Pics[w.pic].frames, f = frame_of(w) / step * step;
    bool any = false;
    for (int k = Of.from[w.pic]; k < Of.from[w.pic + 1]; ++k) any |= on_page(w, k, f, 0);
    if (!any) return f;                                // out of sight
    ++shown;
    for (int i = 0; i < n; ++i) {
        const int q = (f + n - i) % n;
        bool all = true;
        for (int k = Of.from[w.pic]; k < Of.from[w.pic + 1] && all; ++k) all = !on_page(w, k, q, 0) || have(Parts[k].first + q, now);
        if (!all) continue;
        late += i >= step;
        for (int k = Of.from[w.pic]; k < Of.from[w.pic + 1]; ++k) if (on_page(w, k, q, 0)) used[Parts[k].first + q] = now;
        return q;
    }
    ++late;
    return -1;
}
inline int pace_of(float walk) { return walk > 1.4f ? 2 : 1; }                // at double speed every other one of Zomboss's pictures will do
// One of Zomboss's pictures: the one wanted, or the last one shown until it has come. -1: none
inline int show_boss(int k, int f, int& last, live::i64 now) {
    const int code = k * 1000 + f;
    ++shown;
    if (have(first_of(k) + f, now)) last = code;
    else { ++late; if (last >= 0 && !have(first_of(last / 1000) + last % 1000, now)) last = -1; }
    if (last >= 0) used[first_of(last / 1000) + last % 1000] = now;
    return last;
}
// Chooses the steps, then what to paint next, the most urgent first. Returns how many of out[] are filled: piece * 1000 + frame.
inline int plan(const Walk* w, int n, float walk, live::i64 now, const bool* wanted, int* out, const Need* needs = nullptr, int need = 0) {
    constexpr int Near = 90;                           // px off the page: soon to be seen
    walk = walk < 0.25f ? 0.25f : walk;
    // Whoever is close behind another of his kind shows the same pictures a little later; the others need their own
    float gap[MostWalkers], price[MostWalkers];        // ticks to the next one ahead of him
    bool soon[MostWalkers], shares[MostWalkers] = {};
    n = n > MostWalkers ? MostWalkers : n;
    for (int i = 0; i < n; ++i) {
        const int k = Of.from[w[i].pic];
        soon[i] = false;                               // any frame that may be asked for below counts
        for (int f = frame_of(w[i]), q = 0; q <= MostAhead + Coarsest && !soon[i]; ++q) soon[i] = on_page(w[i], k, (f + q) % Pics[w[i].pic].frames, Near);
        const int c = __atomic_load_n(&cost[k], __ATOMIC_RELAXED);
        price[i] = c ? float(c) : 1000 + float(bytes(k)) * 0.0018f;
    }
    for (int i = 0; i < n; ++i) {
        gap[i] = 1e6f;
        for (int q = 0; q < n; ++q) {
            if (q == i || !soon[q] || w[q].pic != w[i].pic) continue;
            float d = w[q].phase - w[i].phase;
            d = d < 0 ? d + float(w[i].ticks) : d;
            if (d == 0 && q > i) continue;             // in step: one of the two paints
            gap[i] = d < gap[i] ? d : gap[i];
        }
    }
    // What Zomboss takes of the time and of the store comes first
    live::i64 his_room = 0; float his_once = 0, his_rate = 0, his_count = 0, his_count_rate = 0;
    for (int i = 0; i < need; ++i) {
        const int k = needs[i].k, c = __atomic_load_n(&cost[k], __ATOMIC_RELAXED);
        if (needs[i].keep) continue;                   // that is the one more below
        his_room += bytes(k);
        if (i && needs[i - 1].k == k && !needs[i - 1].keep) continue;
        const float us = c ? float(c) : 15000;
        his_room += bytes(k); his_once += us; ++his_count; his_rate += us / (k < PartCount + 5 ? 5.0f : 6.0f) / float(pace_of(walk)); his_count_rate += 0.2f / float(pace_of(walk));
    }
    int s = 1, a = 1;
    for (;; ++s) {
        bool good = false;
        for (a = MostAhead / s < 1 ? 1 : MostAhead / s; a >= 1; --a) {
            for (int i = 0; i < n; ++i) shares[i] = false;
            for (;;) {
                live::i64 room = his_room; float once = his_once, rate = his_rate, count = his_count, count_rate = his_count_rate, names = float(need), least = 1e6f;
                int next = -1;
                bool in_time = true;
                for (int i = 0; i < n; ++i) {
                    if (!soon[i]) continue;
                    const float ticks = float(w[i].ticks) / float(Pics[w[i].pic].frames) * float(s), g = gap[i] / ticks;       // a step lasts
                    if (g <= float(a + 2)) shares[i] = true;
                    if (shares[i]) { room += (int(g) + 1) * bytes(Of.from[w[i].pic]); names += g + 1; continue; }
                    if (g < least) least = g, next = i;
                    room += (a + 2) * bytes(Of.from[w[i].pic]); names += float(a + 1);
                    once += price[i]; ++count; rate += price[i] / ticks; count_rate += 1 / ticks;
                }
                for (int i = 0; i < n; ++i) if (soon[i]) {
                    const float lead = float(a) * float(w[i].ticks) / float(Pics[w[i].pic].frames) * float(s) / walk;
                    in_time &= lead * 16667 >= once * InTurn + Margin && lead >= count * InTurn / PerTick + 2;
                }
                if (room > Budget - (2 << 20) || names > float(Asks - 2)) break;
                good = in_time && rate * walk / 16667 <= (need ? 0.88f : 0.7f) && count_rate * walk <= PerTick;
                if (good || next < 0 || least > float(MostKept)) break;
                shares[next] = true;                   // less to paint, but more to keep
            }
            if (good) break;
        }
        if (good || s == Coarsest) break;
    }
    a = a < 1 ? 1 : a;
    if (s >= step) step = s, ahead = a, calm = 0;
    else if (++calm > 90) step = s, ahead = a, calm = 0;         // finer again only once it stays easy
    coarse_ticks += step > 1; coarsest = step > coarsest ? step : coarsest;

    waiting = 0;
    for (int i = 0; i < EverySpot; ++i) waiting += asked[i] > when(landed[i]) && now - asked[i] < 60;
    // Everything that is still to be shown is named every tick, whether it is there or not: so the app throws out what is done with first.
    int asks = 0;
    const auto want = [&](int k, int f, bool keep_only) {
        const int i = first_of(k) + f, code = k * 1000 + f;
        if (asks == Asks) return;
        for (int q = 0; q < asks; ++q) if (out[q] == code) return;
        if (have(i, now)) used[i] = now;
        else {
            if (keep_only || (when(landed[i]) && now <= when(landed[i]))) return;         // it has only just come
            const bool on_its_way = asked[i] > when(landed[i]) && now - asked[i] < 60;
            if (!on_its_way) { if (waiting >= 24) return; ++waiting; asked[i] = now; }
        }
        out[asks++] = code;
    };
    for (int i = 0; i < need; ++i) want(needs[i].k, needs[i].f, needs[i].keep);
    for (int lead = 0; lead <= ahead + MostKept; ++lead)
        for (int i = 0; i < n; ++i) {
            const int all = Pics[w[i].pic].frames, f = (frame_of(w[i]) / step + lead) * step, q = f < all ? f : (f - all) / step * step;
            // only as far as the next one of his kind is, if they share
            if (lead > ahead && (!shares[i] || float((lead - 1) * step) * float(w[i].ticks) / float(all) > gap[i])) continue;
            for (int k = Of.from[w[i].pic]; k < Of.from[w[i].pic + 1]; ++k) if (on_page(w[i], k, q, Near)) want(k, q, lead > ahead);
        }
    for (int p = 0; p < PicCount && !waiting; ++p) if (wanted[p] && !rig_state[p]) want(Of.from[p], 0, false);     // read whoever is coming
    return asks;
}
}  // namespace live_zombies
