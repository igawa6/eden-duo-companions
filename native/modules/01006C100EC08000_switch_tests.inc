// the HUD values after a switch from the MAP page to the dock page (the widget pass over the object array ran 16 s after the switch, the value age line said every value
// was 16 s old, the census and the report waited for it). A game whose hotbar widgets cannot be found (the objects are gone from the array) keeps the pass running; the values the page shows must
// follow the game within a fraction of a second all the same, with a clock that charges time like the device does (the tick budgets bite).
static void TestSwitchLag() {
    struct Stat {
        int worst_health = 0, worst_souls = 0, worst_arrows = 0, worst_cd = 0;
        bool sweeping = false;
        u64 sweeps = 0;
    };
    const auto run = [&](const char* label, const char* cfg, bool hide_on) {
        Stat st;
        ProfileScene s(hide_on, cfg);
        McdUe::s64 now = 80000000;
        McdUe::SetTestClock([&] { return now += 12; }); // every look at the clock costs 12 us: the 800 us sweep budget ends after 66 looks
        s.ctx.text_in["__page"] = "map";
        const auto tick = [&] {
            now += 16667;
            s.Tick();
        };
        s.w.SetTagCounts(s.w.A, {});
        s.w.mem.WF(s.w.world_obj + 0x528, 130.0f);
        for (int i = 0; i < 1500; ++i)
            tick();
        // the hotbar widgets go (a level change): the pass over the object array has nothing to find; the object array is big
        for (int i = 0; i < 3; ++i) {
            u32 idx = 0;
            s.w.mem.Read(s.w.widget[i] + 0xc, &idx, 4);
            s.w.mem.W64(s.w.objchunk0 + 0x18 * static_cast<u64>(idx), 0);
        }
        s.w.PadObjects(400000, 0, 0);
        for (int i = 0; i < 200; ++i)
            tick();
        s.ctx.text_in["__page"] = "dock"; // the switch
        // every tick the game's values change; the age of what the page shows is the number of ticks since the game held that value
        float hp = 50.0f;
        int arrows = 20;
        std::vector<float> hp_hist;
        std::vector<int> arrow_hist;
        int cd_started_at = -1, cd_seen_at = -1;
        constexpr int kTicks = 420; // 7 s at 60 ticks a second
        for (int i = 0; i < kTicks; ++i) {
            hp = 50.0f + static_cast<float>(i % 97);
            s.w.mem.WF(s.w.health_set + 0x30, hp);
            hp_hist.push_back(hp);
            if (i % 30 == 0) {
                ++arrows;
                s.w.mem.W32(s.w.A.arrow + 0x1fc, static_cast<u32>(arrows));
            }
            arrow_hist.push_back(arrows);
            if (i == 200) { // an artifact starts its cooldown
                s.w.SetTagCounts(s.w.A, {{s.w.A.tag[0], 1}, {s.w.A.tag[1], 1}, {s.w.A.tag[2], 0}, {s.w.A.tag[3], 1}, {s.w.A.other_tag, 5}});
                s.w.mem.WF(s.w.world_obj + 0x528, 100.0f); // the effects start at this game clock: the cooldowns run
                cd_started_at = i;
            }
            tick();
            if (std::getenv("MCD_SWDUMP") && i % 60 == 0) {
                const auto at = [&](const char* k) { return s.ctx.cap.i64.count(k) ? static_cast<long long>(s.ctx.cap.i64.at(k)) : -1LL; };
                const std::string ud = s.ctx.cap.text.count("mcd.usable.diag") ? s.ctx.cap.text.at("mcd.usable.diag").substr(0, 90) : "";
                std::printf("  [%s] tick %d: health shown %.0f game %.0f, arrows %lld game %d, cd %lld, walks %lld; %s\n", label, i, s.ctx.cap.f64.count("mcd.health") ? s.ctx.cap.f64.at("mcd.health") : -1.0, hp,
                            at("mcd.arrows"), arrows, at("mcd.art1.cd"), at("mcd.cd.walks"), ud.c_str());
            }
            // the health the page shows: which tick's value is it?
            if (s.ctx.cap.f64.count("mcd.health")) {
                const double shown = s.ctx.cap.f64.at("mcd.health");
                int age = 99;
                for (int k = 0; k <= 60 && k <= i; ++k)
                    if (std::fabs(hp_hist[static_cast<std::size_t>(i - k)] - shown) < 1e-3) {
                        age = k;
                        break;
                    }
                if (i >= 40)
                    st.worst_health = std::max(st.worst_health, age);
            }
            if (s.ctx.cap.i64.count("mcd.arrows")) {
                const std::int64_t shown = s.ctx.cap.i64.at("mcd.arrows");
                int age = 0;
                while (age < i && arrow_hist[static_cast<std::size_t>(i - age)] != shown && age < 90)
                    ++age;
                if (i > 60)
                    st.worst_arrows = std::max(st.worst_arrows, age);
            }
            if (cd_started_at >= 0 && cd_seen_at < 0 && s.ctx.cap.i64.count("mcd.art1.cd") && s.ctx.cap.i64.at("mcd.art1.cd") > 0)
                cd_seen_at = i;
        }
        st.worst_cd = cd_seen_at < 0 ? 999 : cd_seen_at - cd_started_at;
        std::printf("switch lag (%s): worst health age %d ticks, arrows %d ticks, cooldown shown after %d ticks (60 ticks = 1 s)\n", label, st.worst_health, st.worst_arrows, st.worst_cd);
        McdUe::SetTestClock({});
        return st;
    };
    const Stat a = run("hide off", "{\"mcd_hide_stage\": 0}", false);
    const Stat b = run("hide on, stage 2", "{\"mcd_hide_stage\": 2}", true);
    for (const Stat& st : {a, b}) {
        CHECK(st.worst_health <= 12);   // 0.2 s
        CHECK(st.worst_arrows <= 12);
        CHECK(st.worst_cd <= 20);       // the walk runs about every 6 ticks
    }
}

