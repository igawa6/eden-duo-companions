// SPDX-License-Identifier: GPL-3.0-or-later
// the direct path to the hotbar widgets (Hud::PathStep): controller.SharedUI.PlayerHUD.<hotbar>.PermanentItemSlotsLite.PermanentItemNLite, by property name.
// The scenes are built the way the game builds them. Included after hide_tests.inc (the timing test uses its fixtures).

struct PathOpts {
    bool reverse = false;     // the engine links Children in reverse: PlayerHUD at 0x38, the items at 0x250/0x248/0x240
    bool coop = false;        // PlayerHUD.UMG_Hotbar_Solo is another player's; ours is UMG_Hotbar_P1
    bool setup = true;        // HudSetupDone
    bool pc_unset = false;    // the hotbars' PlayerController is null (only the ItemSlot match tells them apart)
    bool bad_item = false;    // PermanentItem1Lite names an object of a wrong class whose ItemSlot equals the pawn's slot 1
};
struct PathLevel {
    u64 ctl = 0, shared = 0, phud = 0, solo = 0, p1 = 0, perm_solo = 0, perm_p1 = 0, wrong = 0;
    u64 item[3] = {};        // our three hotbar widgets
    u64 other_item[3] = {};  // another player's (co-op)
    u32 off_shared = 0x3d0, off_setup = 0x3d8, off_phud = 0, off_item[3] = {};
};
static std::string PH(u64 v) {
    char b[24];
    std::snprintf(b, sizeof b, "0x%llX", static_cast<unsigned long long>(v));
    return b;
}
static constexpr u32 kPathHotbarOff[6] = {0x300, 0x308, 0x310, 0x318, 0x320, 0x328};

// the classes of the chain (once per world); the controller class is the world's own "PlayerController" (0x400 bytes: the two properties sit at 0x3d0 and 0x3d8)
static void PathClasses(World& w, bool reverse, bool renamed = false) {
    if (w.cls.count("BP_PlayerControllerSharedUI_C"))
        return;
    const u64 obj = w.cls["Object"];
    const u64 c_shared = w.MakeClass("BP_PlayerControllerSharedUI_C", obj, w.pkg_game);
    const u64 c_phud = w.MakeClass("UMG_PlayerHUD_C", obj, w.pkg_game);
    const u64 c_h2 = w.MakeClass("UMG_Hotbar2_C", obj, w.pkg_game);
    const u64 c_solo = w.MakeClass("UMG_Hotbar_Solo_C", c_h2, w.pkg_game);
    const u64 c_p1 = w.MakeClass("UMG_Hotbar_P1_C", c_h2, w.pkg_game);
    const u64 c_perm = w.MakeClass("UMG_HotbarPermanentItemsLite_C", obj, w.pkg_game);
    const u64 pcc = w.cls["PlayerController"];
    w.MakeObjProp(pcc, "SharedUI", 0x3d0, c_shared);
    const u64 pb = w.MakeProp(pcc, "BoolProperty", "HudSetupDone", 0x3d8, 1);
    w.mem.W8(pb + 0x70, 1);
    w.mem.W8(pb + 0x71, 0);
    w.mem.W8(pb + 0x72, 1);
    w.mem.W8(pb + 0x73, 1);
    w.MakeObjProp(c_shared, "OverlayHUD", 0x30, c_phud);
    w.MakeObjProp(c_shared, "PlayerHUD", reverse ? 0x38 : 0x60, c_phud);
    static const char* const kNames[6] = {"UMG_Hotbar_Solo", "UMG_Hotbar_P1", "UMG_Hotbar_P2", "UMG_Hotbar_P3", "UMG_Hotbar_P4", "UMG_Hotbar_XCloud"};
    w.MakeObjProp(c_phud, "MainHUD_Panel", 0x2f0, obj);
    for (int k = 0; k < 6; ++k)
        w.MakeObjProp(c_phud, renamed ? std::string("Renamed_") + kNames[k] : std::string(kNames[k]), kPathHotbarOff[k], k == 0 ? c_solo : c_p1);
    w.MakeObjProp(c_h2, "PlayerController", 0x1f0, pcc);
    w.MakeObjProp(c_solo, "PermanentItemSlots", 0x2b8, c_perm);
    w.MakeObjProp(c_solo, "PermanentItemSlotsLite", 0x2c0, c_perm);
    w.MakeObjProp(c_p1, "PermanentItemSlots", 0x2c0, c_perm);
    w.MakeObjProp(c_p1, "PermanentItemSlotsLite", 0x2c8, c_perm);
    for (int i = 0; i < 3; ++i)
        w.MakeObjProp(c_perm, "PermanentItem" + std::to_string(i + 1) + "Lite", reverse ? 0x250 - 8 * i : 0x238 + 8 * i, w.c_widget);
}

