// ---- the map probe, second version (mcd_map.h): a GameBP that owns a grid, a MapTexture2D, a MapStatActor and the registry ----------------------------
// The scene follows the game's layout: GameBP +0x4d8 -> a 0x108-byte grid of eight layers (coarse and fine, ragged rows, each row its own block), lists at +0x648 / +0x6a0, a stat actor with
// 8-byte elements, a registry at main+0x8506680. The test builds the game's picture with its own copy of rule B (RefRuleB, written separately from the module's RuleB).
struct MapOpts {
    float x_cm = 14150.0f, y_cm = 12150.0f, z_cm = 8750.0f; // fine cell 141,121, fz 87; coarse centre 70,60
    bool classes = true;                                       // make the classes (once per world)
    const char* tag = "0";
};
struct MapScene {
    u64 gp = 0, grid = 0, tex = 0, buf = 0, stat = 0, root = 0, reg = 0, canvas = 0;
    std::vector<std::vector<u64>> rowaddr; // [layer][row] block address
    u64 rowvec[8] = {};
};
static int g_map_rows = 120, g_map_len = 100; // the big-level test sets 1226 rows of 320..379 cells (Treetop Tangle: 1226 coarse rows) and puts them back
static int MapRows(int layer) { return layer == 3 || layer == 5 || layer == 7 ? g_map_rows : (layer == 2 || layer == 4 || layer == 6) ? 2 * g_map_rows : 4; }
static int MapLen(int layer, int r) {
    if (layer == 3 || layer == 5 || layer == 7)
        return g_map_len + (r * 13) % 60;
    if (layer == 2 || layer == 4 || layer == 6)
        return 2 * (g_map_len + ((r / 2) * 13) % 60);
    return 8;
}
static unsigned MapCell(int layer, int x, int y) {
    switch (layer) {
    case 3: return 6u * static_cast<unsigned>((x + y * 2) % 7);
    case 5: return static_cast<unsigned>((x * 3 + y * 5) % 5);
    case 7: return static_cast<unsigned>((x * 7 + y * 3) % 6);
    case 2: return 3u * static_cast<unsigned>(x % 5);
    case 4: return static_cast<unsigned>((x + y) % 4);
    case 6: return static_cast<unsigned>((x * y) % 3);
    default: return static_cast<unsigned>((x + y) & 3);
    }
}
static unsigned MapDefault(int layer) { return layer == 5 ? 7u : (layer == 3 || layer == 7) ? 0u : 1u; }
static u64 MapEs(int layer) { return layer == 2 || layer == 3 ? 2 : layer == 6 || layer == 7 ? 4 : 1; }

// the test's own rule B: written out again from the rule, not shared with the module
static void RefRuleB(unsigned type, unsigned h, unsigned rev, int fz, int step, int& b0, int& b1) {
    const unsigned hq = static_cast<unsigned>((fz / step) * step) & 0xffffu;
    const unsigned d = hq > h ? hq - h : h - hq;
    int cls;
    if (hq < h)
        cls = d > static_cast<unsigned>(step) ? 3 : 2;
    else
        cls = d <= static_cast<unsigned>(step) ? 2 : 1;
    b0 = (type == 0 || type == 3) ? cls : 0;
    b1 = rev == 0 ? 0 : rev == 1 ? 1 : 99;
}
// the game's 256x256 picture centred on the coarse cell (gcx, gcy), straight from the generators (defaults outside the rows)
static std::vector<u8> RefGame(int gcx, int gcy, int fz, int step) {
    std::vector<u8> out(131072, 0);
    for (int py = 0; py < 256; ++py)
        for (int px = 0; px < 256; ++px) {
            const int x = gcx - 128 + px, y = gcy - 128 + py;
            const auto cell = [&](int layer) { return y >= 0 && y < MapRows(layer) && x >= 0 && x < MapLen(layer, y) ? MapCell(layer, x, y) : MapDefault(layer); };
            int b0, b1;
            RefRuleB(cell(5), cell(3), cell(7), fz, step, b0, b1);
            out[(static_cast<std::size_t>(py) * 256 + static_cast<std::size_t>(px)) * 2] = static_cast<u8>(b0);
            out[(static_cast<std::size_t>(py) * 256 + static_cast<std::size_t>(px)) * 2 + 1] = static_cast<u8>(b1);
        }
    return out;
}

