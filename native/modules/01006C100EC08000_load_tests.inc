// the loading screen. Part 1 replays the run-42 timelines through McdLoad::Watch (the code the module runs, mcd_loadwatch.h), part 2 drives the
// module itself against the synthetic game with a fake clock: boot, a level load, a death and respawn in one world, a quick blip, a stuck load, quit to title, the switch, the frames.
#include "mcd_loadwatch.h"
#include "mcd_loading_art.h"

namespace {
struct LEv {
    std::int64_t t;
    bool controller, alive, changed;
    std::int32_t x, y; // the hero's position; x == -1: no read
};
struct LResult {
    std::int64_t shown_at = -1, hidden_at = -1;
    int shows = 0;
    McdLoad::EndReason why = McdLoad::EndReason::None;
};

// the events are states held until the next one, sampled every 100 ms (the module's hero poll rate) up to t_end
LResult LReplay(const std::vector<LEv>& ev, std::int64_t t_end, bool running_from_start, std::int64_t running_at = 0) {
    McdLoad::Watch w;
    LResult r;
    std::size_t k = 0;
    bool shown = false;
    for (std::int64_t t = 0; t <= t_end; t += 100) {
        while (k + 1 < ev.size() && ev[k + 1].t <= t)
            ++k;
        const LEv& e = ev[k];
        McdLoad::Observation o;
        o.now_ms = t;
        o.running = running_from_start || t >= running_at;
        o.controller = e.controller;
        o.pawn_alive = e.alive;
        o.pawn_changed = e.changed && (k > 0 && ev[k].t >= t - 100 && ev[k].t <= t);
        o.hero_valid = e.alive && e.x != -1;
        o.hero_x_cm = e.x;
        o.hero_y_cm = e.y;
        const McdLoad::Output out = w.Step(o);
        if (out.show && !shown) {
            if (r.shown_at < 0)
                r.shown_at = t;
            ++r.shows;
            shown = true;
        } else if (!out.show && shown) {
            r.hidden_at = t;
            shown = false;
        }
        if (w.kind() == McdLoad::Kind::None && w.end_reason() != McdLoad::EndReason::None)
            r.why = w.end_reason();
    }
    return r;
}

void TestLoadWatch() {
    // camp -> Overgrown Temple: hero real; pawn 0 at 6532; new pawn at 6816 on the placeholder 1000,1000; real hero at 13107
    {
        const LResult r = LReplay({{0, true, true, false, 19000, 20000}, {6532, true, false, false, -1, -1}, {6816, true, true, true, 1000, 1000}, {13107, true, true, false, 19350, 20450}}, 20000, true);
        CHECK(r.shown_at >= 7000 && r.shown_at <= 7200 && r.hidden_at >= 13600 && r.hidden_at <= 14000 && r.why == McdLoad::EndReason::Level && r.shows == 1);
    }
    // mission -> camp (20:43:59): pawn 0 at 6005, camp pawn at 6523 on 0,0, real hero at 11107
    {
        const LResult r = LReplay({{0, true, true, false, 19000, 20000}, {6005, true, false, false, -1, -1}, {6523, true, true, true, 0, 0}, {11107, true, true, false, 19150, 8350}}, 18000, true);
        CHECK(r.shown_at >= 6500 && r.shown_at <= 6600 && r.hidden_at >= 11600 && r.hidden_at <= 12000);
    }
    // camp -> Creeper Woods (20:46:17): pawn 0 at 1152 (after the press), new pawn at 1485, real hero 10264
    {
        const LResult r = LReplay({{0, true, true, false, 20246, 9108}, {1152, true, false, false, -1, -1}, {1485, true, true, true, 1000, 1000}, {10264, true, true, false, 6350, 6150}}, 16000, true);
        CHECK(r.shown_at >= 1600 && r.shown_at <= 1800 && r.hidden_at >= 10800 && r.hidden_at <= 11200);
    }
    // character select -> camp (20:39:50): the controller is lost at 826, the pawn at 974 on 0,0, real hero at 5848
    {
        const LResult r = LReplay({{0, true, false, false, -1, -1}, {826, false, false, false, -1, -1}, {974, true, true, true, 0, 0}, {5848, true, true, false, 19100, 8300}}, 12000, true);
        CHECK(r.shown_at == 1400 && r.hidden_at > 6300 && r.hidden_at <= 6700);
    }
    // DEATH and respawn in one world: never shown
    {
        const LResult r = LReplay({{0, true, true, false, 13630, 16544}, {4000, true, true, false, 13624, 16775}, {12000, true, true, false, 19350, 20450}}, 40000, true);
        CHECK(r.shown_at < 0 && r.shows == 0);
    }
    // DEATH where the game does swap the pawn for a moment: 0.4 s without a pawn, a new pawn that already stands at a real place: never shown
    {
        const LResult r = LReplay({{0, true, true, false, 13624, 16775}, {5000, true, false, false, -1, -1}, {5400, true, true, true, 19350, 20450}}, 30000, true);
        CHECK(r.shown_at < 0 && r.shows == 0);
    }
    // the same with a new pawn on the placeholder for 0.3 s (a respawn that is not a level change): ends before the delay, never shown
    {
        const LResult r = LReplay({{0, true, true, false, 13624, 16775}, {5000, true, false, false, -1, -1}, {5300, true, true, true, 1000, 1000}, {5400, true, true, false, 19350, 20450}}, 30000, true);
        CHECK(r.shown_at < 0 && r.shows == 0);
    }
    // a very short load: pawn 0 for 200 ms, real again at once
    {
        const LResult r = LReplay({{0, true, true, false, 19000, 20000}, {1000, true, false, false, -1, -1}, {1200, true, true, true, 19000, 20000}}, 6000, true);
        CHECK(r.shown_at < 0);
    }
    // title menu and character selection: a controller and no pawn for 60 s with the module running: nothing shows
    CHECK(LReplay({{0, true, false, false, -1, -1}}, 60000, true).shown_at < 0);
    // boot (module created, 14 s to the name table, controller at 14125)
    {
        const LResult r = LReplay({{0, false, false, false, -1, -1}, {14125, true, false, false, -1, -1}}, 20000, false, 14000);
        CHECK(r.shown_at == 0 && r.hidden_at >= 14125 && r.hidden_at <= 14300 && r.why == McdLoad::EndReason::Boot);
    }
    // a load that never finishes (no real hero): the cap ends it
    {
        const LResult r = LReplay({{0, true, true, false, 19000, 20000}, {6000, true, true, true, 1000, 1000}}, 80000, true);
        CHECK(r.hidden_at > 0 && r.hidden_at - 6000 <= 45500 && r.why == McdLoad::EndReason::Cap);
    }
    // quit to title: pawn 0 with a controller for good: ends after 3 s
    {
        const LResult r = LReplay({{0, true, true, false, 19000, 20000}, {5000, true, false, false, -1, -1}}, 30000, true);
        CHECK(r.hidden_at > 0 && r.hidden_at <= 9500 && r.why == McdLoad::EndReason::Title);
    }
    // after the cap the screen stays off until the next start event, and a second load shows again
    {
        const LResult r = LReplay({{0, true, true, false, 19000, 20000}, {1000, true, true, true, 1000, 1000}, {60000, true, true, false, 19000, 20000}, {70000, true, true, true, 1000, 1000},
                                   {75000, true, true, false, 19000, 20000}}, 90000, true);
        CHECK(r.shows == 2);
    }
    // a gap between two samples (the second screen was hidden) cancels everything
    {
        McdLoad::Watch w;
        McdLoad::Observation o;
        o.running = o.controller = o.pawn_alive = o.hero_valid = true;
        o.hero_x_cm = 19000;
        o.hero_y_cm = 20000;
        w.Step(o);
        o.pawn_changed = true;
        o.hero_x_cm = o.hero_y_cm = 1000;
        o.now_ms = 100;
        w.Step(o);
        o.pawn_changed = false;
        o.now_ms = 700;
        CHECK(w.Step(o).show);
        o.now_ms = 5000;
        CHECK(!w.Step(o).show && w.kind() == McdLoad::Kind::None);
    }
}


// ---- the end of a level load follows the inventory, not the first real position -------------------------------------------------------
// Every level load of runs 42, 44 and 45, times in ms after the start: the pawn comes back on a placeholder, the hero reads real from
// old_end - 500, health is read, the artifact slots are known, the potion slot's item arrives. game_lo / game_hi: the game's own "Traveling to" screen was still up at
// game_lo and gone at game_hi, from main-screen frames of a device run (device clock = shot clock + 1.95 s); -1 where no frames were looked at.
struct LoadCase {
    int run;
    const char* name;
    std::int64_t pawn, health, slots, potion, old_end, game_lo, game_hi;
};
const LoadCase kLoadCases[] = {
    {42, "char select -> camp", 148, 1170, 3055, 5254, 5522, -1, -1},
    {42, "camp -> Overgrown Temple", 284, 1318, 2501, 6801, 7075, -1, -1},
    {42, "mission -> camp", 518, 602, 2951, 4951, 5602, -1, -1},
    {42, "camp -> Creeper Woods", 333, 2404, 3629, 8962, 9612, -1, -1},
    {44, "title -> camp", 165, 1187, 3570, 5920, 6070, -1, -1},
    {44, "camp -> mission", 201, 1259, 4195, 6862, 6995, -1, -1},
    {44, "mission -> camp", 571, 2072, 5016, 11377, 11344, -1, -1},
    {44, "camp -> mission (2)", 1517, 1568, 4998, 9993, 7673, -1, -1},
    {44, "mission -> camp (2)", 605, 657, 4117, 10820, 10652, -1, -1},
    {44, "camp -> mission (3)", 1472, 3388, 5287, 7966, 8049, -1, -1},
    {45, "title -> camp", 183, 1227, 4316, 8649, 7033, 6910, 9190},
    {45, "camp -> Creeper Woods", 629, 696, 3979, 9289, 1829, 9080, 11530},
    {45, "Creeper Woods -> camp", 1413, 1465, 4227, 6893, 6751, 6640, 9360},
    {45, "title -> camp (2)", 200, 1750, 3310, 5334, 5650, 3690, 6510},
};

struct LoadOutcome {
    std::int64_t shown_at = -1, hidden_at = -1;
    McdLoad::EndReason why = McdLoad::EndReason::None;
};
// the case as the module sees it: 100 ms samples from 1 s before the start; potion_at < 0: it never arrives; moves_at >= 0: the hero walks away from there
LoadOutcome ReplayCase(std::int64_t pawn, std::int64_t real, std::int64_t health, std::int64_t slots, std::int64_t potion, std::int64_t t_end, std::int64_t moves_at = -1) {
    McdLoad::Watch w;
    LoadOutcome r;
    bool shown = false;
    for (std::int64_t t = -1000; t <= t_end; t += 100) {
        McdLoad::Observation o;
        o.now_ms = t + 1000000;
        o.running = o.controller = true;
        o.pawn_alive = t < 0 || t >= pawn;
        o.pawn_changed = t >= pawn && t < pawn + 100;
        o.hero_valid = o.pawn_alive;
        const bool is_real = t < 0 || t >= real;
        o.hero_x_cm = is_real ? 19000 : 1000;
        o.hero_y_cm = is_real ? 20000 : 1000;
        if (moves_at >= 0 && t >= moves_at)
            o.hero_x_cm += 300;
        o.ready_known = true;
        const bool fresh = t >= pawn; // the old level's data is there before the start, gone with the pawn
        o.health_ok = t < 0 || (fresh && health >= 0 && t >= health);
        o.slots_known = t < 0 || (fresh && slots >= 0 && t >= slots);
        o.potion_item = t < 0 || (fresh && potion >= 0 && t >= potion);
        const McdLoad::Output out = w.Step(o);
        if (out.show && !shown) {
            if (r.shown_at < 0)
                r.shown_at = t;
            shown = true;
        } else if (!out.show && shown) {
            r.hidden_at = t;
            shown = false;
        }
        if (w.kind() == McdLoad::Kind::None && w.end_reason() != McdLoad::EndReason::None)
            r.why = w.end_reason();
    }
    return r;
}

void TestLoadReplays() {
    const bool table = getenv("MCD_LOADTABLE") != nullptr;
    if (table)
        std::fprintf(stderr, "load table: run, load, old end (ms after the start), new end (screen off), potion item in, game's screen up at / gone by\n");
    for (const LoadCase& c : kLoadCases) {
        const std::int64_t real = c.old_end - 500;
        // the load itself starts at t = 0 with the pawn gone
        const LoadOutcome r = ReplayCase(c.pawn, real, c.health, c.slots, c.potion, c.old_end + 30000);
        // the old rule, for the table: the same replay without the readiness inputs
        McdLoad::Watch old_w;
        std::int64_t old_hidden = -1;
        bool old_shown = false;
        for (std::int64_t t = -1000; t <= c.old_end + 30000; t += 100) {
            McdLoad::Observation o;
            o.now_ms = t + 1000000;
            o.running = o.controller = true;
            o.pawn_alive = t < 0 || t >= c.pawn;
            o.pawn_changed = t >= c.pawn && t < c.pawn + 100;
            o.hero_valid = o.pawn_alive;
            o.hero_x_cm = (t < 0 || t >= real) ? 19000 : 1000;
            o.hero_y_cm = (t < 0 || t >= real) ? 20000 : 1000;
            const McdLoad::Output out = old_w.Step(o);
            if (out.show)
                old_shown = true;
            else if (old_shown && old_hidden < 0)
                old_hidden = t;
        }
        const std::int64_t need = c.potion + McdLoad::kReadySettleMs;
        if (table)
            std::fprintf(stderr, "load table: %d, %s, old end %lld (screen off %lld), new end %lld, potion item %lld, game %lld..%lld\n", c.run, c.name, static_cast<long long>(c.old_end), static_cast<long long>(old_hidden),
                         static_cast<long long>(r.hidden_at), static_cast<long long>(c.potion), static_cast<long long>(c.game_lo), static_cast<long long>(c.game_hi));
        // shown once, 0.5 s after the start (the delay), never before the inventory is in, and not much later than it
        CHECK(r.shown_at >= 500 && r.shown_at <= 600);
        CHECK(r.hidden_at >= need);
        CHECK(r.hidden_at >= c.old_end && r.hidden_at <= std::max(c.old_end, need) + 400);
        CHECK(r.why == McdLoad::EndReason::Level);
        if (c.game_lo >= 0)
            CHECK(r.hidden_at > c.game_lo && r.hidden_at < c.game_hi); // inside the window in which the game's own screen went away
        CHECK(old_hidden >= 0); // the earlier end, for the table
    }
    // the potion item never arrives (no potion in the hotbar): the three other inputs end it after kSlotsOnlyMs
    {
        const LoadOutcome r = ReplayCase(600, 1300, 700, 4000, -1, 40000);
        CHECK(r.why == McdLoad::EndReason::Level && r.hidden_at >= 4000 + McdLoad::kSlotsOnlyMs && r.hidden_at <= 4000 + McdLoad::kSlotsOnlyMs + 400);
    }
    // nothing but a real position (no health, no slots, no potion): the limit after the first real position, and the screen is gone before the 45 s cap
    {
        const LoadOutcome r = ReplayCase(600, 1300, -1, -1, -1, 40000);
        CHECK(r.why == McdLoad::EndReason::Limit && r.hidden_at >= 1300 + McdLoad::kPostRealMaxMs && r.hidden_at <= 1300 + McdLoad::kPostRealMaxMs + 400);
    }
    // the same, but the hero walks away 3 s after it read real: the player is playing, the screen goes
    {
        const LoadOutcome r = ReplayCase(600, 1300, -1, -1, -1, 40000, 4300);
        CHECK(r.why == McdLoad::EndReason::Moved && r.hidden_at >= 4300 + McdLoad::kRealMs && r.hidden_at <= 4300 + McdLoad::kRealMs + 400);
    }
    // a hero placed somewhere else by the level (a jump of 10 m) is not a walk
    {
        McdLoad::Watch w;
        McdLoad::Observation o;
        o.running = o.controller = o.pawn_alive = o.hero_valid = o.ready_known = true;
        o.hero_x_cm = 19000;
        o.hero_y_cm = 20000;
        o.now_ms = 1000;
        w.Step(o);
        o.pawn_alive = false;
        o.now_ms = 1100;
        w.Step(o);
        o.pawn_alive = true;
        o.pawn_changed = true;
        o.hero_x_cm = o.hero_y_cm = 1000;
        o.now_ms = 1200;
        w.Step(o);
        o.pawn_changed = false;
        for (int i = 0; i < 15; ++i) { // 1.5 s on the placeholder: a level load, not a blip
            o.now_ms += 100;
            w.Step(o);
        }
        o.hero_x_cm = 5000;
        o.hero_y_cm = 6000;
        for (int i = 0; i < 20; ++i) {
            o.now_ms += 100;
            w.Step(o);
        }
        o.hero_x_cm = 15700; // 10.7 m away: a placement, not a walk
        for (int i = 0; i < 20; ++i) {
            o.now_ms += 100;
            w.Step(o);
        }
        CHECK(w.kind() == McdLoad::Kind::Level && w.end_reason() != McdLoad::EndReason::Moved);
    }
    // a blip: the pawn back and real within 0.7 s, its data not in yet: ends 0.5 s after the real position, never shown
    {
        const LoadOutcome r = ReplayCase(300, 400, -1, -1, -1, 6000);
        CHECK(r.shown_at < 0 && r.why == McdLoad::EndReason::Level);
    }
    // the readiness inputs are not believed for kReadyStaleMs after a loss (the old level's data): a hero that is real at once with "everything ready" from the old level does not end a load early
    {
        McdLoad::Watch w;
        McdLoad::Observation o;
        o.running = o.controller = o.pawn_alive = o.hero_valid = o.ready_known = o.health_ok = o.slots_known = o.potion_item = true;
        o.hero_x_cm = 19000;
        o.hero_y_cm = 20000;
        o.now_ms = 1000;
        w.Step(o);
        o.pawn_alive = false;
        o.hero_valid = false;
        o.now_ms = 1100;
        w.Step(o);
        o.pawn_alive = true;
        o.pawn_changed = true;
        o.hero_valid = true;
        o.hero_x_cm = o.hero_y_cm = 5000;
        o.now_ms = 3000; // 1.9 s later (not a blip): real, and the old level's inputs still say ready
        w.Step(o);
        o.pawn_changed = false;
        o.now_ms = 3100;
        w.Step(o);
        CHECK(w.kind() == McdLoad::Kind::Level);   // 0.1 s into a trusted-again run: not enough
        for (int i = 0; i < 24; ++i) { // the end is at 3.6 s; the screen (shown 0.5 s after the start) stays its 1.3 s
            o.now_ms += 100;
            w.Step(o);
        }
        CHECK(w.kind() == McdLoad::Kind::None && w.end_reason() == McdLoad::EndReason::Level);
    }
}
// ---- part 2: the module -----------------------------------------------------------------------------------------------------------------------------------
std::int64_t g_load_ms = 0;
std::int64_t LoadClock() { return g_load_ms; }

int CountLog(const Capture& cap, const std::string& text) {
    int n = 0;
    for (const std::string& l : cap.logs)
        if (l.find("] loading: ") != std::string::npos && l.find(text) != std::string::npos)
            ++n;
    return n;
}

// n samples dt ms apart; the published show value after each one goes to `tr`; reads per sample to `reads`
void LStep(MapRun& r, int n, int dt, std::vector<int>* tr = nullptr, std::vector<u64>* reads = nullptr) {
    for (int i = 0; i < n; ++i) {
        g_load_ms += dt;
        const u64 r0 = r.w.mem.reads;
        r.api->sample(r.inst, &r.host);
        if (reads)
            reads->push_back(r.w.mem.reads - r0);
        if (tr)
            tr->push_back(static_cast<int>(r.ctx.cap.i64["mcd.load.show"]));
    }
}
int Sum(const std::vector<int>& v, std::size_t a, std::size_t b) {
    int s = 0;
    for (std::size_t i = a; i < b && i < v.size(); ++i)
        s += v[i];
    return s;
}
// the pawn's slot in the controller: 0 = no pawn (a load), else the pawn
void SetPawn(MapRun& r, u64 pawn) { r.w.mem.W64(r.w.pc + 0x360, pawn); }
void SetHero(MapRun& r, float x, float y) {
    r.w.mem.WF(r.s.root + 0x1a0, x);
    r.w.mem.WF(r.s.root + 0x1a4, y);
}
// a run that has booted and settled (10 s of play)
void Settle(MapRun& r, std::vector<int>* tr = nullptr) {
    McdLoad::test_clock_ms = LoadClock;
    r.ctx.text_in["__page"] = "dock";
    LStep(r, 320, 33, tr);
}

void TestLoadScreen() {
    struct Guard {
        ~Guard() { McdLoad::test_clock_ms = nullptr; }
    } guard;
    // boot: shown from the module's first sample (no controller yet), ended when the chain reaches the controller, at least 1.3 s on screen
    {
        g_load_ms = 100000;
        McdLoad::test_clock_ms = LoadClock;
        MapRun r(kMapCfg);
        std::vector<int> tr;
        r.ctx.text_in["__page"] = "dock";
        LStep(r, 320, 33, &tr);
        CHECK(!tr.empty() && tr[0] == 1);
        CHECK(tr.back() == 0);
        int on = 0;
        for (int v : tr)
            on += v;
        CHECK(on * 33 >= 1300 && on * 33 < 12000);
        CHECK(CountLog(r.ctx.cap, "loading: start (boot, boot)") == 1 && CountLog(r.ctx.cap, "loading: shown (boot) 0 ms after the start") == 1 && CountLog(r.ctx.cap, "loading: end (boot: controller reached)") == 1);
        // while it was up the module published the frame, the line and the dots (checked on a fresh run, right after the first sample)
        MapRun r2(kMapCfg);
        r2.ctx.text_in["__page"] = "dock";
        LStep(r2, 1, 33);
        CHECK(r2.ctx.cap.text["mcd.load.frame"] == "module:mcd:load:scene:0" && r2.ctx.cap.text.find("mcd.load.line") == r2.ctx.cap.text.end() && r2.ctx.cap.i64["mcd.load.dots"] == 0);
        CHECK(r2.ctx.cap.i64["mcd.load.logo_on"] == 0 && r2.ctx.cap.i64["mcd.load.logo_fb"] == 0); // the logo is not read yet: nothing drawn there, no title lettering either
        LStep(r2, 20, 33);
        CHECK(r2.ctx.cap.text["mcd.load.frame"] == "module:mcd:load:scene:" + std::to_string(McdLoad::FrameAt(static_cast<std::uint64_t>(20 * 33))) || r2.ctx.cap.i64["mcd.load.show"] == 0);
    }
    // a level load: no pawn for 0.5 s, a new pawn on the placeholder 1000,1000 for 6 s, then a real hero. Shown 0.5 s after the start, hidden 0.5 s + 1.3 s rule after the real hero.
    {
        g_load_ms = 200000;
        MapRun r(kMapCfg);
        Settle(r);
        std::vector<int> tr;
        SetPawn(r, 0);
        LStep(r, 15, 33, &tr);               // 0.5 s: no pawn
        r.w.mem.W32(r.w.pawn + 0x1c, 77);    // a new object at the same address
        SetPawn(r, r.w.pawn);
        SetHero(r, 1000, 1000);
        LStep(r, 180, 33, &tr);              // 6 s on the placeholder
        const int shown_in_load = Sum(tr, 0, tr.size());
        CHECK(shown_in_load > 120);          // on screen for most of the load
        SetHero(r, 19350, 20450);
        LStep(r, 450, 33, &tr);              // 15 s: real
        CHECK(tr.back() == 0);
        CHECK(CountLog(r.ctx.cap, "loading: start (level, pawn gone)") == 1 && CountLog(r.ctx.cap, "loading: shown (level)") == 1 && CountLog(r.ctx.cap, "loading: end (level: real hero)") == 1);
        CHECK(r.ctx.cap.i64["mcd.load.dots"] == 0);
    }
    // DEATH and respawn in one world: the hero is put back at the start, the pawn object and the controller stay: no start, never shown
    {
        g_load_ms = 300000;
        MapRun r(kMapCfg);
        std::vector<int> tr;
        Settle(r);
        const std::size_t after_boot = tr.size();
        SetHero(r, 13624, 16775);
        LStep(r, 150, 33, &tr);
        SetHero(r, 19350, 20450); // respawn at the start
        LStep(r, 300, 33, &tr);
        CHECK(Sum(tr, after_boot, tr.size()) == 0);
        CHECK(CountLog(r.ctx.cap, "loading: start (level") == 0);
    }
    // a pawn that goes for 0.5 s and comes back on a real place (the safe variant of a respawn that swaps the object): never shown
    {
        g_load_ms = 400000;
        MapRun r(kMapCfg);
        Settle(r);
        std::vector<int> tr;
        SetPawn(r, 0);
        LStep(r, 15, 33, &tr);
        r.w.mem.W32(r.w.pawn + 0x1c, 78);
        SetPawn(r, r.w.pawn);
        SetHero(r, 19350, 20450);
        LStep(r, 200, 33, &tr);
        CHECK(Sum(tr, 0, tr.size()) == 0);
        CHECK(CountLog(r.ctx.cap, "loading: start (level") == 1 && CountLog(r.ctx.cap, "never shown") == 1);
    }
    // a stuck load (the hero stays on the placeholder): the cap, 45 s, brings the normal page back; the log says cap
    {
        g_load_ms = 500000;
        MapRun r(kMapCfg);
        Settle(r);
        std::vector<int> tr;
        SetPawn(r, 0);
        LStep(r, 15, 33);
        r.w.mem.W32(r.w.pawn + 0x1c, 79);
        SetPawn(r, r.w.pawn);
        SetHero(r, 1000, 1000);
        LStep(r, 420, 100, &tr); // 42 s
        CHECK(tr.back() == 1);
        LStep(r, 80, 100, &tr);  // 50 s
        CHECK(tr.back() == 0 && CountLog(r.ctx.cap, "loading: end (cap)") == 1);
        LStep(r, 200, 100, &tr); // and it stays off
        CHECK(tr.back() == 0 && CountLog(r.ctx.cap, "loading: start (level") == 1);
    }
    // quit to title: the pawn is gone for good, the controller stays: shown, then ended after 3 s (the front end)
    {
        g_load_ms = 600000;
        MapRun r(kMapCfg);
        Settle(r);
        std::vector<int> tr;
        SetPawn(r, 0);
        LStep(r, 150, 33, &tr); // 5 s
        CHECK(tr.back() == 0 && Sum(tr, 0, tr.size()) > 0 && Sum(tr, 0, tr.size()) * 33 < 3500);
        CHECK(CountLog(r.ctx.cap, "loading: end (title)") == 1);
        LStep(r, 600, 33, &tr);
        CHECK(tr.back() == 0 && CountLog(r.ctx.cap, "loading: start (level") == 1); // the title menu itself is never covered again
    }
    // the first 0.5 s of a level load: the page keeps the last live sample's values (no "No hero in the world yet" and empty slots in front of the screen); never past the screen
    {
        g_load_ms = 650000;
        MapRun r(kMapCfg);
        Settle(r);
        const auto sample = [&](int n) {
            for (int i = 0; i < n; ++i) {
                g_load_ms += 33;
                r.ctx.cap.i64.clear();
                r.ctx.cap.f64.clear();
                r.ctx.cap.text.clear();
                r.api->sample(r.inst, &r.host);
            }
        };
        sample(3);
        CHECK(r.ctx.cap.i64["mcd.hud.ok"] == 1 && r.ctx.cap.f64.count("mcd.health") == 1 && r.ctx.cap.i64["mcd.load.show"] == 0);
        const double hp = r.ctx.cap.f64["mcd.health"];
        SetPawn(r, 0);
        sample(8); // 0.26 s: a level load is pending, the screen is not up: the values stand
        CHECK(r.ctx.cap.i64["mcd.load.show"] == 0 && r.ctx.cap.i64["mcd.hud.ok"] == 1 && r.ctx.cap.f64.count("mcd.health") == 1 && r.ctx.cap.f64["mcd.health"] == hp);
        sample(12); // 0.66 s: the screen is up. the values still stand
        CHECK(r.ctx.cap.i64["mcd.load.show"] == 1 && r.ctx.cap.i64["mcd.hud.ok"] == 1 && r.ctx.cap.f64["mcd.health"] == hp);
        CHECK(CountLog(r.ctx.cap, "loading: shown (level)") == 1);
        sample(50); // 2.3 s without a pawn (the front end would be 3 s): held all the way
        CHECK(r.ctx.cap.i64["mcd.load.show"] == 1 && r.ctx.cap.i64["mcd.hud.ok"] == 1 && r.ctx.cap.f64["mcd.health"] == hp);
        r.w.mem.W32(r.w.pawn + 0x1c, 91); // the new pawn, on the placeholder: the HUD pass starts again and reads nothing yet; the page still shows the held values and the map texts do not change
        SetPawn(r, r.w.pawn);
        SetHero(r, 1000, 1000);
        sample(180);
        if (!(r.ctx.cap.i64["mcd.load.show"] == 1 && r.ctx.cap.i64["mcd.hud.ok"] == 1 && r.ctx.cap.f64["mcd.health"] == hp))
            std::fprintf(stderr, "held test 501: show %lld ok %lld health %f (held %f) count %d\n", static_cast<long long>(r.ctx.cap.i64["mcd.load.show"]), static_cast<long long>(r.ctx.cap.i64["mcd.hud.ok"]), r.ctx.cap.f64["mcd.health"], hp, static_cast<int>(r.ctx.cap.f64.count("mcd.health")));
        CHECK(r.ctx.cap.i64["mcd.load.show"] == 1 && r.ctx.cap.i64["mcd.hud.ok"] == 1 && r.ctx.cap.f64["mcd.health"] == hp);
        SetHero(r, 19350, 20450);
        sample(450); // the inventory arrives (the fixture has it), the screen goes, and the values are live and real
        CHECK(r.ctx.cap.i64["mcd.load.show"] == 0 && r.ctx.cap.i64["mcd.hud.ok"] == 1 && r.ctx.cap.f64.count("mcd.health") == 1);
        CHECK(CountLog(r.ctx.cap, "loading: inventory in") == 1 && CountLog(r.ctx.cap, "loading: end (level: real hero)") == 1 && CountLog(r.ctx.cap, "loading: probe +") >= 1);
    }
    {   // a pawn that is back within the 0.5 s (a blip, never a screen): the values are live again at once
        g_load_ms = 660000;
        MapRun r(kMapCfg);
        Settle(r);
        r.ctx.cap.i64.clear();
        SetPawn(r, 0);
        for (int i = 0; i < 6; ++i) {
            g_load_ms += 33;
            r.ctx.cap.i64.clear();
            r.api->sample(r.inst, &r.host);
        }
        CHECK(r.ctx.cap.i64["mcd.hud.ok"] == 1 && r.ctx.cap.i64["mcd.load.show"] == 0);
        SetPawn(r, r.w.pawn);
        SetHero(r, 3000, 4000);
        for (int i = 0; i < 200; ++i) { // the HUD pass finds its widgets again within a few seconds
            g_load_ms += 33;
            r.ctx.cap.i64.clear();
            r.api->sample(r.inst, &r.host);
        }
        CHECK(r.ctx.cap.i64["mcd.hud.ok"] == 1);
        CHECK(r.ctx.cap.i64["mcd.load.show"] == 0);
        CHECK(CountLog(r.ctx.cap, "(never shown)") == 1);
    }
    // quit to title with the MAP tab open: the last level's map is cleared (as at boot); a load that is not the title keeps it
    {
        g_load_ms = 670000;
        MapRun r(kMapCfg);
        r.ctx.text_in["__page"] = "map";
        LStep(r, 600, 33);
        const std::string img = r.ctx.cap.text["mcd.map.img"];
        CHECK(img.rfind("module:mcd:map:", 0) == 0);
        SetPawn(r, 0);
        LStep(r, 60, 33); // 2 s: a level load so far: the map is kept
        CHECK(r.ctx.cap.text["mcd.map.img"] == img);
        LStep(r, 90, 33); // 5 s: the front end
        CHECK(CountLog(r.ctx.cap, "loading: end (title)") == 1 && r.ctx.cap.text["mcd.map.img"].empty() && r.ctx.cap.text["mcd.map.status"].empty());
        int dropped = 0;
        for (const std::string& l : r.ctx.cap.logs)
            dropped += l.find("level dropped: the title menu") != std::string::npos;
        CHECK(dropped == 1);
    }
    // the title menu from the start: no pawn ever: the boot screen ends with the controller and nothing comes after it
    {
        g_load_ms = 700000;
        MapRun r(kMapCfg, [](World& w, MapScene&) { w.mem.W64(w.pc + 0x360, 0); });
        std::vector<int> tr;
        Settle(r, &tr);
        LStep(r, 900, 33, &tr);
        CHECK(tr.back() == 0 && CountLog(r.ctx.cap, "loading: start (level") == 0 && CountLog(r.ctx.cap, "loading: end (boot: controller reached)") == 1);
    }
    // a gap (the second screen was hidden for 5 s while it was up): the next sample finds it off
    {
        g_load_ms = 800000;
        MapRun r(kMapCfg);
        std::vector<int> tr;
        r.ctx.text_in["__page"] = "dock";
        LStep(r, 3, 33, &tr);
        CHECK(tr.back() == 1);
        g_load_ms += 5000;
        LStep(r, 1, 33, &tr);
        CHECK(tr.back() == 0 && CountLog(r.ctx.cap, "loading: end (gap)") == 1);
    }
    // no cost while no load is going on: the reads of a steady sample are the same with the screen on and off
    {
        g_load_ms = 900000;
        MapRun on(kMapCfg), off("{\"mcd_hide_stage\": 0, \"mcd_load_screen\": 0}");
        Settle(on);
        std::vector<u64> ra, rb;
        LStep(on, 600, 33, nullptr, &ra);
        McdLoad::test_clock_ms = LoadClock;
        on.ctx.cap.logs.clear();
        g_load_ms = 900000;
        off.ctx.text_in["__page"] = "dock";
        LStep(off, 320, 33);
        LStep(off, 600, 33, nullptr, &rb);
        u64 sa = 0, sb = 0;
        for (u64 v : ra)
            sa += v;
        for (u64 v : rb)
            sb += v;
        if (getenv("MCD_ODUMP"))
            std::fprintf(stderr, "load reads on %llu off %llu\n", static_cast<unsigned long long>(sa), static_cast<unsigned long long>(sb));
        CHECK(sa <= sb + 100 + 420); // plus the loading state, read at 10 Hz (two reads, 400 over these 20 s); // a hero poll (3 reads every 100 ms, 600 over this stretch) would show; the rest is the module's own wall-clock-paced work, which differs between two runs by a few dozen
        CHECK(off.ctx.cap.i64.find("mcd.load.show") == off.ctx.cap.i64.end() && CountLog(off.ctx.cap, "loading") == 0);
    }
    // the logo (the game's own picture, read at run time): pending, ready (fades in from the later of "shown" and "ready"), unavailable (the title lettering), unreadable romfs (stays pending)
    {
        const EdenDsmodModuleExtensions* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
        auto gradient = [](std::uint32_t x, std::uint32_t y) { return std::array<std::uint8_t, 4>{static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y), 9, 255}; };
        struct Sink {
            int n = 0;
            std::uint32_t w = 0, h = 0;
        };
        const auto take = [](void* rc, std::uint32_t gw, std::uint32_t gh, const u8*, std::size_t) {
            auto* s = static_cast<Sink*>(rc);
            ++s->n;
            s->w = gw;
            s->h = gh;
        };
        for (int variant = 0; variant < 3; ++variant) { // 0 present, 1 absent from the files, 2 the host cannot read the files at all
            fx::Files files;
            std::vector<fx::Item> items = {{"Dungeons/Content/UI/Materials/HotBar/heart_frame.uexp", fx::BgraTexture(8, 8, gradient)}, {"Dungeons/Content/Fonts/MinecraftTen.ufont", fx::Bytes(600, 0)}};
            if (variant != 1)
                items.push_back({"Dungeons/Content/UI/Materials/Menu/logo_mainscreen.uexp", fx::BgraTexture(1024, 256, gradient)});
            files.f["Dungeons/Content/Paks/pakchunk0-Switch.pak"] = fx::MakePak(items);
            g_romfs_files = &files;
            g_load_ms = 1000000;
            McdLoad::test_clock_ms = LoadClock;
            MapRun r(kMapCfg);
            r.host.read_romfs = variant == 2 ? nullptr : CbRomfs;
            r.ctx.text_in["__page"] = "dock";
            LStep(r, 12, 33); // the boot screen is up (0.4 s), the logo not asked for yet
            CHECK(r.ctx.cap.i64["mcd.load.show"] == 1 && r.ctx.cap.i64["mcd.load.logo_on"] == 0 && r.ctx.cap.i64["mcd.load.logo_fb"] == 0);
            Sink sk;
            const bool served = ext->load_image(r.inst, &r.host, McdLoad::kLogoKey, &sk, take);
            if (variant == 0) {
                CHECK(served && sk.n == 1 && sk.w == 480 && sk.h == 120);
                LStep(r, 1, 33);
                CHECK(r.ctx.cap.i64["mcd.load.show"] == 1 && r.ctx.cap.i64["mcd.load.logo_on"] == 1 && r.ctx.cap.i64["mcd.load.logo_fb"] == 0 && r.ctx.cap.i64["mcd.load.logo_a"] == 0); // late: starts at step 0, no pop
                LStep(r, 5, 33); // 200 ms later
                const std::int64_t mid = r.ctx.cap.i64["mcd.load.logo_a"];
                CHECK(mid >= 3 && mid <= 5);
                LStep(r, 10, 33); // 530 ms
                CHECK(r.ctx.cap.i64["mcd.load.show"] == 1 && r.ctx.cap.i64["mcd.load.logo_a"] == McdLoad::kLogoSteps - 1);
                CHECK(CountLog(r.ctx.cap, "loading: logo ready (read and decode") == 1);
            } else if (variant == 1) {
                CHECK(!served);
                LStep(r, 1, 33);
                CHECK(r.ctx.cap.i64["mcd.load.logo_on"] == 0 && r.ctx.cap.i64["mcd.load.logo_fb"] == 1);
                LStep(r, 15, 33);
                CHECK(r.ctx.cap.i64["mcd.load.logo_a"] == McdLoad::kLogoSteps - 1 && CountLog(r.ctx.cap, "loading: logo unavailable") == 1);
            } else {
                CHECK(!served);
                for (int i = 0; i < 5; ++i)
                    ext->load_image(r.inst, &r.host, McdLoad::kLogoKey, &sk, take);
                LStep(r, 3, 33);
                CHECK(r.ctx.cap.i64["mcd.load.logo_on"] == 0 && r.ctx.cap.i64["mcd.load.logo_fb"] == 0); // no answer is not "unavailable": the screen stays complete without it
            }
            g_romfs_files = nullptr;
        }
    }
    // the frames: 72 pictures of 192 x 92, opaque, different from each other where the scene moves, frame 72 is not served; the loop closes (frame 71 -> 0 is one step of the scroll)
    {
        MapRun r(kMapCfg);
        const EdenDsmodModuleExtensions* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
        CHECK(ext && ext->load_image);
        struct Got {
            std::uint32_t w = 0, h = 0;
            std::vector<u8> px;
        } a, b;
        const auto take = [](void* rc, std::uint32_t gw, std::uint32_t gh, const u8* p, std::size_t n) {
            auto* g = static_cast<Got*>(rc);
            g->w = gw;
            g->h = gh;
            g->px.assign(p, p + n);
        };
        int ok = 0, opaque = 0;
        for (int k = 0; k < McdLoad::kFrames; ++k) {
            Got g;
            ok += ext->load_image(r.inst, &r.host, ("module:mcd:load:scene:" + std::to_string(k)).c_str(), &g, take) && g.w == 192 && g.h == 92 && g.px.size() == 192 * 92 * 4;
            bool all = true;
            for (std::size_t i = 3; i < g.px.size(); i += 4)
                all = all && g.px[i] == 255;
            opaque += all;
            if (k == 0)
                a = g;
            if (k == 1)
                b = g;
        }
        CHECK(ok == 72 && opaque == 72 && a.px != b.px);
        Got g;
        CHECK(!ext->load_image(r.inst, &r.host, "module:mcd:load:scene:72", &g, take) && !ext->load_image(r.inst, &r.host, "module:mcd:load:scene:", &g, take) &&
              !ext->load_image(r.inst, &r.host, "module:mcd:load:scene:3x", &g, take) && !ext->load_image(r.inst, &r.host, "module:mcd:load:scene:-1", &g, take));
        Got again;
        CHECK(ext->load_image(r.inst, &r.host, "module:mcd:load:scene:5", &g, take) && ext->load_image(r.inst, &r.host, "module:mcd:load:scene:5", &again, take) && g.px == again.px); // a pure function of k
        // the frames come out without the module having run a single sample (the preload asks at the package's second tick)
    }
}