// One level's HUD for `ctl` and the pawn's player `p` (its widgets: w.widget for the world's own player A, new ones for another).
static PathLevel BuildPathLevel(World& w, u64 ctl, const Player& p, const PathOpts& o, const std::string& sfx) {
    PathClasses(w, o.reverse);
    PathLevel L;
    L.ctl = ctl;
    L.off_phud = o.reverse ? 0x38 : 0x60;
    for (int i = 0; i < 3; ++i)
        L.off_item[i] = o.reverse ? 0x250 - 8 * i : 0x238 + 8 * i;
    for (int i = 0; i < 3; ++i) {
        if (&p == &w.A) {
            L.item[i] = w.widget[i];
        } else {
            L.item[i] = w.MakeInst("DungeonsHotbarSlotItemSlotLite", "PathWidget" + sfx + std::to_string(i), 0x2b0, w.engine);
            w.mem.W64(L.item[i] + 0x230, p.slot[i]);
        }
    }
    L.shared = w.MakeInst("BP_PlayerControllerSharedUI_C", "SharedUI" + sfx, 0x80, ctl);
    L.phud = w.MakeInst("UMG_PlayerHUD_C", "PlayerHUD" + sfx, 0x340, ctl);
    w.mem.W64(L.shared + L.off_phud, L.phud);
    L.perm_solo = w.MakeInst("UMG_HotbarPermanentItemsLite_C", "PermSolo" + sfx, 0x260, ctl);
    L.perm_p1 = w.MakeInst("UMG_HotbarPermanentItemsLite_C", "PermP1" + sfx, 0x260, ctl);
    L.solo = w.MakeInst("UMG_Hotbar_Solo_C", "HotbarSolo" + sfx, 0x2d0, ctl);
    L.p1 = w.MakeInst("UMG_Hotbar_P1_C", "HotbarP1" + sfx, 0x2d0, ctl);
    w.mem.W64(L.solo + 0x2c0, L.perm_solo);
    w.mem.W64(L.p1 + 0x2c8, L.perm_p1);
    if (o.bad_item) {
        L.wrong = w.MakeInst("Object", "WrongObject" + sfx, 0x300, ctl);
        w.mem.W64(L.wrong + 0x230, p.slot[0]);
    }
    const u64 ours = o.coop ? L.p1 : L.solo, theirs = o.coop ? L.solo : L.p1;
    const u64 perm_ours = o.coop ? L.perm_p1 : L.perm_solo, perm_theirs = o.coop ? L.perm_solo : L.perm_p1;
    w.mem.W64(L.phud + kPathHotbarOff[o.coop ? 1 : 0], ours);
    if (o.coop)
        w.mem.W64(L.phud + kPathHotbarOff[0], theirs);
    if (!o.pc_unset) {
        w.mem.W64(ours + 0x1f0, ctl);
        if (o.coop)
            w.mem.W64(theirs + 0x1f0, w.pc == ctl ? w.pc + 0x10 : w.pc); // another controller: any other address
    }
    for (int i = 0; i < 3; ++i)
        w.mem.W64(perm_ours + L.off_item[i], i == 0 && o.bad_item ? L.wrong : L.item[i]);
    if (o.coop) {
        for (int i = 0; i < 3; ++i) {
            L.other_item[i] = w.MakeInst("DungeonsHotbarSlotItemSlotLite", "OtherWidget" + sfx + std::to_string(i), 0x2b0, w.engine);
            w.mem.W64(L.other_item[i] + 0x230, w.A.slot[i] + 0x100000); // not our slots
            w.mem.W64(perm_theirs + L.off_item[i], L.other_item[i]);
        }
    }
    w.mem.W64(ctl + 0x3d0, L.shared);
    w.mem.W8(ctl + L.off_setup, o.setup ? 1 : 0);
    return L;
}

static void PathDrain(Hud& h, std::vector<std::string>& out) {
    for (std::string& e : h.TakeEvents())
        out.push_back(std::move(e));
}
static bool PathHas(const std::vector<std::string>& v, const std::string& part) {
    for (const std::string& e : v)
        if (e.find(part) != std::string::npos)
            return true;
    return false;
}
// ticks until the three widgets are held (max ticks); -1 when not
static int PathRun(Rig& g, std::vector<std::string>& ev, int max, const u64* want = nullptr) {
    for (int i = 0; i < max; ++i) {
        g.hud.Tick(g.sample++);
        PathDrain(g.hud, ev);
        const bool all = g.hud.SlotWidget(0) && g.hud.SlotWidget(1) && g.hud.SlotWidget(2);
        if (all && (!want || (g.hud.SlotWidget(0) == want[0] && g.hud.SlotWidget(1) == want[1] && g.hud.SlotWidget(2) == want[2])))
            return i + 1;
    }
    return -1;
}

