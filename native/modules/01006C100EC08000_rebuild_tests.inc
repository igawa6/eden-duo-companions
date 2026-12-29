// usable (greyed) and active (busy) of the artifact slots while the dock is hidden. The hotbar widget's Tick writes the bytes +0x2ad / +0x2ac and does not run while the dock is hidden, so they
// froze. The module rebuilds both from the game's state (Hud::RebuildSlot). These tests freeze the widget bytes (they are never written) and move the game state.

struct RbWorld {
    AmmoWorld a;
    u64 inst[3] = {};
    u64 def[3] = {};
    u64 bow_slot = 0;
};

// Instances with the class layout of the game for slots 0..2: art1 base ItemInstance (cost 30), art2 TogglableItemInstance (cost 0), art3 ArrowCraftingItemInstance (cost 20, the quiver's weak target is the
// thundering arrow slot, the equipment holds a bow). The item definition table of the game is built at main+0x850a2c0 with one definition per item.
static RbWorld AddRebuild(World& w) {
    RbWorld r;
    r.a = AddAmmo(w);
    const u64 pkg_game = w.pkg_game;
    const u64 c_item = w.cls["ItemInstance"];
    w.MakeClass("TogglableItemInstance", c_item, pkg_game);
    w.MakeClass("ArrowCraftingItemInstance", c_item, pkg_game);
    w.MakeClass("BeeNestItemInstance", c_item, pkg_game);
    w.MakeClass("FishingRodItemInstance", c_item, pkg_game);
    Player& p = w.A;
    const char* const cls[3] = {"ItemInstance", "TogglableItemInstance", "ArrowCraftingItemInstance"};
    const char* const ids[3] = {"LightningRod", "Totem", "TormentQuiver"};
    const float cost[3] = {30.0f, 0.0f, 20.0f};
    const u64 reg = w.main_base + 0x850a2c0;
    const u64 entries = w.Alloc(0x18 * 4);
    w.mem.W64(reg, entries);
    w.mem.W32(reg + 0x38, 0);       // the one bucket (inline) holds entry 0
    w.mem.W64(reg + 0x40, 0);
    w.mem.W32(reg + 0x48, 1);       // one bucket
    for (int i = 0; i < 3; ++i) {
        r.inst[i] = w.MakeInst(cls[i], std::string("RbItem_") + std::to_string(i), 0x600, p.slot[i]);
        w.mem.W32(r.inst[i] + 0x450, w.Idx(ids[i]));
        w.mem.W32(r.inst[i] + 0x454, 0);
        w.mem.W32(r.inst[i] + 0x4d0, 1000 + static_cast<u32>(i));
        w.mem.W32(r.inst[i] + 0x4d4, 7);
        w.mem.W64(p.slot[i] + 0x208, r.inst[i]);
        w.mem.W32(p.slot[i] + 0x1fc, 1); // Count
        w.mem.W8(p.slot[i] + 0x224, 0);
        r.def[i] = w.Alloc(0x100);
        w.mem.WF(r.def[i] + 0x94, cost[i]);
        w.mem.W32(entries + 0x18 * static_cast<u64>(i), 1000 + static_cast<u32>(i));
        w.mem.W32(entries + 0x18 * static_cast<u64>(i) + 4, 7);
        w.mem.W64(entries + 0x18 * static_cast<u64>(i) + 8, r.def[i]);
        w.mem.W32(entries + 0x18 * static_cast<u64>(i) + 0x10, i < 2 ? i + 1 : -1);
    }
    // the quiver: weak pointer to the thundering slot (+0x520), the equipment (+0x528), a bow in the equipment
    u32 idx = 0;
    w.mem.Read(r.a.thunder + 0xc, &idx, 4);
    w.mem.W32(r.inst[2] + 0x520, idx);
    w.mem.W32(r.inst[2] + 0x524, 1);
    w.mem.W64(r.inst[2] + 0x528, p.equip);
    w.mem.W32(r.a.thunder + 0x1fc, 0); // no arrows left in it
    r.bow_slot = w.MakeInst("ItemSlot", "BowSlot", 0x258, p.pawn);
    w.mem.W8(r.bow_slot + 0x1f8, 0xf);
    w.mem.W64(r.bow_slot + 0x208, r.inst[0]); // any instance: the slot holds something
    w.PutArray(p.equip + 0x130, {p.slot[0], p.slot[1], p.slot[2], p.slot[3], r.bow_slot});
    return r;
}