// ---- the end and the start follow the game's LoadingState --------------------------------------------------------------------------------
// The eight level loads of one device run. The state was 1 at our start in all of them, 2 for 0.95 to 1.05 s before 0.
// pawn < 0: the pawn never came back (the title menu); ctl_back: the controller was gone until then (0: it stayed). inv: the potion item and the arrow count arrived (the "inventory in" line,
// or the arrow count where the old end came first). old_end: the earlier end as logged (ms after the start): 1016 and 1804 were far too early.
struct LsCase {
    const char* name;
    std::int64_t ctl_back, pawn, ls2, ls0, inv, old_end;
};
const LsCase kLsCases[] = {
    {"camp -> mission (1)", 211, 211, 6410, 7442, 6659, 6959},
    {"camp -> mission (2)", 0, 600, 9699, 10616, 10033, 10333},
    {"camp -> mission (3)", 0, 1460, 6350, 7350, 6716, 7016},
    {"camp -> Overgrown (4)", 0, 533, 7810, 8759, 8311, 1016},
    {"camp -> mission (5)", 0, 1345, 6328, 7354, 6628, 6928},
    {"camp -> Creeper Woods (6)", 0, 634, 8497, 9537, 8936, 1804},
    {"camp -> mission (7)", 0, 1637, 6773, 7783, 7157, 7457},
    {"quit to title (8)", 742, -1, 947, 1865, -1, 3707},
};
struct LsOut {
    std::int64_t shown_at = -1, hidden_at = -1;
    McdLoad::EndReason why = McdLoad::EndReason::None;
};
// one load as the module sees it, 100 ms samples from 2 s before the start. ls_on: the state is readable. early_pos: the new pawn stands at a position that is not a placeholder ([4000,4000,20000]
// was read as real in earlier versions and ended two loads at 1016 and 1804 ms). ls_lead: the state rises this long before the pawn or controller goes.
LsOut LsReplay(const LsCase& c, bool ls_on, bool early_pos, std::int64_t ls_lead = 0, std::int64_t t_end = 0) {
    McdLoad::Watch w;
    LsOut r;
    bool shown = false;
    if (t_end == 0)
        t_end = std::max<std::int64_t>(c.ls0, c.inv) + 20000;
    for (std::int64_t t = -2000; t <= t_end; t += 100) {
        McdLoad::Observation o;
        o.now_ms = t + 1000000;
        o.running = true;
        o.controller = t < 0 || t >= c.ctl_back;
        o.pawn_alive = c.pawn < 0 ? t < 0 : (t < 0 || t >= c.pawn);
        o.pawn_changed = c.pawn >= 0 && t >= c.pawn && t < c.pawn + 100;
        o.hero_valid = o.pawn_alive;
        const bool is_real = t < 0 || t >= c.ls2;
        o.hero_x_cm = is_real ? 19350 : (early_pos && t >= c.pawn ? 4100 : 1000);
        o.hero_y_cm = is_real ? 18350 : (early_pos && t >= c.pawn ? 4200 : 1000);
        o.world_changed = c.pawn >= 0 && t >= c.pawn; // a level load brings the new level's world with the pawn
        o.ready_known = true;
        const bool fresh = c.pawn >= 0 && t >= c.pawn; // the old level's data is there before the start, gone with the pawn
        o.health_ok = t < 0 || (fresh && t >= c.pawn + 500);
        o.slots_known = t < 0 || (fresh && t >= c.pawn + 900);
        o.potion_item = t < 0 || (fresh && c.inv >= 0 && t >= c.inv);
        if (ls_on)
            o.ls_state = t + ls_lead < 0 ? 0 : t < c.ls2 ? 1 : t < c.ls0 ? 2 : 0;
        const McdLoad::Output out = w.Step(o);
        if (out.show && !shown) {
            if (r.shown_at < 0)
                r.shown_at = t;
            shown = true;
        } else if (!out.show && shown) {
            r.hidden_at = t;
            shown = false;
        }
        if (w.kind() == McdLoad::Kind::None && w.end_reason() != McdLoad::EndReason::None)
            r.why = w.end_reason();
    }
    return r;
}