static MapScene AddMapScene(World& w, const MapOpts& o = MapOpts{}) {
    MapScene s;
    if (o.classes) {
        const u64 c_actor = w.cls["Actor"], c_obj = w.cls["Object"];
        w.MakeClass("MapTexture2D", c_obj, w.pkg_game);
        w.MakeClass("LovikaLevelActor", c_actor, w.pkg_game);
        const u64 c_gbp = w.MakeClass("GameBP", c_actor, w.pkg_game);
        w.MakeClass("BP_GameBP_C", c_gbp, w.pkg_game);
        w.MakeClass("BP_LobbyBP_C", w.MakeClass("LobbyBP", c_gbp, w.pkg_game), w.pkg_game); // the camp's GameBP class
        w.MakeClass("MapStatActor", c_actor, w.pkg_game);
        w.MakeClass("UMG_MapCanvas_C", c_obj, w.pkg_game);
    }
    const std::string t = o.tag;
    // the hero
    s.root = w.Alloc(0x300);
    w.mem.W64(w.pawn + 0x158, s.root);
    w.mem.WF(s.root + 0x1a0, o.x_cm);
    w.mem.WF(s.root + 0x1a4, o.y_cm);
    w.mem.WF(s.root + 0x1a8, o.z_cm);
    w.mem.WF(s.root + 0x190, 0.0f);
    w.mem.WF(s.root + 0x194, 0.0f);
    w.mem.WF(s.root + 0x198, 0.70710678f);
    w.mem.WF(s.root + 0x19c, 0.70710678f); // yaw 90 degrees
    // the texture: all zero until the map is opened
    s.tex = w.MakeInst("MapTexture2D", "MapTexture2D_" + t, 0x80, w.engine);
    s.buf = w.Alloc(131072);
    w.mem.W32(s.tex + 0x38, 256);
    w.mem.W32(s.tex + 0x3c, 256);
    w.mem.W32(s.tex + 0x40, 2);
    w.mem.W8(s.tex + 0x44, 1);
    w.mem.W32(s.tex + 0x48, 2);
    w.mem.W64(s.tex + 0x58, s.buf);
    w.mem.W64(s.tex + 0x60, 131072);
    w.mem.W8(s.tex + 0x70, 6);
    // GameBP and its grid
    s.gp = w.MakeInst("BP_GameBP_C", "BP_GameBP_C_" + t, 0xc90, w.engine);
    s.grid = w.Alloc(0x108);
    w.mem.W64(s.gp + 0x4d8, s.grid);
    s.rowaddr.assign(8, {});
    for (int i = 0; i < 8; ++i) {
        const int rows = MapRows(i);
        const u64 es = MapEs(i), off = 0x20ull * static_cast<u64>(i);
        s.rowvec[i] = w.Alloc(24ull * static_cast<u64>(rows));
        for (int r = 0; r < rows; ++r) {
            const int len = MapLen(i, r);
            const u64 b = w.Alloc(es * static_cast<u64>(len));
            s.rowaddr[static_cast<std::size_t>(i)].push_back(b);
            std::vector<u8> bytes(es * static_cast<u64>(len));
            for (int x = 0; x < len; ++x) {
                const unsigned v = MapCell(i, x, r);
                std::memcpy(bytes.data() + es * static_cast<u64>(x), &v, es);
            }
            w.mem.Write(b, bytes.data(), bytes.size());
            w.mem.W64(s.rowvec[i] + 24ull * static_cast<u64>(r), b);
            w.mem.W64(s.rowvec[i] + 24ull * static_cast<u64>(r) + 8, b + es * static_cast<u64>(len));
            w.mem.W64(s.rowvec[i] + 24ull * static_cast<u64>(r) + 16, b + es * static_cast<u64>(len));
        }
        const unsigned def = MapDefault(i);
        w.mem.Write(s.grid + off, &def, es);
        w.mem.W64(s.grid + off + 8, s.rowvec[i]);
        w.mem.W64(s.grid + off + 0x10, s.rowvec[i] + 24ull * static_cast<u64>(rows));
        w.mem.W64(s.grid + off + 0x18, s.rowvec[i] + 24ull * static_cast<u64>(rows));
    }
    w.mem.W8(s.grid + 0x100, 70);
    w.mem.W8(s.grid + 0x101, 16);
    w.mem.W8(s.grid + 0x102, 0);
    w.mem.W8(s.gp + 0x63c, 3);
    w.mem.W64(s.gp + 0x490, 0x1111);
    // the lists at the corrected offsets
    const u64 obj = w.Alloc(24), rew = w.Alloc(12);
    const float ov[6] = {1000.0f, 2000.0f, 50.0f, 3000.0f, 4000.0f, 60.0f}, rv[3] = {5000.0f, 6000.0f, 70.0f};
    for (int i = 0; i < 6; ++i)
        w.mem.WF(obj + 4ull * static_cast<u64>(i), ov[i]);
    for (int i = 0; i < 3; ++i)
        w.mem.WF(rew + 4ull * static_cast<u64>(i), rv[i]);
    w.mem.W64(s.gp + 0x648, obj);
    w.mem.W32(s.gp + 0x650, 2);
    w.mem.W32(s.gp + 0x654, 2);
    w.mem.W8(s.gp + 0x658, 1);
    w.mem.W64(s.gp + 0x6a0, rew);
    w.mem.W32(s.gp + 0x6a8, 1);
    w.mem.W32(s.gp + 0x6ac, 1);
    // the stat actor: {ChestsSpawned 6}, {SecretsSpawned 3}
    s.stat = w.MakeInst("MapStatActor", "MapStatActor_" + t, 0x3a0, w.engine);
    const u64 el = w.Alloc(16);
    w.mem.W8(el, 1);
    w.mem.W32(el + 4, 6);
    w.mem.W8(el + 8, 3);
    w.mem.W32(el + 12, 3);
    w.mem.W64(s.stat + 0x390, el);
    w.mem.W32(s.stat + 0x398, 2);
    w.mem.W32(s.stat + 0x39c, 2);
    s.canvas = w.MakeInst("UMG_MapCanvas_C", "UMG_MapCanvas_C_" + t, 0x300, w.engine);
    // the registry: one element whose value list holds the GameBP
    s.reg = w.main_base + 0x8506680;
    w.mem.Map(s.reg, 0x50);
    const u64 elems = w.Alloc(32), data = w.Alloc(8);
    w.mem.W64(data, s.gp);
    w.mem.W64(elems, 0x7777000011110000ull);
    w.mem.W64(elems + 8, data);
    w.mem.W32(elems + 16, 1);
    w.mem.W32(elems + 20, 1);
    w.mem.W64(s.reg, elems);
    w.mem.W32(s.reg + 8, 1);
    w.mem.W32(s.reg + 12, 1);
    // the world's player list: one weak pointer {index, serial} to the player controller
    if (o.classes) {
        const u64 list = w.Alloc(8);
        u32 idx = 0;
        w.mem.Read(w.pc + 0xc, &idx, 4);
        w.mem.W32(list, idx);
        w.mem.W32(list + 4, 0);
        w.mem.W64(w.world_obj + 0x1a0, list);
        w.mem.W32(w.world_obj + 0x1a8, 1);
        w.mem.W32(w.world_obj + 0x1ac, 1);
    }
    return s;
}
// the game draws its picture (map open): centred on the coarse cell (gcx, gcy)
static void MapDraw(World& w, const MapScene& s, int gcx, int gcy, int fz, int step = 6) {
    const std::vector<u8> g = RefGame(gcx, gcy, fz, step);
    w.mem.Write(s.buf, g.data(), g.size());
}

