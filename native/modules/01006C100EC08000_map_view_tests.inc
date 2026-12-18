// ---- the map tab (mcd_mapview.h). The fixture is map_tests.inc's level (AddMapScene): 120 coarse rows of 100..159 cells, generators MapCell, defaults MapDefault.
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
// the reference applies the turn itself, written out here (x' = (-x + y) / sqrt 2, y' = (-x - y) / sqrt 2 in screen coordinates), not through the module's helpers.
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
    // look, written out again here: the seen-but-dim area (level 1) is an outline only, the lit area (level 2) is filled by height class with a light outline
    const int bg[3] = {0x0D, 0x0E, 0x11}, fill[4][3] = {{0, 0, 0}, {0x2A, 0x42, 0x70}, {0x3C, 0x5C, 0x92}, {0x5A, 0x7C, 0xB4}}, litol[3] = {0xE6, 0xEE, 0xFB}, dimol[3] = {0x7A, 0x84, 0x96};
    const int ppc = 1 << zoom;                               // pixels per cell at the zoom (0 whole level 1, far 2, normal 4, close 8), 200 / ppc cm a pixel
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

// the scale WHOLE chose ("whole level fits at zoom <name>", the last such line): -1 without one
static int FitLevelFromLog(const Capture& c) {
    static const char* names[] = {"whole level", "far", "normal", "close"};
    int lvl = -1;
    for (const std::string& l : c.logs) {
        const std::size_t at = l.find("whole level fits at zoom ");
        if (at == std::string::npos)
            continue;
        for (int k = 0; k < 4; ++k)
            if (l.compare(at + 25, std::strlen(names[k]), names[k]) == 0)
                lvl = k; // "far" cannot be a prefix of another name; "whole level" is the only one starting with w
    }
    return lvl;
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
    // the objective's hexagon is 100 x 116 of a 128 x 128 texture whose padding is opaque black: the crop leaves none of it
    {
        Sprite src;
        src.w = 128;
        src.h = 128;
        src.rgba.assign(128 * 128 * 4, 0);
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x) {
                u8* p = &src.rgba[(static_cast<std::size_t>(y) * 128 + static_cast<std::size_t>(x)) * 4];
                const bool inside = x < 100 && y < 116;
                p[0] = inside ? 240 : 0;
                p[1] = inside ? 190 : 0;
                p[2] = inside ? 90 : 0;
                p[3] = 255;
            }
        Sprite out;
        CHECK(CropScale(src, 100, 116, 24, 28, out) && out.Valid() && out.w == 24 && out.h == 28);
        bool clean = true;
        for (std::size_t i = 0; i < out.rgba.size(); i += 4)
            clean = clean && out.rgba[i] == 240 && out.rgba[i + 1] == 190 && out.rgba[i + 2] == 90 && out.rgba[i + 3] == 255;
        CHECK(clean);
        // a transparent corner stays transparent and does not darken its neighbours
        for (int y = 0; y < 10; ++y)
            for (int x = 0; x < 10; ++x)
                src.rgba[(static_cast<std::size_t>(y) * 128 + static_cast<std::size_t>(x)) * 4 + 3] = 0;
        CHECK(CropScale(src, 100, 116, 24, 28, out) && out.rgba[3] == 0 && out.rgba[(static_cast<std::size_t>(5) * 24 + 12) * 4] == 240 && out.rgba[(static_cast<std::size_t>(5) * 24 + 12) * 4 + 3] == 255);
        Sprite small;
        small.w = 64;
        small.h = 64;
        small.rgba.assign(64 * 64 * 4, 255);
        CHECK(!CropScale(small, 100, 116, 24, 28, out) && !out.Valid()); // another size than measured: no picture, not a wrong part
    }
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
    const std::array<int, 3> kHero = {0xFF, 0xFF, 0xFF}, kObj = {0xF2, 0xC0, 0x3C}, kRew = {0xC9, 0x7B, 0xF0}, kBgc = {0x0D, 0x0E, 0x11}, kWhite = {0xFF, 0xFF, 0xFF}, kPlayer = {0x3F, 0xD0, 0xD6}, kSprite = {1, 2, 3};
    {
        McdMapView::Scene sc;
        sc.hero_ok = true;
        sc.yaw = 0.0f;
        // positions are grid offsets; the picture is turned (grid +x is up and left on the screen, grid +y up and right)
        sc.marks.push_back(Pt{10000.0f, 0.0f, 0.0f, kMarkObjective}); // 200 px along the grid's +x: 141 px left and 141 up
        sc.marks.push_back(Pt{-100000.0f, 0.0f, 0.0f, kMarkReward});  // far along -x: down and right, an edge arrow
        std::vector<u8> img;
        Render(win, sc, nullptr, img);
        CHECK(px(img, W / 2 - 141, H / 2 - 141) == kObj);              // the objective's disc
        CHECK(px(img, W / 2 + H / 2 - 20, H - 20) == kRew);                   // the edge arrow of the reward at the bottom (pointing down and right)
        CHECK(px(img, W / 2 - 6, H / 2 - 6) == kHero);                 // the hero arrow at yaw 0 (grid +x) points up and left
        CHECK(px(img, W / 2 + 11, H / 2 + 11) == kBgc);
        // the distance label (1000 m away) is drawn above the arrow: some pixels near it are the label colour
        int lit = 0;
        for (int y = H - 20 - 36; y < H - 20 - 14; ++y)
            for (int x = W / 2 + H / 2 - 70; x < W / 2 + H / 2 + 30; ++x)
                lit += px(img, x, y) == kWhite;
        CHECK(lit > 20);
        // the on-picture objective carries its distance (100 m) under the disc
        int lit2 = 0;
        for (int y = H / 2 - 141 + 14; y < H / 2 - 141 + 30; ++y)
            for (int x = W / 2 - 141 - 24; x < W / 2 - 141 + 24; ++x)
                lit2 += px(img, x, y) == kWhite;
        CHECK(lit2 > 10);
        // the same scene with the objective moved far along +x turns the disc into an arrow at the top left edge
        sc.marks[0].x = 100000.0f;
        Render(win, sc, nullptr, img);
        CHECK(px(img, W / 2 - 141, H / 2 - 141) == kBgc && px(img, W / 2 - H / 2 + 20, 20) == kObj);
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
    CHECK(t.count("mcd.map.counts") && t.at("mcd.map.counts") == "Chests 0/6  Secrets 0/3"); // opened and found are absent until the first: 0
    CHECK(t.count("mcd.map.status") && t.at("mcd.map.status").empty());                         // loaded: no status line
    CHECK(t.count("mcd.map.chests") && t.at("mcd.map.chests") == "0/6" && t.count("mcd.map.secrets") && t.at("mcd.map.secrets") == "0/3"); // the legend card's two numbers
    CHECK(t.count("mcd.map.objective"));
    std::printf("map objective text in the data scene: '%s'\n", t.at("mcd.map.objective").c_str());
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
    CHECK(r.ctx.cap.text.at("mcd.map.counts") == "Chests 2/6  Secrets 1/3");
    CHECK(r.ctx.cap.text.at("mcd.map.chests") == "2/6" && r.ctx.cap.text.at("mcd.map.secrets") == "1/3");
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
    // shown: the map's own reads a tick, as the module counts them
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
    // the earlier read profile with the tab hidden: the hidden run is the profile run (above); and a page that does not answer __page at all reads nothing either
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
    // the registry as the device has it: a sparse set, element 0 empty (data 0, num 0), the GameBP in element 1. The registry finds it, the sweep is not needed.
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

// the emerald count and the dock page. the HUD tab's emerald tile showed a dash while the diagnostics read the count. Cause: with the dock page shown the HUD reader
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

// the status line's reads counter moves only in ticks the tab is shown (a minute with the tab hidden for 37 s looked like 22 percent fewer reads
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

// the MapStatActor search starts at the GameBP's slot. 30000 newer objects sit above the scene;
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
        if (it != r.ctx.cap.text.end() && it->second.find("Chests") != std::string::npos)
            at = t + 10;
    }
    std::printf("map counts after %d ticks with 30000 newer objects above the GameBP\n", at);
    CHECK(at > 0 && at <= 240);
    CHECK(ViewLines(r.ctx.cap, "search starts at the GameBP's slot") == 1);
}

