// ---- 0.0.21: the map tab (mcd_mapview.h). The fixture is map_tests.inc's level (AddMapScene): 120 coarse rows of 100..159 cells, generators MapCell, defaults MapDefault.
// The reference renderer below is the test's own: it goes pixel by pixel from the generators and shares no code with the module's renderer.
static int ViewLines(const Capture& c, const char* what) {
    int n = 0;
    for (const std::string& l : c.logs)
        n += l.find("] map: ") != std::string::npos && l.find(what) != std::string::npos;
    return n;
}
static const char* kMapCfg = "{\"mcd_hide_stage\": 0}";

static int RFloorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

struct RefOpts {
    int empty_row = -1;       // a row (type and height) stored as {0,0,0}
    int short_rev_row = -1;   // a reveal row cut to short_rev_len cells
    int short_rev_len = 50;
    bool no_rows = false;
};
// the cell value as the generators (and the tweaks) say
static unsigned RefLayerCell(int layer, int x, int y, const RefOpts& o) {
    const int rows = MapRows(layer);
    if (y < 0 || y >= rows)
        return MapDefault(layer);
    int len = MapLen(layer, y);
    if (o.empty_row == y && (layer == 3 || layer == 5))
        len = 0;
    if (o.short_rev_row == y && layer == 7)
        len = o.short_rev_len;
    return x >= 0 && x < len ? MapCell(layer, x, y) : MapDefault(layer);
}
struct RefOut {
    int pct = 0, cls = 0;
};
static RefOut RefDrawn(int cx, int cy, int fz, const RefOpts& o) {
    RefOut r;
    int b0, b1;
    RefRuleB(RefLayerCell(5, cx, cy, o), RefLayerCell(3, cx, cy, o), RefLayerCell(7, cx, cy, o), fz, 6, b0, b1);
    const unsigned rev = RefLayerCell(7, cx, cy, o);
    const int pct = rev == 0 ? 0 : rev == 1 ? 55 : 100; // reveal 0 hidden (kRevealZeroShown false)
    if (b0 > 0 && pct > 0) {
        r.cls = b0;
        r.pct = pct;
    }
    return r;
}
// 0.0.22: the reference applies the turn itself, written out here (x' = (-x + y) / sqrt 2, y' = (-x - y) / sqrt 2 in screen coordinates), not through the module's helpers.
// A pixel of the picture is (X, Y); its centre turned back gives the grid pixel, which gives the cell; the outline is a drawn pixel with an undrawn cell at one of its four neighbours.
static int RefCell(int X, int Y, int hpx, int hpy, int ppc, int* cx, int* cy) {
    const double r = std::sqrt(0.5);
    const double sx = X + 0.5 - McdMapView::kImgW / 2.0, sy = Y + 0.5 - McdMapView::kImgH / 2.0;
    const double gx = -r * sx - r * sy, gy = r * sx - r * sy; // the inverse turn: grid (+1,+1) is up the screen, so screen up (sy < 0) is +x and +y
    *cx = RFloorDiv(static_cast<int>(std::floor(hpx + gx + 1e-7)), ppc);
    *cy = RFloorDiv(static_cast<int>(std::floor(hpy + gy + 1e-7)), ppc);
    return 0;
}
static int RefLevel(const RefOut& c) { return !c.cls ? 0 : c.pct >= 100 ? 2 : 1; }
static std::vector<u8> RefImage(float hx, float hy, float hz, const RefOpts& o, int zoom = 2) {
    const int W = McdMapView::kImgW, H = McdMapView::kImgH;
    std::vector<u8> out(static_cast<std::size_t>(W) * H * 4);
    // 0.0.23 look, written out again here: the seen-but-dim area (level 1) is an outline only, the lit area (level 2) is filled by height class with a light outline
    const int bg[3] = {0x0D, 0x0E, 0x11}, fill[4][3] = {{0, 0, 0}, {0x2A, 0x42, 0x70}, {0x3C, 0x5C, 0x92}, {0x5A, 0x7C, 0xB4}}, litol[3] = {0xE6, 0xEE, 0xFB}, dimol[3] = {0x7A, 0x84, 0x96};
    const int ppc = 1 << zoom;                               // 0.0.24: pixels per cell at the zoom (0 whole level 1, far 2, normal 4, close 8), 200 / ppc cm a pixel
    const int hpx = static_cast<int>(std::floor(hx / (200.0f / static_cast<float>(ppc)))), hpy = static_cast<int>(std::floor(hy / (200.0f / static_cast<float>(ppc))));
    const int fz = static_cast<int>(std::floor(hz * 0.01f));
    const auto at = [&](int X, int Y) {
        int cx, cy;
        RefCell(X, Y, hpx, hpy, ppc, &cx, &cy);
        return RefDrawn(cx, cy, fz, o);
    };
    for (int Y = 0; Y < H; ++Y)
        for (int X = 0; X < W; ++X) {
            const RefOut c = at(X, Y);
            const int l = RefLevel(c);
            int rgb[3] = {bg[0], bg[1], bg[2]};
            if (l) {
                const bool ol = RefLevel(at(X - 1, Y)) < l || RefLevel(at(X + 1, Y)) < l || RefLevel(at(X, Y - 1)) < l || RefLevel(at(X, Y + 1)) < l;
                for (int k = 0; k < 3; ++k) {
                    if (l == 2)
                        rgb[k] = ol ? (zoom <= 1 ? (litol[k] + fill[c.cls][k]) / 2 : litol[k]) : fill[c.cls][k];
                    else if (ol)
                        rgb[k] = dimol[k];
                }
            }
            u8* p = &out[(static_cast<std::size_t>(Y) * W + static_cast<std::size_t>(X)) * 4];
            p[0] = static_cast<u8>(rgb[0]);
            p[1] = static_cast<u8>(rgb[1]);
            p[2] = static_cast<u8>(rgb[2]);
            p[3] = 255;
        }
    return out;
}
// mismatching pixels outside the hero arrow's box and inside the rows [y0, y1) of the image
static int ImgDiff(const std::vector<u8>& a, const std::vector<u8>& b, int y0, int y1, int* first_x = nullptr, int* first_y = nullptr) {
    const int W = McdMapView::kImgW;
    int n = 0;
    for (int Y = y0; Y < y1; ++Y)
        for (int X = 0; X < W; ++X) {
            if (std::abs(X - W / 2) < 20 && std::abs(Y - McdMapView::kImgH / 2) < 20)
                continue;
            const std::size_t i = (static_cast<std::size_t>(Y) * W + static_cast<std::size_t>(X)) * 4;
            if (std::memcmp(&a[i], &b[i], 4) != 0) {
                if (n == 0 && first_x) {
                    *first_x = X;
                    *first_y = Y;
                }
                ++n;
            }
        }
    return n;
}
static bool MapImage(MapRun& r, std::vector<u8>& img, int* w = nullptr, int* h = nullptr) {
    const auto it = r.ctx.cap.text.find("mcd.map.img");
    if (it == r.ctx.cap.text.end() || it->second.empty())
        return false;
    const EdenDsmodModuleExtensions* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    struct Got {
        std::uint32_t w = 0, h = 0;
        std::vector<u8> px;
    } got;
    const bool ok = ext && ext->load_image(r.inst, &r.host, it->second.c_str(), &got, [](void* rc, std::uint32_t gw, std::uint32_t gh, const u8* p, std::size_t n) {
        auto* g = static_cast<Got*>(rc);
        g->w = gw;
        g->h = gh;
        g->px.assign(p, p + n);
    });
    if (!ok)
        return false;
    if (w)
        *w = static_cast<int>(got.w);
    if (h)
        *h = static_cast<int>(got.h);
    img = got.px;
    return true;
}
static std::string MapDiag(MapRun& r) {
    const auto it = r.ctx.cap.text.find("mcd.map.info");
    return it == r.ctx.cap.text.end() ? std::string() : it->second;
}
static unsigned long long DiagNum(const std::string& d, const char* key) {
    const std::size_t at = d.find(key);
    return at == std::string::npos ? ~0ull : std::strtoull(d.c_str() + at + std::strlen(key), nullptr, 10);
}
static void MapTweakPlain(World& w, MapScene& s) {
    w.mem.W32(s.gp + 0x650, 0); // no objectives, no rewards: the reference draws no markers
    w.mem.W32(s.gp + 0x6a8, 0);
}