static std::vector<std::string> ProbeLines(const Capture& c, const char* what = "") {
    std::vector<std::string> v;
    for (const std::string& l : c.logs)
        if (l.find("map probe: ") != std::string::npos && l.find(what) != std::string::npos)
            v.push_back(l);
    return v;
}
static int CountLines(const Capture& c, const char* what = "") { return static_cast<int>(ProbeLines(c, what).size()); }

struct MapRun {
    Ctx ctx;
    HideWorld w;
    MapScene s;
    EdenDsmodHostApi host{};
    const EdenDsmodModuleApi* api = nullptr;
    void* inst = nullptr;
    std::vector<u64> per_tick;
    MapRun(const char* cfg, const std::function<void(World&, MapScene&)>& tweak = {}, const MapOpts& o = MapOpts{}, HideOpts ho = HideOpts{}) : w(ho) {
        ctx.mem = &w.mem;
        s = AddMapScene(w, o);
        if (tweak)
            tweak(w, s);
        host = w.Host(ctx);
        api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
        inst = api->create(&host, cfg);
    }
    ~MapRun() {
        if (getenv("MCD_PDUMP")) {
            static int n = 0;
            std::fprintf(stderr, "=== run %d\n", n++);
            for (const std::string& l : ctx.cap.logs)
                if (l.find("] map: ") != std::string::npos)
                    std::fprintf(stderr, "%s\n", l.substr(0, 300).c_str());
            for (const std::string& l : ProbeLines(ctx.cap))
                if (l.find("probe: grid") == std::string::npos && l.find("probe: rgrid") == std::string::npos && l.find("center row") == std::string::npos)
                    std::fprintf(stderr, "%s\n", l.substr(0, 330).c_str());
        }
        api->destroy(inst);
    }
    void Run(int n) {
        for (int i = 0; i < n; ++i) {
            const u64 r0 = w.mem.reads;
            api->sample(inst, &host);
            per_tick.push_back(w.mem.reads - r0);
        }
    }
};
static const char* kOn = "{\"mcd_map_probe\": 1, \"mcd_hide_stage\": 0}";