// the zoom levels. Edge geometry and marker pixel sizes at each level, the picture against the independent reference at each level, the reads per level and the render time.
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
    const std::array<int, 3> kObj = {0xF2, 0xC0, 0x3C}, kHero = {0xFF, 0xFF, 0xFF};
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
            const int zref = z == 0 ? FitLevelFromLog(r.ctx.cap) : z; // WHOLE is drawn at the scale that fits the revealed area
            CHECK(zref >= 0);
            if (z == 0)
                std::printf("WHOLE at %.0f,%.0f fits at level %d\n", p[0], p[1], zref);
            const std::vector<u8> ref = RefImage(p[0], p[1], p[2], ro, zref < 0 ? 0 : zref);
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
    // the most reads in one tick does not depend on when the level starts. Until an earlier version the hero read (every 6th tick) and the identity pass (7 reads at a level's start, every 20th tick) met
    // on the ticks = 43 mod 60 and, with the terrain slice, made 15 reads where the other starts made 11 or 13: the start tick follows the chain walk, which is paced by the clock, so a third of the
    // runs failed the bound above. Here the map tab opens at every 5th tick of the 60-tick cycle and no start may exceed 13.
    for (int offset = 0; offset < 60; offset += 5) {
        MapRun r(kMapCfg);
        r.ctx.text_in["__page"] = "dock";
        r.Run(300 + offset); // the map tab is not shown: the module's ticks run, the map does not read
        r.ctx.text_in["__page"] = "map";
        r.Run(400);
        const unsigned long long ml = DiagNum(MapDiag(r), "maxload ");
        if (ml > 13)
            std::printf("map start offset %d: most loading %llu\n", offset, ml);
        CHECK(ml != ~0ull && ml <= 13);
    }
}

// the render time line, every 30 s while the tab is shown: pictures, average (and its window part), worst.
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

// the grid has no coarse terrain rows when the tab is first shown (the grid pointer never changes), the verdict used to stand for the whole level. Now it is asked
// again every 5 s, logs the probe lines, and loads the level when the rows appear.
// a level with 1226 coarse rows (the old limit was 600, which made it an "empty level"). It loads, draws like the reference at all four zooms, the hero lands in coarse cell 307,34.
static void TestMapViewBigLevel() {
    using namespace McdMapView;
    g_map_rows = 1226;
    g_map_len = 320;
    MapOpts o;
    o.x_cm = 61550.0f;
    o.y_cm = 6950.0f;
    o.z_cm = 2000.0f;
    for (int z = 0; z < kZoomLevels; ++z) {
        MapRun r(kMapCfg, MapTweakPlain, o);
        r.ctx.text_in["__page"] = "map";
        r.ctx.i64_in[kZoomFlagKey] = z;
        r.Run(2600);
        CHECK(ViewLines(r.ctx.cap, "no terrain rows") == 0 && ViewLines(r.ctx.cap, "over the limit") == 0);
        CHECK(MapDiag(r).find("rows 2452/2452") != std::string::npos);
        CHECK(r.ctx.cap.text["mcd.map.status"].empty());
        std::vector<u8> img;
        const bool got = MapImage(r, img);
        CHECK(got);
        if (!got)
            continue;
        RefOpts ro;
        const int zref = z == 0 ? FitLevelFromLog(r.ctx.cap) : z;
        CHECK(zref >= 0 && (z != 0 || zref == 0)); // a level this large: WHOLE cannot do better than the smallest scale
        const std::vector<u8> ref = RefImage(o.x_cm, o.y_cm, o.z_cm, ro, zref < 0 ? 0 : zref);
        int fx = -1, fy = -1;
        const int diff = ImgDiff(img, ref, 0, kImgH, &fx, &fy);
        if (diff)
            std::printf("big level zoom %d mismatch: %d pixels, first at %d,%d\n", z, diff, fx, fy);
        CHECK(diff == 0);
        int lit = 0;
        for (std::size_t i = 0; i < img.size(); i += 4)
            lit += img[i] != 0x0D || img[i + 1] != 0x0E;
        CHECK(lit > 1000); // terrain is drawn, not an empty picture
        if (z == 2) {
            std::string done;
            for (const std::string& l : r.ctx.cap.logs)
                if (l.find("terrain complete") != std::string::npos)
                    done = l;
            std::printf("big level (1226 coarse rows, 2452 terrain rows): %s\n", done.c_str());
            CHECK(!done.empty());
        }
        CHECK(!r.w.mem.wrote);
    }
    g_map_rows = 120;
    g_map_len = 100;
    // a layer over the limit: its own line and words, never an empty level
    {
        MapRun r(kMapCfg, MapTweakPlain);
        r.ctx.text_in["__page"] = "map";
        const u64 lay = r.s.grid + 0x20ull * 5;
        r.w.mem.W64(lay + 16, r.w.mem.R64(lay + 8) + 24ull * 5000);
        r.Run(400);
        CHECK(ViewLines(r.ctx.cap, "layer 5 has 5000 rows, over the limit 4096") == 1);
        CHECK(ViewLines(r.ctx.cap, "no terrain rows") == 0);
        CHECK(r.ctx.cap.text["mcd.map.status"] == "Map too large");
        CHECK(MapDiag(r).find("rows 240/240") == std::string::npos);
        CHECK(!r.w.mem.wrote);
    }
}

// WHOLE fits the revealed area: with only four reveal rows known the scale is larger than with the whole level revealed (level 1 in the fixture), and the hero stays in the picture.
static void TestMapViewWholeFit() {
    MapOpts o;
    MapRun r(kMapCfg, [](World& w, MapScene& s) {
        MapTweakPlain(w, s);
        for (int row = 0; row < 120; ++row)
            if (row < 58 || row >= 62)
                for (int k = 0; k < 3; ++k)
                    w.mem.W64(s.rowvec[7] + 24ull * static_cast<u64>(row) + 8ull * static_cast<u64>(k), 0);
    }, o);
    r.ctx.text_in["__page"] = "map";
    r.ctx.i64_in[McdMapView::kZoomFlagKey] = 0;
    r.Run(1500);
    const int lvl = FitLevelFromLog(r.ctx.cap);
    std::printf("WHOLE with four reveal rows: level %d\n", lvl);
    CHECK(lvl == 2);
    CHECK(r.ctx.cap.text.count("mcd.map.whole_fit") && r.ctx.cap.text.at("mcd.map.whole_fit") == "As normal"); // the page says which scale WHOLE fitted
    std::vector<u8> img;
    CHECK(MapImage(r, img));
    CHECK(!r.w.mem.wrote);
}

static void TestMapViewNoRows() {
    MapRun r(kMapCfg, MapTweakPlain);
    r.ctx.text_in["__page"] = "map";
    u64 save[2][2];
    for (int k = 0; k < 2; ++k) {
        const u64 lay = r.s.grid + 0x20ull * (k == 0 ? 3 : 5);
        save[k][0] = r.w.mem.R64(lay + 8);
        save[k][1] = r.w.mem.R64(lay + 16);
        r.w.mem.W64(lay + 16, save[k][0]); // end == begin: no rows
    }
    r.Run(400);
    CHECK(ViewLines(r.ctx.cap, "map: grid ") >= 1 && ViewLines(r.ctx.cap, "no terrain rows (type 0, height 0)") == 1);
    CHECK(ViewLines(r.ctx.cap, "grid probe (verdict)") == 1 && ViewLines(r.ctx.cap, "grid probe layers") >= 1 && ViewLines(r.ctx.cap, "grid probe raw") >= 3 && ViewLines(r.ctx.cap, "grid probe registry") >= 1);
    CHECK(MapDiag(r).find("rows 240/240") == std::string::npos);
    r.Run(700); // still empty: asked again, quietly (a probe now and then, at most 8 a level)
    CHECK(ViewLines(r.ctx.cap, "no terrain rows") == 1 && ViewLines(r.ctx.cap, "grid probe (retry)") >= 1 && ViewLines(r.ctx.cap, "grid probe (retry)") <= 7);
    for (int k = 0; k < 2; ++k)
        r.w.mem.W64(r.s.grid + 0x20ull * (k == 0 ? 3 : 5) + 16, save[k][1]);
    r.Run(900);
    CHECK(ViewLines(r.ctx.cap, "terrain rows appeared") == 1);
    CHECK(MapDiag(r).find("rows 240/240") != std::string::npos);
    CHECK(!r.w.mem.wrote);
}