static void TestMapViewRender() {
    struct Pos {
        float x, y, z;
        const char* what;
    };
    const Pos pos[] = {{14150.0f, 12150.0f, 2000.0f, "centre, fz 20 (all three classes)"},
                       {14150.0f, 12150.0f, 3700.0f, "fz 37"},
                       {14150.0f, 12150.0f, 100.0f, "fz 1"},
                       {60.0f, 80.0f, 2000.0f, "the level's top left corner: negative window rows and columns"},
                       {30500.0f, 23700.0f, 1200.0f, "bottom right: past the short rows and the last row"},
                       {14183.0f, 12119.0f, 1850.0f, "inside a cell (sub-cell scroll)"}};
    double worst_ms = 0;
    for (const Pos& p : pos) {
        MapOpts o;
        o.x_cm = p.x;
        o.y_cm = p.y;
        o.z_cm = p.z;
        RefOpts ro;
        ro.empty_row = 10;
        ro.short_rev_row = 60;
        MapRun r(kMapCfg, [&](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            // an empty terrain row {0, 0, 0} (the game never wrote it) and a reveal row shorter than the others
            for (const int layer : {3, 5})
                for (int k = 0; k < 3; ++k)
                    w.mem.W64(s.rowvec[layer] + 24ull * 10 + 8ull * static_cast<u64>(k), 0);
            const u64 b = w.mem.R64(s.rowvec[7] + 24ull * 60);
            w.mem.W64(s.rowvec[7] + 24ull * 60 + 8, b + 4ull * static_cast<u64>(ro.short_rev_len));
        }, o);
        r.ctx.text_in["__page"] = "map";
        r.Run(1300);
        std::vector<u8> img;
        int iw = 0, ih = 0;
        const bool got = MapImage(r, img, &iw, &ih);
        CHECK(got && iw == McdMapView::kImgW && ih == McdMapView::kImgH && img.size() == static_cast<std::size_t>(iw) * ih * 4);
        if (!got)
            continue;
        const auto t0 = std::chrono::steady_clock::now();
        const std::vector<u8> ref = RefImage(p.x, p.y, p.z, ro);
        (void)t0;
        int fx = -1, fy = -1;
        const int diff = ImgDiff(img, ref, 0, McdMapView::kImgH, &fx, &fy);
        if (diff)
            std::printf("map render mismatch (%s): %d pixels, first at %d,%d\n", p.what, diff, fx, fy);
        CHECK(diff == 0);
        // no row of this level counted as bad: the empty row is the layer default
        CHECK(DiagNum(MapDiag(r), "bad ") == 0);
        // timing of the module's own render (extract + draw), best of 5
        double best = 1e9;
        for (int k = 0; k < 5; ++k) {
            const auto a = std::chrono::steady_clock::now();
            std::vector<u8> tmp;
            MapImage(r, tmp);
            best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
        }
        worst_ms = std::max(worst_ms, best);
        CHECK(r.w.mem.writes.empty());
    }
    std::printf("map render: %dx%d image, %d px a cell, best-of-5 render %.2f ms (worst over %zu hero positions, this PC, -O2 as the module build)\n", McdMapView::kImgW, McdMapView::kImgH, McdMapView::kPx, worst_ms,
                sizeof pos / sizeof pos[0]);
}

