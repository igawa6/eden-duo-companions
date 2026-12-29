// a quiver's special arrows on the HUD page. The game's hexagon counts the CURRENT AMMO SLOT of the pawn's RangedAttackComponent (AmmoSlot, a weak pointer): the pawn owns one ArrowItemSlot
// per ammunition (ArrowItemSlot, ThunderingArrowSlot, BurningArrowSlot, ...), each with the counter widget class of its type (AmmoCounterLiteContentWidgetClass). The module publishes the
// number and the kind of the current slot while it is a special one (mcd.arrows is that number then, mcd.arrows_n the normal count) and the normal values otherwise.

struct AmmoWorld {
    u64 ranged = 0;
    u64 normal = 0, thunder = 0, fire = 0, voidarrow = 0, harpoon = 0, torment = 0;
    u64 cls_normal = 0, cls_thunder = 0, cls_fire = 0, cls_void = 0, cls_harpoon = 0, cls_torment = 0, cls_odd = 0;
};

// The pawn of `w.A` gets a RangedAttackComponent and one ArrowItemSlot per ammunition; they join its OwnedComponents (the TSet is rebuilt larger). AmmoSlot points to the normal slot.
static AmmoWorld AddAmmo(World& w, bool with_widget_class = true) {
    AmmoWorld a;
    const u64 pkg_game = w.pkg_game;
    if (!w.cls.count("WeakObjectProperty"))
        w.MakeClass("WeakObjectProperty", 0, w.pkg0);
    const u64 c_ranged = w.MakeClass("RangedAttackComponent", w.cls["ActorComponent"], pkg_game);
    w.MakeProp(c_ranged, "WeakObjectProperty", "AmmoSlot", 0x360, 8);
    if (with_widget_class)
        w.MakeProp(w.cls["ArrowItemSlot"], "ClassProperty", "AmmoCounterLiteContentWidgetClass", 0x268, 8);
    const u64 c_object = w.cls["Object"];
    a.cls_normal = w.MakeClass("UMG_ArrowCounter_NormalLite_Content_C", c_object, pkg_game);
    a.cls_thunder = w.MakeClass("UMG_ArrowCounter_LightningLite_Content_C", c_object, pkg_game);
    a.cls_fire = w.MakeClass("UMG_ArrowCounter_FireLite_Content_C", c_object, pkg_game);
    a.cls_void = w.MakeClass("UMG_ArrowCounter_VoidArrowLite_Content_C", c_object, pkg_game);
    a.cls_harpoon = w.MakeClass("UMG_ArrowCounter_HarpoonLite_Content_C", c_object, pkg_game);
    a.cls_torment = w.MakeClass("UMG_ArrowCounter_TormentLite_Content_C", c_object, pkg_game);
    a.cls_odd = w.MakeClass("SomethingElse_C", c_object, pkg_game);
    Player& p = w.A;
    a.ranged = w.MakeInst("RangedAttackComponent", "RangedAttackComponent_0", 0x418, p.pawn);
    a.normal = p.arrow;
    const auto slot = [&](const char* name, u64 widget_cls, int count) {
        const u64 s = w.MakeInst("ArrowItemSlot", name, 0x2b0, p.pawn);
        w.mem.W32(s + 0x1fc, static_cast<u32>(count));
        w.mem.W32(s + 0x2a8, 0);
        w.mem.W32(s + 0x2ac, 1);
        w.mem.W64(s + 0x268, widget_cls);
        return s;
    };
    w.mem.W64(a.normal + 0x268, a.cls_normal);
    a.thunder = slot("ThunderingArrowSlot_0", a.cls_thunder, 5);
    a.fire = slot("BurningArrowSlot_0", a.cls_fire, 9);
    a.voidarrow = slot("VoidArrowSlot_0", a.cls_void, 7);
    a.harpoon = slot("HeavyHarpoonSlot_0", a.cls_harpoon, 3);
    a.torment = slot("TormentProjectileSlot_0", a.cls_torment, 4);
    // the object array's serial numbers (a weak pointer names {index, serial})
    for (const u64 o : {a.normal, a.thunder, a.fire, a.voidarrow, a.harpoon, a.torment}) {
        u32 idx = 0;
        w.mem.Read(o + 0xc, &idx, 4);
        w.mem.W32(w.ItemAt(idx) + 0x10, 1);
    }
    // the same weak pointer each slot has for its own validity (the normal one's is the item set's index)
    for (const u64 o : {a.thunder, a.fire, a.voidarrow, a.harpoon, a.torment}) {
        u32 widx = 0;
        w.mem.Read(p.item_set + 0xc, &widx, 4);
        w.mem.W32(o + 0x2a8, widx);
    }
    const std::vector<u64> extra = {a.ranged, a.thunder, a.fire, a.voidarrow, a.harpoon, a.torment};
    const std::size_t n = 9 + extra.size();
    const u64 owned = w.Alloc(16 * n);
    for (std::size_t i = 0; i < 9; ++i) {
        u64 v = 0;
        w.mem.Read(p.owned + 16 * i, &v, 8);
        w.mem.W64(owned + 16 * i, v);
        w.mem.W32(owned + 16 * i + 8, 0xffffffffu);
    }
    for (std::size_t i = 0; i < extra.size(); ++i) {
        w.mem.W64(owned + 16 * (9 + i), extra[i]);
        w.mem.W32(owned + 16 * (9 + i) + 8, 0xffffffffu);
    }
    p.owned = owned;
    w.mem.W64(p.pawn + 0x2b0, owned);
    w.mem.W32(p.pawn + 0x2b8, static_cast<u32>(n));
    w.mem.W32(p.pawn + 0x2bc, static_cast<u32>(n));
    // AmmoSlot -> the normal slot
    u32 idx = 0;
    w.mem.Read(a.normal + 0xc, &idx, 4);
    w.mem.W32(a.ranged + 0x360, idx);
    w.mem.W32(a.ranged + 0x364, 1);
    return a;
}