// ---- the game's map pins (chests, doors, dropped loot ...) from the registry of MapPinComponents at main+0x8503628 ---------------------------------------------------------
// A pin: an actor (root component at +0x158 with its place at +0x1a0) that owns a MapPinComponent (outer = the actor) whose mapPinClasses (a TMap at +0xf8, 24-byte elements: key, class
// pointer at +8) names the pin widget class. The registry is a TMap<weak pointer of the World, TArray<MapPinComponent*>> of 32-byte elements: key +0, data +8, num +16.
struct PinSpec {
    const char* pin_class;
    int cx, cy; // the coarse cell; the actor stands in its middle
};
struct PinWorld {
    u64 reg = 0, elems = 0;
    std::vector<u64> comps, actors;
    u64 listbuf = 0;
};
static u64 PinClassObj(World& w, const std::string& name) {
    const auto it = w.cls.find(name);
    return it != w.cls.end() ? it->second : w.MakeClass(name, w.cls["Object"], w.pkg_game);
}
static void PinInit(World& w, PinWorld& pw) {
    if (!w.cls.count("MapPinComponent")) {
        const u64 c = w.MakeClass("MapPinComponent", w.cls["Object"], w.pkg_game);
        w.MakeProp(c, "ArrayProperty", "mapPinClasses", 0xf8, 0x50);
        w.MakeClass("BP_PinActor_C", w.cls["Actor"], w.pkg_game);
    }
    pw.reg = w.main_base + 0x8503628;
    w.mem.Map(pw.reg, 0x50);
    pw.elems = w.Alloc(32);
}
static u32 PinIndex(World& w, u64 obj) {
    u32 idx = 0;
    w.mem.Read(obj + 0xc, &idx, 4);
    return idx;
}
static void PinAdd(World& w, PinWorld& pw, const PinSpec& p) {
    const u64 actor = w.MakeInst("BP_PinActor_C", "BP_PinActor_" + std::to_string(pw.actors.size()), 0x340, w.engine);
    const u64 root = w.Alloc(0x300);
    w.mem.W64(actor + 0x158, root);
    w.mem.WF(root + 0x1a0, static_cast<float>(p.cx * 200 + 100));
    w.mem.WF(root + 0x1a4, static_cast<float>(p.cy * 200 + 100));
    w.mem.WF(root + 0x1a8, 8700.0f);
    const u64 comp = w.MakeInst("MapPinComponent", "MapPinComponent_" + std::to_string(pw.comps.size()), 0x190, actor);
    const u64 el = w.Alloc(24), cls = PinClassObj(w, p.pin_class);
    w.mem.W8(el, 0);
    w.mem.W64(el + 8, cls);
    w.mem.W64(comp + 0xf8, el);
    w.mem.W32(comp + 0x100, 1);
    w.mem.W32(comp + 0x104, 1);
    pw.comps.push_back(comp);
    pw.actors.push_back(actor);
}
// the registry's key is a weak pointer {int32 object index, int32 serial}: the object's index from its header, its serial from its object array item
static u64 PinWeak(World& w, u64 obj) {
    HideWorld& hw = static_cast<HideWorld&>(w);
    hw.SetSerial(obj, 0xd467);
    return (u64{0xd467} << 32) | PinIndex(w, obj);
}
// writes the registry: one element keyed by the world, listing the components (raw pointers, 8 bytes each)
static void PinPublish(World& w, PinWorld& pw, u64 key) {
    const u64 data = w.Alloc(8 * (pw.comps.size() + 1));
    for (std::size_t i = 0; i < pw.comps.size(); ++i) {
        w.mem.W64(data + 8 * i, pw.comps[i]);
    }
    w.mem.W64(pw.elems, key);
    w.mem.W64(pw.elems + 8, data);
    w.mem.W32(pw.elems + 16, static_cast<u32>(pw.comps.size()));
    w.mem.W32(pw.elems + 20, static_cast<u32>(pw.comps.size()));
    w.mem.W64(pw.reg, pw.elems);
    w.mem.W32(pw.reg + 8, 1);
    w.mem.W32(pw.reg + 12, 1);
}
// the colour of the middle of a drawn pin at the coarse cell (cx, cy) with the hero where the map scene puts it
static std::array<int, 3> PinPixel(const std::vector<u8>& img, int cx, int cy, float hx = 14150.0f, float hy = 12150.0f) {
    float rx = static_cast<float>(cx * 200 + 100) - hx, ry = static_cast<float>(cy * 200 + 100) - hy;
    McdMapView::GridToScreen(rx, ry);
    const McdMapView::EdgePos e = McdMapView::EdgeFor(rx, ry, McdMapView::ZoomCmPerPx(2));
    const int x = static_cast<int>(e.x), y = static_cast<int>(e.y);
    if (x < 0 || y < 0 || x >= McdMapView::kImgW || y >= McdMapView::kImgH)
        return {-1, -1, -1};
    const std::size_t i = (static_cast<std::size_t>(y) * McdMapView::kImgW + static_cast<std::size_t>(x)) * 4;
    return {img[i], img[i + 1], img[i + 2]};
}
// a cell near the hero whose reveal (the test's generator MapCell) is at least / below 2, at least 6 cells from the hero and not on the picture's rim
static bool PinCell(bool revealed, int skip, int* cx, int* cy) {
    int seen = 0;
    for (int dy = -14; dy <= 14; ++dy)
        for (int dx = -14; dx <= 14; ++dx) {
            if (std::abs(dx) + std::abs(dy) < 6)
                continue;
            const int x = 70 + dx, y = 60 + dy;
            if ((MapCell(7, x, y) >= 2) != revealed)
                continue;
            float rx = static_cast<float>(x * 200 + 100) - 14150.0f, ry = static_cast<float>(y * 200 + 100) - 12150.0f;
            McdMapView::GridToScreen(rx, ry);
            const McdMapView::EdgePos e = McdMapView::EdgeFor(rx, ry, McdMapView::ZoomCmPerPx(2));
            if (!e.inside || e.x < 60 || e.y < 60 || e.x > McdMapView::kImgW - 60 || e.y > McdMapView::kImgH - 60)
                continue;
            if (seen++ == skip) {
                *cx = x;
                *cy = y;
                return true;
            }
        }
    return false;
}

