// an address is not an identity. The allocator hands a freed address to the next object.
// Each test changes an object IN PLACE (new class and/or name number, same address) and requires what the module logs and draws to follow the new object.
static void Reborn(World& w, u64 obj, u64 cls, const std::string& name, u32 number) { w.Init(obj, cls, name, w.mem.R64(obj + 0x20), number); }

static void TestAddressReuse() {
    const auto text = [](MapRun& r) {
        const auto it = r.ctx.cap.text.find("mcd.map.objective");
        return it == r.ctx.cap.text.end() ? std::string() : it->second;
    };
    // camp -> mission at one address: the camp's GameBP class is a LobbyBP (the list is drawn), the mission's is not (the passage is drawn)
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) {
            BuildPath(w, s.gp, "path", "x");
            Reborn(w, s.gp, w.cls["BP_LobbyBP_C"], "BP_LobbyBP_C_1", 1);
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(700);
        CHECK(ViewLines(r.ctx.cap, "objective: source list, count 2 ") >= 1 && ViewLines(r.ctx.cap, "LobbyBP yes") >= 1 && ViewLines(r.ctx.cap, "objective: source path") == 0);
        Reborn(r.w, r.s.gp, r.w.cls["BP_GameBP_C"], "BP_GameBP_C_2", 2); // the same address, a new object of another class
        r.Run(700);
        CHECK(ViewLines(r.ctx.cap, "LobbyBP no") >= 1 && ViewLines(r.ctx.cap, "objective: source path, count 1 [18050,12550,4000]") >= 1 && text(r) == "39 m");
        CHECK(ViewLines(r.ctx.cap, "a new object at the address of the old one") == 1);
    }
    // mission -> camp
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) { BuildPath(w, s.gp, "path", "x"); });
        r.ctx.text_in["__page"] = "map";
        r.Run(700);
        CHECK(ViewLines(r.ctx.cap, "objective: source path, count 1 ") >= 1 && ViewLines(r.ctx.cap, "LobbyBP no") >= 1);
        Reborn(r.w, r.s.gp, r.w.cls["BP_LobbyBP_C"], "BP_LobbyBP_C_3", 3);
        r.Run(700);
        CHECK(ViewLines(r.ctx.cap, "LobbyBP yes") >= 1 && ViewLines(r.ctx.cap, "objective: source list, count 2 ") >= 1 && text(r) == "138 m");
    }
    // the class OBJECT at a reused address: the class tables of the old class must not answer for the new one (the class cache is dropped with the level)
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) { BuildPath(w, s.gp, "path", "x"); });
        r.ctx.text_in["__page"] = "map";
        r.Run(700);
        CHECK(ViewLines(r.ctx.cap, "LobbyBP no") >= 1);
        r.w.mem.W64(r.w.cls["BP_GameBP_C"] + 0x40, r.w.cls["LobbyBP"]); // the class at this address now derives from LobbyBP
        Reborn(r.w, r.s.gp, r.w.cls["BP_GameBP_C"], "BP_GameBP_C_4", 4);
        r.Run(700);
        CHECK(ViewLines(r.ctx.cap, "LobbyBP yes") >= 1);
    }
    // a class that cannot be read: unknown, not the old answer
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) { BuildPath(w, s.gp, "path", "x"); Reborn(w, s.gp, w.cls["BP_LobbyBP_C"], "BP_LobbyBP_C_5", 5); });
        r.ctx.text_in["__page"] = "map";
        r.Run(700);
        CHECK(ViewLines(r.ctx.cap, "LobbyBP yes") >= 1);
        r.w.mem.W64(r.s.gp + 0x10, 0); // the class pointer is gone
        r.Run(300);
        CHECK(ViewLines(r.ctx.cap, "the GameBP's class cannot be read now: the answer is unknown") == 1 && ViewLines(r.ctx.cap, "LobbyBP unknown") >= 1);
    }
    // the world at a reused address: the new world's name decides the camp (no fog) and the pin registry's world
    {
        MapRun r(kMapCfg);
        r.ctx.text_in["__page"] = "map";
        r.Run(400);
        CHECK(ViewLines(r.ctx.cap, "] map: world 0x") == 1 && ViewLines(r.ctx.cap, "(camp: no fog)") == 0);
        Reborn(r.w, r.w.world_obj, r.w.mem.R64(r.w.world_obj + 0x10), "Lobby_Camp_World", 2);
        r.Run(400);
        if (getenv("MCD_ODUMP"))
            for (const std::string& l : r.ctx.cap.logs)
                if (l.find("world 0x") != std::string::npos || l.find("new object") != std::string::npos)
                    std::fprintf(stderr, "%s\n", l.substr(0, 250).c_str());
        CHECK(ViewLines(r.ctx.cap, "] map: world 0x") == 2 && ViewLines(r.ctx.cap, "is a new object at the same address") >= 1 && ViewLines(r.ctx.cap, "Lobby Camp World 1' (camp: no fog)") == 1);
    }
    // the pawn at a reused address: the level state is dropped as for a changed pawn
    {
        MapRun r(kMapCfg);
        r.ctx.text_in["__page"] = "map";
        r.Run(400);
        const int before = ViewLines(r.ctx.cap, "level dropped");
        r.w.mem.W32(r.w.pawn + 0x1c, 9); // the pawn's name number: a new instance
        r.Run(400);
        CHECK(ViewLines(r.ctx.cap, "the player's pawn") >= 1 && ViewLines(r.ctx.cap, "is a new object at the same address") >= 1 && ViewLines(r.ctx.cap, "level dropped") > before);
    }
    // the dump belongs to the GameBP OBJECT: a new object at the same address dumps again (mapprobe)
    {
        MapRun r("{\"mcd_hide_stage\": 0, \"mcd_map_probe\": 1}", [&](World& w, MapScene& s) { BuildPath(w, s.gp, "path", "x"); });
        r.ctx.text_in["__page"] = "map";
        r.Run(900);
        CHECK(ViewLines(r.ctx.cap, "objective dump 1:") == 1 && ViewLines(r.ctx.cap, "objective dump 2:") == 0);
        Reborn(r.w, r.s.gp, r.w.mem.R64(r.s.gp + 0x10), "BP_GameBP_C_6", 6);
        r.Run(900);
        CHECK(ViewLines(r.ctx.cap, "objective dump 2:") == 1);
    }
}