static void SetAmmoSlot(World& w, const AmmoWorld& a, u64 slot) {
    if (!slot) {
        w.mem.W32(a.ranged + 0x360, 0xffffffffu); // no weapon: the weak pointer is cleared (index -1, serial 0)
        w.mem.W32(a.ranged + 0x364, 0);
        return;
    }
    u32 idx = 0;
    w.mem.Read(slot + 0xc, &idx, 4);
    w.mem.W32(a.ranged + 0x360, idx);
    w.mem.W32(a.ranged + 0x364, 1);
}

static std::int64_t Cap(const Ctx& c, const char* k, std::int64_t none = -999) {
    const auto it = c.cap.i64.find(k);
    return it == c.cap.i64.end() ? none : it->second;
}
static int CountLogs(const Ctx& c, const char* part) {
    int n = 0;
    for (const std::string& l : c.cap.logs)
        if (l.find(part) != std::string::npos)
            ++n;
    return n;
}

static void TestSpecialArrows() {
    constexpr std::int64_t kAbsentV = -1000000000000LL; // anything at or below -1e9 is "absent" for the page
    const auto absent = [&](const Ctx& c, const char* k) {
        const auto it = c.cap.i64.find(k);
        return it == c.cap.i64.end() || it->second <= -1000000000LL;
    };
    (void)kAbsentV;
    {
        ProfileScene s(false, "{\"mcd_hide_stage\": 0}");
        World& w = s.w;
        const AmmoWorld a = AddAmmo(w);
        s.Warm(400);
        Ctx& c = s.ctx;
        // 1. the normal arrows: the number is the normal slot's, no special arrows
        CHECK(Cap(c, "mcd.arrows") == 38 && Cap(c, "mcd.arrows_n") == 38 && Cap(c, "mcd.arrow.sp") == 0);
        CHECK(absent(c, "mcd.arrow.kind") && !c.cap.text.count("mcd.arrow.sp_m"));
        // 2. a Thundering Quiver is used: the game's counter shows its 5 arrows; the page shows 5 and the kind, the normal count stays beside it
        SetAmmoSlot(w, a, a.thunder);
        s.Warm(30);
        CHECK(Cap(c, "mcd.arrows") == 5 && Cap(c, "mcd.arrows_n") == 38 && Cap(c, "mcd.arrow.sp") == 1 && Cap(c, "mcd.arrow.kind") == McdUe::AK_Lightning);
        CHECK(CountLogs(c, "ammo current slot: ThunderingArrowSlot 0 kind lightning") >= 1);
        CHECK(CountLogs(c, "arrows 38 -> 5") == 1);
        // no art in this scene (no pak): the picture is not published and the flag says so: the page keeps the normal arrow with the right number, never another type
        CHECK(Cap(c, "mcd.arrow.icon") == 0 && !c.cap.text.count("mcd.arrow.sp_s") && !c.cap.text.count("mcd.arrow.sp_m") && !c.cap.text.count("mcd.arrow.sp_l"));
        // 3. the count moves with each shot
        w.mem.W32(a.thunder + 0x1fc, 4);
        s.Warm(20);
        CHECK(Cap(c, "mcd.arrows") == 4 && Cap(c, "mcd.arrow.sp") == 1);
        // 4. used up: the slot is empty (the game hands the counter back): the normal number and no type
        w.mem.W32(a.thunder + 0x1fc, 0);
        s.Warm(20);
        CHECK(Cap(c, "mcd.arrows") == 38 && Cap(c, "mcd.arrow.sp") <= 0 && absent(c, "mcd.arrow.kind"));
        // 5. the game makes the normal slot current again
        w.mem.W32(a.thunder + 0x1fc, 6);
        s.Warm(20);
        CHECK(Cap(c, "mcd.arrows") == 6 && Cap(c, "mcd.arrow.sp") == 1);
        SetAmmoSlot(w, a, a.normal);
        s.Warm(20);
        CHECK(Cap(c, "mcd.arrows") == 38 && Cap(c, "mcd.arrow.sp") == 0);
        // 6. two quivers one after the other: each one's own number and kind; the first quiver's arrows left over do not show while the other is current
        SetAmmoSlot(w, a, a.thunder);
        s.Warm(20);
        CHECK(Cap(c, "mcd.arrows") == 6 && Cap(c, "mcd.arrow.kind") == McdUe::AK_Lightning);
        SetAmmoSlot(w, a, a.fire);
        s.Warm(20);
        CHECK(Cap(c, "mcd.arrows") == 9 && Cap(c, "mcd.arrow.kind") == McdUe::AK_Fire && Cap(c, "mcd.arrows_n") == 38);
        SetAmmoSlot(w, a, a.voidarrow);
        s.Warm(20);
        CHECK(Cap(c, "mcd.arrows") == 7 && Cap(c, "mcd.arrow.kind") == McdUe::AK_Void);
        SetAmmoSlot(w, a, a.torment);
        s.Warm(20);
        CHECK(Cap(c, "mcd.arrows") == 4 && Cap(c, "mcd.arrow.kind") == McdUe::AK_Torment);
        // the harpoon quiver: a kind the page has no picture for: the number and the kind are published all the same (the page shows the normal arrow with the harpoon count)
        SetAmmoSlot(w, a, a.harpoon);
        s.Warm(20);
        CHECK(Cap(c, "mcd.arrows") == 3 && Cap(c, "mcd.arrow.kind") == McdUe::AK_Harpoon && Cap(c, "mcd.arrow.icon") == 0);
        // 7. a quiver swapped away in the inventory: the game clears the weak pointer or makes the normal slot current: the normal count
        SetAmmoSlot(w, a, 0);
        s.Warm(20);
        CHECK(Cap(c, "mcd.arrows") == 38 && Cap(c, "mcd.arrow.sp") <= 0 && absent(c, "mcd.arrow.kind"));
        // the weak pointer names a slot the game destroyed (a serial that no longer matches): not special
        SetAmmoSlot(w, a, a.fire);
        s.Warm(20);
        CHECK(Cap(c, "mcd.arrow.sp") == 1);
        {
            u32 idx = 0;
            w.mem.Read(a.fire + 0xc, &idx, 4);
            w.mem.W32(w.ItemAt(idx) + 0x10, 2); // the item's serial moved on
        }
        s.Warm(60);
        CHECK(Cap(c, "mcd.arrows") == 38 && Cap(c, "mcd.arrow.sp") <= 0);
        {
            u32 idx = 0;
            w.mem.Read(a.fire + 0xc, &idx, 4);
            w.mem.W32(w.ItemAt(idx) + 0x10, 1);
        }
        // 8. no bow: no weapon; the normal count stays (the game's NoWeapon counter shows no number; the page keeps the number it has always shown)
        SetAmmoSlot(w, a, 0);
        s.Warm(30);
        CHECK(Cap(c, "mcd.arrows") == 38 && Cap(c, "mcd.arrow.sp") <= 0);
        CHECK(!w.mem.wrote);
    }
    {
        // 9. the MAP page: the page is not the dock, a quiver is used on the map, and the switch back shows it at once
        ProfileScene s(false, "{\"mcd_hide_stage\": 0}");
        World& w = s.w;
        const AmmoWorld a = AddAmmo(w);
        s.Warm(400);
        s.ctx.text_in["__page"] = "map";
        s.Warm(200);
        SetAmmoSlot(w, a, a.thunder);
        s.Warm(300);
        s.ctx.text_in["__page"] = "dock";
        s.Warm(6);
        CHECK(Cap(s.ctx, "mcd.arrows") == 5 && Cap(s.ctx, "mcd.arrow.sp") == 1 && Cap(s.ctx, "mcd.arrow.kind") == McdUe::AK_Lightning);
    }
    {
        // 10. loading: a new pawn (the level changes): the old slots are gone, the new pawn has none of the special arrows loaded: the normal count (after the zero hold) and no special state
        ProfileScene s(false, "{\"mcd_hide_stage\": 0}");
        World& w = s.w;
        const AmmoWorld a = AddAmmo(w);
        s.Warm(400);
        SetAmmoSlot(w, a, a.thunder);
        s.Warm(60);
        CHECK(Cap(s.ctx, "mcd.arrow.sp") == 1);
        w.mem.W64(w.pc + 0x360, 0); // the pawn is gone (death or a level change): everything is absent
        w.mem.W64(w.pc + 0x3b0, 0);
        w.mem.W64(w.pc + Off::ControllerPawn, 0);
        s.Warm(90);
        CHECK(absent(s.ctx, "mcd.arrows") && absent(s.ctx, "mcd.arrow.kind") && absent(s.ctx, "mcd.arrows_n") && Cap(s.ctx, "mcd.arrow.sp") <= 0);
        CHECK(!s.ctx.cap.text.count("mcd.arrow.sp_m"));
    }
    {
        // 11. an unknown counter class (a quiver of a later game version): the number is the slot's; the kind then comes from the slot's own name (the cross-check), never from a guess
        ProfileScene s(false, "{\"mcd_hide_stage\": 0}");
        World& w = s.w;
        const AmmoWorld a = AddAmmo(w);
        w.mem.W64(a.thunder + 0x268, a.cls_odd);
        s.Warm(400);
        SetAmmoSlot(w, a, a.thunder);
        s.Warm(30);
        CHECK(Cap(s.ctx, "mcd.arrows") == 5 && Cap(s.ctx, "mcd.arrow.kind") == McdUe::AK_Lightning);
    }
    {
        // 12. a build without the AmmoCounterLite property or without RangedAttackComponent: only the normal count, in earlier versions (the slot name still names the kind)
        ProfileScene s(false, "{\"mcd_hide_stage\": 0}");
        World& w = s.w;
        const AmmoWorld a = AddAmmo(w, false);
        s.Warm(400);
        SetAmmoSlot(w, a, a.thunder);
        s.Warm(30);
        CHECK(Cap(s.ctx, "mcd.arrows") == 5 && Cap(s.ctx, "mcd.arrow.kind") == McdUe::AK_Lightning); // by the slot's name
        ProfileScene t(false, "{\"mcd_hide_stage\": 0}");
        t.Warm(400);
        CHECK(Cap(t.ctx, "mcd.arrows") == 38 && Cap(t.ctx, "mcd.arrow.sp") <= 0 && absent(t.ctx, "mcd.arrow.kind")); // no ranged component in the pawn
    }
    {
        // 13. every change is logged with a limit: 400 changes of the slot make 120 lines and one line that says the limit was reached
        ProfileScene s(false, "{\"mcd_hide_stage\": 0}");
        World& w = s.w;
        const AmmoWorld a = AddAmmo(w);
        s.Warm(400);
        s.ctx.cap.logs.clear();
        for (int i = 0; i < 400; ++i) {
            SetAmmoSlot(w, a, i % 2 ? a.thunder : a.fire);
            s.Warm(25);
        }
        const int n = CountLogs(s.ctx, "ammo current slot");
        std::printf("special arrows: %d change lines for 400 changes\n", n);
        CHECK(n <= 121 && n >= 100);
        CHECK(CountLogs(s.ctx, "ammo log capped") <= 1);
    }
}