static void TestHudPath() {
    // 1. the plain scene: found by the path within a few ticks of the structure, no pass over the object array, no write, the reads a tick
    {
        Rig g;
        World& w = g.w;
        const PathLevel L = BuildPathLevel(w, w.pc, w.A, {}, "");
        std::vector<std::string> ev;
        g.Set(w.pawn);
        const int t = PathRun(g, ev, 80);
        std::printf("path scene: widgets held after %d ticks, %llu walks / %llu reads (most %llu in one walk), %llu learns\n", t, (unsigned long long)g.hud.path_stats().resolves, (unsigned long long)g.hud.path_stats().resolve_reads,
                    (unsigned long long)g.hud.path_stats().resolve_max, (unsigned long long)g.hud.path_stats().learns);
        CHECK(t > 0 && t < 40);
        CHECK(g.hud.SlotWidget(0) == w.widget[0] && g.hud.SlotWidget(1) == w.widget[1] && g.hud.SlotWidget(2) == w.widget[2]);
        CHECK(g.hud.stats().widget_sweeps == 0 && g.hud.stats().widget_visits == 0); // the pass never ran
        CHECK(g.hud.PathHeld() && !g.hud.SweepAllowed());
        CHECK(g.hud.path_stats().delivered == 1 && g.hud.path_stats().fallback_opened == 0 && g.hud.path_stats().rejected == 0);
        CHECK(PathHas(ev, "hide: widgets found in") && PathHas(ev, "(path;"));
        CHECK(PathHas(ev, "hudpath: controller 0x") && PathHas(ev, " SharedUI off 0x3D0 ") && PathHas(ev, "PlayerHUD off 0x60 ") && PathHas(ev, "hotbar UMG_Hotbar_Solo off 0x300 "));
        CHECK(PathHas(ev, "slots off 0x2C0 ") && PathHas(ev, "item1/2/3 off 0x238/0x240/0x248 ") && PathHas(ev, "HudSetupDone 1"));
        CHECK(PathHas(ev, "hudpath: offsets read PlayerHUD 0x60 ") && PathHas(ev, "items 0x238/0x240/0x248 "));
        CHECK(PathHas(ev, "hudpath: widgets by path ") && PathHas(ev, "by sweep not run; same objects: n/a"));
        CHECK(!w.mem.wrote);
        // while held: 5 reads every 60 ticks
        const auto before = g.hud.path_stats();
        g.Run(600);
        PathDrain(g.hud, ev);
        const auto after = g.hud.path_stats();
        const u64 checks = after.rechecks - before.rechecks, reads = after.recheck_reads - before.recheck_reads;
        std::printf("path held: %llu re-checks in 600 ticks, %llu reads (%.1f each)\n", (unsigned long long)checks, (unsigned long long)reads, checks ? static_cast<double>(reads) / static_cast<double>(checks) : 0.0);
        CHECK(checks >= 9 && checks <= 11 && reads == checks * 5);
        CHECK(after.resolves == before.resolves && after.delivered == 1 && g.hud.PathHeld());
        // the probe lines are few: one world line and one per change, not one per tick
        int lines = 0;
        for (const std::string& e : ev)
            lines += e.rfind("hudpath: controller", 0) == 0;
        CHECK(lines >= 1 && lines <= 4);
        (void)L;
    }
    // 2. the engine links Children in reverse: other offsets, found by name, the same widgets; the offsets line says which rule held
    {
        Rig g;
        World& w = g.w;
        PathOpts o;
        o.reverse = true;
        BuildPathLevel(w, w.pc, w.A, o, "");
        std::vector<std::string> ev;
        g.Set(w.pawn);
        CHECK(PathRun(g, ev, 80) > 0);
        CHECK(g.hud.SlotWidget(0) == w.widget[0] && g.hud.SlotWidget(2) == w.widget[2] && g.hud.stats().widget_visits == 0);
        CHECK(PathHas(ev, "PlayerHUD off 0x38 ") && PathHas(ev, "item1/2/3 off 0x250/0x248/0x240 ") && PathHas(ev, "hudpath: offsets read PlayerHUD 0x38 "));
    }
    // 3. HudSetupDone is 0 for the first ticks and the chain below is null: 2 reads a tick while waiting, the widgets within a few ticks of HudSetupDone
    {
        Rig g;
        World& w = g.w;
        PathOpts o;
        o.setup = false;
        const PathLevel L = BuildPathLevel(w, w.pc, w.A, o, "");
        const u64 shared = L.shared;
        w.mem.W64(w.pc + 0x3d0, 0); // not even SharedUI yet
        std::vector<std::string> ev;
        g.Set(w.pawn);
        g.Run(30); // the structure resolves
        PathDrain(g.hud, ev);
        CHECK(g.hud.StructureComplete() && !g.hud.SlotWidget(0));
        const auto s0 = g.hud.path_stats();
        g.Run(20);
        const auto s1 = g.hud.path_stats();
        const double per = static_cast<double>(s1.resolve_reads - s0.resolve_reads) / static_cast<double>(s1.resolves - s0.resolves);
        std::printf("path waiting for HudSetupDone: %.1f reads a tick\n", per);
        CHECK(s1.resolves - s0.resolves >= 18 && per <= 2.1);
        CHECK(g.hud.stats().widget_visits == 0 && !g.hud.SweepAllowed()); // within the grace time no pass
        w.mem.W64(w.pc + 0x3d0, shared);
        w.mem.W8(w.pc + 0x3d8, 1);
        const int t = PathRun(g, ev, 40);
        std::printf("path: widgets %d ticks after HudSetupDone\n", t);
        CHECK(t > 0 && t <= 6); // the first world: one class walk a tick (SharedUI, PlayerHUD, hotbar, slots), in later worlds the classes are known
        CHECK(g.hud.stats().widget_visits == 0);
    }
    // 4. a world change: the new controller's chain is null for M ticks, the old controller (stale, nulled by the game) is never read; the held widgets are dropped at once
    {
        Rig g;
        World& w = g.w;
        const PathLevel L1 = BuildPathLevel(w, w.pc, w.A, {}, "1");
        std::vector<std::string> ev;
        g.Set(w.pawn);
        CHECK(PathRun(g, ev, 80) > 0 && g.hud.SlotWidget(0) == L1.item[0]);
        // level 2: the old controller's chain is nulled, the new controller and a new pawn exist, their HUD is not built yet
        Player b = w.BuildPlayer("B", w.engine);
        const u64 ctl2 = w.MakeInst("PlayerController", "PlayerController_2", 0x400, w.engine);
        w.mem.W64(ctl2 + Off::ControllerPawn, b.pawn);
        w.mem.W64(w.pc + 0x3d0, 0);
        w.mem.W8(w.pc + 0x3d8, 0);
        w.mem.W64(L1.shared + L1.off_phud, 0);
        g.hud.SetPawn(b.pawn, ctl2);
        CHECK(!g.hud.SlotWidget(0) && !g.hud.SlotWidget(1) && !g.hud.SlotWidget(2) && !g.hud.PathHeld());
        g.Run(25); // the null chain of the new controller: nothing delivered, nothing of the old level
        PathDrain(g.hud, ev);
        CHECK(!g.hud.SlotWidget(0) && !g.hud.SlotWidget(1) && !g.hud.SlotWidget(2));
        const PathLevel L2 = BuildPathLevel(w, ctl2, b, {}, "2");
        const u64 want[3] = {L2.item[0], L2.item[1], L2.item[2]};
        const int t = PathRun(g, ev, 60, want);
        std::printf("path after a world change: widgets held %d ticks after the new HUD was built\n", t);
        CHECK(t > 0 && t < 20);
        CHECK(g.hud.stats().widget_visits == 0 && g.hud.SlotWidget(0) == L2.item[0] && g.hud.SlotWidget(1) == L2.item[1]);
        int world_lines = 0;
        for (const std::string& e : ev)
            world_lines += e.rfind("hudpath: controller " + PH(ctl2), 0) == 0;
        CHECK(world_lines >= 1 && world_lines <= 6);
        // the same pawn, another controller: the widgets of the old controller's HUD are dropped as well
        const u64 ctl3 = w.MakeInst("PlayerController", "PlayerController_3", 0x400, w.engine);
        g.hud.SetPawn(b.pawn, ctl3);
        CHECK(!g.hud.SlotWidget(0) && !g.hud.SlotWidget(1) && !g.hud.SlotWidget(2));
        g.Run(10);
        CHECK(!g.hud.SlotWidget(0)); // ctl3 has no chain at all: the property is missing in its class? it has the class's properties, the chain is null
    }
    // 5. co-op: the Solo hotbar shows another player's slots; ours is P1. With and without the hotbar's PlayerController set
    for (const bool pc_unset : {false, true}) {
        Rig g;
        World& w = g.w;
        PathOpts o;
        o.coop = true;
        o.pc_unset = pc_unset;
        const PathLevel L = BuildPathLevel(w, w.pc, w.A, o, "");
        std::vector<std::string> ev;
        g.Set(w.pawn);
        CHECK(PathRun(g, ev, 80) > 0);
        CHECK(g.hud.SlotWidget(0) == L.item[0] && g.hud.SlotWidget(1) == L.item[1] && g.hud.SlotWidget(2) == L.item[2]);
        for (int i = 0; i < 3; ++i)
            CHECK(g.hud.SlotWidget(i) != L.other_item[0] && g.hud.SlotWidget(i) != L.other_item[1] && g.hud.SlotWidget(i) != L.other_item[2]);
        CHECK(g.hud.stats().widget_visits == 0 && !w.mem.wrote);
        CHECK(PathHas(ev, "hotbar UMG_Hotbar_P1 off 0x308 ") || pc_unset); // with the PlayerController the line names our hotbar first
    }
    // 6. a wrong object on the path (a class that is not a hotbar slot widget, ItemSlot equal to the pawn's slot 1): rejected by the checks, never handed on; the other two are
    {
        Rig g;
        World& w = g.w;
        PathOpts o;
        o.bad_item = true;
        const PathLevel L = BuildPathLevel(w, w.pc, w.A, o, "");
        std::vector<std::string> ev;
        g.Set(w.pawn);
        g.Run(60);
        PathDrain(g.hud, ev);
        CHECK(g.hud.SlotWidget(0) == 0 && g.hud.SlotWidget(1) == L.item[1] && g.hud.SlotWidget(2) == L.item[2]);
        CHECK(g.hud.path_stats().rejected >= 1);
        for (int i = 0; i < 3; ++i)
            CHECK(g.hud.SlotWidget(i) != L.wrong);
        const auto a = g.hud.Anchors();
        CHECK(a[0] == 0 && a[1] == L.item[1] && a[2] == L.item[2]);
        CHECK(!w.mem.wrote);
    }
    // 7. the game builds a new PlayerHUD under the same controller (UpdateLocalHotbars again): the re-check sees it within 60 ticks and hands the new widgets on
    {
        Rig g;
        World& w = g.w;
        const PathLevel L = BuildPathLevel(w, w.pc, w.A, {}, "");
        std::vector<std::string> ev;
        g.Set(w.pawn);
        CHECK(PathRun(g, ev, 80) > 0);
        // a second PlayerHUD with its own three widgets
        const u64 phud2 = w.MakeInst("UMG_PlayerHUD_C", "PlayerHUD_again", 0x340, w.pc);
        const u64 solo2 = w.MakeInst("UMG_Hotbar_Solo_C", "HotbarSolo_again", 0x2d0, w.pc);
        const u64 perm2 = w.MakeInst("UMG_HotbarPermanentItemsLite_C", "PermSolo_again", 0x260, w.pc);
        u64 nw[3];
        for (int i = 0; i < 3; ++i) {
            nw[i] = w.MakeInst("DungeonsHotbarSlotItemSlotLite", "PathWidget_again" + std::to_string(i), 0x2b0, w.engine);
            w.mem.W64(nw[i] + 0x230, w.A.slot[i]);
            w.mem.W64(perm2 + L.off_item[i], nw[i]);
        }
        w.mem.W64(solo2 + 0x2c0, perm2);
        w.mem.W64(solo2 + 0x1f0, w.pc);
        w.mem.W64(phud2 + kPathHotbarOff[0], solo2);
        w.mem.W64(L.shared + L.off_phud, phud2);
        const int t = PathRun(g, ev, 130, nw);
        CHECK(t > 0 && t <= 61 && g.hud.stats().widget_visits == 0);
    }
    // 8. a property name is missing in the live class. the pass over the object array no longer starts at once: the property has to stay missing for 5 s (a controller that is being
    // torn down at a level change has a class without SharedUI, and the pass started for a world that was already gone); the line names the property and the class
    for (int variant = 0; variant < 2; ++variant) {
        Rig g;
        World& w = g.w;
        if (variant == 1) {
            PathClasses(w, false, true); // the PlayerHUD class lacks all six hotbar names (a build that renamed them)
            BuildPathLevel(w, w.pc, w.A, {}, "");
        } // variant 0: no path classes at all: the controller's class has no SharedUI
        McdUe::s64 now = 5000000;
        McdUe::SetTestClock([&] { return now; });
        std::vector<std::string> ev;
        auto run = [&](double seconds) {
            for (int i = 0, n = static_cast<int>(seconds * 60); i < n; ++i) {
                now += 16667;
                g.hud.Tick(g.sample++);
                PathDrain(g.hud, ev);
            }
        };
        McdUe::Hud::SetPathMissingGraceUs(McdUe::Hud::kPathGraceUs);
        g.Set(w.pawn);
        run(3.5);
        CHECK(g.hud.path_stats().fallback_opened == 0 && g.hud.stats().widget_visits == 0 && !PathHas(ev, "starts as the fallback"));
        run(2.0);
        CHECK(g.hud.path_stats().fallback_opened == 1 && g.hud.stats().widget_sweeps >= 1);
        CHECK(PathHas(ev, "the pass over the object array starts as the fallback: a property of the path is missing in the live class (for 5 s): "));
        CHECK(variant == 0 ? PathHas(ev, "property SharedUI (ObjectProperty) not in class 'PlayerController'") : PathHas(ev, "no hotbar property in class 'UMG PlayerHUD C'"));
        run(30.0);
        CHECK(g.hud.SlotWidget(0) == w.widget[0] && g.hud.SlotWidget(1) == w.widget[1]);
        McdUe::Hud::SetPathMissingGraceUs(0);
        McdUe::SetTestClock({});
    }
    // 8b. the property is missing for a while and then there (a controller whose class is not built yet, or one that is going away and is replaced): no pass starts, the path delivers
    {
        Rig g;
        World& w = g.w;
        McdUe::s64 now = 5000000;
        McdUe::SetTestClock([&] { return now; });
        std::vector<std::string> ev;
        auto run = [&](double seconds) {
            for (int i = 0, n = static_cast<int>(seconds * 60); i < n; ++i) {
                now += 16667;
                g.hud.Tick(g.sample++);
                PathDrain(g.hud, ev);
            }
        };
        McdUe::Hud::SetPathMissingGraceUs(McdUe::Hud::kPathGraceUs);
        g.Set(w.pawn);
        run(1.5);
        CHECK(!g.hud.SlotWidget(0) && g.hud.path_stats().fallback_opened == 0);
        PathClasses(w, false);
        BuildPathLevel(w, w.pc, w.A, {}, "");
        run(3.0);
        CHECK(g.hud.SlotWidget(0) == w.widget[0] && g.hud.SlotWidget(1) == w.widget[1] && g.hud.SlotWidget(2) == w.widget[2]);
        CHECK(g.hud.path_stats().fallback_opened == 0 && g.hud.stats().widget_visits == 0 && !PathHas(ev, "starts as the fallback"));
        run(10.0);
        CHECK(g.hud.path_stats().fallback_opened == 0 && g.hud.PathHeld());
        McdUe::Hud::SetPathMissingGraceUs(0);
        McdUe::SetTestClock({});
    }
    // 9. the chain never completes (HudSetupDone stays 0): no pass for 5 s of the hero, then the pass starts
    {
        Rig g;
        World& w = g.w;
        PathOpts o;
        o.setup = false;
        BuildPathLevel(w, w.pc, w.A, o, "");
        McdUe::s64 now = 5000000;
        McdUe::SetTestClock([&] { return now; });
        std::vector<std::string> ev;
        g.Set(w.pawn);
        for (int i = 0; i < 290; ++i) { // 4.8 s
            now += 16667;
            g.hud.Tick(g.sample++);
        }
        CHECK(!g.hud.SweepAllowed() && g.hud.stats().widget_visits == 0 && g.hud.path_stats().fallback_opened == 0);
        int t = -1;
        for (int i = 0; i < 600 && t < 0; ++i) {
            now += 16667;
            g.hud.Tick(g.sample++);
            if (g.hud.SlotWidget(0) && g.hud.SlotWidget(1) && g.hud.SlotWidget(2))
                t = i;
            PathDrain(g.hud, ev);
        }
        std::printf("path never ready: the pass found the widgets %d ticks after the grace time\n", t);
        CHECK(t > 0 && g.hud.path_stats().fallback_opened == 1 && g.hud.SweepAllowed());
        CHECK(PathHas(ev, "has not delivered within 5 s"));
        // the path comes up while the pass runs: the pass is dropped (no probe), the widgets stay the same
        McdUe::SetTestClock({});
    }
    // 10. the log-only variants (probe on): the pass runs beside the path; the comparison line says the objects are the same
    {
        Rig g;
        World& w = g.w;
        BuildPathLevel(w, w.pc, w.A, {}, "");
        g.hud.SetPathProbe(true);
        std::vector<std::string> ev;
        g.Set(w.pawn);
        for (int i = 0; i < 600; ++i) {
            g.hud.Tick(g.sample++);
            PathDrain(g.hud, ev);
        }
        if (getenv("PDBG"))
            for (const std::string& l : ev)
                std::printf("  EV %s\n", l.c_str());
        CHECK(g.hud.SlotWidget(0) == w.widget[0] && g.hud.stats().widget_sweeps >= 1);
        CHECK(PathHas(ev, "hudpath: widgets by path ") && PathHas(ev, "same objects: yes") && !PathHas(ev, "by sweep not run"));
    }
}