// a hand-made sequence for the state edge cases: loss at t = 1000 with the state, then `seq` gives the state per 100 ms step from there; the inventory arrives at inv_at (< 0: never)
struct EdgeRun {
    McdLoad::Watch w;
    std::int64_t shown_at = -1, hidden_at = -1;
    McdLoad::EndReason why = McdLoad::EndReason::None;
    bool shown = false;
    std::int64_t t = 0;
    bool world = false; // the map view saw a new world
    void Step(int ls, bool pawn, bool ready, bool controller = true, bool real = true, bool changed = false) {
        McdLoad::Observation o;
        o.now_ms = t;
        o.running = true;
        o.controller = controller;
        o.pawn_alive = pawn;
        o.pawn_changed = changed;
        o.hero_valid = pawn;
        o.hero_x_cm = real ? 19000 : 1000;
        o.hero_y_cm = real ? 20000 : 1000;
        o.ready_known = true;
        o.health_ok = o.slots_known = o.potion_item = ready;
        o.ls_state = ls;
        o.world_changed = world;
        const McdLoad::Output out = w.Step(o);
        if (out.show && !shown) {
            if (shown_at < 0)
                shown_at = t - 1000;
            shown = true;
        } else if (!out.show && shown) {
            hidden_at = t - 1000;
            shown = false;
        }
        if (w.kind() == McdLoad::Kind::None && w.end_reason() != McdLoad::EndReason::None)
            why = w.end_reason();
        t += 100;
    }
    void Quiet(int n, int ls = 0) { // play in 100 ms steps, n tenths
        for (int i = 0; i < n; ++i)
            Step(ls, true, true);
    }
};