// The reads a tick the special arrows cost: one 8-byte read of AmmoSlot per tick, plus the special slot's Count while one is current.
static void TestSpecialArrowReads() {
    constexpr int kN = 1800;
    const auto fight = [](ProfileScene& s) {
        return [&s](int i) {
            s.w.mem.WF(s.w.health_set + 0x30, 50.0f + static_cast<float>(i % 40));
            s.w.mem.WF(s.w.item_set + 0x4c, static_cast<float>(i % 90));
        };
    };
    Profile prof[3][2][2]; // [mode][hide][idle, fight]; modes: 0 no ranged component, 1 normal arrows, 2 special arrows
    static const char* const kMode[3] = {"no ranged component", "normal arrows", "special arrows"};
    for (int mode = 0; mode < 3; ++mode) {
        for (int hide = 0; hide < 2; ++hide) {
            ProfileScene s(hide != 0, "{\"mcd_hide_stage\": 2}");
            if (mode > 0) {
                const AmmoWorld a = AddAmmo(s.w);
                if (mode == 2)
                    SetAmmoSlot(s.w, a, a.thunder);
            }
            s.w.SetTagCounts(s.w.A, {});
            s.w.mem.WF(s.w.world_obj + 0x528, 130.0f);
            s.Warm(2400);
            prof[mode][hide][0] = s.Measure(kN);
            s.w.SetTagCounts(s.w.A, {{s.w.A.tag[0], 1}, {s.w.A.tag[1], 1}, {s.w.A.tag[2], 0}, {s.w.A.tag[3], 1}, {s.w.A.other_tag, 5}});
            s.w.mem.WF(s.w.world_obj + 0x528, 100.0f);
            s.Warm(120);
            prof[mode][hide][1] = s.Measure(kN, fight(s));
            PrintProfile((std::string(kMode[mode]) + (hide ? ", hiding, idle" : ", hide off, idle")).c_str(), prof[mode][hide][0]);
            PrintProfile((std::string(kMode[mode]) + (hide ? ", hiding, fight" : ", hide off, fight")).c_str(), prof[mode][hide][1]);
        }
    }
    for (int hide = 0; hide < 2; ++hide)
        for (int f = 0; f < 2; ++f) {
            // normal arrows: the one 8-byte read of AmmoSlot a tick (plus a look at the slot now and then); special arrows: and the special slot's Count, one more
            CHECK(prof[1][hide][f].per_tick - prof[0][hide][f].per_tick <= 1.3);
            CHECK(prof[2][hide][f].per_tick - prof[1][hide][f].per_tick <= 1.3);
            CHECK(prof[2][hide][f].per_tick - prof[0][hide][f].per_tick <= 2.3);
        }
}