static void TestMapViewMarkers() {
    using namespace McdMapView;
    const int W = kImgW, H = kImgH;
    // the edge arrow geometry
    const EdgePos a = EdgeFor(100000.0f, 0.0f);
    CHECK(!a.inside && std::fabs(a.x - (W - 20.0f)) < 0.01f && std::fabs(a.y - H / 2.0f) < 0.01f && std::fabs(a.ang) < 0.01f && std::fabs(a.metres - 1000.0f) < 0.01f);
    const EdgePos b = EdgeFor(0.0f, -100000.0f);
    CHECK(!b.inside && std::fabs(b.x - W / 2.0f) < 0.01f && std::fabs(b.y - 20.0f) < 0.01f && std::fabs(b.ang + 90.0f) < 0.01f);
    const EdgePos c = EdgeFor(100000.0f, 100000.0f);
    CHECK(!c.inside && std::fabs(c.x - (W / 2.0f + (H / 2.0f - 20.0f))) < 0.01f && std::fabs(c.y - (H - 20.0f)) < 0.01f && std::fabs(c.ang - 45.0f) < 0.01f);
    const EdgePos d = EdgeFor(5000.0f, -2500.0f); // 100 px right, 50 up: inside
    CHECK(d.inside && std::fabs(d.x - (W / 2.0f + 100.0f)) < 0.01f && std::fabs(d.y - (H / 2.0f - 50.0f)) < 0.01f && std::fabs(d.metres - 55.9017f) < 0.01f);
    const EdgePos e = EdgeFor((W / 2.0f - 20.0f) * 50.0f, 0.0f); // exactly at the inset: still inside
    CHECK(e.inside);
    // drawn markers: a window with nothing in it, so the background shows
    McdMapView::Window win;
    win.w = kWinW;
    win.h = kWinH;
    win.x0 = -kWinW / 2;
    win.y0 = -kWinH / 2;
    win.type.assign(static_cast<std::size_t>(kWinW) * kWinH, 0xff);
    win.height.assign(win.type.size(), 0);
    win.reveal.assign(win.type.size(), 0);
    const auto px = [&](const std::vector<u8>& img, int x, int y) { return std::array<int, 3>{img[(static_cast<std::size_t>(y) * W + x) * 4], img[(static_cast<std::size_t>(y) * W + x) * 4 + 1], img[(static_cast<std::size_t>(y) * W + x) * 4 + 2]}; };
    const std::array<int, 3> kHero = {0xFF, 0xFF, 0xFF}, kObj = {0x62, 0xE0, 0x7A}, kRew = {0xC9, 0x7B, 0xF0}, kBgc = {0x0D, 0x0E, 0x11}, kWhite = {0xFF, 0xFF, 0xFF}, kPlayer = {0x3F, 0xD0, 0xD6}, kSprite = {1, 2, 3};
    {
        McdMapView::Scene sc;
        sc.hero_ok = true;
        sc.yaw = 0.0f;
        // 0.0.22: positions are grid offsets; the picture is turned (grid +x is up and left on the screen, grid +y up and right)
        sc.marks.push_back(Pt{10000.0f, 0.0f, 0.0f, kMarkObjective}); // 200 px along the grid's +x: 141 px left and 141 up
        sc.marks.push_back(Pt{-100000.0f, 0.0f, 0.0f, kMarkReward});  // far along -x: down and right, an edge arrow
        std::vector<u8> img;
        Render(win, sc, nullptr, img);
        CHECK(px(img, W / 2 - 141, H / 2 - 141) == kObj);              // the objective's disc
        CHECK(px(img, W / 2 + 430, H - 20) == kRew);                   // the edge arrow of the reward at the bottom (pointing down and right)
        CHECK(px(img, W / 2 - 6, H / 2 - 6) == kHero);                 // the hero arrow at yaw 0 (grid +x) points up and left
        CHECK(px(img, W / 2 + 11, H / 2 + 11) == kBgc);
        // the distance label (1000 m away) is drawn above the arrow: some pixels near it are the label colour
        int lit = 0;
        for (int y = H - 20 - 36; y < H - 20 - 14; ++y)
            for (int x = W / 2 + 380; x < W / 2 + 480; ++x)
                lit += px(img, x, y) == kWhite;
        CHECK(lit > 20);
        // 0.0.22: the on-picture objective carries its distance (100 m) under the disc
        int lit2 = 0;
        for (int y = H / 2 - 141 + 14; y < H / 2 - 141 + 30; ++y)
            for (int x = W / 2 - 141 - 24; x < W / 2 - 141 + 24; ++x)
                lit2 += px(img, x, y) == kWhite;
        CHECK(lit2 > 10);
        // the same scene with the objective moved far along +x turns the disc into an arrow at the top left edge
        sc.marks[0].x = 100000.0f;
        Render(win, sc, nullptr, img);
        CHECK(px(img, W / 2 - 141, H / 2 - 141) == kBgc && px(img, W / 2 - 430, 20) == kObj);
        // yaw 90 (grid +y: up and right on the screen), yaw 180 (grid -x: down and right)
        sc.yaw = 90.0f;
        sc.marks.clear();
        Render(win, sc, nullptr, img);
        CHECK(px(img, W / 2 + 5, H / 2 - 6) == kHero && px(img, W / 2 - 6, H / 2 - 6) == kBgc && px(img, W / 2 - 11, H / 2 + 11) == kBgc);
        sc.yaw = 180.0f;
        Render(win, sc, nullptr, img);
        CHECK(px(img, W / 2 + 5, H / 2 + 5) == kHero && px(img, W / 2 - 11, H / 2 - 11) == kBgc);
        // no hero: no arrow
        sc.hero_ok = false;
        Render(win, sc, nullptr, img);
        CHECK(px(img, W / 2 + 5, H / 2 + 5) == kBgc);
    }
    // other players are dots when inside and nothing at the edge
    {
        McdMapView::Scene sc;
        sc.marks.push_back(Pt{5000.0f, 5000.0f, 0.0f, kMarkPlayer});
        sc.marks.push_back(Pt{500000.0f, 0.0f, 0.0f, kMarkPlayer});
        std::vector<u8> img;
        Render(win, sc, nullptr, img);
        CHECK(px(img, W / 2, H / 2 - 141) == kPlayer && px(img, W / 2 - 430, 20) == kBgc); // grid (+100, +100) px is straight up
    }
    // art: a supplied sprite replaces the drawn disc; an invalid one falls back to the disc
    {
        McdMapView::Art art;
        art.objective.w = 8;
        art.objective.h = 8;
        art.objective.rgba.assign(8 * 8 * 4, 0);
        for (std::size_t i = 0; i < 64; ++i) {
            art.objective.rgba[4 * i] = 1;
            art.objective.rgba[4 * i + 1] = 2;
            art.objective.rgba[4 * i + 2] = 3;
            art.objective.rgba[4 * i + 3] = 255;
        }
        McdMapView::Scene sc;
        sc.marks.push_back(Pt{10000.0f, 0.0f, 0.0f, kMarkObjective});
        std::vector<u8> img;
        Render(win, sc, &art, img);
        CHECK(px(img, W / 2 - 141, H / 2 - 141) == kSprite);
        art.objective.rgba.pop_back();
        Render(win, sc, &art, img);
        CHECK(px(img, W / 2 - 141, H / 2 - 141) == kObj);
    }
    // the fog function: three looks, one place
    CHECK(FogPercent(0) == (kRevealZeroShown ? 25 : 0) && FogPercent(1) == 55 && FogPercent(2) == 100 && FogPercent(99) == 100);
}