static void TestMapHelpers() {
    std::vector<u8> b(131072, 0);
    b[(100 * 256 + 50) * 2] = 2;
    b[(100 * 256 + 50) * 2 + 1] = 99;
    b[(120 * 256 + 70) * 2] = 7;
    const McdMap::PixelStats p = McdMap::Analyze(b.data(), b.size());
    CHECK(p.nonzero == 2 && p.b0[2] == 1 && p.b0[4] == 1 && p.b1[2] == 1 && p.x0 == 50 && p.x1 == 70 && p.y0 == 100 && p.y1 == 120 && p.b0[0] == 65534);
    CHECK(McdMap::Downsample(b.data(), 0, 0).size() == 64 && McdMap::Downsample(b.data(), 0, 63).find_first_not_of('.') == std::string::npos);
    b[(26 * 256 + 18) * 2] = 3; // the cell of row 6, column 4 is the pixel at (4*4+2, 4*6+2)
    CHECK(McdMap::Downsample(b.data(), 0, 6)[4] == '3');
    // the module's rule B against the test's own, over a grid of inputs (fz negative and positive, heights near hq, every type and reveal class)
    int diffs = 0, n = 0;
    for (int fz : {-37, -13, -1, 0, 5, 6, 7, 87, 300})
        for (unsigned h : {0u, 6u, 12u, 78u, 84u, 90u, 96u, 65524u, 65535u})
            for (unsigned type : {0u, 1u, 3u, 7u})
                for (unsigned rev : {0u, 1u, 2u, 99u}) {
                    u8 a0, a1;
                    int r0, r1;
                    McdMap::RuleB(static_cast<u8>(type), static_cast<std::uint16_t>(h), rev, fz, 6, a0, a1);
                    RefRuleB(type, h, rev, fz, 6, r0, r1);
                    diffs += a0 != r0 || a1 != r1;
                    ++n;
                }
    CHECK(n == 9 * 9 * 4 * 4 && diffs == 0);
}