// the hider never stores to a widget that is not a hotbar widget, whatever hands it over (the path's own checks come first, the hider validates again)
static void TestHudPathHiderValidation() {
    HRig g(2);
    const u64 wrong = g.w.Mk("Object", "WrongObject", 0x300, g.w.pc);
    g.anchors = {wrong, wrong, wrong};
    g.anchors_set = true;
    g.Step(400);
    CHECK(g.w.mem.writes.empty());
    CHECK(g.h->state() != HideState::Active);
}

// the hide start with the path: widgets found within a second of the chain being complete, on the 612k-entry device scene, and the pass is the fallback when the chain is not there
static void TestHidePathTiming() {
    for (const int variant : {0, 1, 2}) { // 0: log-only (the pass runs beside the path), 1 and 2: the default (stage 2): the chain complete at the hero's arrival, and later
        const int stage = variant == 0 ? 0 : 2, ready_tick = variant == 2 ? 1000 : 0;
        { // the chain complete when the hero appears (the object array's index takes about 740 ticks here), and 4 s later
        HideOpts o;
        o.pad_total = 612587 - 86000;
        o.pad_filler = 61000;
        o.tail_pad = 86000;
        o.bp = true;
        Ctx ctx;
        HideWorld w(o);
        PathClasses(w, false);
        const PathLevel L = BuildPathLevel(w, w.pc, w.A, {}, "");
        w.mem.W8(w.pc + L.off_setup, ready_tick == 0 ? 1 : 0);
        ctx.mem = &w.mem;
        ctx.heap_begin = 0x40000000;
        ctx.heap_end = 0x60000000;
        if (stage > 0)
            w.mem.allow_writes = true;
        ctx.i64_in[McdHide::kFlagKey] = 1;
        ctx.i64_in["__aux_present"] = 1;
        ctx.text_in["__page"] = "dock";
        EdenDsmodHostApi host = w.Host(ctx);
        host.get_heap_begin = CbHeapBegin;
        host.get_heap_end = CbHeapEnd;
        g_sim_now = 1000000;
        w.mem.hook = [&](u64, std::size_t n) { ++g_sim_reads; g_sim_now += kHideSimReadUs + static_cast<McdUe::s64>(n / 1024); };
        McdUe::SetTestClock([] { return g_sim_now; });
        const EdenDsmodModuleApi* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
        host.capabilities = stage > 0 ? EDEN_DSMOD_CAP_WRITE_MEMORY : 0;
        const std::string cfg = "{\"mcd_hide_stage\": " + std::to_string(stage) + "}";
        void* inst = api->create(&host, stage > 0 ? cfg.c_str() : nullptr);
        int widgets = -1, ready_at = -1, would = -1;
        std::size_t seen = 0;
        std::string found_line;
        for (int i = 0; i < 4000 && (widgets < 0 || would < 0); ++i) {
            const McdUe::s64 t0 = g_sim_now;
            if (i == ready_tick && ready_tick > 0) {
                w.mem.W8(w.pc + L.off_setup, 1);
                ready_at = i;
            }
            api->sample(inst, &host);
            api->tick(inst, &host);
            g_sim_now = std::max<McdUe::s64>(g_sim_now, t0 + 16667);
            for (; seen < ctx.cap.logs.size(); ++seen) {
                const std::string& l = ctx.cap.logs[seen];
                if (widgets < 0 && l.find("art1 hotbar widget found") != std::string::npos)
                    widgets = i;
                if (l.find("hide: widgets found in") != std::string::npos)
                    found_line = l;
            }
            const auto it = ctx.cap.text.find("mcd.hide.reason");
            if (would < 0 && it != ctx.cap.text.end() && it->second.find("would hide") != std::string::npos)
                would = i;
            if (would < 0 && stage > 0 && !w.mem.writes.empty())
                would = i; // stage 2: the first store
        }
        McdUe::SetTestClock({});
        if (getenv("PDBG"))
            for (const std::string& l : ctx.cap.logs)
                if (l.find("hudpath") != std::string::npos)
                    std::printf("  %s\n", l.c_str());
        std::printf("hide start with the path (chain ready at tick %d): widgets found at tick %d (%d ticks after the chain was ready), would hide at tick %d; %s\n", std::max(ready_at, 0), widgets, widgets - std::max(ready_at, 0), would, found_line.c_str());
        CHECK(widgets > 0 && found_line.find("(path;") != std::string::npos);
        // the line's own time is counted from the hero's arrival; the old pass needed 1.4 to 1.9 s here and 15 to 37 s on the device
        const std::size_t at = found_line.find("found in ");
        const double ms = at == std::string::npos ? -1.0 : std::atof(found_line.c_str() + at + 9);
        std::printf("  widgets found %.0f ms after the hero\n", ms);
        if (stage == 0) {
            CHECK(ms >= 0 && ms < 500 && found_line.find("(path;") != std::string::npos);
        } else if (ready_tick == 0) {
            CHECK(ms >= 0 && ms < 500);
        } else {
            CHECK(widgets - ready_at < 30); // within half a second of the chain being complete, whatever the size of the object array
        }
        api->destroy(inst);
        }
    }
}