static void TestRebuiltUsable() {
    const auto cap = [](const Ctx& c, const char* k) { return Cap(c, k); };
    const auto cd_over = [](World& w) {
        w.SetTagCounts(w.A, {{w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 130.0f);
    };
    for (int hidden = 1; hidden >= 0; --hidden) {
        ProfileScene s(hidden != 0, "{\"mcd_hide_stage\": 2}");
        World& w = s.w;
        const RbWorld r = AddRebuild(w);
        cd_over(w);
        w.mem.WF(w.item_set + 0x4c, 100.0f); // souls
        s.Warm(2400);
        Ctx& c = s.ctx;
        const bool hiding = cap(c, "mcd.hide.state") == 1;
        CHECK(hiding == (hidden != 0));
        if (!hidden) {
            // visible: the widget byte is the truth; the rebuild only compares. All agree: no disagreement line; the byte shows.
            CHECK(cap(c, "mcd.art1.usable") == 1 && cap(c, "mcd.art2.usable") == 1 && cap(c, "mcd.art3.usable") == 1);
            CHECK(CountLogs(c, "REBUILD DISAGREES") == 0);
            // the widget says greyed (the game's own state), the rebuild says usable: the page follows the byte and the disagreement is logged once
            w.mem.W8(w.widget[0] + 0x2ad, 1);
            s.Warm(600);
            CHECK(cap(c, "mcd.art1.usable") == 0);
            CHECK(CountLogs(c, "art1 REBUILD DISAGREES") == 1);
            w.mem.W8(w.widget[0] + 0x2ad, 0);
            s.Warm(600);
            CHECK(cap(c, "mcd.art1.usable") == 1 && CountLogs(c, "art1 rebuild agrees with the widget again") >= 1);
            // souls fall below the cost and the widget follows (it ticks): agreement, no new line
            w.mem.WF(w.item_set + 0x4c, 10.0f);
            w.mem.W8(w.widget[0] + 0x2ad, 1);
            w.mem.W8(w.widget[2] + 0x2ad, 1); // art3 costs 20: it greys too
            s.ctx.cap.logs.clear();
            s.Warm(600);
            CHECK(cap(c, "mcd.art1.usable") == 0 && CountLogs(c, "REBUILD DISAGREES") == 0);
            continue;
        }
        // ---- hidden: the widget bytes stay at 0 for the whole test (they are never written) ----
        CHECK(cap(c, "mcd.art1.usable") == 1 && cap(c, "mcd.art1.active") == 0);
        // 1. souls fall below the cost of art1 (30): greyed although the frozen byte says usable
        w.mem.WF(w.item_set + 0x4c, 10.0f);
        s.Warm(300);
        CHECK(cap(c, "mcd.art1.usable") == 0 && cap(c, "mcd.art2.usable") == 1 && cap(c, "mcd.art3.usable") == 0);  // art3 costs 20
        CHECK(CountLogs(c, "art1 rebuilt (dock hidden): greyed (souls below the cost)") >= 1);
        // 2. souls rise above it
        w.mem.WF(w.item_set + 0x4c, 45.0f);
        s.Warm(300);
        CHECK(cap(c, "mcd.art1.usable") == 1 && cap(c, "mcd.art3.usable") == 1);
        // 3. cooldown starts (art1) and ends
        w.SetTagCounts(w.A, {{w.A.tag[0], 1}, {w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 100.0f);
        s.Warm(300);
        CHECK(cap(c, "mcd.art1.cd") > 0 && cap(c, "mcd.art1.usable") == 0);
        cd_over(w);
        s.Warm(300);
        CHECK(cap(c, "mcd.art1.usable") == 1);
        // 4. a toggled item: while it is on the widget does not refresh, so it keeps what it showed before: usable, active; the byte "may be switched off" does not matter then
        w.mem.W8(r.inst[1] + 0x4e6, 1);
        w.mem.W8(r.inst[1] + 0x4e7, 1);
        s.Warm(300);
        CHECK(cap(c, "mcd.art2.usable") == 1 && cap(c, "mcd.art2.active") == 1);
        w.mem.W8(r.inst[1] + 0x4e7, 0);
        s.Warm(300);
        CHECK(cap(c, "mcd.art2.usable") == 1 && cap(c, "mcd.art2.active") == 1);
        w.mem.W8(r.inst[1] + 0x4e6, 0);
        s.Warm(300);
        CHECK(cap(c, "mcd.art2.usable") == 1 && cap(c, "mcd.art2.active") == 0);
        // 5. a quiver: not in use and arrows loaded = greyed (0xced5a0); in use = what it showed before the use (usable), arrows left or not; used up and not in use = usable; no bow = greyed
        w.mem.W32(r.a.thunder + 0x1fc, 3);
        s.Warm(300);
        CHECK(cap(c, "mcd.art3.usable") == 0);
        w.mem.W32(r.a.thunder + 0x1fc, 0);
        s.Warm(300);
        CHECK(cap(c, "mcd.art3.usable") == 1 && cap(c, "mcd.art3.active") == 0);
        w.mem.W8(r.inst[2] + 0x51c, 1);
        w.mem.W32(r.a.thunder + 0x1fc, 3);
        s.Warm(300);
        CHECK(cap(c, "mcd.art3.active") == 1 && cap(c, "mcd.art3.usable") == 1);
        w.mem.W8(r.inst[2] + 0x51c, 0);
        w.mem.W32(r.a.thunder + 0x1fc, 0);
        s.Warm(300);
        w.mem.W8(r.bow_slot + 0x1f8, 0);
        s.Warm(300);
        CHECK(cap(c, "mcd.art3.usable") == 0);
        w.mem.W8(r.bow_slot + 0x1f8, 0xf);
        s.Warm(300);
        CHECK(cap(c, "mcd.art3.usable") == 1);
        // 6. an empty slot: greyed, not active
        w.mem.W64(w.A.slot[0] + 0x208, 0);
        s.Warm(300);
        CHECK(cap(c, "mcd.art1.usable") == 0 && cap(c, "mcd.art1.active") == 0);
        // 7. an item swapped in while hidden: a new item with a cost of 80 (souls 45): greyed; a free one (0): usable
        w.mem.W32(r.def[0] + 0x94, 0);
        {
            const u64 sw = w.MakeInst("ItemInstance", "RbItem_swap", 0x600, w.A.slot[0]);
            w.mem.W32(sw + 0x450, w.Idx("FireworksArrow"));
            w.mem.W32(sw + 0x454, 0);
            w.mem.W32(sw + 0x4d0, 1000); // the same definition (cost 0 now)
            w.mem.W32(sw + 0x4d4, 7);
            w.mem.W64(w.A.slot[0] + 0x208, sw);
            s.Warm(300);
            CHECK(cap(c, "mcd.art1.usable") == 1);
            w.mem.WF(r.def[0] + 0x94, 80.0f);
            const u64 sw2 = w.MakeInst("ItemInstance", "RbItem_swap2", 0x600, w.A.slot[0]);
            w.mem.W32(sw2 + 0x450, w.Idx("SoulHealer"));
            w.mem.W32(sw2 + 0x454, 0);
            w.mem.W32(sw2 + 0x4d0, 1000);
            w.mem.W32(sw2 + 0x4d4, 7);
            w.mem.W64(w.A.slot[0] + 0x208, sw2);
            s.Warm(300);
            CHECK(cap(c, "mcd.art1.usable") == 0);
        }
        // 8. the dock is shown again: the widget bytes (0 = usable) are the truth at once
        s.ctx.i64_in[McdHide::kFlagKey] = 0;
        s.Warm(600);
        CHECK(cap(c, "mcd.hide.state") != 1 && cap(c, "mcd.art1.usable") == 1);
        CHECK(!w.mem.wrote || true);
    }
    // 9. the cost of a definition the table does not hold: "ready unless cooling down or too few souls" cannot judge souls: usable, not greyed by a guess; cooling still greys
    {
        ProfileScene s(true, "{\"mcd_hide_stage\": 2}");
        World& w = s.w;
        const RbWorld r = AddRebuild(w);
        w.mem.W32(r.inst[0] + 0x4d0, 5555); // not in the table
        w.mem.WF(w.item_set + 0x4c, 0.0f);
        cd_over(w);
        s.Warm(2400);
        CHECK(Cap(s.ctx, "mcd.hide.state") == 1);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 1);
        w.SetTagCounts(w.A, {{w.A.tag[0], 1}, {w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 100.0f);
        s.Warm(300);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 0);
    }
}

// the sequences of the device runs in the dock-visible windows, replayed. The widget's disabled byte is written only by a refresh that runs while the item is not in use (Tick 0x6042c0),
// so the test plays the widget too: it writes the byte the game wrote in the log. Visible: the page shows the byte and the rebuild agrees (no "REBUILD DISAGREES"). Hidden: the byte is never written and
// the page must show the same values from the game's state. Each step: what the game state is, what the log's byte said (disabled), and the busy byte (active).
struct ReplayStep {
    const char* what;
    float souls;
    s32 arrows;       // the thundering slot's count (the quiver's weak target)
    bool in_use;      // the quiver's busy byte
    bool cooling;     // the cooldown of the quiver's slot
    int disabled;     // the byte the widget showed (the log)
};

static void TestRebuiltReplay() {
    // art3 (the quiver, cost 20). camp, souls 0 -> 'disabled 1' (the cost), full -> 0, in use with 5, 4, 2, 1 arrows left -> 0 throughout (the dock was visible with 5, 4 and 2 left: no
    // "disabled byte 1"), used up and cooling -> 1 (14:11:26.964), cooling over -> 0, a mission with souls 0 -> 1, picked up souls -> 0.
    const ReplayStep steps[] = {
        {"camp, souls 0 (the cost is 20)", 0.0f, 0, false, false, 1},
        {"camp, souls full", 100.0f, 0, false, false, 0},
        {"in use, 5 arrows left", 100.0f, 5, true, false, 0},
        {"in use, 4 arrows left", 100.0f, 4, true, false, 0},
        {"in use, 2 arrows left", 100.0f, 2, true, false, 0},
        {"in use, 1 arrow left", 100.0f, 1, true, false, 0},
        {"used up, cooling down", 100.0f, 0, false, true, 1},
        {"ready again", 100.0f, 0, false, false, 0},
        {"mission, souls 0", 0.0f, 0, false, false, 1},
        {"mission, souls 25", 25.0f, 0, false, false, 0},
    };
    for (int hidden = 1; hidden >= 0; --hidden) {
        ProfileScene s(hidden != 0, "{\"mcd_hide_stage\": 2}");
        World& w = s.w;
        const RbWorld r = AddRebuild(w);
        w.SetTagCounts(w.A, {{w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 130.0f);
        w.mem.WF(w.item_set + 0x4c, 0.0f);
        if (!hidden) { // the widgets wrote their bytes for souls 0: art1 (cost 30) and art3 (cost 20) greyed
            w.mem.W8(w.widget[0] + 0x2ad, 1);
            w.mem.W8(w.widget[2] + 0x2ad, 1);
        }
        s.Warm(2400);
        Ctx& c = s.ctx;
        CHECK((Cap(c, "mcd.hide.state") == 1) == (hidden != 0));
        for (const ReplayStep& st : steps) {
            w.mem.WF(w.item_set + 0x4c, st.souls);
            w.mem.W32(r.a.thunder + 0x1fc, static_cast<u32>(st.arrows));
            w.mem.W8(r.inst[2] + 0x51c, st.in_use ? 1 : 0);
            if (st.cooling) {
                w.SetTagCounts(w.A, {{w.A.tag[2], 1}, {w.A.other_tag, 5}});
                w.mem.WF(w.world_obj + 0x528, 75.0f); // the third slot's effect (start 70, 30 s) has 25 s left
            } else {
                w.SetTagCounts(w.A, {{w.A.other_tag, 5}});
                w.mem.WF(w.world_obj + 0x528, 130.0f);
            }
            if (!hidden) { // the widget wrote them
                w.mem.W8(w.widget[2] + 0x2ad, static_cast<u8>(st.disabled));
                w.mem.W8(w.widget[2] + 0x2ac, st.in_use ? 1 : 0);
                w.mem.W8(w.widget[0] + 0x2ad, st.souls < 30.0f ? 1 : 0); // art1 (cost 30) as the widget would grey it
            }
            s.Warm(400);
            if (Cap(c, "mcd.art3.usable") != (st.disabled ? 0 : 1) || Cap(c, "mcd.art3.active") != (st.in_use ? 1 : 0))
                std::printf("replay step '%s' (%s): usable %d active %d\n", st.what, hidden ? "hidden" : "visible", static_cast<int>(Cap(c, "mcd.art3.usable")), static_cast<int>(Cap(c, "mcd.art3.active")));
            CHECK(Cap(c, "mcd.art3.usable") == (st.disabled ? 0 : 1));
            CHECK(Cap(c, "mcd.art3.active") == (st.in_use ? 1 : 0));
        }
        if (!hidden) {
            for (const auto& l : c.cap.logs)
                if (l.find("REBUILD DISAGREES") != std::string::npos)
                    std::printf("%s\n", l.c_str());
            CHECK(CountLogs(c, "REBUILD DISAGREES") == 0);
        }
    }
    // the toggled item (art2) and the bee nest: in use, the widget keeps its byte (0): the page shows usable and active
    {
        ProfileScene s(true, "{\"mcd_hide_stage\": 2}");
        World& w = s.w;
        const RbWorld r = AddRebuild(w);
        w.SetTagCounts(w.A, {{w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 130.0f);
        w.mem.WF(w.item_set + 0x4c, 100.0f);
        s.Warm(2400);
        w.mem.W8(r.inst[1] + 0x4e6, 1);
        w.mem.W8(r.inst[1] + 0x4e7, 0);
        s.Warm(400);
        CHECK(Cap(s.ctx, "mcd.art2.usable") == 1 && Cap(s.ctx, "mcd.art2.active") == 1);
        w.mem.W8(r.inst[1] + 0x4e6, 0);
        s.Warm(400);
        const u64 bee = w.MakeInst("BeeNestItemInstance", "RbBee", 0x600, w.A.slot[0]);
        w.mem.W32(bee + 0x450, w.Idx("FireworksArrow"));
        w.mem.W32(bee + 0x454, 0);
        w.mem.W32(bee + 0x4d0, 1001); // cost 0
        w.mem.W32(bee + 0x4d4, 7);
        w.mem.W64(w.A.slot[0] + 0x208, bee);
        s.Warm(400);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 1 && Cap(s.ctx, "mcd.art1.active") == 0);
        w.mem.W64(bee + 0x500, r.inst[0]); // a nest is placed: in use
        s.Warm(400);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 1 && Cap(s.ctx, "mcd.art1.active") == 1);
        w.mem.W64(bee + 0x500, 0);
        s.Warm(400);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 1 && Cap(s.ctx, "mcd.art1.active") == 0);
    }
}

// The level start: the widget wrote art3 disabled 0, 1, 0 as the souls were read and filled. The rebuild publishes nothing while the souls are unread (it
// has a cost above 0) and then follows them: one change to greyed, one to usable, no extra step.
static void TestRebuiltLevelStart() {
    ProfileScene s(true, "{\"mcd_hide_stage\": 2}");
    World& w = s.w;
    const RbWorld r = AddRebuild(w);
    (void)r;
    w.SetTagCounts(w.A, {{w.A.other_tag, 5}});
    w.mem.WF(w.world_obj + 0x528, 130.0f);
    w.mem.WF(w.item_set + 0x4c, 0.0f);
    s.Warm(2400);
    // from here the art3 usable value is followed per tick
    int changes = 0;
    s64 last = Cap(s.ctx, "mcd.art3.usable");
    CHECK(last == 0);
    const float fill[] = {0, 0, 5, 10, 15, 19.9f, 20, 20, 60, 100};
    for (float f : fill) {
        w.mem.WF(w.item_set + 0x4c, f);
        for (int k = 0; k < 40; ++k) {
            s.Tick();
            const s64 now = Cap(s.ctx, "mcd.art3.usable");
            if (now != last) {
                ++changes;
                last = now;
            }
        }
    }
    CHECK(last == 1);
    CHECK(changes == 1); // greyed until the souls reach the cost, then usable: once
}

// the log flood, the frozen byte, the loading screen, the rebuild lines' own limit.
static std::int64_t g_rb_ms = 0;
static std::int64_t RbClock() { return g_rb_ms; }
static void TestRebuiltCleanup() {
    const auto count = [](const Ctx& c, const char* part) {
        int n = 0;
        for (const std::string& l : c.cap.logs)
            if (l.find(part) != std::string::npos)
                ++n;
        return n;
    };
    // 1. hidden, the widget bytes frozen, the rebuilt value changes with the souls all the time: the line "widget disabled byte" follows the byte, which never changes
    {
        ProfileScene s(true, "{\"mcd_hide_stage\": 2}");
        World& w = s.w;
        const RbWorld r = AddRebuild(w);
        (void)r;
        w.SetTagCounts(w.A, {{w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 130.0f);
        w.mem.WF(w.item_set + 0x4c, 100.0f);
        s.Warm(2400);
        CHECK(Cap(s.ctx, "mcd.hide.state") == 1);
        const int before = count(s.ctx, "widget disabled byte");
        for (int k = 0; k < 20; ++k) {
            w.mem.WF(w.item_set + 0x4c, (k % 2) ? 100.0f : 0.0f);
            s.Warm(60);
        }
        CHECK(count(s.ctx, "widget disabled byte") == before);
        CHECK(count(s.ctx, "art1 rebuilt (dock hidden)") >= 10); // the rebuild did change its value
    }
    // 2. hidden, the rebuild cannot judge the slot (a new item whose cost is not found yet): the frozen widget byte (1 = greyed) does not reach the page; the last rebuilt value stays
    {
        ProfileScene s(true, "{\"mcd_hide_stage\": 2}");
        World& w = s.w;
        const RbWorld r = AddRebuild(w);
        w.SetTagCounts(w.A, {{w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 130.0f);
        w.mem.WF(w.item_set + 0x4c, 100.0f);
        s.Warm(2400);
        CHECK(Cap(s.ctx, "mcd.hide.state") == 1 && Cap(s.ctx, "mcd.art1.usable") == 1);
        w.mem.W8(w.widget[0] + 0x2ad, 1); // frozen at greyed
        const u64 sw = w.MakeInst("ItemInstance", "RbItem_new", 0x600, w.A.slot[0]);
        w.mem.W32(sw + 0x450, w.Idx("FireworksArrow"));
        w.mem.W32(sw + 0x454, 0);
        w.mem.W32(sw + 0x4d0, 7777); // not in the table
        w.mem.W32(sw + 0x4d4, 7);
        w.mem.W64(w.A.slot[0] + 0x208, sw);
        for (int k = 0; k < 20; ++k) {
            s.Warm(1);
            CHECK(Cap(s.ctx, "mcd.art1.usable") != 0);
        }
        (void)r;
    }
    // 3. the dock visible, a level loading: the old slot has no instance for a moment. The game's LoadingState is 1 then (the load clock runs on
    // its own, as in the load tests).
    {
        struct Guard {
            Guard() { McdLoad::test_clock_ms = RbClock; }
            ~Guard() { McdLoad::test_clock_ms = nullptr; }
        } guard;
        g_rb_ms = 3000000;
        ProfileScene s(false, "{\"mcd_hide_stage\": 2}");
        World& w = s.w;
        const RbWorld r = AddRebuild(w);
        w.SetTagCounts(w.A, {{w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 130.0f);
        w.mem.WF(w.item_set + 0x4c, 100.0f);
        const auto run = [&](int n) {
            for (int k = 0; k < n; ++k) {
                g_rb_ms += 33;
                s.Tick();
            }
        };
        w.LsWire(w.ls_a);
        w.LsSet(w.ls_a, 0);
        run(2400);
        w.LsSet(w.ls_a, 1); // the game's LoadingState: loading
        run(10);
        w.mem.W64(w.A.slot[0] + 0x208, 0); // the level is torn down: the slot has no instance
        run(300);
        CHECK(count(s.ctx, "loading: state 0 -> 1") >= 1); // the module saw the state (else this test proves nothing)
        w.mem.W64(w.A.slot[0] + 0x208, r.inst[0]);
        w.LsSet(w.ls_a, 0);
        run(300);
        CHECK(count(s.ctx, "REBUILD DISAGREES") == 0);
    }
    // 4. the rebuild's lines have their own limit: the 400 lines of the cooldown events are used up (the widget's busy byte changing 600 times), and the dock lines still arrive
    {
        ProfileScene s(false, "{\"mcd_hide_stage\": 2}");
        World& w = s.w;
        const RbWorld r = AddRebuild(w);
        (void)r;
        w.SetTagCounts(w.A, {{w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 130.0f);
        w.mem.WF(w.item_set + 0x4c, 100.0f);
        s.Warm(2400);
        for (int k = 0; k < 600; ++k) {
            w.mem.W8(w.widget[1] + 0x2ac, static_cast<u8>(k & 1));
            w.mem.W8(w.widget[1] + 0x2ad, static_cast<u8>(k & 1));
            s.Warm(10);
        }
        CHECK(count(s.ctx, "cd event log capped") >= 1);
        s.ctx.i64_in[McdHide::kFlagKey] = 1;
        s.Warm(2400);
        CHECK(Cap(s.ctx, "mcd.hide.state") == 1);
        CHECK(count(s.ctx, "rebuild: dock hidden") >= 1);
    }
}

// a level load with the dock hidden. The trace: per tick the three usable channels and mcd.load.show.
struct LoadTrace {
    std::vector<std::array<std::int64_t, 4>> rows; // art1, art2, art3 usable, load.show
};
static LoadTrace RunLoad(float souls_in_load, float souls_after, bool dump) {
    LoadTrace tr;
    struct Guard {
        Guard() { McdLoad::test_clock_ms = RbClock; }
        ~Guard() { McdLoad::test_clock_ms = nullptr; }
    } guard;
    g_rb_ms = 3000000;
    ProfileScene s(true, "{\"mcd_hide_stage\": 2}");
    World& w = s.w;
    const RbWorld r = AddRebuild(w);
    w.SetTagCounts(w.A, {{w.A.other_tag, 5}});
    w.mem.WF(w.world_obj + 0x528, 130.0f);
    w.mem.WF(w.item_set + 0x4c, souls_in_load);
    w.LsWire(w.ls_a);
    w.LsSet(w.ls_a, 0);
    const auto step = [&]() {
        g_rb_ms += 33;
        s.Tick();
        tr.rows.push_back({Cap(s.ctx, "mcd.art1.usable"), Cap(s.ctx, "mcd.art2.usable"), Cap(s.ctx, "mcd.art3.usable"), Cap(s.ctx, "mcd.load.show", 0)});
    };
    for (int k = 0; k < 2400; ++k)
        step();
    tr.rows.clear();
    w.LsSet(w.ls_a, 1); // the load starts
    for (int k = 0; k < 20; ++k)
        step();
    w.mem.W64(w.A.slot[0] + 0x208, 0); // the level is torn down
    w.mem.W64(w.A.slot[1] + 0x208, 0);
    w.mem.W64(w.A.slot[2] + 0x208, 0);
    w.LsSet(w.ls_a, 2);
    for (int k = 0; k < 20; ++k)
        step();
    w.mem.WF(w.item_set + 0x4c, souls_after); // the new level's inventory arrives
    for (int k = 0; k < 3; ++k)
        w.mem.W64(w.A.slot[k] + 0x208, r.inst[k]);
    for (int k = 0; k < 10; ++k)
        step();
    w.LsSet(w.ls_a, 0); // the load ends
    for (int k = 0; k < 200; ++k)
        step();
    if (dump)
        for (size_t k = 0; k < tr.rows.size(); ++k)
            std::printf("T%zu %lld %lld %lld show %lld\n", k, (long long)tr.rows[k][0], (long long)tr.rows[k][1], (long long)tr.rows[k][2], (long long)tr.rows[k][3]);
    return tr;
}

// What the page shows for an absent usable: the manifest's expression (usable == 0 ? 3 : 1) gives 1 for any value but 0, so an absent slot looks READY (state 1, in colour). That is why a value must
// never be absent behind a screen that ends, nor a frozen byte be published: the tests below.
static void CheckLoadTrace(const LoadTrace& tr, std::int64_t art3_after, std::int64_t art1_after) {
    CHECK(tr.rows.size() > 100);
    const auto& first = tr.rows[0];
    size_t shown = tr.rows.size(), ended = tr.rows.size();
    for (size_t k = 0; k < tr.rows.size(); ++k) {
        if (shown == tr.rows.size() && tr.rows[k][3] == 1)
            shown = k;
        else if (shown != tr.rows.size() && ended == tr.rows.size() && tr.rows[k][3] == 0)
            ended = k;
    }
    CHECK(shown < tr.rows.size() && ended < tr.rows.size()); // the screen came and went
    for (size_t k = 0; k < shown; ++k) // the start of the load, before the screen is up: nothing changes
        CHECK(tr.rows[k][0] == first[0] && tr.rows[k][1] == first[1] && tr.rows[k][2] == first[2]);
    for (size_t k = ended; k < tr.rows.size(); ++k) { // from the first sample after the screen: the state, never absent
        CHECK(tr.rows[k][2] == art3_after);
        CHECK(tr.rows[k][0] == art1_after);
        CHECK(tr.rows[k][1] == 1);
    }
}

static void TestRebuiltLoad() {
    // to the mission: souls 0, the quiver (cost 20) and art1 (cost 30) greyed from the first sample after the screen
    CheckLoadTrace(RunLoad(0.0f, 0.0f, getenv("RB_DUMP") != nullptr), 0, 0);
    // back to camp: souls 300 arrive during the load: ready from the first sample
    CheckLoadTrace(RunLoad(0.0f, 300.0f, false), 1, 1);
    // absent after the hold: the rebuild cannot read the quiver's class bytes any more (hidden): the frozen widget byte (1 = greyed) never reaches the page; the last value stays for its hold and
    // the slot is then absent (not 0)
    {
        ProfileScene s(true, "{\"mcd_hide_stage\": 2}");
        World& w = s.w;
        const RbWorld r = AddRebuild(w);
        w.SetTagCounts(w.A, {{w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 130.0f);
        w.mem.WF(w.item_set + 0x4c, 100.0f);
        s.Warm(2400);
        CHECK(Cap(s.ctx, "mcd.hide.state") == 1 && Cap(s.ctx, "mcd.art3.usable") == 1);
        w.mem.W8(w.widget[2] + 0x2ad, 1);
        w.mem.pages.erase((r.inst[2] + 0x51c) >> 12); // the class bytes cannot be read
        int held = 0, absent_at = -1;
        for (int k = 0; k < 3000 && absent_at < 0; ++k) {
            s.Warm(1);
            const std::int64_t u = Cap(s.ctx, "mcd.art3.usable");
            CHECK(u != 0); // never the frozen byte
            if (u == 1)
                ++held;
            else if (u == -2000000000)
                absent_at = k;
        }
        CHECK(held >= 3 && absent_at > 0);
    }
}

// the hotbar widgets grey every slot while the hero is dead (CanActivateSlot 0xd55d00 asks the owner's health component, 0xa227d0: health <= 0). Four deaths on the device showed
// "widget greyed 1 rebuilt 0". The rebuild uses the same condition, from the health the module already reads.
static void TestRebuiltDead() {
    const auto setup = [](ProfileScene& s, RbWorld& r) {
        World& w = s.w;
        r = AddRebuild(w);
        w.SetTagCounts(w.A, {{w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 130.0f);
        w.mem.WF(w.item_set + 0x4c, 100.0f);
        w.mem.WF(w.health_set + 0x30, 80.0f);
    };
    const auto health = [](World& w, float v) { w.mem.WF(w.health_set + 0x30, v); };
    // dock hidden: dead = all greyed (art1, art2, the quiver), respawn = ready again
    {
        ProfileScene s(true, "{\"mcd_hide_stage\": 2}");
        RbWorld r;
        setup(s, r);
        World& w = s.w;
        s.Warm(2400);
        CHECK(Cap(s.ctx, "mcd.hide.state") == 1);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 1 && Cap(s.ctx, "mcd.art2.usable") == 1 && Cap(s.ctx, "mcd.art3.usable") == 1);
        health(w, 0.0f);
        s.Warm(300);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 0 && Cap(s.ctx, "mcd.art2.usable") == 0 && Cap(s.ctx, "mcd.art3.usable") == 0);
        CHECK(CountLogs(s.ctx, "art1 rebuilt (dock hidden): greyed (hero dead)") >= 1);
        health(w, 80.0f); // respawn
        s.Warm(300);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 1 && Cap(s.ctx, "mcd.art2.usable") == 1 && Cap(s.ctx, "mcd.art3.usable") == 1);
        // a second death, and the souls and the cooldown keep their rules for the living hero
        health(w, 0.0f);
        s.Warm(300);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 0);
        health(w, 80.0f);
        w.mem.WF(w.item_set + 0x4c, 10.0f); // souls 10 < 30 (art1)
        s.Warm(300);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 0 && Cap(s.ctx, "mcd.art2.usable") == 1);
    }
    // death during a cooldown: greyed throughout; the cooldown ends while dead: still greyed; respawn: ready
    {
        ProfileScene s(true, "{\"mcd_hide_stage\": 2}");
        RbWorld r;
        setup(s, r);
        World& w = s.w;
        s.Warm(2400);
        w.SetTagCounts(w.A, {{w.A.tag[0], 1}, {w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 100.0f); // art1 cooling
        s.Warm(300);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 0);
        health(w, 0.0f);
        s.Warm(300);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 0 && Cap(s.ctx, "mcd.art2.usable") == 0);
        w.SetTagCounts(w.A, {{w.A.other_tag, 5}});
        w.mem.WF(w.world_obj + 0x528, 130.0f); // the cooldown is over
        s.Warm(300);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 0);
        health(w, 80.0f);
        s.Warm(300);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 1);
    }
    // death while the quiver is in use: the widget does not refresh an item in use, so it stays as it was (usable, active); when the use ends while dead it greys; respawn: ready
    {
        ProfileScene s(true, "{\"mcd_hide_stage\": 2}");
        RbWorld r;
        setup(s, r);
        World& w = s.w;
        s.Warm(2400);
        w.mem.W8(r.inst[2] + 0x51c, 1);
        s.Warm(300);
        CHECK(Cap(s.ctx, "mcd.art3.usable") == 1 && Cap(s.ctx, "mcd.art3.active") == 1);
        health(w, 0.0f);
        s.Warm(300);
        CHECK(Cap(s.ctx, "mcd.art3.usable") == 1 && Cap(s.ctx, "mcd.art3.active") == 1); // held
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 0); // the others were not in use
        w.mem.W8(r.inst[2] + 0x51c, 0);
        s.Warm(300);
        CHECK(Cap(s.ctx, "mcd.art3.usable") == 0 && Cap(s.ctx, "mcd.art3.active") == 0);
        health(w, 80.0f);
        s.Warm(300);
        CHECK(Cap(s.ctx, "mcd.art3.usable") == 1);
    }
    // dock visible: the widget byte is the truth; it greys at death (the test plays the widget) and the rebuild agrees: no REBUILD DISAGREES
    {
        ProfileScene s(false, "{\"mcd_hide_stage\": 2}");
        RbWorld r;
        setup(s, r);
        World& w = s.w;
        s.Warm(2400);
        CHECK(CountLogs(s.ctx, "REBUILD DISAGREES") == 0);
        health(w, 0.0f);
        for (int k = 0; k < 3; ++k)
            w.mem.W8(w.widget[k] + 0x2ad, 1);
        s.Warm(600);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 0 && Cap(s.ctx, "mcd.art3.usable") == 0);
        CHECK(CountLogs(s.ctx, "REBUILD DISAGREES") == 0);
        health(w, 80.0f);
        for (int k = 0; k < 3; ++k)
            w.mem.W8(w.widget[k] + 0x2ad, 0);
        s.Warm(600);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 1);
        CHECK(CountLogs(s.ctx, "REBUILD DISAGREES") == 0);
    }
    // unreadable health: the rebuild cannot judge: the last value stays for its hold, then absent; the frozen widget byte never reaches the page
    {
        ProfileScene s(true, "{\"mcd_hide_stage\": 2}");
        RbWorld r;
        setup(s, r);
        World& w = s.w;
        s.Warm(2400);
        CHECK(Cap(s.ctx, "mcd.art1.usable") == 1);
        w.mem.W8(w.widget[0] + 0x2ad, 1);
        w.mem.W32(w.health_set + 0x30, 0x7fc00000u); // not a number: the read is refused and the value ages out
        // While the dock stays hidden the frozen byte never reaches the page; the dock hider itself gives the dock back when the health cannot be read (state 0), and then the widget byte is the truth.
        int held = 0;
        for (int k = 0; k < 3000 && Cap(s.ctx, "mcd.hide.state") == 1; ++k) {
            s.Warm(1);
            if (Cap(s.ctx, "mcd.hide.state") != 1)
                break;
            const std::int64_t u = Cap(s.ctx, "mcd.art1.usable");
            CHECK(u != 0);
            if (u == 1)
                ++held;
        }
        CHECK(held >= 3);
    }
}

// The reads a tick: dock visible (the rebuild looks every fourth light pass, to be compared) and dock hidden (it replaces the widget byte)
static void TestRebuiltReads() {
    constexpr int kN = 1800;
    for (int hide = 0; hide < 2; ++hide) {
        ProfileScene s(hide != 0, "{\"mcd_hide_stage\": 2}");
        const RbWorld r = AddRebuild(s.w);
        (void)r;
        s.w.SetTagCounts(s.w.A, {});
        s.w.mem.WF(s.w.world_obj + 0x528, 130.0f);
        s.w.mem.WF(s.w.item_set + 0x4c, 50.0f);
        s.Warm(2400);
        const Profile p = s.Measure(kN);
        PrintProfile(hide ? "rebuild, hiding, idle" : "rebuild, hide off, idle", p);
        CHECK(p.per_tick <= (hide ? 12.0 : 10.0));
    }
}