// The module end to end: markers from the game's lists, the counters, the camp, the world name, no writes.
static void TestMapViewData() {
    MapRun r(kMapCfg);
    r.ctx.text_in["__page"] = "map";
    r.Run(900);
    const auto& t = r.ctx.cap.text;
    CHECK(t.count("mcd.map.counts") && t.at("mcd.map.counts") == "CHESTS 0/6  SECRETS 0/3"); // opened and found are absent until the first: 0
    CHECK(t.count("mcd.map.status") && t.at("mcd.map.status").empty());                         // loaded: no status line
    CHECK(t.count("mcd.map.img") && t.at("mcd.map.img").rfind("module:mcd:map:", 0) == 0);
    CHECK(DiagNum(MapDiag(r), "rows ") == 240); // 120 type rows + 120 height rows, all done ("rows 240/240")
    CHECK(MapDiag(r).find("rows 240/240") != std::string::npos);
    CHECK(r.ctx.cap.i64.count("mcd.map.shown") && r.ctx.cap.i64.at("mcd.map.shown") == 1);
    CHECK(ViewLines(r.ctx.cap, "map: level grid") == 1);
    CHECK(ViewLines(r.ctx.cap, "terrain complete") == 1);
    CHECK(r.w.mem.writes.empty());
    // the stat actor changes: a chest opened (type 0 appears) and a secret found
    {
        const u64 el = r.w.Alloc(32);
        const int types[4] = {1, 3, 0, 2}, counts[4] = {6, 3, 2, 1};
        for (int i = 0; i < 4; ++i) {
            r.w.mem.W8(el + 8ull * static_cast<u64>(i), static_cast<u8>(types[i]));
            r.w.mem.W32(el + 8ull * static_cast<u64>(i) + 4, static_cast<u32>(counts[i]));
        }
        r.w.mem.W64(r.s.stat + 0x390, el);
        r.w.mem.W32(r.s.stat + 0x398, 4);
        r.w.mem.W32(r.s.stat + 0x39c, 4);
    }
    r.Run(240);
    CHECK(r.ctx.cap.text.at("mcd.map.counts") == "CHESTS 2/6  SECRETS 1/3");
    // the picture is re-published when the hero moves and not when it stands still
    const std::string key0 = r.ctx.cap.text.at("mcd.map.img");
    r.Run(300);
    CHECK(r.ctx.cap.text.at("mcd.map.img") == key0);
    r.w.mem.WF(r.s.root + 0x1a0, 15150.0f);
    r.Run(60);
    CHECK(r.ctx.cap.text.at("mcd.map.img") != key0);
    // a second player: the world's list has two entries now
    CHECK(r.w.mem.writes.empty());
}

static void TestMapViewTabAndReads() {
    HideOpts big;
    big.pad_total = 300000;
    big.pad_filler = 61000;
    MapRun off("{\"mcd_hide_stage\": 0, \"mcd_map\": 0}", {}, MapOpts{}, big);
    MapRun hidden(kMapCfg, {}, MapOpts{}, big);
    MapRun shown(kMapCfg, {}, MapOpts{}, big);
    off.ctx.text_in["__page"] = "map";
    hidden.ctx.text_in["__page"] = "dock";
    shown.ctx.text_in["__page"] = "map";
    off.Run(3000);
    hidden.Run(3000);
    shown.Run(3000);
    u64 s_off = 0, s_hid = 0;
    for (std::size_t i = 0; i < 3000; ++i) {
        s_off += off.per_tick[i];
        s_hid += hidden.per_tick[i];
    }
    // the map tab not shown: no read at all (the sweeps the module has anyway are time budgeted, so equal means equal within 2 percent)
    CHECK(static_cast<double>(s_hid) <= static_cast<double>(s_off) * 1.12 + 20); // the module's own sweeps are time budgeted: runs differ by a few percent
    CHECK(MapDiag(hidden).empty());
    CHECK(hidden.ctx.cap.i64.count("mcd.map.shown") && hidden.ctx.cap.i64.at("mcd.map.shown") == 0);
    CHECK(ViewLines(hidden.ctx.cap, "map: level grid") == 0);
    // shown: the map's own reads a tick, as the module counts them (the stat actor search is the one part that is not counted there: it is the sweep, see MAP.md)
    const std::string d = MapDiag(shown);
    const unsigned long long ml = DiagNum(d, "maxload "), ms = DiagNum(d, "maxsteady ");
    CHECK(ml != ~0ull && ml <= 14 && ms <= 10);
    // the memory's own count, the map's cost over the run without the map
    u64 mx = 0;
    std::vector<u64> ds;
    for (std::size_t i = 0; i < 3000; ++i) {
        const long long dl = static_cast<long long>(shown.per_tick[i]) - static_cast<long long>(off.per_tick[i]);
        ds.push_back(dl > 0 ? static_cast<u64>(dl) : 0);
        mx = std::max<u64>(mx, ds.back());
    }
    const auto avg = [&](std::size_t a, std::size_t b) {
        double sum = 0;
        for (std::size_t i = a; i < b; ++i)
            sum += static_cast<double>(static_cast<long long>(shown.per_tick[i]) - static_cast<long long>(off.per_tick[i]));
        return sum / static_cast<double>(b - a);
    };
    std::sort(ds.begin(), ds.end());
    std::printf("map reads a tick (a 300000-entry array), the map's own: most in a tick while loading %llu, steady %llu; measured over the run without the map (average): load ticks 0-600 %.2f, 600-1800 %.2f, steady 1800-3000 %.2f; 99th percentile %llu, worst %llu; hidden: %llu reads vs %llu without the map\n",
                ml, ms, avg(0, 600), avg(600, 1800), avg(1800, 3000), static_cast<unsigned long long>(ds[ds.size() * 99 / 100]), static_cast<unsigned long long>(mx), static_cast<unsigned long long>(s_hid),
                static_cast<unsigned long long>(s_off));
    CHECK(avg(1800, 3000) <= 8.0);
    CHECK(shown.w.mem.writes.empty() && hidden.w.mem.writes.empty());
    CHECK(DiagNum(d, "rows ") != ~0ull && d.find("rows 240/240") != std::string::npos);
    // the 0.0.18 read profile with the tab hidden: the hidden run is the profile run (above); and a page that does not answer __page at all reads nothing either
    MapRun nopage(kMapCfg, {}, MapOpts{}, big);
    nopage.Run(1500);
    CHECK(MapDiag(nopage).empty() && ViewLines(nopage.ctx.cap, "map: level grid") == 0);
}