static void TestMapProbe() {
    // The module's sweeps end a step by wall-clock budget (McdUe::NowUs). With the real clock two identical runs read a few percent different amounts (a tick can differ by hundreds of
    // reads), so the comparisons below flaked under ASan. A clock that never advances ends no budget: both runs do exactly the same work and differ only by what the probe adds.
    ConstClock const_clock;
    // off by default and without the key: no line, and the reads are those of an earlier version (the probe is not even created)
    {
        MapRun off("{\"mcd_hide_stage\": 0}");
        off.Run(400);
        CHECK(CountLines(off.ctx.cap) == 0);
        MapRun key0("{\"mcd_map_probe\": 0, \"mcd_hide_stage\": 0}");
        key0.Run(400);
        CHECK(CountLines(key0.ctx.cap) == 0 && key0.w.mem.reads <= off.w.mem.reads + off.w.mem.reads / 50 && off.w.mem.reads <= key0.w.mem.reads + key0.w.mem.reads / 50); // the module's own sweeps have time budgets: equal within 2 percent
    }
    // the whole path: map closed (buffer all zero), then the game opens its map and draws a picture centred one coarse cell right and one up of the hero
    {
        MapRun r(kOn);
        r.Run(900);
        const Capture& c = r.ctx.cap;
        CHECK(!r.w.mem.wrote && r.w.mem.writes.empty());
        CHECK(CountLines(c, "on: reads only, writes nothing") == 1);
        CHECK(CountLines(c, "inst (objects") >= 1 && CountLines(c, "GameBP 1 ") >= 1 && CountLines(c, "MapTexture2D 1 ") >= 1 && CountLines(c, "MapStatActor 1 ") >= 1);
        CHECK(CountLines(c, "hero cell 141,121 z 87.5 m yaw 90.0 deg") >= 3);
        // the registry
        CHECK(CountLines(c, "reg raw ") >= 1 && CountLines(c, ":GameBP") >= 1 && CountLines(c, "same as swept: yes") >= 1);
        // the level: the grid read from GameBP+0x4d8
        CHECK(CountLines(c, "level grid 0x") == 1 && CountLines(c, "radii 70,16 dirty 0 state63c 3 raw490 0x1111") == 1);
        CHECK(CountLines(c, "level layer 5 (+0xa0 u8 type coarse) default 7 rows 120 size 2880 mod24 0 row0 len 100 gaps ") == 1);
        CHECK(CountLines(c, "mid(") >= 8 && CountLines(c, " last len ") >= 8);
        // the census: values over the whole level
        CHECK(CountLines(c, "level census layer 5 (+0xa0 u8 type coarse) rows 120 ") == 1 && CountLines(c, "level census layer 7 (+0xe0 u32 reveal coarse) rows 120 ") == 1 && CountLines(c, "level census done") == 1);
        const auto cl = ProbeLines(c, "level census layer 7");
        CHECK(!cl.empty() && cl[0].find(" values 0:") != std::string::npos && cl[0].find(" 5:") != std::string::npos);
        // map closed: the buffer is all zero, but the rebuilt picture exists and is logged
        CHECK(CountLines(c, "all zero") == 1 && CountLines(c, "cmp ") == 0);
        CHECK(CountLines(c, "rebuilt hash ") >= 1 && CountLines(c, "rgrid begin 1 ") == 1 && CountLines(c, "rgrid0 1 ") == 64 && CountLines(c, "rgrid1 1 ") == 64 && CountLines(c, "rgrid end 1") == 1);
        CHECK(CountLines(c, "probe: grid begin") == 0); // the game's picture has not been drawn
        // lists at the corrected offsets, next to the hero
        CHECK(CountLines(c, "probe: gbp 0x") == 1 && CountLines(c, "use 1 objectives 2 [1000,2000,50 3000,4000,60] rewards 1 [5000,6000,70] hero cm 14150,12150,8750 cell 141,121") == 1);
        CHECK(CountLines(c, "stat 0x") == 1 && CountLines(c, "tracked num 2 max 2 [type=count: 1=6 3=3]") == 1);
        CHECK(CountLines(c, "players 1 [controller ") == 1 && CountLines(c, "cell 141,121]") >= 1);
        // every important line starts with its fixed tag
        for (const std::string& l : ProbeLines(c)) {
            const std::string m = l.substr(l.find("map probe: ") + 11);
            const char* tags[] = {"on:", "inst", "hero", "world", "reg", "tex", "buf", "level", "cmp", "gbp", "stat", "players", "tim", "grid", "rgrid", "rebuilt", "log queue"};
            bool ok = false;
            for (const char* t : tags)
                ok = ok || m.rfind(t, 0) == 0;
            CHECK(ok);
        }
        // the game opens its map: the buffer is drawn centred on (71,59)
        MapDraw(r.w, r.s, 71, 59, 87);
        r.Run(900);
        CHECK(CountLines(c, "buf 0x") >= 1 && CountLines(c, " first") >= 1);
        CHECK(CountLines(c, "cmp best offset 1,-1 byte0 match 65536/65536 byte1 match 65536/65536 ") == 1);
        CHECK(CountLines(c, "cmp mis total 0 of 65536") == 1 && CountLines(c, "cmp mis ") == 1 && CountLines(c, "cmp offsets (dx,dy:byte0/byte1 matches) ") == 1 && CountLines(c, "cmp hist mine ") == 1);
        CHECK(CountLines(c, "probe: grid begin 1 hash ") == 1 && CountLines(c, "probe: grid0 1 ") == 64 && CountLines(c, "probe: grid end 1") == 1);
        CHECK(AllDiagSafe(c));
        CHECK(!r.w.mem.wrote && r.w.mem.writes.empty());
    }
    // a wrong rule shows as mismatches: five pixels of the game's byte 0 differ; the list has the inputs
    {
        MapRun r(kOn);
        r.Run(300);
        MapDraw(r.w, r.s, 70, 60, 87);
        for (int i = 0; i < 5; ++i)
            r.w.mem.W8(r.s.buf + (static_cast<u64>(100 + i) * 256 + 100) * 2, 9);
        r.Run(900);
        const Capture& c = r.ctx.cap;
        CHECK(CountLines(c, "cmp best offset 0,0 byte0 match 65531/65536 byte1 match 65536/65536 ") == 1);
        CHECK(CountLines(c, "cmp mis 100,100 mine ") == 1 && CountLines(c, " game 9/") >= 5 && CountLines(c, "cmp mis total 5 of 65536") == 1);
        const auto ml = ProbeLines(c, "cmp mis 100,100 mine ");
        CHECK(!ml.empty() && ml[0].find(" type ") != std::string::npos && ml[0].find(" height ") != std::string::npos && ml[0].find(" reveal ") != std::string::npos && ml[0].find(" fz 87") != std::string::npos);
    }
    // a negative z: the signed division of rule B
    {
        MapOpts o;
        o.z_cm = -1250.0f; // -12.5 m: fz -13
        MapRun r(kOn, {}, o);
        r.Run(300);
        MapDraw(r.w, r.s, 70, 60, -13);
        r.Run(900);
        CHECK(CountLines(r.ctx.cap, "cmp best offset 0,0 byte0 match 65536/65536 byte1 match 65536/65536 ") == 1 && CountLines(r.ctx.cap, "fz -13 step 6") >= 1);
    }
    // refusals: each is one plain line, the branch stops, the rest go on
    {
        MapRun r(kOn, [](World& w, MapScene& s) { w.mem.W64(s.gp + 0x4d8, 0); });
        r.Run(1500);
        const Capture& c = r.ctx.cap;
        CHECK(CountLines(c, "GameBP +0x4d8 is not a pointer") == 1 && CountLines(c, "rebuilt hash") == 0 && CountLines(c, "level census") == 0);
        CHECK(CountLines(c, "probe: gbp 0x") == 1 && CountLines(c, "tex 0x") >= 1 && CountLines(c, "stat 0x") == 1);
    }
    {
        MapRun r(kOn, [](World& w, MapScene& s) { w.mem.W64(s.grid + 0x60 + 0x10, s.rowvec[3] + 24 * 120 + 7); }); // a size that is not a multiple of 24
        r.Run(1500);
        const Capture& c = r.ctx.cap;
        CHECK(CountLines(c, "GameBP grid layer 3 is not a list of at most 20000 rows of 24 bytes (size 2887, mod 24 = 7)") == 1);
        CHECK(CountLines(c, "rebuilt hash") == 0 && CountLines(c, "level census layer 5 ") == 1 && CountLines(c, "level layer 3 (+0x60 u16 height coarse) default 0 rows 0") == 1);
    }
    {
        MapRun r(kOn, [](World& w, MapScene& s) { // wild row pointers in the coarse type layer
            for (int y = 40; y < 80; ++y)
                w.mem.W64(s.rowvec[5] + 24ull * static_cast<u64>(y), 0x40);
        });
        r.Run(900);
        const auto rl = ProbeLines(r.ctx.cap, "rebuilt hash ");
        CHECK(!rl.empty() && rl[0].find(" bad rows 40 ") != std::string::npos);
    }
    {
        MapRun r(kOn, [](World& w, MapScene& s) { // rows shorter than the hero's x (coarse x is 70): every row of the three coarse layers has 10 cells
            for (int i : {3, 5, 7})
                for (int y = 0; y < 120; ++y)
                    w.mem.W64(s.rowvec[i] + 24ull * static_cast<u64>(y) + 8, s.rowaddr[static_cast<std::size_t>(i)][static_cast<std::size_t>(y)] + MapEs(i) * 10);
        });
        r.Run(900);
        const auto rl = ProbeLines(r.ctx.cap, "rebuilt hash ");
        CHECK(!rl.empty() && rl[0].find(" nonzero 1080 ") != std::string::npos && rl[0].find(" bad rows 0 ") != std::string::npos);
    }
    {
        MapRun r(kOn, [](World& w, MapScene& s) { // the grid is replaced by a copy while the last window row is read
            const u64 g2 = w.Alloc(0x108);
            u8 blk[0x108];
            w.mem.Read(s.grid, blk, sizeof blk);
            w.mem.Write(g2, blk, sizeof blk);
            const u64 gp = s.gp, hit = s.rowaddr[7][60];
            bool done = false;
            World* wp = &w;
            w.mem.hook = [wp, gp, g2, hit, done](u64 a, std::size_t) mutable {
                if (!done && a == hit) {
                    done = true;
                    wp->mem.W64(gp + 0x4d8, g2);
                }
            };
        });
        r.Run(1400);
        const Capture& c = r.ctx.cap;
        CHECK(CountLines(c, "replaced while the window was read") == 1 && CountLines(c, "level new grid ") >= 1);
        CHECK(CountLines(c, "rebuilt hash ") >= 1); // a later job on the new grid
    }
    {
        MapRun r(kOn, [](World& w, MapScene& s) { w.mem.W64(s.tex + 0x60, 100); });
        r.Run(1500);
        const Capture& c = r.ctx.cap;
        CHECK(CountLines(c, "MapTexture2D +0x60 is 100, expected 131072") == 1 && CountLines(c, "probe: buf 0x") == 0 && CountLines(c, "size 100:BAD") >= 1);
        CHECK(CountLines(c, "probe: gbp 0x") == 1 && CountLines(c, "rebuilt hash ") >= 1);
    }
    {
        MapRun r(kOn, [](World& w, MapScene& s) { w.mem.W32(s.tex + 0x38, 512); w.mem.W32(s.tex + 0x48, 7); w.mem.W64(s.tex + 0x58, 5); w.mem.W8(s.tex + 0x70, 0); });
        r.Run(1500);
        const Capture& c = r.ctx.cap;
        CHECK(CountLines(c, "MapTexture2D +0x38 is 512, expected 256") == 1 && CountLines(c, "MapTexture2D +0x48 is 7, expected 1 or 2") == 1 && CountLines(c, "MapTexture2D +0x58 is 0x5, expected a pointer") == 1);
        CHECK(CountLines(c, "MapTexture2D +0x70 is 0, expected a small positive step; 6 is used") == 1 && CountLines(c, " step 6 reads ") >= 1);
    }
    {
        MapRun r(kOn, [](World& w, MapScene& s) { w.mem.W64(s.gp + 0x648, 0x10); w.mem.W32(s.stat + 0x398, 99999); });
        r.Run(1500);
        const Capture& c = r.ctx.cap;
        CHECK(CountLines(c, "GameBP list at +0x648 has num 2 max 2 data 0x10") == 1 && CountLines(c, "MapStatActor +0x390 has num 99999") == 1 && CountLines(c, "level grid 0x") == 1);
    }
    {
        MapRun r(kOn, [](World& w, MapScene& s) { w.mem.W64(s.reg, 0x12); }); // a registry with a wild element pointer: the sweep still finds the GameBP
        r.Run(900);
        CHECK(CountLines(r.ctx.cap, "reg: count 1 elements 0x12, expected 0..256 and a pointer") == 1 && CountLines(r.ctx.cap, "level grid 0x") == 1);
    }
    {
        MapRun r(kOn, [](World& w, MapScene& s) { for (u64 i = 0; i < 131072; ++i) w.mem.W8(s.buf + i, 0); }); // a torn or not yet drawn frame
        r.Run(1500);
        CHECK(CountLines(r.ctx.cap, "all zero") == 1 && CountLines(r.ctx.cap, "cmp ") == 0 && CountLines(r.ctx.cap, "probe: grid begin") == 0);
    }
    {
        MapRun r(kOn, [](World& w, MapScene&) { w.mem.W64(w.pawn + 0x158, 0x40); }); // the hero's root is wild
        r.Run(1500);
        CHECK(CountLines(r.ctx.cap, "hero cell 141,121 z") == 0 && CountLines(r.ctx.cap, "rebuilt hash") == 0 && CountLines(r.ctx.cap, "probe: gbp 0x") == 1);
    }
}