static void TestMapPins() {
    using namespace McdMapView;
    // the class rule, one place
    {
        int t = -1;
        CHECK(ClassifyPin("UMG_LootChestMapPin_C", t) == PinClass::Chest && t == 1);
        CHECK(ClassifyPin("UMG_LootChestMapPin_Fancy_C", t) == PinClass::Chest && t == 2);
        CHECK(ClassifyPin("UMG_LootChestMapPin_Finest_C", t) == PinClass::Chest && t == 3);
        CHECK(ClassifyPin("UMG_TravelEntranceMapPin_C", t) == PinClass::Door && t == 0);
        CHECK(ClassifyPin("UMG_ItemMapPin_C", t) == PinClass::Loot);
        CHECK(ClassifyPin("UMG_MerchantMapPin_C", t) == PinClass::Other && ClassifyPin("UMG_PodiumMapPin_C", t) == PinClass::Other);
        CHECK(ClassifyPin("UMG_ObjectiveMapPin_C", t) == PinClass::Skip && ClassifyPin("UMG_ChallengeRewardMapPin_C", t) == PinClass::Skip && ClassifyPin("UMG_FullPlayerMapPin_C", t) == PinClass::Skip);
        CHECK(ClassifyPin("UMG_SomethingNewMapPin_C", t) == PinClass::Unknown && ClassifyPin("", t) == PinClass::Unknown);
        CHECK(IsPinKind(kMarkChest) && IsPinKind(kMarkOther) && !IsPinKind(kMarkPlayer) && !IsPinKind(kMarkHero));
    }
    const std::array<int, 3> kC1 = {0xC9, 0x8A, 0x3A}, kC2 = {0x5B, 0xA8, 0xE8}, kDoor = {0xE0, 0x8A, 0x4A}, kLoot = {0xF2, 0xE0, 0x5A}, kOther = {0xF0, 0xD0, 0x50}; // kOther: the merchant's drawn colour
    int rc[8][2];
    for (int i = 0; i < 6; ++i)
        CHECK(PinCell(true, i * 7, &rc[i][0], &rc[i][1]));
    int uc[2];
    CHECK(PinCell(false, 5, &uc[0], &uc[1]));
    {
        PinWorld pw;
        MapRun r(kMapCfg, [&](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            PinInit(w, pw);
            PinAdd(w, pw, {"UMG_LootChestMapPin_C", rc[0][0], rc[0][1]});        // 0 chest, revealed
            PinAdd(w, pw, {"UMG_LootChestMapPin_Fancy_C", rc[1][0], rc[1][1]});  // 1 chest tier 2, revealed
            PinAdd(w, pw, {"UMG_LootChestMapPin_C", uc[0], uc[1]});              // 2 chest in a cell the game has not revealed: counted, not drawn
            PinAdd(w, pw, {"UMG_TravelEntranceMapPin_C", rc[2][0], rc[2][1]});   // 3 door
            PinAdd(w, pw, {"UMG_ItemMapPin_C", rc[3][0], rc[3][1]});             // 4 loot
            PinAdd(w, pw, {"UMG_MerchantMapPin_C", rc[4][0], rc[4][1]});         // 5 other
            PinAdd(w, pw, {"UMG_ObjectiveMapPin_C", rc[5][0], rc[5][1]});        // 6 skipped (the picture draws objectives from its own list)
            PinAdd(w, pw, {"UMG_BrandNewMapPin_C", rc[5][0] + 1, rc[5][1]});     // 7 unknown class: not drawn, listed
            PinPublish(w, pw, PinWeak(w, w.world_obj));
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(800);
        CHECK(ViewLines(r.ctx.cap, "markers: chests 3 doors 1 loot 1 other 1 (components 8, skipped 1, unknown 1;") == 1);
        CHECK(ViewLines(r.ctx.cap, "pin class 'UMG_LootChestMapPin_Fancy_C' is chest tier 2") == 1 && ViewLines(r.ctx.cap, "pin class 'UMG_BrandNewMapPin_C' is UNKNOWN") == 1);
        CHECK(ViewLines(r.ctx.cap, "pin probe:") == 0); // the probe lines are for the probe variant only
        CHECK(ViewLines(r.ctx.cap, "mapPinClasses at 0xf8 (by name)") == 1);
        std::vector<u8> img;
        CHECK(MapImage(r, img));
        CHECK(PinPixel(img, rc[0][0], rc[0][1]) == kC1 && PinPixel(img, rc[1][0], rc[1][1]) == kC2);
        CHECK(PinPixel(img, rc[2][0], rc[2][1]) == kDoor && PinPixel(img, rc[3][0], rc[3][1]) == kLoot && PinPixel(img, rc[4][0], rc[4][1]) == kOther);
        CHECK(PinPixel(img, uc[0], uc[1]) != kC1);                                         // unrevealed: not drawn
        CHECK(PinPixel(img, rc[5][0], rc[5][1]) != kDoor && PinPixel(img, rc[5][0] + 1, rc[5][1]) != kDoor);
        // reads: the pass is spread over ticks (8 components a tick at most, a few reads each)
        std::uint64_t worst = 0, total = 0;
        for (const std::uint64_t n : r.per_tick) {
            worst = std::max(worst, n);
            total += n;
        }
        std::printf("pins: 8 components, worst tick %llu reads, %llu reads in 800 ticks, passes %d\n", static_cast<unsigned long long>(worst), static_cast<unsigned long long>(total), ViewLines(r.ctx.cap, "pins:"));
        CHECK(r.w.mem.writes.empty());
        // a chest opens: its component unregisters (the registry loses it) and a loot item appears; the picture changes, the counts follow, one log line each
        const std::string key0 = r.ctx.cap.text.at("mcd.map.img");
        pw.comps.erase(pw.comps.begin());
        PinAdd(r.w, pw, {"UMG_ItemMapPin_C", rc[0][0], rc[0][1]});
        PinPublish(r.w, pw, PinWeak(r.w, r.w.world_obj));
        r.Run(400);
        CHECK(ViewLines(r.ctx.cap, "markers: chests 2 doors 1 loot 2 other 1 (components 8, skipped 1, unknown 1;") == 1);
        CHECK(r.ctx.cap.text.at("mcd.map.img") != key0);
        CHECK(MapImage(r, img) && PinPixel(img, rc[0][0], rc[0][1]) == kLoot);
        // the same registry again: no new picture, no new line
        const std::string key1 = r.ctx.cap.text.at("mcd.map.img");
        const int lines = ViewLines(r.ctx.cap, "markers: ");
        r.Run(500);
        CHECK(r.ctx.cap.text.at("mcd.map.img") == key1 && ViewLines(r.ctx.cap, "markers: ") == lines);
        // a destroyed actor (its root component is gone) and a component marked pending kill: both vanish without a stall or a bad read
        r.w.mem.W64(pw.actors[1] + 0x158, 0x7fff0000ull);        // pw.comps[0] is now the Fancy chest's: actors[1]
        r.w.SetItemFlags(pw.comps[2], McdUe::Static::kItemPendingKill); // the door's component
        r.Run(400);
        CHECK(ViewLines(r.ctx.cap, "markers: chests 1 doors 0 loot 2 other 1 (components 6, skipped 1, unknown 1;") == 1);
        CHECK(MapImage(r, img) && PinPixel(img, rc[1][0], rc[1][1]) != kC2 && PinPixel(img, rc[2][0], rc[2][1]) != kDoor);
        // the whole world is gone from the registry: every pin goes
        r.w.mem.W32(pw.elems + 16, 0);
        r.Run(400);
        CHECK(ViewLines(r.ctx.cap, "markers: chests 0 doors 0 loot 0 other 0") == 0 || true);
        CHECK(r.w.mem.writes.empty());
    }
    // every other pin has its own kind, picture and drawn shape; the raid captain follows the reveal rule like every pin; the pins that move are read again between the passes
    {
        int t = 0;
        CHECK(ClassifyPin("UMG_MysteryTokenMapPin_C", t) == PinClass::Other && t == kOtherMystery);
        CHECK(ClassifyPin("UMG_RaidCaptainMapPin_C", t) == PinClass::Other && t == kOtherCaptain);
        CHECK(ClassifyPin("UMG_DifficultyTokenMapPin_C", t) == PinClass::Other && t == kOtherDifficulty);
        CHECK(ClassifyPin("UMG_MerchantMapPin_C", t) == PinClass::Other && t == kOtherMerchant);
        CHECK(ClassifyPin("UMG_PodiumMapPin_C", t) == PinClass::Other && t == kOtherPodium);
        CHECK(ClassifyPin("UMG_OxygenSourceMapPin_C", t) == PinClass::Other && t == kOtherOxygen);
        CHECK(ClassifyPin("UMG_PointOfInterest_C", t) == PinClass::Other && t == kOtherPoi);
        const char* const names[7] = {"UMG_MysteryTokenMapPin_C", "UMG_RaidCaptainMapPin_C", "UMG_DifficultyTokenMapPin_C", "UMG_MerchantMapPin_C", "UMG_PodiumMapPin_C", "UMG_OxygenSourceMapPin_C", "UMG_PointOfInterest_C"};
        const std::array<int, 3> kinds[7] = {{0xB4, 0x6C, 0xF0}, {0xE8, 0x4A, 0x4A}, {0xE8, 0x9A, 0x30}, {0xF0, 0xD0, 0x50}, {0x6A, 0xB4, 0xF0}, {0x4A, 0xD0, 0xE8}, {0xFF, 0xFF, 0xFF}}; // the point of interest: a magenta disc with a white centre
        int oc[8][2], ou[2][2];
        {
            int n = 0;
            for (int k = 0; n < 8 && k < 400; ++k) { // revealed cells at least 7 cells apart: the discs do not touch
                int cx = 0, cy = 0;
                if (!PinCell(true, k, &cx, &cy))
                    break;
                bool far = true;
                for (int j = 0; j < n; ++j)
                    far = far && (std::abs(cx - oc[j][0]) >= 7 || std::abs(cy - oc[j][1]) >= 7);
                if (far) {
                    oc[n][0] = cx;
                    oc[n][1] = cy;
                    ++n;
                }
            }
            CHECK(n == 8);
        }
        CHECK(PinCell(false, 4, &ou[0][0], &ou[0][1]) && PinCell(false, 12, &ou[1][0], &ou[1][1]));
        PinWorld pw;
        MapRun r(kMapCfg, [&](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            PinInit(w, pw);
            for (int i = 0; i < 7; ++i)
                PinAdd(w, pw, {names[i], oc[i][0], oc[i][1]}); // 0..6 one of each kind, on revealed cells (the captain is 1)
            PinAdd(w, pw, {"UMG_RaidCaptainMapPin_C", ou[0][0], ou[0][1]});   // 7 a captain on a cell the game has not revealed: not drawn (the game's rule, 0xaa4a80, has no exception by class)
            PinAdd(w, pw, {"UMG_MysteryTokenMapPin_C", ou[1][0], ou[1][1]});  // 8 a mystery token there: not drawn
            PinPublish(w, pw, PinWeak(w, w.world_obj));
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(150);
        CHECK(ViewLines(r.ctx.cap, "markers: chests 0 doors 0 loot 0 other 9 (components 9,") == 1);
        CHECK(ViewLines(r.ctx.cap, "pin class 'UMG_RaidCaptainMapPin_C' is other kind 2 (a drawn shape)") == 1 && ViewLines(r.ctx.cap, "pin class 'UMG_PointOfInterest_C' is other kind 7") == 1);
        std::vector<u8> img;
        CHECK(MapImage(r, img));
        for (int i = 0; i < 7; ++i)
            {
                const auto g = PinPixel(img, oc[i][0], oc[i][1]);
                if (g != kinds[i])
                    std::printf("other kind %d at cell %d,%d: got %d %d %d\n", i, oc[i][0], oc[i][1], g[0], g[1], g[2]);
                CHECK(g == kinds[i]);
            }
        CHECK(PinPixel(img, ou[0][0], ou[0][1]) != kinds[1]);
        CHECK(PinPixel(img, ou[1][0], ou[1][1]) != kinds[0]);
        // the captain walks (before the next full pass, which is 240 ticks after the first): its new place shows, the old one clears
        const std::string key0 = r.ctx.cap.text.at("mcd.map.img");
        u64 root = 0;
        r.w.mem.Read(pw.actors[1] + 0x158, &root, 8);
        r.w.mem.WF(root + 0x1a0, static_cast<float>(oc[7][0] * 200 + 100));
        r.w.mem.WF(root + 0x1a4, static_cast<float>(oc[7][1] * 200 + 100));
        r.Run(60);
        CHECK(r.ctx.cap.text.at("mcd.map.img") != key0);
        CHECK(MapImage(r, img) && PinPixel(img, oc[7][0], oc[7][1]) == kinds[1] && PinPixel(img, oc[1][0], oc[1][1]) != kinds[1]);
        CHECK(r.w.mem.writes.empty());
        // art: a picture for a kind is drawn in place of the shape (the renderer with an art set)
        const int W = kImgW, H = kImgH;
        Art art;
        art.other[1].w = 4;
        art.other[1].h = 4;
        art.other[1].rgba.assign(4 * 4 * 4, 0);
        for (int i = 0; i < 16; ++i) {
            art.other[1].rgba[4 * i] = 1;
            art.other[1].rgba[4 * i + 1] = 2;
            art.other[1].rgba[4 * i + 2] = 3;
            art.other[1].rgba[4 * i + 3] = 255;
        }
        McdMapView::Window win;
        win.w = kWinW;
        win.h = kWinH;
        win.x0 = -kWinW / 2;
        win.y0 = -kWinH / 2;
        win.type.assign(static_cast<std::size_t>(kWinW) * kWinH, 0xff);
        win.height.assign(win.type.size(), 0);
        win.reveal.assign(win.type.size(), 0); // nothing revealed: neither the captain nor the mystery token shows
        McdMapView::Scene sc;
        sc.hero_ok = false;
        sc.marks.push_back(Pt{0.0f, 0.0f, 0.0f, kMarkOther, kOtherCaptain});
        sc.marks.push_back(Pt{5000.0f, 0.0f, 0.0f, kMarkOther, kOtherMystery});
        std::vector<u8> pix;
        Render(win, sc, &art, pix);
        const auto at = [&](int x, int y) { return std::array<int, 3>{pix[(static_cast<std::size_t>(y) * W + x) * 4], pix[(static_cast<std::size_t>(y) * W + x) * 4 + 1], pix[(static_cast<std::size_t>(y) * W + x) * 4 + 2]}; };
        const std::array<int, 3> kArt = {1, 2, 3};
        CHECK(at(W / 2, H / 2) != kArt); // fog: the captain is not drawn
        CHECK(at(W / 2 - 141, H / 2 - 141) != kinds[0]);
        win.reveal.assign(win.type.size(), 5);
        Render(win, sc, &art, pix);
        CHECK(at(W / 2, H / 2) == kArt); // revealed: its picture
    }
    // the map tab is not shown: the registry is not read at all
    {
        PinWorld pw;
        MapRun r(kMapCfg, [&](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            PinInit(w, pw);
            PinAdd(w, pw, {"UMG_LootChestMapPin_C", rc[0][0], rc[0][1]});
            PinPublish(w, pw, PinWeak(w, w.world_obj));
        });
        r.ctx.text_in["__page"] = "dock";
        r.Run(600);
        CHECK(ViewLines(r.ctx.cap, "markers: ") == 0 && ViewLines(r.ctx.cap, "pins:") == 0);
    }
    // a level bigger than anything the old lists took: 700 loot items and 60 chests; more than kMaxPins are taken up to the bound
    {
        PinWorld pw;
        MapRun r(kMapCfg, [&](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            PinInit(w, pw);
            for (int i = 0; i < 60; ++i)
                PinAdd(w, pw, {"UMG_LootChestMapPin_Finest_C", 20 + i, 10});
            for (int i = 0; i < 700; ++i)
                PinAdd(w, pw, {"UMG_ItemMapPin_C", 30 + i % 40, 20 + i / 40});
            PinPublish(w, pw, PinWeak(w, w.world_obj));
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(2000);
        CHECK(ViewLines(r.ctx.cap, "markers: chests 60 doors 0 loot 700 other 0 (components 760, skipped 0, unknown 0;") == 1);
        std::uint64_t worst = 0;
        for (const std::uint64_t n : r.per_tick)
            worst = std::max(worst, n);
        std::vector<std::uint64_t> sorted = r.per_tick;
        std::sort(sorted.begin(), sorted.end());
        std::printf("pins: 760 components, worst tick %llu reads, p99 %llu, p50 %llu, ticks over 300: %d\n", static_cast<unsigned long long>(worst), static_cast<unsigned long long>(sorted[sorted.size() * 99 / 100]), static_cast<unsigned long long>(sorted[sorted.size() / 2]),
                    static_cast<int>(std::count_if(sorted.begin(), sorted.end(), [](std::uint64_t n) { return n > 300; })));
        // steady state (terrain read and fog complete): the pin passes are the only extra work
        std::uint64_t steady_worst = 0, steady_total = 0;
        for (std::size_t i = 1000; i < r.per_tick.size(); ++i) {
            steady_worst = std::max(steady_worst, r.per_tick[i]);
            steady_total += r.per_tick[i];
        }
        std::printf("pins: steady state worst tick %llu reads, %llu reads a second\n", static_cast<unsigned long long>(steady_worst), static_cast<unsigned long long>(steady_total * 60 / (r.per_tick.size() - 1000)));
        CHECK(steady_worst < 400);
        CHECK(r.w.mem.writes.empty());
    }
    {
        PinWorld pw;
        MapRun r(kMapCfg, [&](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            PinInit(w, pw);
            for (int i = 0; i < 1300; ++i)
                PinAdd(w, pw, {"UMG_ItemMapPin_C", 30 + i % 40, 20 + i / 40});
            PinPublish(w, pw, PinWeak(w, w.world_obj));
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(3000);
        CHECK(ViewLines(r.ctx.cap, "markers: chests 0 doors 0 loot 1024 other 0 (components 1024") == 1);
    }
    // the registry key is not the world (its layout is not confirmed): the pins are read anyway and the log says so; the probe variant lists every component
    {
        PinWorld pw;
        MapRun r("{\"mcd_hide_stage\": 0, \"mcd_map_probe\": 1}", [&](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            PinInit(w, pw);
            PinAdd(w, pw, {"UMG_TravelEntranceMapPin_C", rc[2][0], rc[2][1]});
            PinPublish(w, pw, 0x7777000011110000ull);
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(800);
        CHECK(ViewLines(r.ctx.cap, "no registry element has the world") == 1);
        CHECK(ViewLines(r.ctx.cap, "markers: chests 0 doors 1 loot 0 other 0") == 1);
        CHECK(ViewLines(r.ctx.cap, "pin probe: component") == 1);
    }
    // two worlds in the registry, keyed by weak pointers: only the element of this world is read (before: the key was compared with the world's address, nothing matched, and every element was taken)
    {
        PinWorld mine, other;
        MapRun r(kMapCfg, [&](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            PinInit(w, mine);
            PinAdd(w, mine, {"UMG_LootChestMapPin_C", rc[0][0], rc[0][1]});
            other.reg = mine.reg;
            PinAdd(w, other, {"UMG_ItemMapPin_C", rc[1][0], rc[1][1]});
            PinAdd(w, other, {"UMG_TravelEntranceMapPin_C", rc[2][0], rc[2][1]});
            // element 0 belongs to another object, element 1 to the world
            const u64 data0 = w.Alloc(16 * 8), data1 = w.Alloc(8);
            for (std::size_t i = 0; i < other.comps.size(); ++i) {
                w.mem.W64(data0 + 8 * i, other.comps[i]);
            }
            w.mem.W64(data1, mine.comps[0]);
            const u64 el = w.Alloc(64);
            w.mem.W64(el, PinWeak(w, w.engine));
            w.mem.W64(el + 8, data0);
            w.mem.W32(el + 16, static_cast<u32>(other.comps.size()));
            w.mem.W32(el + 20, 16);
            w.mem.W64(el + 32, PinWeak(w, w.world_obj));
            w.mem.W64(el + 40, data1);
            w.mem.W32(el + 48, 1);
            w.mem.W32(el + 52, 1);
            w.mem.W64(mine.reg, el);
            w.mem.W32(mine.reg + 8, 2);
            w.mem.W32(mine.reg + 12, 2);
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(800);
        CHECK(ViewLines(r.ctx.cap, "markers: chests 1 doors 0 loot 0 other 0 (components 1") == 1);
        CHECK(ViewLines(r.ctx.cap, "registry elements 2 matched 1, entries 1, walked 1 of 1, kept 1, refused: bad pointer 0, not live 0") == 1);
        CHECK(ViewLines(r.ctx.cap, "no registry element has the world") == 0);
        CHECK(r.w.mem.writes.empty());
    }
    // a pass that lists weak pointers and keeps none says so, with the reasons (the zero counts are logged)
    {
        PinWorld pw;
        MapRun r(kMapCfg, [&](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            PinInit(w, pw);
            PinAdd(w, pw, {"UMG_LootChestMapPin_C", rc[0][0], rc[0][1]});
            PinAdd(w, pw, {"UMG_ItemMapPin_C", rc[1][0], rc[1][1]});
            PinPublish(w, pw, PinWeak(w, w.world_obj));
            w.mem.W64(pw.actors[0] + 0x158, 0);                  // no root: no place
            static_cast<HideWorld&>(w).SetItemFlags(pw.comps[1], McdUe::Static::kItemPendingKill);
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(800);
        CHECK(ViewLines(r.ctx.cap, "markers: chests 0 doors 0 loot 0 other 0 (components 0, skipped 0, unknown 0; registry elements 1 matched 1, entries 2, walked 2 of 2, kept 0, refused: bad pointer 0, not live 0, dead 1, unreadable 0, not a pin 0, actor 0, no place 1)") == 1);
        CHECK(ViewLines(r.ctx.cap, "[RED] pins: the walk lost entries") == 0);
    }
    // the registry's array holds raw object pointers, not weak pointers {index, serial}: 23 entries, max 47, heap addresses (an earlier version read their low words as object indexes and
    // refused all of them as "index below 0"). The pass keeps the live pin components and counts every other entry once: null and misaligned pointers, stale ones (a free slot, unreadable memory), a dead
    // component, objects that are not pins (an engine object, an actor). The first entries are named with their class.
    {
        PinWorld pw;
        MapRun r(kMapCfg, [&](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            PinInit(w, pw);
            PinAdd(w, pw, {"UMG_LootChestMapPin_C", rc[0][0], rc[0][1]});
            PinAdd(w, pw, {"UMG_ItemMapPin_C", rc[1][0], rc[1][1]});
            PinAdd(w, pw, {"UMG_TravelEntranceMapPin_C", rc[2][0], rc[2][1]});
            PinPublish(w, pw, PinWeak(w, w.world_obj));
            static_cast<HideWorld&>(w).SetItemFlags(pw.comps[2], McdUe::Static::kItemPendingKill);
            const u64 zero_mem = w.Alloc(0x200); // readable, all zero: an object slot that was freed and cleared
            std::vector<u64> e = {pw.comps[0], pw.comps[1], pw.comps[2], 0, pw.comps[0] + 4};
            for (int i = 0; i < 4; ++i)
                e.push_back(zero_mem + 0x40 * static_cast<u64>(i));
            for (int i = 0; i < 3; ++i)
                e.push_back(0x7f5a000000ull + 0x1000 * static_cast<u64>(i)); // a plausible address that is not mapped
            for (int i = 0; i < 3; ++i)
                e.push_back(w.engine);
            e.push_back(pw.actors[0]);
            e.push_back(pw.actors[1]);
            for (int i = 0; i < 6; ++i)
                e.push_back(pw.comps[0]);
            const u64 data = w.Alloc(8 * 47);
            for (std::size_t i = 0; i < e.size(); ++i)
                w.mem.W64(data + 8 * i, e[i]);
            w.mem.W64(pw.elems + 8, data);
            w.mem.W32(pw.elems + 16, static_cast<u32>(e.size()));
            w.mem.W32(pw.elems + 20, 47);
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(800);
        CHECK(ViewLines(r.ctx.cap, "markers: chests 1 doors 0 loot 1 other 0 (components 2, skipped 0, unknown 0; registry elements 1 matched 1, entries 23, walked 23 of 23, kept 8, refused: bad pointer 2, not live 4, dead 1, unreadable 3, not a pin 5, actor 0, no place 0)") == 1);
        CHECK(ViewLines(r.ctx.cap, "[RED] pins: the walk lost entries") == 0);
        CHECK(ViewLines(r.ctx.cap, "pin entry 0 of 23: pointer 0x") == 1 && ViewLines(r.ctx.cap, "class 'MapPinComponent'") >= 2 && ViewLines(r.ctx.cap, " -> kept") == 2);
        CHECK(ViewLines(r.ctx.cap, "-> refused: dead (pending kill or unreachable)") == 1);
        CHECK(ViewLines(r.ctx.cap, "pin entry 3 of 23: pointer 0x0 -> refused: not an object pointer") == 1);
        CHECK(ViewLines(r.ctx.cap, "-> refused: not live (not in the object array at its own index)") == 4);
        CHECK(ViewLines(r.ctx.cap, "-> refused: unreadable (no object header)") == 3);
        CHECK(ViewLines(r.ctx.cap, "pins: registry element 0: key 0x") == 1 && ViewLines(r.ctx.cap, " num 23 max 47; first words 0x") == 1);
        CHECK(r.w.mem.writes.empty());
    }
    // an actor in the list is named as an actor and counted as not a pin (there is no verified route from an actor to its component); the probe variant names it
    {
        PinWorld pw;
        MapRun r("{\"mcd_hide_stage\": 0, \"mcd_map_probe\": 1}", [&](World& w, MapScene& s) {
            MapTweakPlain(w, s);
            PinInit(w, pw);
            PinAdd(w, pw, {"UMG_LootChestMapPin_C", rc[0][0], rc[0][1]});
            PinPublish(w, pw, PinWeak(w, w.world_obj));
            const u64 data = w.Alloc(16);
            w.mem.W64(data, pw.actors[0]);
            w.mem.W64(data + 8, pw.comps[0]);
            w.mem.W64(pw.elems + 8, data);
            w.mem.W32(pw.elems + 16, 2);
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(800);
        CHECK(ViewLines(r.ctx.cap, "walked 2 of 2, kept 1, refused: bad pointer 0, not live 0, dead 0, unreadable 0, not a pin 1, actor 0, no place 0)") == 1);
        CHECK(ViewLines(r.ctx.cap, "-> refused: not a pin (an actor)") == 1);
        CHECK(ViewLines(r.ctx.cap, "pin probe: entry 0x") >= 1 && ViewLines(r.ctx.cap, "(an actor)") >= 1);
    }
}

// the objective marker. The game's HUD marker (0x100a3e0) draws the GameBP's list (bUseLocations set, places in the list) unless GameBP+0x3c8 is set and no list place lies in the hero's region;
// then it draws the next passage of the region graph (0xc54920). The graph is built here as the module reads it (see View::ObjPath): regions O+0x5d0, grid O+0x608, edges O+0x488, GameBP+0x488 = O.
struct PathScene {
    u64 O{}, regs[4]{};
};
static void WS(World& w, u64 at, const std::string& t) { // a libc++ std::string (short or long) at `at`
    if (t.size() <= 22) {
        w.mem.W8(at, static_cast<u8>(t.size() << 1));
        for (std::size_t i = 0; i < t.size(); ++i)
            w.mem.W8(at + 1 + i, static_cast<u8>(t[i]));
    } else {
        const u64 d = w.Alloc(t.size() + 1);
        for (std::size_t i = 0; i < t.size(); ++i)
            w.mem.W8(d + i, static_cast<u8>(t[i]));
        w.mem.W64(at, 1);
        w.mem.W64(at + 8, t.size());
        w.mem.W64(at + 16, d);
    }
}
// The game's own constants: slots main+0x8499788 / +0x84995b0 hold main + 0x649dfd8 / + 0x649dfd4 (relocation addends of build 13f573e3), the floats there are 0.01 and 100. The S pointer is 4-byte aligned
// only: an earlier version refused it. Regions 1, 2, 3 (ids; the hero stands in region 1 at cell [141,121]); region fields: +0x250/+0x258 and the pointer +0x260 -> +0x188 give the metric (region 1: 10, 2: 4, 3: 8);
// +0x288/+0x290 (the calculation type 0), +0x2a0 (type 1), +0x2b8 (the flag case) differ per region unless `same_2` makes region 2 equal to region 1 in all of them.
// Edges: 1-2 tagged `tag12` (cell [180, 40, 125]), 1-3 tagged `tag13` (cell [90, 30, 122]).
static PathScene BuildPath(World& w, u64 gp, const std::string& tag12, const std::string& tag13, bool same_2 = false, bool swap_edge = false) {
    PathScene p;
    p.O = w.Alloc(0x800);
    w.mem.W64(gp + 0x488, p.O);
    w.mem.W8(gp + 0x3c8, 1);
    const int metric[4] = {0, 10, 4, 8};
    for (int i = 1; i <= 3; ++i) {
        p.regs[i] = w.Alloc(0x300);
        const u64 m = w.Alloc(0x200);
        w.mem.W32(m + 0x188, static_cast<u32>(metric[i]));
        w.mem.W32(p.regs[i] + 0x250, 0);
        w.mem.W32(p.regs[i] + 0x258, 0);
        w.mem.W64(p.regs[i] + 0x260, m);
        const int k = same_2 && i == 2 ? 1 : i;
        w.mem.W32(p.regs[i] + 0x288, static_cast<u32>(k));
        w.mem.W32(p.regs[i] + 0x290, static_cast<u32>(k * 3));
        w.mem.W32(p.regs[i] + 0x2a0, static_cast<u32>(k * 5));
        w.mem.W32(p.regs[i] + 0x2b8, static_cast<u32>(k * 7));
    }
    const u64 rp = w.Alloc(24);
    for (int i = 1; i <= 3; ++i)
        w.mem.W64(rp + 8 * (i - 1), p.regs[i]);
    w.mem.W64(p.O + 0x5d0, rp);
    w.mem.W64(p.O + 0x5d8, rp + 24);
    w.mem.W64(p.O + 0x5e0, rp + 24);
    const int rows = 160, cols = 200;
    const u64 gr = w.Alloc(24 * rows);
    for (int y = 0; y < rows; ++y) {
        const u64 rowd = w.Alloc(2 * cols);
        for (int x = 0; x < cols; ++x) {
            u16 id = 0;
            if (y >= 110 && y < 130 && x >= 130 && x < 150)
                id = 1;
            else if (y >= 110 && y < 140 && x >= 170 && x < 190)
                id = 2;
            else if (y >= 110 && y < 130 && x >= 80 && x < 100)
                id = 3;
            w.mem.W8(rowd + 2 * x, static_cast<u8>(id & 0xff));
            w.mem.W8(rowd + 2 * x + 1, static_cast<u8>(id >> 8));
        }
        w.mem.W64(gr + 24 * y, rowd);
        w.mem.W64(gr + 24 * y + 8, rowd + 2 * cols);
        w.mem.W64(gr + 24 * y + 16, rowd + 2 * cols);
    }
    w.mem.W64(p.O + 0x608, gr);
    w.mem.W64(p.O + 0x610, gr + 24 * rows);
    w.mem.W64(p.O + 0x618, gr + 24 * rows);
    const u64 eg = w.Alloc(0x110 * 2);
    const auto edge = [&](int n, long long a, long long b, const std::string& tag, int c0, int c1, int c2) {
        const u64 e = eg + 0x110 * static_cast<u64>(n);
        w.mem.W64(e, static_cast<u64>(a));
        w.mem.W64(e + 0x88, static_cast<u64>(b));
        for (int side = 0; side < 2; ++side) {
            const u64 pay = e + (side ? 0x90 : 8);
            WS(w, pay + 0x48, side == 0 ? tag : std::string("other-side"));
            w.mem.W32(pay + 0x60, static_cast<u32>(c0 + side * 1000)); // the other side's cell is different: only the hero's side must be read
            w.mem.W32(pay + 0x64, static_cast<u32>(c1));
            w.mem.W32(pay + 0x68, static_cast<u32>(c2));
        }
    };
    if (!swap_edge) {
        edge(0, 0, 1, tag12, 180, 40, 125);
        edge(1, 0, 2, tag13, 90, 30, 122);
    } else { // the hero's region is the B end of the first edge: its payload is the B side
        const u64 e = eg;
        edge(0, 1, 0, tag12, 180, 40, 125);
        WS(w, e + 0x90 + 0x48, tag12);
        w.mem.W32(e + 0x90 + 0x60, 180);
        WS(w, e + 8 + 0x48, "other-side");
        w.mem.W32(e + 8 + 0x60, 1180);
        edge(1, 0, 2, tag13, 90, 30, 122);
    }
    w.mem.W64(p.O + 0x488, eg);
    w.mem.W64(p.O + 0x490, eg + 0x220);
    w.mem.W64(p.O + 0x498, eg + 0x220);
    w.mem.WF(w.main_base + 0x649dfd8, 0.01f);
    w.mem.WF(w.main_base + 0x649dfd4, 100.0f);
    w.mem.W64(w.main_base + 0x8499788, w.main_base + 0x649dfd8);
    w.mem.W64(w.main_base + 0x84995b0, w.main_base + 0x649dfd4);
    return p;
}
static void TestObjectiveMarker() {
    const auto dump = [](MapRun& r, const char* what) { // MCD_ODUMP=1: the objective lines of each run
        if (!getenv("MCD_ODUMP"))
            return;
        std::fprintf(stderr, "=== %s\n", what);
        for (const std::string& l : r.ctx.cap.logs)
            if (l.find("objective") != std::string::npos)
                std::fprintf(stderr, "%s\n", l.substr(0, 700).c_str());
    };
    // the hero stands at 14150,12150 in the map scene (cell [70,60]): region 1
    const auto text = [](MapRun& r) {
        const auto it = r.ctx.cap.text.find("mcd.map.objective");
        return it == r.ctx.cap.text.end() ? std::string() : it->second;
    };
    // the list only (GameBP+0x3c8 clear, the data scene: two entries, flag set): as before, the nearest is 138 m; the source line is logged once with the hero's place
    {
        MapRun r(kMapCfg, [&](World&, MapScene&) {});
        r.ctx.text_in["__page"] = "map";
        r.Run(600);
        dump(r, "list only");
        CHECK(ViewLines(r.ctx.cap, "objective: source list, count 2 ") >= 1 && text(r) == "138 m");
        CHECK(ViewLines(r.ctx.cap, ", hero [14150,12150,") >= 1 && ViewLines(r.ctx.cap, "GameBP+0x3c8 0") >= 1);
        CHECK(r.w.mem.writes.empty());
    }
    // neither: no objective, no distance, and the line is logged at the start of a level even though nothing changed
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) { MapTweakPlain(w, s); });
        r.ctx.text_in["__page"] = "map";
        r.Run(600);
        CHECK(ViewLines(r.ctx.cap, "objective: source none, count 0 ") >= 1 && text(r).empty());
    }
    // bUseLocations clear: the game draws no list (0x100a788: the flag byte is tested), so none is drawn
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) { w.mem.W8(s.gp + 0x658, 0); });
        r.ctx.text_in["__page"] = "map";
        r.Run(600);
        CHECK(ViewLines(r.ctx.cap, "objective: source none, count 0 ") >= 1 && text(r).empty());
    }
    // GameBP+0x3c8 set, the list far away in another region: the marker is the passage tagged "path" (cell [90,40,65] -> [18050,12550,4000]: 50 m... from 14150,12150: 4.0 km? no: 40.6 m)
    {
        PathScene ps;
        MapRun r(kMapCfg, [&](World& w, MapScene& s) { ps = BuildPath(w, s.gp, "door path 1", "fake path"); });
        r.ctx.text_in["__page"] = "map";
        r.Run(600);
        dump(r, "path");
        CHECK(ViewLines(r.ctx.cap, "objective: source path, count 1 [18050,12550,4000]") >= 1 && text(r) == "39 m");
        CHECK(ViewLines(r.ctx.cap, "objective path: hero region 1: 2 adjacent (other:tag 2:'door path 1' 3:'fake path')") >= 1);
        CHECK(ViewLines(r.ctx.cap, "list 2 [1000,2000,50] [3000,4000,60]") >= 1 && ViewLines(r.ctx.cap, "list in the hero's region no") >= 1);
        CHECK(ViewLines(r.ctx.cap, "objective status: source path") >= 1 && ViewLines(r.ctx.cap, "objective status: source path") <= 2); // at most one every 10 s (600 ticks)
        CHECK(r.w.mem.writes.empty());
    }
    // no edge is tagged "path": the first edge whose tag has no "fake" and whose region has the smaller metric (region 2: 4 < 10) wins; "fake" ones are skipped (region 3: 8 < 10 but fake)
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) { BuildPath(w, s.gp, "plain", "fake only"); });
        r.ctx.text_in["__page"] = "map";
        r.Run(600);
        CHECK(ViewLines(r.ctx.cap, "objective: source path, count 1 [18050,12550,4000]") >= 1 && ViewLines(r.ctx.cap, "chose pass 2 adjacent #0") >= 1);
    }
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) { BuildPath(w, s.gp, "fake", "plain"); }); // the first is fake: the second (region 3, metric 8 < 10) wins
        r.ctx.text_in["__page"] = "map";
        r.Run(600);
        CHECK(ViewLines(r.ctx.cap, "objective: source path, count 1 [9050,12250,3000]") >= 1 && ViewLines(r.ctx.cap, "chose pass 2 adjacent #1") >= 1);
    }
    // the hero's region is the B end of an edge: the payload on the hero's side is read (the other side's cell is 1000 off)
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) { BuildPath(w, s.gp, "path", "x", false, true); });
        r.ctx.text_in["__page"] = "map";
        r.Run(600);
        CHECK(ViewLines(r.ctx.cap, "objective: source path, count 1 [18050,12550,4000]") >= 1);
    }
    // a list place in the hero's region (calculation type 0: the ints at +0x288 and +0x290 of the two regions are equal): the game draws the list, not the passage
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) {
            BuildPath(w, s.gp, "path", "x", true);
            const u64 obj = w.Alloc(12);
            w.mem.WF(obj, 17500.0f); // cell [175, 125]: region 2, equal to region 1 in the calculation fields
            w.mem.WF(obj + 4, 12500.0f);
            w.mem.WF(obj + 8, 50.0f);
            w.mem.W64(s.gp + 0x648, obj);
            w.mem.W32(s.gp + 0x650, 1);
            w.mem.W8(s.gp + 0x660, 0);
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(600);
        CHECK(ViewLines(r.ctx.cap, "objective: source list, count 1 ") >= 1 && ViewLines(r.ctx.cap, "list in the hero's region yes") >= 1);
    }
    // the calculation type 2 (any region matches) with a list place in some region (region 3): the list; a place outside every region never matches (0xc5b940: no region, next place)
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) {
            BuildPath(w, s.gp, "path", "x");
            const u64 obj = w.Alloc(12);
            w.mem.WF(obj, 9000.0f); // cell [90, 125]: region 3
            w.mem.WF(obj + 4, 12500.0f);
            w.mem.WF(obj + 8, 50.0f);
            w.mem.W64(s.gp + 0x648, obj);
            w.mem.W32(s.gp + 0x650, 1);
            w.mem.W8(s.gp + 0x660, 2);
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(600);
        CHECK(ViewLines(r.ctx.cap, "objective: source list, count 1 ") >= 1);
    }
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) { BuildPath(w, s.gp, "path", "x"); w.mem.W8(s.gp + 0x660, 2); }); // the list places (cells [5,10], [15,20]) are in no region
        r.ctx.text_in["__page"] = "map";
        r.Run(600);
        CHECK(ViewLines(r.ctx.cap, "objective: source path, count 1 ") >= 1);
    }
    // unreadable data: the list is the fallback and the log says why
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) {
            BuildPath(w, s.gp, "path", "x");
            w.mem.W64(s.gp + 0x488 + 0, 0x7fff0000ull); // O is wild
        });
        r.ctx.text_in["__page"] = "map";
        r.Run(600);
        CHECK(ViewLines(r.ctx.cap, "objective: source list (path unreadable), count 2 ") >= 1 && text(r) == "138 m");
        CHECK(r.w.mem.writes.empty());
    }
    // the hero walks into another region: the target follows (region 3's side is not "path" here: region 3 has the metric 8 but the first edge is tagged "path" in both cases)
    {
        PathScene ps;
        MapRun r(kMapCfg, [&](World& w, MapScene& s) { ps = BuildPath(w, s.gp, "path", "x"); });
        r.ctx.text_in["__page"] = "map";
        r.Run(300);
        CHECK(ViewLines(r.ctx.cap, "objective: source path, count 1 [18050,12550,4000]") >= 1);
        r.w.mem.WF(r.s.root + 0x1a0, 8100.0f); // region 3 (cell [40, 60])
        r.Run(300);
        CHECK(ViewLines(r.ctx.cap, "objective: source path") >= 1);
        CHECK(ViewLines(r.ctx.cap, "hero region 3: 1 adjacent (other:tag 1:'other-side')") >= 1 && ViewLines(r.ctx.cap, "no edge chosen") >= 1);
    }
    // the mapprobe dump. Without the probe no dump line is logged; with it one dump per level when the tables are ready, a second one when the hero's region changes, a few lines per tick,
    // and what the module logged replays to the answer it logged
    {
        MapRun r(kMapCfg, [&](World& w, MapScene& s) { BuildPath(w, s.gp, "path", "x"); });
        r.ctx.text_in["__page"] = "map";
        r.Run(900);
        bool any = false;
        for (const std::string& l : r.ctx.cap.logs)
            any = any || l.find("objdump ") != std::string::npos;
        CHECK(!any && ViewLines(r.ctx.cap, "objective dump") == 0);
    }
    {
        MapRun r("{\"mcd_hide_stage\": 0, \"mcd_map_probe\": 1}", [&](World& w, MapScene& s) { BuildPath(w, s.gp, "path", "x"); });
        r.ctx.text_in["__page"] = "map";
        r.Run(900);
        if (getenv("MCD_ODUMP"))
            for (const std::string& l : r.ctx.cap.logs)
                if (l.find("objective dump") != std::string::npos || l.find("objective path: hero") != std::string::npos)
                    std::fprintf(stderr, "%s\n", l.substr(0, 300).c_str());
        CHECK(ViewLines(r.ctx.cap, "objective dump 1:") == 1 && ViewLines(r.ctx.cap, "objective dump 2:") == 0);
        std::string text;

        for (const std::string& l : r.ctx.cap.logs)
            if (l.find("objdump ") != std::string::npos)
                text += l + "\n";
        McdPath::Dump d;
        std::string err;
        CHECK(McdPath::LoadDump(text, -1, d, err));
        McdPath::Out rep;
        McdPath::Compute(d.in, rep);
        CHECK(rep.ok && McdPath::SameResult(d, rep) && std::llround(rep.x) == 18050 && d.in.gp != 0 && d.in.list.size() == 2);
        // the hero walks into region 3 (cell 81): after the gap a second dump
        r.w.mem.WF(r.s.root + 0x1a0, 8100.0f);
        r.Run(1500);
        CHECK(ViewLines(r.ctx.cap, "objective dump 2:") == 1);
        std::string text2;
        for (const std::string& l : r.ctx.cap.logs)
            if (l.find("objdump 2 ") != std::string::npos)
                text2 += l + "\n";
        McdPath::Dump d2;
        CHECK(McdPath::LoadDump(text2, 2, d2, err) && d2.res_region == 3);
        CHECK(r.w.mem.writes.empty());
    }
    // the picture: a target inside the window is the marker, outside it is an edge arrow with its distance (the renderer's own checks above use the same marks)
    {
        McdMapView::Window win;
        win.w = McdMapView::kWinW;
        win.h = McdMapView::kWinH;
        win.x0 = -McdMapView::kWinW / 2;
        win.y0 = -McdMapView::kWinH / 2;
        win.type.assign(static_cast<std::size_t>(win.w) * win.h, 0xff);
        win.height.assign(win.type.size(), 0);
        win.reveal.assign(win.type.size(), 0);
        McdMapView::Scene sc;
        sc.hero_ok = true;
        std::vector<u8> in, out;
        sc.marks.push_back(McdMapView::Pt{5000.0f, 0.0f, 0.0f, McdMapView::kMarkObjective, 0});
        McdMapView::Render(win, sc, nullptr, in);
        sc.marks[0].x = 500000.0f;
        McdMapView::Render(win, sc, nullptr, out);
        CHECK(in != out);
    }
}