void TestLoadState() {
    const bool table = getenv("MCD_LOADTABLE") != nullptr;
    if (table)
        std::fprintf(stderr, "ls table: load, old end (0.0.46, logged), new end (screen off), ls 2, ls 0, inventory, shown at, reason; then the same with the state unreadable\n");
    for (const LsCase& c : kLsCases) {
        const bool title = c.pawn < 0;
        const LsOut a = LsReplay(c, true, false);
        const LsOut b = LsReplay(c, true, true);   // the early non-placeholder position changes nothing with the state readable
        const LsOut f = LsReplay(c, false, false);
        const LsOut g = LsReplay(c, false, true);  // the state unreadable and the earlier trap: a position that reads real 0.5 s after the start
        if (table) {
            std::fprintf(stderr, "ls table: %-26s old %5lld  new %5lld  ls2 %5lld  ls0 %5lld  inv %5lld  shown %4lld  %s | no state: %5lld (%s), early pos %5lld\n", c.name, static_cast<long long>(c.old_end),
                         static_cast<long long>(a.hidden_at), static_cast<long long>(c.ls2), static_cast<long long>(c.ls0), static_cast<long long>(c.inv), static_cast<long long>(a.shown_at),
                         McdLoad::EndName(a.why), static_cast<long long>(f.hidden_at), McdLoad::EndName(f.why), static_cast<long long>(g.hidden_at));
        }
        // shown at once (the loss and the state 1 are there at the start), gone after the state left 1 and the inventory settled, never before either
        CHECK(a.shown_at >= 0 && a.shown_at <= 100);
        if (!title) {
            CHECK(a.why == McdLoad::EndReason::LsInventory);
            CHECK(a.hidden_at >= c.inv + McdLoad::kReadySettleMs && a.hidden_at <= c.inv + McdLoad::kReadySettleMs + 200);
            CHECK(a.hidden_at >= c.ls2);
            CHECK(a.hidden_at > 4 * 1000); // none of the early ends of the earlier rules (1016, 1804)
            CHECK(b.hidden_at == a.hidden_at && b.why == a.why);
            // no state: the earlier rules, with the blip rule only for a new pawn; the two A loads end with the inventory too
            CHECK(f.why == McdLoad::EndReason::Level && f.hidden_at >= c.inv + McdLoad::kReadySettleMs && f.hidden_at <= c.inv + McdLoad::kReadySettleMs + 200);
            CHECK(g.why == McdLoad::EndReason::Level && g.hidden_at == f.hidden_at);
            CHECK(f.shown_at >= 500 && f.shown_at <= 600);
        } else {
            CHECK(a.why == McdLoad::EndReason::Title && a.hidden_at >= c.ls2 && a.hidden_at <= c.ls0 + 100); // 3707
            CHECK(f.why == McdLoad::EndReason::Title && f.hidden_at >= 3000);
        }
    }
    // the state rises before the pawn goes: the load starts from the state, the screen shows when the loss follows, and the end is the same
    {
        const LsCase& c = kLsCases[3];
        const LsOut a = LsReplay(c, true, false, 300);
        const LsOut ref = LsReplay(c, true, false, 0);
        CHECK(a.shown_at >= -300 && a.shown_at <= 100 && a.hidden_at == ref.hidden_at);
        // the state alone, without a loss: shows after kLsOnlyShowMs, ends after it left 1 (and the inventory, which never left)
        EdgeRun e;
        e.Quiet(10);
        e.Step(1, true, true);                // the state rises at t = 1000
        for (int i = 0; i < 3; ++i)
            e.Step(1, true, true);            // 0.3 s: not shown yet
        CHECK(e.shown_at < 0);
        for (int i = 0; i < 5; ++i)
            e.Step(1, true, true);
        CHECK(e.shown_at >= 400 && e.shown_at <= 600);
        for (int i = 0; i < 20; ++i)
            e.Step(1, true, true);            // while the state reads 1 nothing else ends it: the hero is real, the inventory is in
        CHECK(e.hidden_at < 0 && e.w.kind() == McdLoad::Kind::Level);
        e.Step(2, true, true);
        e.Step(2, true, true);
        e.Step(2, true, true);
        e.Step(2, true, true);
        CHECK(e.hidden_at >= 0 && e.why == McdLoad::EndReason::LsInventory);
    }
    // a one-tick blip of the state with no loss never shows (a return to a checkpoint that touches the state for 0.1 s)
    {
        EdgeRun e;
        e.Quiet(10);
        e.Step(1, true, true);
        e.Step(1, true, true);
        e.Step(0, true, true);
        e.Quiet(30);
        CHECK(e.shown_at < 0 && e.w.kind() == McdLoad::Kind::None);
    }
    // a loss with the state staying 0 (a respawn that swaps the pawn): never shown, ends with the inventory, or kLsIdleMs after the start at the latest
    {
        EdgeRun e;
        e.Quiet(10);
        e.Step(0, false, false, true, false);
        e.Step(0, true, false, true, false, true);
        for (int i = 0; i < 40; ++i)
            e.Step(0, true, false);
        CHECK(e.shown_at < 0 && e.w.kind() == McdLoad::Kind::None && e.why == McdLoad::EndReason::LsIdle);
        EdgeRun e2;
        e2.Quiet(10);
        e2.Step(0, false, false, true, false);
        e2.Step(0, true, false, true, false, true);
        for (int i = 0; i < 40; ++i)
            e2.Step(0, true, i >= 3);
        CHECK(e2.shown_at < 0 && e2.w.kind() == McdLoad::Kind::None && e2.why == McdLoad::EndReason::LsInventory);
    }
    // the state stuck at 1: only the cap ends it, whatever the hero and the inventory do
    {
        EdgeRun e;
        e.Quiet(10);
        e.Step(1, false, false, true, false);
        for (int i = 0; i < 400; ++i)
            e.Step(1, true, true);
        CHECK(e.hidden_at < 0 && e.w.kind() == McdLoad::Kind::Level);
        for (int i = 0; i < 100; ++i)
            e.Step(1, true, true);
        CHECK(e.w.kind() == McdLoad::Kind::None && e.why == McdLoad::EndReason::Cap);
    }
    // the state stuck at 2 with no inventory: kLsLeftMaxMs after it left 1; with the inventory: as soon as it settles
    {
        EdgeRun e;
        e.Quiet(10);
        e.Step(1, false, false, true, false);
        for (int i = 0; i < 20; ++i)
            e.Step(1, true, false);
        for (int i = 0; i < 160; ++i)
            e.Step(2, true, false);
        CHECK(e.w.kind() == McdLoad::Kind::None && e.why == McdLoad::EndReason::Limit && e.hidden_at >= 2000 + McdLoad::kLsLeftMaxMs - 200 && e.hidden_at <= 2000 + McdLoad::kLsLeftMaxMs + 300);
        EdgeRun e2;
        e2.Quiet(10);
        e2.Step(1, false, false, true, false);
        for (int i = 0; i < 20; ++i)
            e2.Step(1, true, false);
        for (int i = 0; i < 10; ++i)
            e2.Step(2, true, false);
        for (int i = 0; i < 6; ++i)
            e2.Step(2, true, true);
        CHECK(e2.w.kind() == McdLoad::Kind::None && e2.why == McdLoad::EndReason::LsInventory);
    }
    // the state unreadable in mid-load (the object is being replaced): the last state stands for kLsStaleMs; a new object that reads 1 again carries on; one that stays unreadable hands over to
    // the earlier rules after that
    {
        EdgeRun e;
        e.Quiet(10);
        e.Step(1, false, false, true, false);
        for (int i = 0; i < 10; ++i)
            e.Step(1, true, true);
        for (int i = 0; i < 20; ++i)
            e.Step(-1, true, true);           // 2 s unreadable, state last read 1: still a load
        CHECK(e.w.kind() == McdLoad::Kind::Level && e.hidden_at < 0);
        for (int i = 0; i < 10; ++i)
            e.Step(1, true, true);
        CHECK(e.w.kind() == McdLoad::Kind::Level);
        EdgeRun f;
        f.Quiet(10);
        f.Step(1, false, false, true, false);
        for (int i = 0; i < 10; ++i)
            f.Step(1, true, true);
        for (int i = 0; i < 80; ++i)
            f.Step(-1, true, true);           // 8 s unreadable: the earlier rules (real hero and the inventory in) end it
        CHECK(f.w.kind() == McdLoad::Kind::None && f.why == McdLoad::EndReason::Level);
        // the new object reads 0 (Idle) while the old one said 1: the load is over as far as the game says, the inventory ends it
        EdgeRun g;
        g.Quiet(10);
        g.Step(1, false, false, true, false);
        for (int i = 0; i < 10; ++i)
            g.Step(1, true, false);
        for (int i = 0; i < 6; ++i)
            g.Step(0, true, true);
        CHECK(g.w.kind() == McdLoad::Kind::None && g.why == McdLoad::EndReason::LsInventory);
    }
    // a death with no change of state: no start; the state rising for a respawn that swaps the pawn is a start
    {
        EdgeRun e;
        e.Quiet(10);
        for (int i = 0; i < 30; ++i)
            e.Step(0, true, true);
        CHECK(e.shown_at < 0 && e.w.kind() == McdLoad::Kind::None && e.why == McdLoad::EndReason::None);
    }
    // the blip rule only counts while the world is the same one (a respawn): without a state, the pawn swapped in place with a real hero ends 0.5 s after, never shown
    {
        EdgeRun e;
        e.Quiet(10, -1);
        e.Step(-1, true, false, true, true, true);
        for (int i = 0; i < 12; ++i)
            e.Step(-1, true, false);
        CHECK(e.shown_at < 0 && e.w.kind() == McdLoad::Kind::None && e.why == McdLoad::EndReason::Level);
        // the same with a new world (a level load): the blip rule does not apply and the load stays until the inventory is in
        EdgeRun f;
        f.Quiet(10, -1);
        f.Step(-1, false, false, true, false);
        f.world = true;
        f.Step(-1, true, false, true, true, true);
        for (int i = 0; i < 30; ++i)
            f.Step(-1, true, false);
        CHECK(f.w.kind() == McdLoad::Kind::Level);
    }
    // the module: a state-driven load against the fixture. The page keeps the last good sample (before the game cleared the inventory) from the start of the load to its end.
    {
        g_load_ms = 1100000;
        MapRun r(kMapCfg);
        Settle(r);
        r.w.LsWire(r.w.ls_a);
        r.w.LsSet(r.w.ls_a, 0);
        LStep(r, 40, 33);
        CHECK(CountLog(r.ctx.cap, "loading: state object") == 1 && CountLog(r.ctx.cap, "loading: state unreadable -> 0") == 1);
        struct Row {
            std::int64_t t;
            std::int64_t show, ok, arrows, art0;
            bool has_arrows;
        };
        std::vector<Row> rows;
        std::int64_t t0 = g_load_ms;
        const auto sample = [&](int n) {
            for (int i = 0; i < n; ++i) {
                g_load_ms += 33;
                r.ctx.cap.i64.clear();
                r.api->sample(r.inst, &r.host);
                rows.push_back({g_load_ms - t0, r.ctx.cap.i64["mcd.load.show"], r.ctx.cap.i64["mcd.hud.ok"], r.ctx.cap.i64.count("mcd.arrows") ? r.ctx.cap.i64["mcd.arrows"] : -1, r.ctx.cap.i64["mcd.art1.present"],
                            r.ctx.cap.i64.count("mcd.arrows") != 0});
            }
        };
        sample(30); // 1 s of play before
        const std::int64_t arrows_before = rows.back().arrows;
        CHECK(arrows_before == 38 && rows.back().ok == 1);
        // the game clears the inventory 0.2 s before anything else changes; then the state rises, then the pawn goes
        r.w.mem.W32(r.w.A.arrow + 0x1fc, 0);
        r.w.mem.W64(r.w.A.slot[3] + 0x208, 0);
        sample(6);
        const std::size_t first_load_row = rows.size();
        r.w.LsSet(r.w.ls_a, 1);
        sample(3);
        SetPawn(r, 0);
        sample(60); // 2 s with no pawn: the state is 1
        r.w.mem.W32(r.w.pawn + 0x1c, 93);
        SetPawn(r, r.w.pawn);
        SetHero(r, 1000, 1000);
        r.w.mem.W32(r.w.A.arrow + 0x1fc, 0);
        sample(120);
        // from the start of the load: shown at once (the state read 1 with the pawn about to go: after the loss), never the cleared values
        std::int64_t shown_first = -1;
        for (std::size_t i = first_load_row; i < rows.size(); ++i) {
            if (rows[i].show && shown_first < 0)
                shown_first = static_cast<std::int64_t>(i - first_load_row);
            CHECK(rows[i].ok == 1);
            CHECK(rows[i].has_arrows && rows[i].arrows == 38); // published the cleared 0 / none here
        }
        CHECK(shown_first >= 0 && shown_first <= 12 + 3);
        // the game's screen goes: 2 for 1 s, the inventory arrives with it
        r.w.LsSet(r.w.ls_a, 2);
        SetHero(r, 19350, 20450);
        r.w.mem.W32(r.w.A.arrow + 0x1fc, 38);
        r.w.mem.W64(r.w.A.slot[3] + 0x208, r.w.A.inst[3]);
        const std::size_t before_end = rows.size();
        sample(45);
        r.w.LsSet(r.w.ls_a, 0);
        sample(60);
        std::size_t end_row = rows.size();
        for (std::size_t i = before_end; i < rows.size(); ++i)
            if (!rows[i].show) {
                end_row = i;
                break;
            }
        CHECK(end_row < rows.size() && end_row - before_end <= 25); // the end follows the inventory (about 0.3 s after it settled), not the state's 0
        for (std::size_t i = end_row; i < rows.size(); ++i)
            CHECK(rows[i].ok == 1 && rows[i].has_arrows && rows[i].arrows == 38);
        CHECK(CountLog(r.ctx.cap, "loading: start (level, loading state)") + CountLog(r.ctx.cap, "loading: start (level, pawn gone)") == 1);
        CHECK(CountLog(r.ctx.cap, "loading: end (level: loading state ended, inventory in)") == 1);
        CHECK(CountLog(r.ctx.cap, "loading: state 0 -> 1") == 1 && CountLog(r.ctx.cap, "loading: state 1 -> 2") == 1 && CountLog(r.ctx.cap, "loading: state 2 -> 0") == 1);
    }
    // the state object replaced in mid-load: the module follows the pointer, checks the new object's class once, logs both, and does not read an object that is not a LoadingScreenInitializer
    {
        g_load_ms = 1200000;
        MapRun r(kMapCfg);
        Settle(r);
        r.w.LsWire(r.w.ls_a);
        r.w.LsSet(r.w.ls_a, 0);
        LStep(r, 10, 33);
        r.w.LsSet(r.w.ls_a, 1);
        LStep(r, 5, 33);
        CHECK(CountLog(r.ctx.cap, "loading: state 0 -> 1") == 1);
        r.w.LsSet(r.w.ls_b, 1);
        r.w.LsWire(r.w.ls_b);
        LStep(r, 5, 33);
        CHECK(CountLog(r.ctx.cap, "a LoadingScreenInitializer") == 2 && CountLog(r.ctx.cap, "loading: state 1 -> 1") == 0);
        r.w.LsWire(r.w.not_ls);
        LStep(r, 5, 33);
        CHECK(CountLog(r.ctx.cap, "not a LoadingScreenInitializer: not used") == 1 && CountLog(r.ctx.cap, "loading: state 1 -> unreadable") == 1);
        r.w.LsWire(0);
        LStep(r, 5, 33);
        CHECK(CountLog(r.ctx.cap, "loading: state object") == 3);
    }
}

} // namespace