// A failed check is retried: logged again when its text changes (inputs changed) and at the latest after 60 s; a success forgets it.
static void TestMapProbeRetry() {
    MapRun r(kOn, [](World& w, MapScene& s) { w.mem.W64(s.tex + 0x60, 100); });
    r.Run(1500);
    CHECK(CountLines(r.ctx.cap, "MapTexture2D +0x60 is 100, expected 131072") == 1);
    r.Run(2300); // 3800 ticks: past the 60 s retry
    CHECK(CountLines(r.ctx.cap, "MapTexture2D +0x60 is 100, expected 131072") == 2);
    r.w.mem.W64(r.s.tex + 0x60, 77); // the input changed: logged at once
    r.Run(130);
    CHECK(CountLines(r.ctx.cap, "MapTexture2D +0x60 is 77, expected 131072") == 1);
    r.w.mem.W64(r.s.tex + 0x60, 131072); // fixed: the buffer is read
    r.Run(130);
    CHECK(CountLines(r.ctx.cap, "all zero") >= 1);
    r.w.mem.W64(r.s.tex + 0x60, 100); // fails again: logged at once, a success had forgotten it
    r.Run(130);
    CHECK(CountLines(r.ctx.cap, "MapTexture2D +0x60 is 100, expected 131072") == 3);
}