// the path took 5.4 to 5.5 s after a level load that was spent on the MAP page, the fallback opened (page not the dock: no pass ran), the path delivered 0.3 s
// later, and the first tick of the dock page started a pass over the whole object array (16 s) although all three widgets were held. A held set drops the fallback and the request.
static void TestNeedlessPass() {
    for (const int variant : {0, 1, 2, 3}) {
        // 0: the earlier case: a slow path on the MAP page, then the switch: no pass, cooldown at once
        // 1: the path gives nothing: the pass runs (the fallback) and the cooldown is still shown
        // 2: a widget lost in the middle of play (the path held them): the fallback opens again after 5 s and the pass runs
        // 3: the earlier case, and a widget is lost right at the switch: the dropped request must not hide the loss
        Rig g;
        World& w = g.w;
        McdUe::s64 now = 5000000;
        McdUe::SetTestClock([&] { return now += 4; });
        std::vector<std::string> ev;
        const auto run = [&](double seconds) {
            for (int i = 0, n = static_cast<int>(seconds * 60); i < n; ++i) {
                now += 16667;
                g.hud.Tick(g.sample++);
                PathDrain(g.hud, ev);
            }
        };
        w.PadObjects(300000, 0, 0);
        w.SetTagCounts(w.A, {{w.A.tag[0], 1}, {w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 100.0f);
        g.Set(w.pawn);
        PathLevel L;
        if (variant == 1) {
            g.hud.SetWantWidgets(true);
            run(6.5); // nothing builds the chain: the fallback opens after 5 s and the pass runs
            CHECK(g.hud.path_stats().fallback_opened == 1 && g.hud.stats().widget_visits > 0);
            CHECK(g.hud.Cooldown(0).has_value() && *g.hud.Cooldown(0) > 0 && g.hud.stats().walks > 0); // the walk is not starved by the pass
        } else if (variant == 2) {
            L = BuildPathLevel(w, w.pc, w.A, {}, "");
            g.hud.SetWantWidgets(true);
            run(3.0);
            CHECK(g.hud.PathHeld() && g.hud.stats().widget_visits == 0);
            w.mem.W32(L.item[1] + 8, Static::kObjBeginDestroyed); // widget 1 dies and the chain that named it goes (as in the game: the old HUD is torn down)
            w.mem.W64(w.pc + 0x3d0, 0);
            run(3.0);
            CHECK(g.hud.stats().widget_lost >= 1 && !g.hud.SlotWidget(1));
            CHECK(g.hud.path_stats().fallback_opened == 0 && g.hud.stats().widget_visits == 0); // within the 5 s of grace: nothing yet
            run(4.5);
            CHECK(g.hud.path_stats().fallback_opened == 1 && g.hud.stats().widget_visits > 0);
        } else {
            g.hud.SetWantWidgets(false); // the MAP page during the load
            run(5.6);
            CHECK(g.hud.path_stats().fallback_opened == 1 && g.hud.stats().widget_visits == 0);
            L = BuildPathLevel(w, w.pc, w.A, {}, ""); // the path delivers 0.3 s later
            run(0.5);
            CHECK(g.hud.PathHeld() && g.hud.stats().widget_visits == 0);
            CHECK(!g.hud.SweepAllowed()); // the held set closed the fallback
            if (variant == 3) {
                w.mem.W32(L.item[1] + 8, Static::kObjBeginDestroyed);
                w.mem.W64(w.pc + 0x3d0, 0);
            }
            g.hud.SetWantWidgets(true); // the switch
            run(1.0);
            if (variant == 0) {
                CHECK(g.hud.stats().widget_visits == 0 && g.hud.stats().widget_sweeps == 0 && !g.hud.SweepUrgent());
                CHECK(g.hud.Cooldown(0).has_value() && *g.hud.Cooldown(0) > 0);
                CHECK(g.hud.Settled()); // reads are paced at once
                run(20.0);
                CHECK(g.hud.stats().widget_visits == 0 && g.hud.path_stats().fallback_opened == 1);
            } else {
                run(3.0);
                CHECK(g.hud.stats().widget_lost >= 1);
                run(6.0);
                CHECK(g.hud.path_stats().fallback_opened == 2 && g.hud.stats().widget_visits > 0); // the loss is seen and the pass is the fallback again
            }
        }
        std::printf("needless pass, variant %d: visits %llu, sweeps %llu, fallbacks %llu, lost %llu\n", variant, static_cast<unsigned long long>(g.hud.stats().widget_visits),
                    static_cast<unsigned long long>(g.hud.stats().widget_sweeps), static_cast<unsigned long long>(g.hud.path_stats().fallback_opened), static_cast<unsigned long long>(g.hud.stats().widget_lost));
        McdUe::SetTestClock({});
    }
}