// , the widgets were held for 90 s, then the old controller's chain went null (SharedUI 0, HudSetupDone still 1) and its HUD was destroyed. The fallback must count 5 s from the
// loss, not from the old hero: nothing opens while the new world builds its chain.
static void TestHudPathLoss() {
    for (const int variant : {0, 1}) { // 0: the earlier level change; 1: the loss and the chain never comes back
        Rig g;
        World& w = g.w;
        const PathLevel L1 = BuildPathLevel(w, w.pc, w.A, {}, "1");
        McdUe::s64 now = 5000000;
        McdUe::SetTestClock([&] { return now; });
        std::vector<std::string> ev;
        auto run = [&](double seconds) {
            for (int i = 0, n = static_cast<int>(seconds * 60); i < n; ++i) {
                now += 16667;
                g.hud.Tick(g.sample++);
                PathDrain(g.hud, ev);
            }
        };
        g.Set(w.pawn);
        run(1.0);
        CHECK(g.hud.PathHeld());
        run(90.0);
        CHECK(g.hud.PathHeld() && g.hud.path_stats().fallback_opened == 0);
        // the end of the mission: the chain goes null on the old controller, the old HUD widgets are destroyed
        w.mem.W64(w.pc + 0x3d0, 0);
        for (const u64 x : L1.item)
            w.mem.W32(x + 8, Static::kObjBeginDestroyed);
        run(1.0);
        CHECK(!g.hud.SlotWidget(0) && !g.hud.PathHeld());
        CHECK(g.hud.path_stats().fallback_opened == 0 && !g.hud.SweepAllowed());
        if (variant == 0) {
            run(1.3); // the new world: a new pawn and controller, the chain null for 2.4 s, then ready
            Player b = w.BuildPlayer("B", w.engine);
            const u64 ctl2 = w.MakeInst("PlayerController", "PlayerController_2", 0x400, w.engine);
            w.mem.W64(ctl2 + Off::ControllerPawn, b.pawn);
            g.hud.SetPawn(b.pawn, ctl2);
            run(2.4);
            CHECK(g.hud.path_stats().fallback_opened == 0 && g.hud.stats().widget_visits == 0 && !g.hud.SweepAllowed());
            const PathLevel L2 = BuildPathLevel(w, ctl2, b, {}, "2");
            run(0.5);
            CHECK(g.hud.SlotWidget(0) == L2.item[0] && g.hud.SlotWidget(2) == L2.item[2]);
            CHECK(g.hud.path_stats().fallback_opened == 0 && g.hud.stats().widget_visits == 0 && !PathHas(ev, "starts as the fallback"));
        } else {
            run(3.8); // 4.8 s after the loss (the loss was noticed within the last second of the one second above)
            CHECK(g.hud.path_stats().fallback_opened == 0 && g.hud.stats().widget_visits == 0);
            run(1.5);
            CHECK(g.hud.path_stats().fallback_opened == 1 && g.hud.SweepAllowed() && PathHas(ev, "has not delivered within 5 s"));
            run(1.0);
            CHECK(g.hud.stats().widget_visits > 0);
        }
        McdUe::SetTestClock({});
    }
}