// A new level: every cached address is dropped, nothing of the old GameBP is read again, the new one is found at once through the registry.
static void TestMapProbeWorldChange() {
    MapRun r(kOn);
    r.Run(900);
    const u64 gp1 = r.s.gp;
    CHECK(CountLines(r.ctx.cap, "level grid 0x") == 1);
    MapOpts o2;
    o2.classes = false;
    o2.tag = "1";
    o2.x_cm = 20050.0f; // another start
    const MapScene s2 = AddMapScene(r.w, o2);
    const u64 world2 = r.w.MakeInst("World", "World_1", 0x638, r.w.pkg_engine);
    r.w.mem.WF(world2 + 0x528, 100.0f);
    u64 old_reads = 0;
    r.w.mem.hook = [&old_reads, gp1](u64 a, std::size_t) {
        if (a >= gp1 + 0x100 && a < gp1 + 0xc90) // the old GameBP's fields (its object header, below 0x100, is the sweep's)
            ++old_reads;
    };
    r.w.mem.W64(r.w.A.asc + 0xf0, world2);
    bool seen = false;
    for (int i = 0; i < 500; ++i) {
        r.Run(1);
        if (!seen && CountLines(r.ctx.cap, "world reset") > 0) {
            seen = true;
            old_reads = 0; // only what is read after the reset counts
        }
    }
    const Capture& c = r.ctx.cap;
    CHECK(CountLines(c, "world reset (world changed)") == 1 && CountLines(c, "world 0x") == 2);
    CHECK(old_reads == 0);
    bool new_gbp = false, new_grid = false, new_tex = false, whole = false;
    for (const std::string& l : ProbeLines(c)) {
        char b[32];
        std::snprintf(b, sizeof b, "0x%llx", static_cast<unsigned long long>(s2.gp));
        new_gbp = new_gbp || l.find(std::string("gbp ") + b + " use") != std::string::npos;
        std::snprintf(b, sizeof b, "0x%llx", static_cast<unsigned long long>(s2.grid));
        new_grid = new_grid || l.find(std::string("level grid ") + b) != std::string::npos;
        std::snprintf(b, sizeof b, "0x%llx", static_cast<unsigned long long>(s2.tex));
        new_tex = new_tex || l.find(std::string("tex ") + b) != std::string::npos;
        whole = whole || (l.find("inst (") != std::string::npos && l.find("whole array") != std::string::npos);
    }
    CHECK(new_gbp && new_grid && new_tex && whole);
    CHECK(CountLines(c, "level census done") == 2 && CountLines(c, "hero cell 200,121 z") >= 1);
}