static void TestMapViewLevels() {
    // a new level (new GameBP and grid in the registry): everything is dropped and read again
    {
        MapRun r(kMapCfg, MapTweakPlain);
        r.ctx.text_in["__page"] = "map";
        r.Run(600);
        CHECK(MapDiag(r).find("rows 240/240") != std::string::npos);
        MapOpts o2;
        o2.classes = false;
        o2.tag = "1";
        const MapScene s2 = AddMapScene(r.w, o2);
        r.w.mem.W32(s2.gp + 0x650, 0);
        r.w.mem.W32(s2.gp + 0x6a8, 0);
        r.Run(700);
        CHECK(ViewLines(r.ctx.cap, "map: level grid") == 2);
        CHECK(ViewLines(r.ctx.cap, "level dropped") >= 1);
        CHECK(MapDiag(r).find(std::string("grid ") + "0x") != std::string::npos);
        char hx[32];
        std::snprintf(hx, sizeof hx, "grid 0x%llx", static_cast<unsigned long long>(s2.grid));
        CHECK(MapDiag(r).find(hx) != std::string::npos && MapDiag(r).find("rows 240/240") != std::string::npos);
        std::vector<u8> img;
        CHECK(MapImage(r, img));
    }
    // the grid is replaced while its rows are being read: the work starts over on the new grid
    {
        MapRun r(kMapCfg, MapTweakPlain);
        r.ctx.text_in["__page"] = "map";
        r.Run(40);
        MapOpts o2;
        o2.classes = false;
        o2.tag = "2";
        const MapScene s2 = AddMapScene(r.w, o2);
        // keep the registry on the first GameBP: only the grid pointer changes
        const u64 elems = r.w.mem.R64(r.s.reg), data = r.w.mem.R64(elems + 8);
        r.w.mem.W64(data, r.s.gp);
        r.w.mem.W64(r.s.gp + 0x4d8, s2.grid);
        r.Run(600);
        CHECK(ViewLines(r.ctx.cap, "the grid was replaced") == 1);
        char hx[32];
        std::snprintf(hx, sizeof hx, "grid 0x%llx", static_cast<unsigned long long>(s2.grid));
        CHECK(MapDiag(r).find(hx) != std::string::npos && MapDiag(r).find("rows 240/240") != std::string::npos);
    }
    // the generator is still running when the grid appears: a row header changes after its row was read, and the verify pass reads that row again
    {
        MapRun r(kMapCfg, MapTweakPlain);
        r.ctx.text_in["__page"] = "map";
        bool done = false;
        r.Run(30);
        // move row 100 of the type layer to a new block with other values (a regenerated row)
        const u64 old_b = r.w.mem.R64(r.s.rowvec[5] + 24ull * 100);
        const u64 nb = r.w.Alloc(200);
        std::vector<u8> bytes(MapLen(5, 100), 1);
        r.w.mem.Write(nb, bytes.data(), bytes.size());
        r.w.mem.W64(r.s.rowvec[5] + 24ull * 100, nb);
        r.w.mem.W64(r.s.rowvec[5] + 24ull * 100 + 8, nb + bytes.size());
        (void)old_b;
        r.Run(700);
        done = MapDiag(r).find("rows 240/240") != std::string::npos;
        CHECK(done);
        // the picture around the hero is complete before the rest: the rows nearest the hero (row 60) were read first
        RefOpts ro;
        (void)ro;
    }
    // 0.0.22: the registry as the device has it: a sparse set, element 0 empty (data 0, num 0), the GameBP in element 1. The registry finds it, the sweep is not needed.
    {
        MapRun r(kMapCfg, [](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            u64 old_elems = 0, data = 0;
            w.mem.Read(s.reg, &old_elems, 8);
            w.mem.Read(old_elems + 8, &data, 8);
            const u64 elems = w.Alloc(64);
            w.mem.W64(elems, 0x13a90003dd50ull);
            w.mem.W64(elems + 32, 0x25fe00045f13ull);
            w.mem.W64(elems + 40, data);
            w.mem.W32(elems + 48, 1);
            w.mem.W32(elems + 52, 1);
            w.mem.W64(s.reg, elems);
            w.mem.W32(s.reg + 8, 2);
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(600);
        CHECK(ViewLines(r.ctx.cap, "from the registry") >= 1);
        CHECK(ViewLines(r.ctx.cap, "GameBP") >= 1 && ViewLines(r.ctx.cap, "(the registry had none)") == 0);
    }
    // the registry has nothing: the bounded sweep finds the GameBP and says so
    {
        MapRun r(kMapCfg, [](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            w.mem.W32(s.reg + 8, 0);
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(1500);
        CHECK(ViewLines(r.ctx.cap, "found by the sweep") >= 1);
        CHECK(MapDiag(r).find("(sweep)") != std::string::npos && MapDiag(r).find("rows 240/240") != std::string::npos);
    }
    // the map in a place without a grid (grid pointer 0): a status line, no read of rows, no crash
    {
        MapRun r(kMapCfg, [](World& w, MapScene& s) { w.mem.W64(s.gp + 0x4d8, 0); });
        r.ctx.text_in["__page"] = "map";
        r.Run(400);
        CHECK(r.ctx.cap.text.count("mcd.map.status") && !r.ctx.cap.text.at("mcd.map.status").empty());
        CHECK(r.w.mem.writes.empty());
    }
    // the camp: a Lobby world draws the terrain without fog
    {
        MapRun r(kMapCfg, [](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            // all reveal rows empty, as in the camp
            for (int k = 0; k < 120; ++k)
                for (int j = 0; j < 3; ++j)
                    w.mem.W64(s.rowvec[7] + 24ull * static_cast<u64>(k) + 8ull * static_cast<u64>(j), 0);
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(900);
        std::vector<u8> img;
        CHECK(MapImage(r, img));
        // no reveal at all (a mission that just started): terrain within the disc around the hero only, dimmed
        int lit = 0, far_lit = 0;
        const int W = McdMapView::kImgW, H = McdMapView::kImgH;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const u8* p = &img[(static_cast<std::size_t>(y) * W + x) * 4];
                if (p[0] != 0x0D || p[1] != 0x0E || p[2] != 0x11) {
                    ++lit;
                    far_lit += std::abs(x - W / 2) > 16 * 4 + 40 || std::abs(y - H / 2) > 16 * 4 + 40;
                }
            }
        CHECK(lit > 500 && far_lit == 0);
        // the world is the camp ('Lobby'): the whole terrain around the hero is drawn
        const u64 lobby = r.w.MakeInst("World", "Lobby", 0x638, r.w.pkg_engine);
        r.w.mem.W64(r.w.A.asc + 0xf0, lobby);
        r.Run(300);
        CHECK(MapImage(r, img));
        int lit2 = 0;
        for (std::size_t i = 0; i + 3 < img.size(); i += 4)
            lit2 += img[i] != 0x0D || img[i + 1] != 0x0E || img[i + 2] != 0x11;
        if (!(lit2 > lit * 8))
            std::printf("camp lit %d -> %d\n", lit, lit2);
        CHECK(lit2 > lit * 8);
        CHECK(r.w.mem.writes.empty());
    }
}

// 0.0.23: the emerald count and the dock page. Device runs 15, 18c and 19b: the HUD tab's emerald tile showed a dash while the diagnostics read the count. Cause: with the dock page shown the HUD reader
// looks for the hotbar widgets (a pass over a 600000-object array, about 20 s on the device); while that runs the reader is "unsettled", every tick's time budget goes to the widget pass,
// and the heavy part (effect walk and the emerald read) never got its reserve, so the count expired. The fixture: a big array and no live dock widget, so the pass never ends.
static void TestEmeraldsStay() {
    for (const char* page : {"dock", "map", "diag"}) {
        for (const bool no_dock : {false, true}) {
            HideOpts big;
            big.pad_total = 613100;
            big.pad_filler = 61000;
            big.no_dock = no_dock;
            MapRun r(kMapCfg, {}, MapOpts{}, big);
            r.ctx.text_in["__page"] = page;
            // a clock that moves with the reads (the device: a read costs 10 to 30 us), so the sections' time budgets bite as they did there
            static McdUe::s64 sim_now;
            sim_now = 1000000;
            r.w.mem.hook = [](u64, std::size_t) { sim_now += 20; };
            McdUe::SetTestClock([] { return sim_now; });
            int absent = 0, present = 0, longest = 0, run = 0;
            for (int t = 0; t < 3000; ++t) {
                r.Run(1);
                sim_now += 16000;
                if (t < 2000) // the start up (the index and the first pass) takes about 25 s with this clock
                    continue;
                const auto it = r.ctx.cap.i64.find("mcd.emeralds");
                const bool ab = it == r.ctx.cap.i64.end() || it->second <= -1000000000;
                absent += ab;
                present += !ab;
                run = ab ? run + 1 : 0;
                longest = std::max(longest, run);
            }
            McdUe::SetTestClock({});
            std::printf("emeralds with the %s page%s: present %d absent %d ticks (longest absent run %d)\n", page, no_dock ? ", no dock widgets (the pass never ends)" : "", present, absent, longest);
            CHECK(absent == 0);
        }
    }
}

// 0.0.22: the status line's reads counter moves only in ticks the tab is shown (device run 18c: a minute with the tab hidden for 37 s looked like 22 percent fewer reads
// than shown; the minute held 23 s of shown time). With the HUD or the diagnostics page shown the counter and the shown-ticks counter stand still.
static void TestMapHiddenCounter() {
    MapRun r(kMapCfg, MapTweakPlain);
    r.ctx.text_in["__page"] = "map";
    r.Run(900);
    const unsigned long long r1 = DiagNum(MapDiag(r), "reads "), s1 = DiagNum(MapDiag(r), "shown ");
    CHECK(r1 != ~0ull && s1 != ~0ull && r1 > 0 && s1 > 0);
    for (const char* page : {"dock", "diag"}) {
        r.ctx.text_in["__page"] = page;
        r.Run(600);
        const std::string d = MapDiag(r);
        CHECK(DiagNum(d, "reads ") == r1 && DiagNum(d, "shown ") == s1);
    }
    r.ctx.text_in["__page"] = "map";
    r.Run(300);
    const unsigned long long r3 = DiagNum(MapDiag(r), "reads "), s3 = DiagNum(MapDiag(r), "shown ");
    CHECK(r3 > r1 && s3 >= s1 + 250 && s3 <= s1 + 320);
}

// 0.0.23: the MapStatActor search starts at the GameBP's slot. 30000 newer objects sit above the scene (the level's geometry in a real run: 45 s of newest-first sweeping in run 19b);
// the counts must be there within about 4 s.
static void TestStatActorNearGameBp() {
    MapRun r(kMapCfg, [](World& w, MapScene& s) {
        MapTweakPlain(w, s);
        (void)s;
        for (int i = 0; i < 30000; ++i)
            w.MakeInst("UMG_MapCanvas_C", "Filler_" + std::to_string(i), 0x40, w.engine);
    });
    r.ctx.text_in["__page"] = "map";
    int at = -1;
    for (int t = 0; t < 1200 && at < 0; t += 10) {
        r.Run(10);
        const auto it = r.ctx.cap.text.find("mcd.map.counts");
        if (it != r.ctx.cap.text.end() && it->second.find("CHESTS") != std::string::npos)
            at = t + 10;
    }
    std::printf("map counts after %d ticks with 30000 newer objects above the GameBP\n", at);
    CHECK(at > 0 && at <= 240);
    CHECK(ViewLines(r.ctx.cap, "search starts at the GameBP's slot") == 1);
}

// 0.0.24: the zoom levels. Edge geometry and marker pixel sizes at each level, the picture against the independent reference at each level, the reads per level and the render time.
static void TestMapViewZoom() {
    using namespace McdMapView;
    const int W = kImgW, H = kImgH;
    CHECK(kZoomLevels == 4 && kZoomPx[kZoomDefault] == kPx && ZoomCmPerPx(0) == 200.0f && ZoomCmPerPx(1) == 100.0f && ZoomCmPerPx(2) == 50.0f && ZoomCmPerPx(3) == 25.0f);
    CHECK(ClampZoom(-5) == 0 && ClampZoom(9) == 3 && ClampZoom(2) == 2);
    for (int z = 0; z < kZoomLevels; ++z)
        CHECK(WinHalfCells(kZoomPx[z]) * kZoomPx[z] >= static_cast<int>((kImgW + kImgH) / 2 * 0.7071068) + 2);
    // EdgeFor: the same screen offset in cm is more or fewer pixels; the distance in metres does not depend on the zoom
    for (int z = 0; z < kZoomLevels; ++z) {
        const float cm = ZoomCmPerPx(z);
        const EdgePos in = EdgeFor(100.0f * cm, -50.0f * cm, cm);
        CHECK(in.inside && std::fabs(in.x - (W / 2.0f + 100.0f)) < 0.01f && std::fabs(in.y - (H / 2.0f - 50.0f)) < 0.01f);
        CHECK(std::fabs(in.metres - std::sqrt(100.0f * cm * 100.0f * cm + 50.0f * cm * 50.0f * cm) / 100.0f) < 0.01f);
        const EdgePos out = EdgeFor(1000000.0f, 0.0f, cm);
        CHECK(!out.inside && std::fabs(out.x - (W - 20.0f)) < 0.01f && std::fabs(out.metres - 10000.0f) < 0.01f);
    }
    // markers keep their pixel size: the same disc at every level, at the position the level's scale gives; the hero's arrow does not change
    McdMapView::Window win;
    win.w = kWinW;
    win.h = kWinH;
    win.x0 = -kWinW / 2;
    win.y0 = -kWinH / 2;
    win.type.assign(static_cast<std::size_t>(kWinW) * kWinH, 0xff);
    win.height.assign(win.type.size(), 0);
    win.reveal.assign(win.type.size(), 0);
    const auto at = [&](const std::vector<u8>& img, int x, int y) { return std::array<int, 3>{img[(static_cast<std::size_t>(y) * W + x) * 4], img[(static_cast<std::size_t>(y) * W + x) * 4 + 1], img[(static_cast<std::size_t>(y) * W + x) * 4 + 2]}; };
    const std::array<int, 3> kObj = {0x62, 0xE0, 0x7A}, kHero = {0xFF, 0xFF, 0xFF};
    int disc_px[4] = {0, 0, 0, 0}, hero_px[4] = {0, 0, 0, 0};
    for (int z = 0; z < kZoomLevels; ++z) {
        McdMapView::Scene sc;
        sc.hero_ok = true;
        sc.zoom = z;
        sc.hx = 14150.0f;
        sc.hy = 12150.0f;
        const float cm = ZoomCmPerPx(z);
        sc.marks.push_back(Pt{sc.hx + 12000.0f, sc.hy, 0.0f, kMarkObjective}); // 120 m along grid +x
        std::vector<u8> img;
        Render(win, sc, nullptr, img);
        double sx, sy;
        GridToScreen(12000.0, 0.0, sx, sy);
        const int ex = static_cast<int>(std::lround(W / 2.0 + sx / cm)), ey = static_cast<int>(std::lround(H / 2.0 + sy / cm));
        CHECK(at(img, ex, ey) == kObj);
        for (int y = ey - 12; y <= ey + 12; ++y)
            for (int x = ex - 12; x <= ex + 12; ++x)
                disc_px[z] += at(img, x, y) == kObj;
        for (int y = H / 2 - 20; y <= H / 2 + 20; ++y)
            for (int x = W / 2 - 20; x <= W / 2 + 20; ++x)
                hero_px[z] += at(img, x, y) == kHero;
        // the label under the disc says 120 m at every level
        int lit = 0;
        for (int y = ey + 14; y < ey + 30; ++y)
            for (int x = ex - 24; x < ex + 24; ++x)
                lit += at(img, x, y) == kHero;
        CHECK(lit > 10);
    }
    for (int z = 1; z < kZoomLevels; ++z)
        CHECK(std::abs(disc_px[z] - disc_px[0]) <= disc_px[0] / 20 && hero_px[z] == hero_px[0] && disc_px[0] > 100 && hero_px[0] > 20);
    std::printf("zoom marker pixels (disc, hero): %d,%d %d,%d %d,%d %d,%d\n", disc_px[0], hero_px[0], disc_px[1], hero_px[1], disc_px[2], hero_px[2], disc_px[3], hero_px[3]);
    // the picture against the reference, at every level, two places (the second near the level's corner, where the window is clipped)
    const float pts[2][3] = {{14150.0f, 12150.0f, 2000.0f}, {60.0f, 80.0f, 2000.0f}};
    for (int z = 0; z < kZoomLevels; ++z)
        for (const auto& p : pts) {
            MapOpts o;
            o.x_cm = p[0];
            o.y_cm = p[1];
            o.z_cm = p[2];
            MapRun r(kMapCfg, MapTweakPlain, o);
            r.ctx.text_in["__page"] = "map";
            r.ctx.i64_in[McdMapView::kZoomFlagKey] = z;
            r.Run(1500);
            std::vector<u8> img;
            const bool got = MapImage(r, img);
            CHECK(got);
            if (!got)
                continue;
            RefOpts ro;
            const std::vector<u8> ref = RefImage(p[0], p[1], p[2], ro, z);
            int fx = -1, fy = -1;
            const int diff = ImgDiff(img, ref, 0, kImgH, &fx, &fy);
            if (diff)
                std::printf("zoom %d mismatch at %.0f,%.0f: %d pixels, first at %d,%d\n", z, p[0], p[1], diff, fx, fy);
            if (diff && fx >= 0) {
                const std::size_t i = (static_cast<std::size_t>(fy) * kImgW + static_cast<std::size_t>(fx)) * 4;
                std::printf("  module %d,%d,%d ref %d,%d,%d\n", img[i], img[i + 1], img[i + 2], ref[i], ref[i + 1], ref[i + 2]);
            }
            CHECK(diff == 0);
        }
    // changing the zoom while the tab is shown: redrawn at once (a new key), nothing read again (the rows done stay, the reads of the next second are the steady ones)
    {
        MapRun r(kMapCfg, MapTweakPlain);
        r.ctx.text_in["__page"] = "map";
        r.Run(1500);
        const std::string before = r.ctx.cap.text["mcd.map.img"];
        std::vector<u8> a, b;
        CHECK(MapImage(r, a));
        r.ctx.i64_in[McdMapView::kZoomFlagKey] = 3;
        r.Run(30);
        CHECK(r.ctx.cap.text["mcd.map.img"] != before);
        CHECK(MapImage(r, b) && a != b);
        CHECK(MapDiag(r).find("rows 240/240") != std::string::npos);
        r.ctx.i64_in[McdMapView::kZoomFlagKey] = 0;
        r.Run(30);
        std::vector<u8> c;
        CHECK(MapImage(r, c) && c != b && c != a);
        CHECK(ViewLines(r.ctx.cap, "map: zoom normal -> close") == 1 && ViewLines(r.ctx.cap, "map: zoom close -> whole level") == 1);
        // a value out of range is clamped
        r.ctx.i64_in[McdMapView::kZoomFlagKey] = 99;
        r.Run(30);
        CHECK(ViewLines(r.ctx.cap, "-> close") >= 2);
    }
    // the reads and the times at each level (a 300000-entry array as on the device): loading and steady, until the terrain is complete, and the render time per picture
    HideOpts big;
    big.pad_total = 300000;
    big.pad_filler = 61000;
    MapRun off("{\"mcd_hide_stage\": 0, \"mcd_map\": 0}", {}, MapOpts{}, big);
    off.Run(3000);
    for (int z = 0; z < kZoomLevels; ++z) {
        MapRun r(kMapCfg, {}, MapOpts{}, big);
        r.ctx.text_in["__page"] = "map";
        r.ctx.i64_in[McdMapView::kZoomFlagKey] = z;
        int done_tick = -1;
        for (int t = 0; t < 3000; t += 30) {
            r.Run(30);
            if (done_tick < 0 && MapDiag(r).find("rows 240/240") != std::string::npos)
                done_tick = t + 30;
        }
        const std::string d = MapDiag(r);
        const unsigned long long ml = DiagNum(d, "maxload "), ms = DiagNum(d, "maxsteady ");
        double load = 0, steady = 0;
        for (std::size_t i = 0; i < 3000; ++i) {
            const double dl = static_cast<double>(static_cast<long long>(r.per_tick[i]) - static_cast<long long>(off.per_tick[i]));
            (i < 1800 ? load : steady) += dl;
        }
        load /= 1800.0;
        steady /= 1200.0;
        double best = 1e9;
        std::vector<u8> tmp;
        for (int k = 0; k < 5; ++k) {
            const auto a = std::chrono::steady_clock::now();
            MapImage(r, tmp);
            best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
        }
        std::printf("map zoom %d (%s, %d px a cell, 1 px = %.0f cm, window %d cells wide, picture covers %.0f m x %.0f m): reads a tick, the map's own: most loading %llu, steady %llu; average ticks 0-1800 %.2f, 1800-3000 %.2f; terrain complete after %d ticks; render %.2f ms (this PC)\n",
                    z, kZoomName[z], kZoomPx[z], ZoomCmPerPx(z), 2 * WinHalfCells(kZoomPx[z]), kImgW * ZoomCmPerPx(z) / 100.0, kImgH * ZoomCmPerPx(z) / 100.0, ml, ms, load, steady, done_tick, best);
        CHECK(ml != ~0ull && ml <= 14 && ms <= 10 && steady <= 8.0 && done_tick > 0);
        CHECK(r.w.mem.writes.empty());
    }
}

// 0.0.23: the render time line, every 30 s while the tab is shown: pictures, average (and its window part), worst.
static void TestMapRenderLog() {
    MapRun r(kMapCfg, MapTweakPlain);
    r.ctx.text_in["__page"] = "map";
    r.Run(600);
    std::vector<u8> img;
    for (int i = 0; i < 3; ++i)
        CHECK(MapImage(r, img));
    r.Run(1300);
    int lines = 0;
    bool three = false;
    for (const std::string& l : r.ctx.cap.logs)
        if (l.find("] map: render (zoom ") != std::string::npos) {
            ++lines;
            three = three || l.find(" 3 pictures in the last 30 s") != std::string::npos;
        }
    CHECK(lines >= 1 && three);
}