// Reads a tick the probe adds (the same scene without the key is the baseline, tick by tick): the first whole-array pass and the level load (census, first window job) in a
// 300000-entry array, a quiet time (normal passes, a window job every 10 s), a compare after the game draws its picture, and a world change.
static void TestMapProbeReads() {
    // The module's sweeps end a step by wall-clock budget (McdUe::NowUs). With the real clock two identical runs read a few percent different amounts (a tick can differ by hundreds of
    // reads), so the comparisons below flaked under ASan. A clock that never advances ends no budget: both runs do exactly the same work and differ only by what the probe adds.
    ConstClock const_clock;
    HideOpts big; // a level's object array: 300000 entries
    big.pad_total = 300000;
    big.pad_filler = 61000;
    MapRun off("{\"mcd_hide_stage\": 0}", {}, MapOpts{}, big);
    MapRun on(kOn, {}, MapOpts{}, big);
    struct W {
        double avg;
        u64 mx, p99;
    };
    const auto delta = [&](std::size_t a, std::size_t b) {
        double sum = 0;
        u64 mx = 0;
        std::vector<u64> ds;
        for (std::size_t i = a; i < b && i < on.per_tick.size() && i < off.per_tick.size(); ++i) {
            const long long d = static_cast<long long>(on.per_tick[i]) - static_cast<long long>(off.per_tick[i]);
            sum += static_cast<double>(d);
            mx = std::max<u64>(mx, d > 0 ? static_cast<u64>(d) : 0);
            ds.push_back(d > 0 ? static_cast<u64>(d) : 0);
        }
        std::sort(ds.begin(), ds.end());
        // the two runs have time budgeted sweeps of their own, so a single tick can differ by hundreds of reads: the 99th percentile is the figure that is checked
        return W{sum / static_cast<double>(std::max<std::size_t>(1, b - a)), mx, ds.empty() ? 0 : ds[ds.size() * 99 / 100]};
    };
    off.Run(4800);
    on.Run(4800);
    const W load = delta(0, 600), pass = delta(600, 2400), quiet = delta(3600, 4800);
    const W base = delta(0, 0);
    (void)base;
    // the game draws its picture: a snapshot, a window job, 25 compare ticks
    MapDraw(on.w, on.s, 70, 60, 87);
    MapDraw(off.w, off.s, 70, 60, 87);
    const std::size_t at = on.per_tick.size();
    off.Run(500);
    on.Run(500);
    const W cmp = delta(at, at + 500);
    // the world change
    MapOpts o2;
    o2.classes = false;
    o2.tag = "1";
    for (MapRun* r : {&off, &on}) {
        AddMapScene(r->w, o2);
        const u64 world2 = r->w.MakeInst("World", "World_1", 0x638, r->w.pkg_engine);
        r->w.mem.W64(r->w.A.asc + 0xf0, world2);
    }
    const std::size_t at2 = on.per_tick.size();
    off.Run(1800);
    on.Run(1800);
    const W wc = delta(at2, at2 + 1800);
    int inst_tick = -1;
    {
        // the first "inst" line after the reset, counted in ticks since the change
        const auto lines = ProbeLines(on.ctx.cap);
        bool after = false;
        int n = 0;
        for (const std::string& l : lines) {
            if (l.find("world reset") != std::string::npos)
                after = true;
            else if (after && l.find("probe: inst (") != std::string::npos && l.find("partial") != std::string::npos) {
                inst_tick = n;
                break;
            }
            ++n;
        }
    }
    const auto ull = [](u64 v) { return static_cast<unsigned long long>(v); };
    std::printf("map probe reads added a tick (a 300000-entry array), average / 99th percentile / worst: load %.2f/%llu/%llu; first whole-array pass %.2f/%llu/%llu; quiet %.2f/%llu/%llu; compare %.2f/%llu/%llu; world change %.2f/%llu/%llu\n",
                load.avg, ull(load.p99), ull(load.mx), pass.avg, ull(pass.p99), ull(pass.mx), quiet.avg, ull(quiet.p99), ull(quiet.mx), cmp.avg, ull(cmp.p99), ull(cmp.mx), wc.avg, ull(wc.p99), ull(wc.mx));
    CHECK(quiet.avg <= 14.0 && quiet.p99 <= 140);
    CHECK(load.p99 <= 330 && pass.p99 <= 330 && cmp.p99 <= 140);
    CHECK(wc.p99 <= 330);
    CHECK(CountLines(on.ctx.cap, "world reset") == 1 && inst_tick >= 0);
}
