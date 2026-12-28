// Compile the native callback implementation into this host-only test translation unit.
#include "0100606026F12000.cpp"
#include <cassert>
#include <set>

// ---- The gates per state ----
// What the module publishes in each representative state, from its own Sample: ffr_manifest_test.py runs
// `dsmod-ffr-test gates` and checks the manifest's tap areas against them, state by state.
namespace {
struct GateHost {
    EdenDsmodHostApi api{};
    std::map<std::string, int64_t> ints;
    std::map<std::string, std::string> texts;
    std::set<std::string> floats;
    int64_t turn_view = 0, hide_quests = 0, hide_interactive = 0;
    std::map<std::string, int64_t> flags;  // any other persisted flag, by name
    std::map<std::string, double> values;  // the host's own values the module reads (a map view's centre and scale), by name

    GateHost() {
        api.userdata = this;
        api.publish_i64 = [](void* p, const char* k, int64_t v) { static_cast<GateHost*>(p)->ints[k] = v; };
        api.publish_f64 = [](void* p, const char* k, double) { static_cast<GateHost*>(p)->floats.insert(k); };
        api.publish_text = [](void* p, const char* k, const char* v) { static_cast<GateHost*>(p)->texts[k] = v; };
        api.read_memory = [](void*, uint64_t, void*, size_t) -> EdenDsmodBool { return EDEN_DSMOD_FALSE; };
        api.get_f64 = [](void* p, const char* k, double fallback) -> double {
            const auto* h = static_cast<GateHost*>(p);
            const auto it = h->values.find(k);
            return it == h->values.end() ? fallback : it->second;
        };
        api.get_i64 = [](void* p, const char* k, int64_t fallback) -> int64_t {
            const auto* h = static_cast<GateHost*>(p);
            if (std::strcmp(k, "@flag:ffr.hide_quests") == 0) return h->hide_quests;
            if (std::strcmp(k, "@flag:ffr.hide_interactive") == 0) return h->hide_interactive;
            if (std::strncmp(k, "@flag:", 6) == 0 && h->flags.count(k + 6)) return h->flags.at(k + 6);
            return std::strcmp(k, "@flag:ffr.turn_view") == 0 ? h->turn_view : fallback;
        };
    }
};

// Everything one sample publishes, with the map's two switches as given (on: that group hidden)
GateHost Published(Instance& in, int64_t hide_quests = 0, int64_t hide_interactive = 0) {
    GateHost h;
    h.hide_quests = hide_quests, h.hide_interactive = hide_interactive;
    in.ticks = 1;
    Sample(&in, &h.api);
    return h;
}

// The same with the world map's view as the host drew it: its centre and px per map unit
GateHost Viewed(Instance& in, double cx, double cy, double ppw, int64_t hide_quests = 0, int64_t hide_interactive = 0) {
    GateHost h;
    h.hide_quests = hide_quests, h.hide_interactive = hide_interactive;
    h.values["@map_view_cx:ffr_world"] = cx, h.values["@map_view_cy:ffr_world"] = cy, h.values["@map_view_ppw:ffr_world"] = ppw;
    in.ticks = 1;
    Sample(&in, &h.api);
    return h;
}

std::map<std::string, int64_t> Gates(Instance& in, int64_t turn_view = 0) {
    GateHost h;
    h.turn_view = turn_view;
    in.ticks = 1;  // (not a full read: the state set here is published as it is)
    Sample(&in, &h.api);
    return h.ints;
}

ffr::GameState Loaded() {
    ffr::GameState s;
    s.in_game = s.save_ok = true;
    s.party = {1001};
    ffr::UnitState u;
    u.id = 1001, u.hp = 100;
    s.units.push_back(u);
    return s;
}

// a town with the world behind it (the scope switch), or the world map itself; a place card open or not
void MapState(Instance& in, bool world, bool world_view, int card) {
    in.state = Loaded();
    auto& m = in.state.map;
    m.valid = true, m.world = world, m.map_id = world ? 1000 : 2010;
    const ffr::Island island{1, "FFRS/Content/UI/Textures/MapCapture/Wld/Wld_1.uasset", 0, 0, 500, 500};
    (world ? m.islands : m.world_islands) = {island};
    if (!world) m.texture = "town", m.bw = m.bh = 100;
    ffr::Landmark place;
    place.map_id = 3000, place.visited = true;
    m.landmarks = {place};
    in.frame = Frame(m), in.wframe = WorldFrame(m);
    in.view.tab = ffr::kTabMap, in.view.map_ok = true;
    in.world_view = world_view, in.card = card;
    in.hud.known = in.hud.field = true;  // (the game's minimap switch: its tap is open in the field)
}

void Battle(Instance& in, bool won) {
    in.state = Loaded();
    in.state.in_battle = true;
    ffr::BattleUnit foe;
    foe.id = 40, foe.enemy = true, foe.hp = foe.max_hp = 100, foe.unit = 1;
    in.state.battle = {foe};
    in.state.result.showing = won;
    if (won) in.state.result.units = {{1001, 10, 20, 1, 1, 0, false}};
    in.view.tab = ffr::kTabBattle;
}
}  // namespace


// ---- The start-up ----
// A host may create the module before the game's first instruction (Eden Duo): the engine's name pool and object array are empty
// then, and the reader has to come up by itself once they are filled.
namespace {
struct BootHost {
    EdenDsmodHostApi api{};
    std::map<uint64_t, uint8_t> mem;  // main's data as it stands: bytes never written read as 0
    std::vector<std::string> logs;

    BootHost() {
        api.userdata = this;
        api.main_base = 0x80000000;
        for (int i = 0; i < 16; ++i) api.build_id[i] = uint8_t(std::stoul(std::string(kBuildHex + 2 * i, 2), nullptr, 16));
        api.publish_i64 = [](void*, const char*, int64_t) {};
        api.publish_f64 = [](void*, const char*, double) {};
        api.publish_text = [](void*, const char*, const char*) {};
        api.get_f64 = [](void*, const char*, double fallback) { return fallback; };
        api.get_i64 = [](void*, const char*, int64_t fallback) { return fallback; };
        api.log = [](void* p, uint32_t, const char* m) { static_cast<BootHost*>(p)->logs.push_back(m); };
        api.read_memory = [](void* p, uint64_t at, void* out, size_t n) -> EdenDsmodBool {
            const auto& m = static_cast<BootHost*>(p)->mem;
            for (size_t i = 0; i < n; ++i) {
                const auto it = m.find(at + i);
                static_cast<uint8_t*>(out)[i] = it == m.end() ? 0 : it->second;
            }
            return EDEN_DSMOD_TRUE;
        };
    }
    void Put(uint64_t at, uint64_t v, int n) {
        for (int i = 0; i < n; ++i) mem[at + uint64_t(i)] = uint8_t(v >> (8 * i));
    }
    void FillNames() {
        constexpr uint64_t kPool = 0x90000000;
        Put(api.main_base + 0x7c54978, kPool, 8);
        Put(kPool, 4 << 6, 2);
        for (int i = 0; i < 4; ++i) Put(kPool + 2 + uint64_t(i), uint8_t("None"[i]), 1);
    }
    void FillObjects() {
        Put(api.main_base + 0x7c8e6a0 + 16, 0x10000, 4);
        Put(api.main_base + 0x7c8e6a0 + 20, 1001, 4);
    }
    void FullRead(Instance* in) {  // up to and with the next full read
        do Sample(in, &api);
        while (in->ticks % 6 != 1);
    }
    long Logged(const char* m) const { return std::count(logs.begin(), logs.end(), std::string("ffr: ") + m); }
};

void StartChecks() {
    {  // created before the game runs: not ready, not "unsupported", and ready once the engine is up
        BootHost h;
        auto* in = static_cast<Instance*>(Create(&h.api, "{}"));
        assert(!in->reader_ok && in->build_ok);
        h.FullRead(in);
        assert(!in->reader_ok && in->state.status == "waiting for the game");
        h.FillNames();  // the names come first, the objects later
        h.FullRead(in);
        assert(!in->reader_ok && in->reader_why == "object array did not validate");
        h.FillObjects();
        h.FullRead(in);
        assert(in->reader_ok && in->reader.Name(0) == "None");
        h.FullRead(in);
        assert(h.Logged("reader ready") == 1 && h.Logged("reader: waiting for the game to start") == 1);
        Destroy(in);
    }
    {  // created once the game runs (Peanuts Native): ready at once
        BootHost h;
        h.FillNames(), h.FillObjects();
        auto* in = static_cast<Instance*>(Create(&h.api, "{}"));
        assert(in->reader_ok && h.Logged("reader ready") == 1 && h.logs.size() == 1);
        Destroy(in);
    }
    {  // the check never passes: said once in the log after a while, and still tried
        BootHost h;
        auto* in = static_cast<Instance*>(Create(&h.api, "{}"));
        in->reader_since_ms = NowMs() - kReaderWarnMs;
        h.FullRead(in), h.FullRead(in);
        assert(h.Logged("reader: name pool did not validate (still trying)") == 1);
        Destroy(in);
    }
    {  // another game version stays refused, whatever its memory holds
        BootHost h;
        h.api.build_id[0] ^= 1;
        h.FillNames(), h.FillObjects();
        auto* in = static_cast<Instance*>(Create(&h.api, "{}"));
        h.FullRead(in);
        assert(!in->reader_ok && in->state.status == "Unsupported game version");
        Destroy(in);
    }
}
} // namespace

void SessionChecks() {
    StartChecks();
    ffr::UiState field_ui;
    field_ui.valid = true;
    assert(field_ui.Quiet() && field_ui.Free());

    ffr::UiState shop;
    shop.valid = true;
    shop.input = "UI.Layer.System";
    assert(!shop.Quiet() && !shop.Free());

    ffr::UiState menu_ui = shop;
    menu_ui.main_menu = true;
    assert(menu_ui.Quiet() && !menu_ui.Free());
    menu_ui.event = true;
    assert(!menu_ui.Quiet());

    ffr::MapState map;
    map.valid = true;
    map.texture = "town";
    map.bw = map.bh = 100;
    map.icons = {{2, 3, 0, "shop"}, {2, 3, 0, "shop"}, {2, 3, 0, "inn"}};
    assert(Frame(map).icons.size() == 2);
    map.icons.clear();
    assert(Frame(map).icons.empty());
    // a dense town: more raw entries than the manifest's markers, many of them the same marker read twice; the frame keeps
    // kMaxIcons distinct ones and every objective
    for (int i = 0; i < 90; ++i) {
        map.icons.push_back({double(i % 10), double(i / 10), 0, "shop"});
        map.icons.push_back({double(i % 10), double(i / 10), 0, "shop"});
    }
    map.goals = {{5, 5, 0, true, false}, {1, 9, 0, false, true}};
    const MapFrame dense = Frame(map);
    assert(int(dense.icons.size()) == kMaxIcons && dense.goal.size() == 2);
    for (size_t i = 0; i < dense.icons.size(); ++i)
        for (size_t j = i + 1; j < dense.icons.size(); ++j)
            assert(dense.icons[i].x != dense.icons[j].x || dense.icons[i].y != dense.icons[j].y);
    // the people to talk to have their own group (drawn under the icons): a town of 64 icons and 100 people keeps every icon and
    // every person, up to the group's kMaxDots
    map.icons.clear(), map.goals.clear();
    for (int i = 0; i < kMaxIcons; ++i) map.icons.push_back({double(i % 10), double(i / 10), 0, "shop"});
    for (int i = 0; i < 100; ++i) map.icons.push_back({double(i % 10) + .5, double(i / 10) + .5, 0, ffr::kDotIcon});
    const MapFrame people = Frame(map);
    assert(int(people.icons.size()) == kMaxIcons && people.dots.size() == 100 && kMaxDots >= 100);
    assert(std::none_of(people.icons.begin(), people.icons.end(), [](const MapFrame::Pin& p) { return p.src == "module:ffr:dot"; }));
    assert(std::all_of(people.dots.begin(), people.dots.end(), [](const MapFrame::Pin& p) { return p.src == "module:ffr:dot"; }));
    for (int i = 100; i < kMaxDots + 10; ++i) map.icons.push_back({double(i % 10) + .5, double(i / 10) + .5, 0, ffr::kDotIcon});
    assert(int(Frame(map).dots.size()) == kMaxDots && int(Frame(map).icons.size()) == kMaxIcons);  // (past the group: the rest wait)
    map.icons.clear(), map.goals.clear();
    map.valid = false;
    assert(Frame(map).mode == 0);
    Instance in;
    EdenDsmodHostApi host{};
    int power[] = {1, 0, 1};
    host.userdata = power;
    host.get_i64 = [](void* ctx, const char* key, int64_t fallback) -> int64_t {
        auto* b = static_cast<int*>(ctx);
        if (std::strcmp(key, "@device.battery_present") == 0) return b[0];
        if (std::strcmp(key, "@device.battery_pct") == 0) return b[1];
        if (std::strcmp(key, "@device.charging") == 0) return b[2];
        return fallback;
    };
    std::tm late{};
    late.tm_year = 125; late.tm_mon = 0; late.tm_mday = 5;
    late.tm_hour = 23; late.tm_min = 59; late.tm_isdst = -1;
    const auto midnight = std::mktime(&late) + 60;
    ffr::GameState device;
    UpdateHeader(&in, &host, midnight - 1, device);
    assert(device.clock_minute == 1439 && device.battery_pct == 0 && device.charging);
    const auto previous = device.Hash();
    UpdateHeader(&in, &host, midnight, device);
    assert(device.clock_minute == 0 && previous != device.Hash());
    const auto same = device.Hash();
    UpdateHeader(&in, &host, midnight + 45, device);
    assert(same == device.Hash());
    power[1] = 100;
    UpdateHeader(&in, &host, midnight, device);
    assert(device.battery_pct == 100);
    power[0] = 0;
    UpdateHeader(&in, &host, midnight, device);
    assert(device.battery_pct == -1 && !device.charging);
    ffr::GameState game;
    game.in_game = game.save_ok = true;
    game.play_time = 120;
    in.view.tab = ffr::kTabParty;
    in.view.member = 2;
    ffr::TalkState talk{true, true, {{"A","first"}, {"","second"}}};
    StepTalk(&in, talk, game);
    assert(in.view.tab == ffr::kTabDialog);
    assert(in.talk.seen.size() == 2);
    in.state = {};
    talk.active = false;
    StepTalk(&in, talk, game);
    assert(in.talk.seen.size() == 2);
    talk.active = true;
    StepTalk(&in, talk, game);
    OnAction(&in, "tab", ffr::kTabDialog);
    in.talk.off_ms = NowMs() - 1000;
    talk.active = false;
    StepTalk(&in, talk, game);
    assert(in.view.tab == ffr::kTabDialog && game.dialog.size() == 2);
    in.state = game;
    game.play_time = 3;
    talk.valid = false;
    StepTalk(&in, talk, game);
    assert(in.talk.seen.empty());
    talk.valid = true;
    StepTalk(&in, talk, game);
    assert(in.talk.seen.empty());
    talk.backlog.push_back({"A","new game"});
    StepTalk(&in, talk, game);
    assert(in.talk.seen.size() == 1 && in.talk.seen.front().text == "new game");

    // automatic Logs: a cut between shots keeps it, the scene's end restores the tab and member
    Instance scene;
    scene.view.tab = ffr::kTabParty;
    scene.view.member = 2;
    game.play_time = 120;
    talk = {true, true, {{"A", "line"}}};
    scene.view.dialog_first = 3;
    StepTalk(&scene, talk, game);
    assert(scene.view.tab == ffr::kTabDialog && scene.talk.automatic && scene.view.dialog_first == -1 && scene.dialog_reset == 1);
    talk.active = false;
    StepTalk(&scene, talk, game);
    assert(scene.view.tab == ffr::kTabDialog);
    scene.talk.off_ms = NowMs() - 1000;
    StepTalk(&scene, talk, game);
    assert(scene.view.tab == ffr::kTabParty && scene.view.member == 2);

    // another save object: a new history only after the load menu was seen
    Instance saves;
    game.save_object = 0x100;
    talk = {true, false, {{"A", "kept"}}};
    StepTalk(&saves, talk, game);
    game.save_object = 0x200;
    StepTalk(&saves, talk, game);
    assert(saves.talk.seen.size() == 1);
    talk.load_menu = true;
    StepTalk(&saves, talk, game);
    talk.load_menu = false;
    game.save_object = 0x300;
    game.play_time = 500;
    StepTalk(&saves, talk, game);
    assert(saves.talk.seen.empty() && saves.view.tab == ffr::kTabMap);  // the old backlog seeds the window, not the log
    talk.backlog.push_back({"B", "other save"});
    StepTalk(&saves, talk, game);
    assert(saves.talk.seen.size() == 1 && saves.talk.seen.front().text == "other save");

    // the title page (no game loaded, no game files): rows of one color each, no logo; then a game, then the title again
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    auto plain_rows = [](const ffr::Canvas& c) {
        const auto& px = c.pixels();
        for (int y = 0; y < ffr::kH; ++y)
            for (int x = 1; x < ffr::kW; ++x)
                if (std::memcmp(&px[(size_t(y) * ffr::kW + size_t(x)) * 4], &px[size_t(y) * ffr::kW * 4], 4) != 0) return false;
        return true;
    };
    ffr::GameState title, loaded;
    loaded.in_game = loaded.save_ok = true;
    ffr::Canvas c(ffr::kW, ffr::kH);
    ffr::ComposePage(c, title, ffr::View{}, art);
    assert(plain_rows(c));
    loaded.in_game = true, loaded.save_ok = false;  // booting into a game: still not loaded
    ffr::ComposePage(c, loaded, ffr::View{}, art);
    assert(plain_rows(c));
    loaded.save_ok = true;
    assert(title.Hash() != loaded.Hash());  // loading a game and going back to the title both draw a new page
    ffr::ComposePage(c, title, ffr::View{}, art);
    assert(plain_rows(c));

    // the second Party page reaches the reserve members and keeps their detail selection
    Instance roster;
    roster.view.tab = ffr::kTabParty;
    roster.state.save_ok = true;
    for (int id = 1001; id <= 1006; ++id) {
        ffr::UnitState member;
        member.id = id;
        roster.state.units.push_back(member);
    }
    const auto first_page = ViewKey(roster.view);
    assert(OnAction(&roster, "party_page", 1) == EDEN_DSMOD_TRUE);
    assert(roster.view.party_page == 1 && ViewKey(roster.view) != first_page);
    assert(OnAction(&roster, "party_page", 1) == EDEN_DSMOD_FALSE);
    assert(OnAction(&roster, "member", 2) == EDEN_DSMOD_FALSE);
    assert(OnAction(&roster, "member", 1) == EDEN_DSMOD_TRUE && roster.view.member == 5);
    assert(OnAction(&roster, "back", 0) == EDEN_DSMOD_TRUE && roster.view.party_page == 1);
    assert(OnAction(&roster, "party_page", -1) == EDEN_DSMOD_TRUE && roster.view.party_page == 0);

    // a quest giver (a side quest not taken yet) gets the game's NoOrderStory icon, where its marker stands, and no "!" of our own
    ffr::MapState town;
    town.valid = true;
    town.texture = "Test";
    town.bw = town.bh = 100;
    town.goals = {{0, 0, 0, false, false, false, true}};
    const auto frame = Frame(town);
    assert(frame.goal.size() == 1 && frame.goal[0].src == "module:ffr:goal:avail" && frame.goal[0].cls == 3);
    Instance pictures;
    const EdenDsmodImageSink drop = [](void*, uint32_t, uint32_t, const uint8_t*, size_t) {};
    assert(MapPicture(&pictures, "goal:avail", nullptr, drop) && !MapPicture(&pictures, "goal:available", nullptr, drop));
    // the map's pickups and places' contents: each picture made (the pins, the cards, the Inside row, list panel and rows)
    for (const char* key : {"pickup:I0:1", "pickup:S3:19", "loot:IC:1:0:1:Potion", "loot:R?:0:2:1:Elixir", "lm:t0t:3", "lm:u1s:c",
                            "inside:0:S1/3,C?/4,V0/1=Name T", "inside:1:P?/1", "inp:1:3:7:-:Kolobos Ruins", "inp:0:0:2:h1|r0.-1|r1.1:Grandport", "inh:Section 2", "inr:0:-1", "inr:0:1"})
        assert(MapPicture(&pictures, key, nullptr, drop));
    assert(!MapPicture(&pictures, "pickup:Z0:1", nullptr, drop) && !MapPicture(&pictures, "inr:99999:0", nullptr, drop));

    // the objectives drawn at 54 px instead of 72 (the manifest): the altitude arrow in an objective's picture grows by 1/0.75 so that
    // it keeps its size on screen; a minimap icon's arrow stays as it was
    town.goals[0].z = town.pz + 601;  // (above the game's SameRange, 600)
    assert(Frame(town).goal[0].src == "module:ffr:alt:u:goal:avail");
    struct Pic { uint32_t w = 0, h = 0; std::vector<uint8_t> px; };
    const EdenDsmodImageSink keep = [](void* r, uint32_t w, uint32_t h, const uint8_t* d, size_t n) {
        auto* p = static_cast<Pic*>(r);
        p->w = w, p->h = h, p->px.assign(d, d + n);
    };
    auto arrow_share = [&](const std::string& key) {  // the share of the picture's width the arrow covers
        Pic base, up;
        assert(MapPicture(&pictures, key, &base, keep) && MapPicture(&pictures, "alt:u:" + key, &up, keep) && base.w == up.w);
        int lo = int(up.w), hi = -1;
        for (size_t i = 0; i < up.px.size(); i += 4) {
            if (!std::memcmp(&up.px[i], &base.px[i], 4)) continue;
            const int x = int(i / 4 % up.w);
            lo = std::min(lo, x), hi = std::max(hi, x);
        }
        return double(hi - lo + 1) / up.w;
    };
    const double goal_arrow = arrow_share("goal:avail"), icon_arrow = arrow_share("dot");
    assert(std::abs(goal_arrow * 54 - 0.46 * 72) < 2 && std::abs(icon_arrow - 0.46) < 0.03);

    // the Bestiary's sort: the selector cycles it, the list follows at once (in its groups), the choice stays with the enemy's id,
    // the scroll goes back to the top, and the sort is kept when another game starts (for the launch)
    Instance dex;
    dex.view.tab = ffr::kTabBestiary;
    for (int id : {30, 10, 20}) {
        ffr::BestiaryEntry e{id};
        e.level = 40 - id;  // 30: 10, 10: 30, 20: 20
        dex.dex.entries.push_back(e);
    }
    dex.state.bestiary = dex.dex.entries;
    dex.view.dex_sel = 10;
    auto order = [&] { std::vector<int> o; for (auto& e : dex.state.bestiary) o.push_back(e.id); return o; };
    const auto unsorted = ViewKey(dex.view);
    // (a tab per sort: a tap applies its sort; the one shown, or one that is not, does nothing)
    assert(OnAction(&dex, "dsort", ffr::kDexByName) == EDEN_DSMOD_TRUE && dex.view.dex_sort == ffr::kDexByName);
    assert(ViewKey(dex.view) != unsorted && dex.view.dex_sel == 10 && dex.dex_reset == 1);  // (the list back at its top)
    // the shown tab again: the other way round (its arrow turns), the list from its top again; once more: back
    const auto name_up = ViewKey(dex.view);
    assert(OnAction(&dex, "dsort", ffr::kDexByName) == EDEN_DSMOD_TRUE && dex.view.dex_reverse && dex.dex_reset == 2);
    assert(ViewKey(dex.view) != name_up && dex.view.dex_sel == 10);
    assert(OnAction(&dex, "dsort", ffr::kDexByName) == EDEN_DSMOD_TRUE && !dex.view.dex_reverse && ViewKey(dex.view) == name_up);
    assert(OnAction(&dex, "dsort", ffr::kDexSortCount) == EDEN_DSMOD_FALSE);
    assert(OnAction(&dex, "dsort", ffr::kDexByLevel) == EDEN_DSMOD_TRUE && dex.view.dex_sort == ffr::kDexByLevel);
    assert((order() == std::vector<int>{30, 20, 10}) && dex.view.dex_sel == 10);
    assert(OnAction(&dex, "dsort", ffr::kDexByLevel) == EDEN_DSMOD_TRUE && dex.view.dex_reverse && (order() == std::vector<int>{10, 20, 30}));
    // A, B, then A again: A from its first way
    assert(OnAction(&dex, "dsort", ffr::kDexByName) == EDEN_DSMOD_TRUE && !dex.view.dex_reverse);
    assert(OnAction(&dex, "dsort", ffr::kDexByLevel) == EDEN_DSMOD_TRUE && !dex.view.dex_reverse && (order() == std::vector<int>{30, 20, 10}));
    assert(dex.view.dex_sel == 10);
    assert(OnAction(&dex, "dsort", ffr::kDexByRecent) == EDEN_DSMOD_TRUE);
    assert(dex.view.dex_sort == ffr::kDexByRecent && (order() == std::vector<int>{30, 10, 20}));
    // a tap on the header folds its group (the choice stays), again unfolds it; off the Bestiary, the tabs do nothing
    const auto unfolded = ViewKey(dex.view);
    assert(OnAction(&dex, "drow", 0) == EDEN_DSMOD_TRUE && dex.view.dex_folded == std::vector<int>{0} && dex.view.dex_sel == 10);
    assert(ViewKey(dex.view) != unfolded && ffr::DexList(dex.state, dex.view).size() == 1);
    assert(OnAction(&dex, "drow", 0) == EDEN_DSMOD_TRUE && dex.view.dex_folded.empty());
    dex.view.tab = ffr::kTabParty;
    assert(OnAction(&dex, "dsort", ffr::kDexByWins) == EDEN_DSMOD_FALSE && dex.view.dex_sort == ffr::kDexByRecent);
    dex.view.dex_sort = ffr::kDexByWins;
    ffr::GameState again;
    again.in_game = again.save_ok = true, again.play_time = 120;
    ffr::TalkState quiet{true, false, {}};
    StepTalk(&dex, quiet, again);
    again.play_time = 3;  // (an earlier play time: another game)
    StepTalk(&dex, quiet, again);
    assert(dex.dex.entries.empty() && dex.view.tab == ffr::kTabMap && dex.view.dex_sort == ffr::kDexByWins);

    // the map's drawers: a handle only with something in it, toggled on the Map tab, the panel's gate and a new page key; a monster
    // tapped in it opens the Bestiary on that monster, its row in view
    Instance maps;
    MapState(maps, false, false, -1);
    assert(Gates(maps)["ffr.map.dm"] == 0 && OnAction(&maps, "drawer", 0) == EDEN_DSMOD_FALSE);  // (nothing met here)
    ffr::BestiaryEntry goblin{5}, bat{6}, crab{9};
    goblin.locations = {{2010, "Kol"}}, bat.locations = {{2010, "Kol"}}, crab.locations = {{1000, ""}};
    goblin.drops.item[0] = 101, goblin.drops.rate[0] = 25;
    for (int id : {20, 21, 22, 23, 24, 25, 26, 27, 28, 29}) maps.state.bestiary.push_back(ffr::BestiaryEntry{id});  // (others, elsewhere)
    maps.state.bestiary.insert(maps.state.bestiary.end(), {goblin, bat, crab});
    // (the goblin's items show once it is scanned: before, no loot drawer)
    assert(Gates(maps)["ffr.map.dm"] == 1 && Gates(maps)["ffr.map.dl"] == 0);
    maps.state.records_ok = true, maps.state.records[5].analyzed = true;
    auto gates = Gates(maps);
    assert(gates["ffr.map.dm"] == 1 && gates["ffr.map.dm_open"] == 0 && gates["ffr.map.dl"] == 1 && gates["ffr.map.dl_open"] == 0);
    const auto closed = ViewKey(maps.view);
    assert(OnAction(&maps, "drawer", 0) == EDEN_DSMOD_TRUE && maps.view.drawer_monsters && ViewKey(maps.view) != closed);
    const auto monsters = ViewKey(maps.view);
    assert(OnAction(&maps, "drawer", 1) == EDEN_DSMOD_TRUE && maps.view.drawer_loot && ViewKey(maps.view) != monsters);
    gates = Gates(maps);
    assert(gates["ffr.map.dm_open"] == 1 && gates["ffr.map.dl_open"] == 1);
    maps.world_view = true;  // the world seen from the town: its own monsters
    gates = Gates(maps);
    assert(gates["ffr.map.dm"] == 1 && gates["ffr.map.dl"] == 0);
    maps.world_view = false;
    // the rows in the host's own scroll region, a picture each named by its monster (or item); a tap names its row, and the
    // module opens the monster it showed there. A list that fits: the whole panel holds the map's drags
    auto drawn = Published(maps);
    assert(drawn.ints["ffr.map.dm.n"] == 2 && drawn.ints["ffr.map.dm_fit"] == 1 && drawn.ints["ffr.map.dm_more"] == 0);
    assert(drawn.texts["ffr.map.dm.row1"].rfind("module:ffr:dmr:2010:6:", 0) == 0);
    assert(drawn.ints["ffr.map.dl.n"] == 1 && drawn.texts["ffr.map.dl.row0"].rfind("module:ffr:dlr:2010:101:", 0) == 0);
    assert(OnAction(&maps, "mrow", 2) == EDEN_DSMOD_FALSE && OnAction(&maps, "mrow", -1) == EDEN_DSMOD_FALSE);
    assert(OnAction(&maps, "mrow", 1) == EDEN_DSMOD_TRUE && maps.view.tab == ffr::kTabBestiary && maps.view.dex_sel == 6);
    const auto rows = ffr::DexRows(maps.state.bestiary);
    int bat_row = -1;
    for (int i = 0; i < int(rows.size()); ++i) if (!rows[size_t(i)].header && maps.state.bestiary[size_t(rows[size_t(i)].entry)].id == 6) bat_row = i;
    auto jumped = Published(maps);  // (the list scrolls to its row: a reset, then the follow target, held a moment)
    assert(jumped.ints["ffr.dex.follow"] == ffr::DexJumpTarget(rows, bat_row) && jumped.ints["ffr.dex.reset"] == 1);
    assert(Published(maps).ints["ffr.dex.follow"] == ffr::DexJumpTarget(rows, bat_row));
    maps.dex_follow_until = 0;  // (the moment past: the list is the finger's again)
    assert(Published(maps).ints["ffr.dex.follow"] == -1);
    maps.view.tab = ffr::kTabMap;
    OnAction(&maps, "drawer", 0);
    assert(!maps.view.drawer_monsters && OnAction(&maps, "mrow", 1) == EDEN_DSMOD_FALSE);  // (closed: nothing to tap)
    // more than fit: every row in reach, the last too; the header alone holds the map's drags (the region has the rest)
    for (int id = 40; id < 50; ++id) {
        ffr::BestiaryEntry e{id};
        e.locations = {{2010, "Kol"}}, e.drops.item[0] = 200 + id, e.drops.rate[0] = 10;
        maps.state.bestiary.push_back(e);
        maps.state.records[id].analyzed = true;  // (scanned: its items show)
    }
    const int64_t reset_before = Published(maps).ints["ffr.map.drawer_reset"];
    OnAction(&maps, "drawer", 0);
    auto crowded = Published(maps);
    assert(crowded.ints["ffr.map.drawer_reset"] != reset_before);  // (a drawer opened: its list from the top)
    assert(crowded.ints["ffr.map.dm.n"] == 12 && crowded.ints["ffr.map.dm_fit"] == 0 && crowded.ints["ffr.map.dm_more"] == 1);
    assert(crowded.ints["ffr.map.dl.n"] == 11 && crowded.texts["ffr.map.dl.row10"].rfind("module:ffr:dlr:2010:249:", 0) == 0);
    assert(crowded.texts["ffr.map.dm.row11"].rfind("module:ffr:dmr:2010:49:", 0) == 0);
    const EdenDsmodImageSink row = [](void*, uint32_t w, uint32_t h, const uint8_t*, size_t) { assert(w == uint32_t(ffr::kDrawerRowW) && h == uint32_t(ffr::kDrawerRowH)); };
    assert(MapPicture(&maps, crowded.texts["ffr.map.dm.row11"].substr(std::strlen(kKeys)), nullptr, row));
    assert(MapPicture(&maps, crowded.texts["ffr.map.dl.row10"].substr(std::strlen(kKeys)), nullptr, row));
    assert(!MapPicture(&maps, "dmr:2010:77:1", nullptr, row) && !MapPicture(&maps, "dlr:2010:999:1", nullptr, row));  // (none here)
    assert(OnAction(&maps, "mrow", 11) == EDEN_DSMOD_TRUE && maps.view.dex_sel == 49);
    // a newcomer first in the list after the rows showed: the tap opens the monster that row showed
    maps.view.tab = ffr::kTabMap;
    Published(maps);
    ffr::BestiaryEntry newcomer{60};
    newcomer.locations = {{2010, "Kol"}};
    maps.state.bestiary.insert(maps.state.bestiary.begin(), newcomer);
    assert(OnAction(&maps, "mrow", 0) == EDEN_DSMOD_TRUE && maps.view.dex_sel == 5);
    // another map shown: its list from the top; another tab: no row to tap
    maps.view.tab = ffr::kTabMap;
    const int64_t here_reset = Published(maps).ints["ffr.map.drawer_reset"];
    maps.world_view = true;
    assert(Published(maps).ints["ffr.map.drawer_reset"] != here_reset);
    maps.world_view = false;
    Published(maps);
    maps.view.tab = ffr::kTabItems;
    assert(OnAction(&maps, "mrow", 0) == EDEN_DSMOD_FALSE);

    // the map's two switches (on: hidden). Quests: the objectives and quest givers (their altitude arrows with them) and the edge
    // arrows. Interactive: the minimap's icons, the people's dots, the world's pins and their names, its other spots and its circles.
    // Both on: the player and the land alone. Each switch's picture says it, and the page key follows each switch
    auto groups = [](const GateHost& h) {  // the marker groups published
        std::set<std::string> out;
        for (const auto& [k, v] : h.texts) {
            const size_t dot = k.find_first_of("0123456789", 8);
            if (k.rfind("ffr.map.", 0) == 0 && dot != std::string::npos && k.size() > 4 && k.compare(k.size() - 4, 4, ".src") == 0)
                out.insert(k.substr(8, dot - 8));
        }
        return out;
    };
    using Groups = std::set<std::string>;
    Instance marked;
    MapState(marked, false, false, -1);
    marked.state.map.icons = {{1, 1, 0, "ICON_MAP_L_Shop"}, {2, 2, 0, ffr::kDotIcon}};
    marked.state.map.goals = {{1, 2, 0, true, false}};
    marked.frame = Frame(marked.state.map);
    marked.have_live = true, marked.live.px = 3, marked.live.py = 4;  // (the player, known)
    auto on = Published(marked, 0, 0);
    assert(groups(on) == Groups({"icon", "dot", "goal"}) && !on.texts.count("ffr.map.icon1.src") && on.texts["ffr.map.dot0.src"] == "module:ffr:dot");
    assert(on.ints["ffr.map.toggles"] == 1 && !marked.view.hide_quests && !marked.view.hide_interactive);
    // each switch lit while its group shows (tog:<q|i>:<shown>), with the persisted flags as they were left (on: hidden)
    assert(on.texts["ffr.map.hide_quests_src"] == "module:ffr:tog:q:1" && on.texts["ffr.map.hide_interactive_src"] == "module:ffr:tog:i:1");
    const auto shown = ViewKey(marked.view);
    auto quests = Published(marked, 1, 0);
    assert(groups(quests) == Groups({"icon", "dot"}) && quests.texts["ffr.map.hide_quests_src"] == "module:ffr:tog:q:0");
    assert(quests.texts["ffr.map.hide_interactive_src"] == "module:ffr:tog:i:1");
    const auto quests_key = ViewKey(marked.view);
    auto inter = Published(marked, 0, 1);
    assert(groups(inter) == Groups({"goal"}) && inter.texts["ffr.map.hide_interactive_src"] == "module:ffr:tog:i:0");
    assert(inter.texts["ffr.map.hide_quests_src"] == "module:ffr:tog:q:1");
    const auto inter_key = ViewKey(marked.view);
    auto both = Published(marked, 1, 1);
    assert(groups(both).empty() && both.floats.count("ffr.map.px") && both.floats.count("ffr.map.vx0"));  // the player and the view stay
    assert(both.texts["ffr.map.hide_quests_src"] == "module:ffr:tog:q:0" && both.texts["ffr.map.hide_interactive_src"] == "module:ffr:tog:i:0");
    assert(std::includes(on.floats.begin(), on.floats.end(), both.floats.begin(), both.floats.end()));
    assert(std::set<uint64_t>({shown, quests_key, inter_key, ViewKey(marked.view)}).size() == 4);
    Instance world;
    MapState(world, true, false, -1);
    world.state.map.goals = {{100, 100, 0, true, false}};
    world.state.map.dwellings = {{120, 120, "ICON_MAP_L_Beast"}};
    world.state.map.areas = {{120, 120, 200}};
    world.frame = Frame(world.state.map);
    on = Viewed(world, 2048, 2048, 0.2);
    assert(groups(on) == Groups({"wt", "lm", "lmn", "tag", "esp", "area", "goal"}));
    assert(groups(Viewed(world, 2048, 2048, 0.2, 1, 0)) == Groups({"wt", "lm", "lmn", "tag", "esp", "area"}));
    assert(groups(Viewed(world, 2048, 2048, 0.2, 0, 1)) == Groups({"wt", "goal"}));
    assert(groups(Viewed(world, 2048, 2048, 0.2, 1, 1)) == Groups({"wt"}));

    // The land: tiles at every zoom, whatever the switches. A new level's tiles go over the last complete ones, which leave only
    // once every new tile has been made and asked for a while (kTileSettle), so the land never blinks; a zoom held between two
    // levels keeps the one it has. A landmass the game does not show (Island::shown) is not drawn, and moves nothing.
    {
        auto tiles_of = [](const GateHost& h) {
            std::set<std::string> out;
            for (const auto& [k, v] : h.texts) if (k.rfind("ffr.map.wt", 0) == 0) out.insert(v.substr(std::strlen(kKeys)));
            return out;
        };
        auto level = [](const std::string& key) { int lv = -1; unsigned long long g = 0; std::sscanf(key.c_str(), "wt:%llu:%d", &g, &lv); return lv; };
        auto made = [&](const std::set<std::string>& t) { for (auto& k : t) world.tiles.made.insert(k); };
        const auto far = tiles_of(Viewed(world, 2048, 2048, 0.2));
        assert(!far.empty() && far.size() <= size_t(kTilesPerLv) && level(*far.begin()) == level(*far.rbegin()));
        made(far);
        for (int i = 0; i < kTileSettle; ++i) assert(tiles_of(Viewed(world, 2048, 2048, 0.2)) == far);
        const auto both_levels = tiles_of(Viewed(world, 2048, 2048, 0.8));
        std::set<std::string> near;
        for (auto& k : both_levels) if (level(k) != level(*far.begin())) near.insert(k);
        assert(!near.empty() && near.size() < both_levels.size());  // (the far ones still under the near ones)
        for (int i = 0; i < 3 * kTileSettle; ++i) assert(tiles_of(Viewed(world, 2048, 2048, 0.8)) == both_levels);  // (not made: they stay)
        made(near);
        for (int i = 0; i + 1 < kTileSettle; ++i) assert(tiles_of(Viewed(world, 2048, 2048, 0.8)) == both_levels);  // (made, not yet surely there)
        Viewed(world, 2048, 2048, 0.8);
        assert(tiles_of(Viewed(world, 2048, 2048, 0.8)) == near);
        // around the middle between two levels: no change to and fro
        const double mid = std::pow(2.0, 2.5 + kTileBias) * kTilePx / kWorldN;
        Viewed(world, 2048, 2048, mid * 0.8);
        const int held = world.tile_lv;
        for (double z : {1.03, 0.98, 1.05, 0.97}) Viewed(world, 2048, 2048, mid * z), assert(world.tile_lv == held);
        Viewed(world, 2048, 2048, mid * 1.2);
        assert(world.tile_lv == held + 1);
        ffr::MapState two = world.state.map;
        two.islands.push_back({10, "FFRS/Content/UI/Textures/MapCapture/Wld/Wld_10.uasset", 2000, 0, 500, 500, false});
        const MapFrame hid = Frame(two);
        two.islands[1].shown = true;
        const MapFrame all = Frame(two);
        assert(hid.mode == 2 && hid.isl_boxes.size() == 1 && all.isl_boxes.size() == 2 && hid.isl_sig != all.isl_sig);
        assert(hid.k == all.k && hid.ox == all.ox && hid.oy == all.oy);  // (the pins stay where they were as one appears)
        for (auto& is : two.islands) is.shown = false;
        assert(Frame(two).mode == 2 && Frame(two).isl_boxes.empty());
    }

    // Spoilers: a place of the game's catalog it does not show yet stays off the map, card included, until the player turns
    // Places on; then it shows in lavender, its card saying it is not found yet, with the game's danger level. Turned off again:
    // gone, its card with it. The Spoilers panel opens over the map, the drawers making way.
    Instance spoil;
    MapState(spoil, true, false, -1);
    ffr::Landmark hidden;
    hidden.key = 10003, hidden.map_id = 3040, hidden.known = false, hidden.x = 200, hidden.y = 200, hidden.danger = 7, hidden.name = "Kolobos Ruins";
    spoil.state.map.landmarks.push_back(hidden);
    spoil.frame = Frame(spoil.state.map);
    auto sp_places = [](const GateHost& h) {  // the places' pins published (not their name tags)
        std::vector<std::string> out;
        for (const auto& [k, v] : h.texts)
            if (k.rfind("ffr.map.lm", 0) == 0 && k.rfind("ffr.map.lmn", 0) != 0 && k.size() > 4 && k.compare(k.size() - 4, 4, ".src") == 0) out.push_back(v);
        return out;
    };
    auto sp_with = [&](Instance& in, int64_t places_on) {
        GateHost h;
        h.flags["ffr.reveal_places"] = places_on;
        // the world map's view as the host drew it: so wide that every place is in it
        h.values["@map_view_cx:ffr_world"] = 2048, h.values["@map_view_cy:ffr_world"] = 2048, h.values["@map_view_ppw:ffr_world"] = 1e-4;
        in.ticks = 1;
        Sample(&in, &h.api);
        return h;
    };
    auto sp_quiet = sp_with(spoil, 0);
    assert(sp_places(sp_quiet).size() == 1 && spoil.reveal == 0 && sp_quiet.texts["ffr.map.spoil_src"] == "module:ffr:tog:s:0");
    spoil.card = 3040;
    assert(sp_with(spoil, 0).ints["ffr.map.card"] == 0);  // (no card for a place not shown)
    auto sp_shown = sp_with(spoil, 1);
    assert(spoil.reveal == kRevealPlaces && sp_places(sp_shown).size() == 2 && sp_shown.texts["ffr.map.lm1.src"] == "module:ffr:lm:u0t");
    assert(sp_shown.texts["ffr.map.tag1.src"] == "module:ffr:lms:u:Kolobos Ruins" && sp_shown.texts["ffr.map.spoil_src"] == "module:ffr:tog:s:1");
    assert(sp_shown.ints["ffr.map.card"] == 1 && sp_shown.ints["ffr.map.card_go"] == 0);
    assert(sp_shown.texts["ffr.map.card_src"] == "module:ffr:card:U:Place:7:Kolobos Ruins");
    auto sp_again = sp_with(spoil, 0);
    assert(sp_places(sp_again).size() == 1 && sp_again.ints["ffr.map.card"] == 0);
    spoil.view.drawer_loot = true;
    assert(OnAction(&spoil, "spoil", 0) == EDEN_DSMOD_TRUE && spoil.spoil_open && !spoil.view.drawer_loot);
    auto sp_panel = sp_with(spoil, 1);
    assert(sp_panel.ints["ffr.map.spoil_open"] == 1 && sp_panel.texts["ffr.map.spoil_panel_src"] == "module:ffr:spoil:1");
    assert(OnAction(&spoil, "spoil", 0) == EDEN_DSMOD_TRUE && !spoil.spoil_open);

    // Pickups use their category until collected, then only the Collected items switch. Each keeps its own
    // slot after the places' (lm kMaxMarks + its index), so a tap opens its card; again: closed. A town's chests show on its own
    // capture, their card unsure whether they are collected (the save does not say).
    assert(std::is_sorted(std::begin(ffr::kFloorCollectibles), std::end(ffr::kFloorCollectibles),
                          [](const ffr::FloorCollectible& a, const ffr::FloorCollectible& b) { return a.map_id < b.map_id; }));
    for (const ffr::WorldShardPin& p : ffr::kWorldShardPins) assert(p.floor && p.floor->item.kind == ffr::kTabletShards);
    // (the game's text for these tests: the pickups are named from it, by id)
    auto lt_names = [](Instance& in) {
        auto& t = in.assets.loc;
        t["ST_ConsumablesName\x1f" "ConsumablesName1"] = "Name A", t["ST_ConsumablesName\x1f" "ConsumablesName3"] = "Name B";
        t["ST_ValuableName\x1f" "ValuableName25004"] = "Name S", t["ST_VisionName\x1f" "VisionName13128"] = "Name V", t["ST_VisionName\x1f" "VisionName13108"] = "Name T";
        t["ST_UnitName\x1f" "UnitName299"] = "Name P";
        in.assets.ready = true;
    };
    Instance loot;
    {  // a pickup's name: nothing while the text is not read, then the item's, the unit's, the gil's, or an item's or gil's
        const ffr::Collectible item{0, 0, ffr::kTreasureChests, 1, ffr::LootIcon::Potion}, pot{0, 0, ffr::kMagicPots, -299, ffr::LootIcon::Pot};
        const ffr::Collectible gil{0, 0, ffr::kTreasureChests, 0, ffr::LootIcon::Gil, 1, 0, false, 0, 400}, either{0, 0, ffr::kTreasureChests, 1, ffr::LootIcon::Potion, 1, 0, false, 0, 500};
        assert(LootName(&loot, item).empty() && LootName(&loot, either).empty() && LootName(&loot, gil) == "400 gil");
        lt_names(loot);
        assert(LootName(&loot, item) == "Name A" && LootName(&loot, pot) == "Name P" && LootName(&loot, gil) == "400 gil" && LootName(&loot, either) == "Name A or 500 gil");
        for (const auto& c : ffr::kWorldCollectibles) assert(c.item || c.gil);
        for (const auto& f : ffr::kFloorCollectibles) assert(f.item.item || f.item.gil);
    }
    MapState(loot, true, false, -1);
    auto lt_with = [&](Instance& in, int64_t treasure, int64_t shards, bool collected = false) {
        GateHost h;
        h.flags["ffr.reveal_treasure"] = treasure, h.flags["ffr.reveal_shards"] = shards;
        h.flags["ffr.reveal_collected"] = collected;
        h.values["@map_view_cx:ffr_world"] = 2048, h.values["@map_view_cy:ffr_world"] = 2048, h.values["@map_view_ppw:ffr_world"] = 1e-4;
        in.ticks = 1;
        Sample(&in, &h.api);
        return h;
    };
    auto lt_pins = [](const GateHost& h) {  // the pickups' pins published (lm kMaxMarks and up)
        std::map<int, std::string> out;
        for (const auto& [k, v] : h.texts)
            if (k.rfind("ffr.map.lm", 0) == 0 && k.rfind("ffr.map.lmn", 0) != 0 && std::atoi(k.c_str() + 10) >= kMaxMarks) out[std::atoi(k.c_str() + 10)] = v;
        return out;
    };
    const size_t world_loot = std::size(ffr::kWorldCollectibles);
    assert(loot.frame.loot.size() == world_loot);
    assert(lt_pins(lt_with(loot, 0, 0)).empty());
    auto lt_on = lt_pins(lt_with(loot, 1, 0));
    assert(lt_on.size() == world_loot);
    assert(lt_on[kMaxMarks] == "module:ffr:pickup:I0:1");  // (the first: a Potion on the ground)
    assert(lt_pins(lt_with(loot, 0, 1)).empty());  // (the shards lie inside places: their places hold them)
    loot.state.collected.pickups.set(ffr::kWorldCollectibles[0].save_id);
    assert(lt_pins(lt_with(loot, 0, 0)).empty());
    assert(OnAction(&loot, "mark", kMaxMarks) == EDEN_DSMOD_FALSE);
    const auto remaining = lt_pins(lt_with(loot, 1, 0));
    assert(remaining.size() == world_loot - 1 && !remaining.count(kMaxMarks));
    assert(lt_pins(lt_with(loot, 1, 0, true)).size() == world_loot);
    auto lt_got = lt_pins(lt_with(loot, 0, 0, true));
    assert(lt_got.size() == 1 && lt_got[kMaxMarks] == "module:ffr:pickup:I2:1");
    assert(OnAction(&loot, "mark", kMaxMarks + 1) == EDEN_DSMOD_FALSE);  // (hidden: no pin to tap)
    assert(OnAction(&loot, "mark", kMaxMarks) == EDEN_DSMOD_TRUE && loot.loot == &ffr::kWorldCollectibles[0] && loot.card == -1);
    auto lt_card = lt_with(loot, 0, 0, true);
    assert(lt_card.ints["ffr.map.card"] == 1 && lt_card.ints["ffr.map.card_go"] == 0);
    assert(lt_card.texts["ffr.map.card_src"] == "module:ffr:loot:IC:1:0:1:Name A");
    assert(lt_pins(lt_card)[kMaxMarks] == "module:ffr:pickup:I2:1");  // (the cursor marks it: its picture does not change)
    assert(OnAction(&loot, "mark", 0) == EDEN_DSMOD_TRUE && loot.loot == nullptr && loot.card == 3000);  // (a place: its card instead)
    assert(OnAction(&loot, "mark", kMaxMarks) == EDEN_DSMOD_TRUE && loot.loot && loot.card == -1);
    assert(OnAction(&loot, "mark", -1) == EDEN_DSMOD_TRUE && !loot.loot);
    // a radar treasure dug up: its flag
    size_t radar = 0;
    while (radar < std::size(ffr::kWorldCollectibles) && ffr::kWorldCollectibles[radar].kind != ffr::kRadarTreasure) ++radar;
    assert(radar < std::size(ffr::kWorldCollectibles));
    loot.state.collected.radar_treasures.set(ffr::kWorldCollectibles[radar].save_id - ffr::kFirstRadarTreasureFlag);
    assert(lt_pins(lt_with(loot, 0, 0)).empty());
    assert(lt_pins(lt_with(loot, 0, 0, true)).count(kMaxMarks + int(radar)));
    // the cursor, looking around, snaps onto a pickup as onto a place: its card, the cursor's (gone as it moves off)
    {
        const MapFrame::Loot& first = loot.frame.loot[0];
        GateHost look_h;
        look_h.flags["ffr.reveal_collected"] = 1, look_h.values["@view_pan_x:ffr_world_map"] = 40;  // (the player looks around)
        look_h.values["@map_view_cx:ffr_world"] = first.x + 1, look_h.values["@map_view_cy:ffr_world"] = first.y, look_h.values["@map_view_ppw:ffr_world"] = 1;
        loot.ticks = 1;
        Sample(&loot, &look_h.api);
        assert(loot.loot == first.item && loot.snap == kLootSnap && loot.card == -1);
        Sample(&loot, &look_h.api);
        assert(look_h.ints["ffr.map.card"] == 1 && look_h.texts["ffr.map.card_src"].rfind("module:ffr:loot:I", 0) == 0);
        look_h.values["@map_view_cx:ffr_world"] = first.x + 500;
        Sample(&loot, &look_h.api);
        assert(!loot.loot && loot.snap == -1);
    }

    // What a place holds inside lies on its place: a bubble on its pin (how many left, a check once all are collected) and a row
    // over its card, only for visible pickups. An undiscovered place holding such a pickup gets a nameless pin.
    auto in_with = [&](Instance& in, unsigned bits) {
        GateHost h;
        for (const ffr::SpoilerRow& r : ffr::kSpoilerRows) h.flags[r.flag] = (bits & r.bit) != 0;
        h.values["@map_view_cx:ffr_world"] = 2048, h.values["@map_view_cy:ffr_world"] = 2048, h.values["@map_view_ppw:ffr_world"] = 1e-4;
        in.ticks = 1;
        Sample(&in, &h.api);
        return h;
    };
    auto ends = [](const std::string& v, const std::string& tail) { return v.size() >= tail.size() && v.compare(v.size() - tail.size(), tail.size(), tail) == 0; };
    int shards3030 = 0, first3030 = -1;
    for (const auto& fc : ffr::kFloorCollectibles)
        if (fc.map_id == 3030 && fc.shard_index >= 0) first3030 = first3030 < 0 ? fc.shard_index : first3030, ++shards3030;
    assert(shards3030 == 3);
    Instance pl_held;
    lt_names(pl_held);
    MapState(pl_held, true, false, -1);
    ffr::Landmark dng;
    dng.map_id = 3030, dng.ids = {3030}, dng.visited = true, dng.x = 120, dng.y = 120, dng.name = "Lanzelt Caves";
    ffr::Landmark lost = dng;
    lost.map_id = 3040, lost.ids = {3040}, lost.known = false, lost.visited = false, lost.x = 160, lost.name = "Kolobos Ruins";
    ffr::Landmark sanctum = dng;
    sanctum.map_id = 10221, sanctum.ids = {10201}, sanctum.type = 4, sanctum.x = 200, sanctum.name = "Sanctum of Light";
    ffr::Landmark unseen = sanctum;
    unseen.map_id = 10202, unseen.ids = {10202}, unseen.known = false, unseen.visited = false, unseen.x = 240, unseen.name = "Sanctum";
    pl_held.state.map.landmarks = {pl_held.state.map.landmarks[0], dng, lost, sanctum, unseen};
    pl_held.frame = Frame(pl_held.state.map, 0, &pl_held.state.collected);
    auto pl_quiet = in_with(pl_held, 0);
    // With all switches off even a completed Sanctum shows only its landmark.
    assert(pl_held.frame.mark_ids == std::vector<int>({3000, 3030, 10221}));
    assert(pl_quiet.texts["ffr.map.lm1.src"].find(':', std::strlen("module:ffr:lm:")) == std::string::npos);
    assert(!ends(pl_quiet.texts["ffr.map.lm2.src"], ":c"));
    pl_held.card = 10221;
    assert(in_with(pl_held, 0).ints["ffr.map.card_inside"] == 0);
    pl_quiet = in_with(pl_held, kRevealCollected);
    assert(ends(pl_quiet.texts["ffr.map.lm2.src"], ":c"));
    assert(pl_quiet.ints["ffr.map.card_inside"] == 1 && pl_quiet.texts["ffr.map.inside_src"] == "module:ffr:inside:0:V1/1=Name T");
    // the shards on: the dungeon's three (none collected), and the place not found that holds two, nameless
    auto pl_lit = in_with(pl_held, kRevealShards);
    assert(pl_held.frame.mark_ids == std::vector<int>({3000, 3030, 3040, 10221}));
    assert(ends(pl_lit.texts["ffr.map.lm1.src"], ":3") && ends(pl_lit.texts["ffr.map.lm2.src"], ":2"));
    assert(pl_lit.texts["ffr.map.lmn2.src"].empty() && pl_lit.texts["ffr.map.lm2.src"].rfind("module:ffr:lm:u", 0) == 0);
    pl_held.card = 3030;
    pl_lit = in_with(pl_held, kRevealShards);
    assert(pl_lit.texts["ffr.map.inside_src"] == "module:ffr:inside:0:S0/3");
    // its list: shut until the row is tapped; then the panel, the three shards' rows (a heading for each section where they
    // lie in more than one), the Spoilers panel making way; another card shuts it
    assert(pl_lit.ints["ffr.map.in_open"] == 0 && pl_lit.ints["ffr.map.in.n"] == 0);
    pl_held.spoil_open = true;
    assert(OnAction(&pl_held, "inside", 0) == EDEN_DSMOD_TRUE && pl_held.inside_open && !pl_held.spoil_open);
    pl_lit = in_with(pl_held, kRevealShards);
    assert(pl_lit.ints["ffr.map.in_open"] == 1 && pl_lit.ints["ffr.map.in_more"] == 0 && pl_lit.ints["ffr.map.in.n"] == 0);
    assert(pl_lit.texts["ffr.map.inside_src"] == "module:ffr:inside:1:S0/3");
    {   // (a list that fits: its rows drawn in the panel, as tall as they need; the block over just that)
        const std::string src = pl_lit.texts["ffr.map.in_src"];
        assert(src.rfind("module:ffr:inp:0:3:3:", 0) == 0 && ends(src, ":Lanzelt Caves"));
        const std::string rows = src.substr(std::strlen("module:ffr:inp:0:3:3:"), src.rfind(':') - std::strlen("module:ffr:inp:0:3:3:"));
        int items = 0, all = 1;
        for (size_t at = 0; at < rows.size(); ++at) items += (at == 0 || rows[at - 1] == '|') && rows[at] == 'r', all += rows[at] == '|';
        assert(items == 3 && ends(rows, ".0") && pl_lit.ints["ffr.map.in_fit" + std::to_string(all)] == 1);
        const EdenDsmodImageSink none = [](void*, uint32_t, uint32_t, const uint8_t*, size_t) {};
        assert(MapPicture(&pl_held, src.substr(std::strlen(kKeys)), nullptr, none));
    }
    // a row tapped: its floor's preview in the list's place (a heading: nothing); Back, the previous and the next of its pickups
    {
        auto pv_at = [](const PanelRect& r) { return int64_t(uint64_t(uint32_t(r.x + r.w / 2)) << 32 | uint32_t(r.y + r.h / 2)); };
        assert(pl_held.inside_rows.size() == 5 && !pl_held.inside_rows[0] && pl_held.inside_rows[1] && pl_held.inside_order.size() == 3);
        assert(OnAction(&pl_held, "intap", 10) == EDEN_DSMOD_FALSE && !pl_held.preview);
        assert(OnAction(&pl_held, "inrow", 3) == EDEN_DSMOD_FALSE);  // (Area 2's heading)
        assert(OnAction(&pl_held, "intap", kInsideRowH + 5) == EDEN_DSMOD_TRUE && pl_held.preview == pl_held.inside_order[0]);
        auto pv = in_with(pl_held, kRevealShards);
        std::string src = pv.texts["ffr.map.in_src"];
        assert(pv.ints["ffr.map.in_view"] == 1 && pv.ints["ffr.map.in_open"] == 1 && pv.ints["ffr.map.in_more"] == 0 && pv.ints["ffr.map.in.n"] == 0);
        for (int r = 1; r <= kInsideFitRows; ++r) assert(pv.ints["ffr.map.in_fit" + std::to_string(r)] == 0);
        assert(src.rfind("module:ffr:inv:", 0) == 0 && src.find(":1:2:1:3:") != std::string::npos && ends(src, ":Lanzelt Caves"));
        const EdenDsmodImageSink none = [](void*, uint32_t, uint32_t, const uint8_t*, size_t) {};
        assert(MapPicture(&pl_held, src.substr(std::strlen(kKeys)), nullptr, none));
        assert(OnAction(&pl_held, "intap", kInsideRowH + 5) == EDEN_DSMOD_FALSE);  // (the list is not there)
        assert(OnAction(&pl_held, "inview", pv_at(kPreviewPrev)) == EDEN_DSMOD_FALSE);  // (the first)
        assert(OnAction(&pl_held, "inview", pv_at(kPreviewNext)) == EDEN_DSMOD_TRUE && pl_held.preview == pl_held.inside_order[1]);
        assert(OnAction(&pl_held, "inview", pv_at(kPreviewNext)) == EDEN_DSMOD_TRUE && pl_held.preview == pl_held.inside_order[2]);
        assert(OnAction(&pl_held, "inview", pv_at(kPreviewNext)) == EDEN_DSMOD_FALSE);  // (the last)
        src = in_with(pl_held, kRevealShards).texts["ffr.map.in_src"];
        assert(src.find(":2:2:3:3:") != std::string::npos);  // (Area 2 of 2, 3 of 3)
        assert(OnAction(&pl_held, "inview", pv_at(kPreviewBack)) == EDEN_DSMOD_TRUE && !pl_held.preview);
        assert(in_with(pl_held, kRevealShards).ints["ffr.map.in_view"] == 0);
        pl_held.preview = pl_held.inside_order[0];
    }
    pl_held.card = 3040;
    pl_lit = in_with(pl_held, kRevealShards);
    assert(!pl_held.inside_open && pl_lit.ints["ffr.map.in_open"] == 0 && !pl_held.preview && pl_lit.ints["ffr.map.in_view"] == 0);
    pl_held.card = 3030;
    pl_held.card = 3040;
    pl_lit = in_with(pl_held, kRevealShards);
    assert(pl_lit.texts["ffr.map.card_src"] == "module:ffr:card:U:Place:-1:Unknown place" && pl_lit.texts["ffr.map.inside_src"] == "module:ffr:inside:0:S0/2");
    // One collected shard and two remaining. Each switch filters the card and pin together.
    pl_held.state.collected.tablet_shards.set(size_t(first3030));
    pl_held.frame = Frame(pl_held.state.map, kRevealShards, &pl_held.state.collected);  // (as the next full read does)
    pl_held.card = 3030;
    pl_lit = in_with(pl_held, kRevealShards);
    assert(pl_lit.texts["ffr.map.inside_src"] == "module:ffr:inside:0:S0/2");
    pl_lit = in_with(pl_held, kRevealShards | kRevealCollected);
    assert(ends(pl_lit.texts["ffr.map.lm1.src"], ":2") && pl_lit.texts["ffr.map.inside_src"] == "module:ffr:inside:0:S1/3");
    assert(in_with(pl_held, 0).ints["ffr.map.card_inside"] == 0);
    pl_quiet = in_with(pl_held, kRevealCollected);
    assert(ends(pl_quiet.texts["ffr.map.lm1.src"], ":c") && pl_quiet.texts["ffr.map.inside_src"] == "module:ffr:inside:0:S1/1");
    // the crystals on: the Sanctum not found holds Noctis's, its state unknown
    pl_held.card = 10202;
    pl_lit = in_with(pl_held, kRevealCrystals);
    assert(pl_lit.texts["ffr.map.inside_src"] == "module:ffr:inside:0:V?/1=Name V" && ends(pl_lit.texts["ffr.map.lm3.src"], ":1"));
    pl_held.card = 3000;
    assert(in_with(pl_held, kRevealCrystals | kRevealShards).ints["ffr.map.card_inside"] == 0);  // (a place holding nothing shown)
    // the Visions the player has, by id: a crystal of one collected, wherever its Sanctum
    {
        ffr::WorldCollection owned = pl_held.state.collected;
        owned.visions = {13128};
        const MapFrame vf = Frame(pl_held.state.map, kRevealCrystals | kRevealCollected, &owned);
        const size_t sanct = size_t(std::find(vf.mark_ids.begin(), vf.mark_ids.end(), 10221) - vf.mark_ids.begin());
        const size_t lost_s = size_t(std::find(vf.mark_ids.begin(), vf.mark_ids.end(), 10202) - vf.mark_ids.begin());
        assert(sanct < vf.mark_inside.size() && lost_s < vf.mark_inside.size());
        assert(vf.mark_inside[sanct][0].got == 0 && vf.mark_inside[lost_s][0].got == 1);  // (Terra's not had; Noctis's had, Sanctum unseen)
    }
    // what has no spot on the maps: a chest of the treasure table not pinned (its box in the save), a reward (how it is won). Last in
    // its place's list, under its own heading where the place holds others; its preview has no floor
    {
        Instance rw;
        MapState(rw, true, false, -1);
        ffr::Landmark tower;
        tower.map_id = 3280, tower.ids = {3280}, tower.visited = true, tower.x = 120, tower.y = 120, tower.name = "Crystal Tower";
        ffr::Landmark chamber = tower;
        chamber.map_id = 3290, chamber.ids = {3290}, chamber.x = 200, chamber.name = "Chamber";
        rw.state.map.landmarks = {tower, chamber};
        rw.frame = Frame(rw.state.map, kRevealTreasure, &rw.state.collected);
        size_t spotless = 0, rewards = 0;
        for (const auto& fc : ffr::kFloorCollectibles) {
            if (!*fc.capture) assert(fc.chest.id >= 0 ? fc.item.kind == ffr::kTreasureChests && !fc.how : fc.item.kind == ffr::kRewards && fc.how && *fc.how);
            spotless += fc.map_id == 3280 && !*fc.capture, rewards += fc.map_id == 3290;
        }
        assert(spotless == 2 && rewards == 24);
        rw.card = 3280;
        in_with(rw, kRevealTreasure);
        assert(OnAction(&rw, "inside", 0) == EDEN_DSMOD_TRUE && rw.inside_open);
        auto g = in_with(rw, kRevealTreasure);
        const auto& rows = rw.inside_rows;
        assert(rows.size() > 4 && rows[rows.size() - 3] == nullptr && rows.back() && !*rows.back()->capture && !*rows[rows.size() - 2]->capture);
        assert(std::none_of(rows.begin(), rows.end() - 3, [](const ffr::FloorCollectible* f) { return f && !*f->capture; }));
        const std::string head = g.ints["ffr.map.in.n"] > 0 ? g.texts["ffr.map.in.row" + std::to_string(rows.size() - 3)] : g.texts["ffr.map.in_src"];
        assert(head.find(g.ints["ffr.map.in.n"] > 0 ? "inh:Unmapped" : "|hUnmapped|") != std::string::npos);
        const ffr::FloorCollectible* eibon = rows.back()->item.item == 10609 ? rows[rows.size() - 2] : rows.back();
        assert(eibon->item.item == 10510 && FloorGot(rw.state.collected, *eibon) == 0);
        rw.state.collected.chests = {ffr::WorldCollection::ChestKey(eibon->chest.map, eibon->chest.id)};
        assert(FloorGot(rw.state.collected, *eibon) == 1);
        rw.preview = eibon;
        const std::string src = in_with(rw, kRevealTreasure).texts["ffr.map.in_src"];
        const std::string want = "module:ffr:inv:" + std::to_string(eibon - ffr::kFloorCollectibles) + ":0:0:";  // (not collected as the frame read it; no area)
        assert(src.rfind(want, 0) == 0);
        const EdenDsmodImageSink none = [](void*, uint32_t, uint32_t, const uint8_t*, size_t) {};
        assert(MapPicture(&rw, src.substr(std::strlen(kKeys)), nullptr, none));
        {  // (a reward found by how it is won)
            SearchHit h;
            h.what = SearchHit::kInside, h.where = "Chamber";
            for (const auto& fc : ffr::kFloorCollectibles)
                if (fc.map_id == 3290 && !h.fc) h.fc = &fc, h.item = &fc.item;
            const std::string w = SearchWords(h);
            assert(w.find("reward") != std::string::npos && w.find("trial") != std::string::npos && w.find("boss") == std::string::npos);
        }
        // a place holding rewards alone: no heading; their state unknown
        rw.card = 3290;
        g = in_with(rw, kRevealTreasure);
        assert(g.texts["ffr.map.inside_src"] == "module:ffr:inside:0:W?/24" && !rw.inside_open);
        assert(OnAction(&rw, "inside", 0) == EDEN_DSMOD_TRUE);
        g = in_with(rw, kRevealTreasure);
        assert(rw.inside_rows.size() == 24 && std::all_of(rw.inside_rows.begin(), rw.inside_rows.end(), [](const ffr::FloorCollectible* f) { return f && f->how; }));
        assert(g.ints["ffr.map.in.n"] == 24 && MapPicture(&rw, g.texts["ffr.map.in.row0"].substr(std::strlen(kKeys)), nullptr, none));
        assert(in_with(rw, 0).ints["ffr.map.card_inside"] == 0);  // (the spoiler off: nothing)
    }
    // a town: its chests on its capture, collected or not unknown
    Instance lt_town;
    lt_names(lt_town);
    MapState(lt_town, false, false, -1);
    lt_town.state.map.map_id = ffr::kFloorCollectibles[0].map_id;
    lt_town.state.map.texture = std::string("FFRS/Content/UI/Textures/MapCapture/") + ffr::kFloorCollectibles[0].capture + ".uasset";
    lt_town.frame = Frame(lt_town.state.map);
    size_t on_capture = 0;
    for (const auto& f : ffr::kFloorCollectibles) on_capture += f.map_id == ffr::kFloorCollectibles[0].map_id && std::strcmp(f.capture, ffr::kFloorCollectibles[0].capture) == 0;
    assert(on_capture > 0 && lt_town.frame.loot.size() == on_capture);
    assert(lt_pins(lt_with(lt_town, 0, 0)).empty() && lt_pins(lt_with(lt_town, 1, 0)).size() == on_capture);
    assert(OnAction(&lt_town, "mark", kMaxMarks) == EDEN_DSMOD_TRUE);
    assert(lt_with(lt_town, 1, 0).texts["ffr.map.card_src"] == "module:ffr:loot:CN:1:0:1:Name B");
    assert(lt_with(lt_town, 0, 0).ints["ffr.map.card"] == 0 && !lt_town.loot);  // (hidden again: its card closes)
    // its chests opened, as the save keeps their boxes (their save map, their table ID): two Ethers alike count once both are open;
    // Collected items shows both in grey. A chest the treasure table does not hold stays unknown.
    {
        const ffr::FloorCollectible& ether = ffr::kFloorCollectibles[0];
        std::vector<const ffr::FloorCollectible*> alike;
        for (const auto& f : ffr::kFloorCollectibles)
            if (f.chest.id >= 0 && f.chest.map == ether.chest.map && f.item.item == ether.item.item && f.item.gil == ether.item.gil && f.item.amount == ether.item.amount) alike.push_back(&f);
        assert(ether.chest.id >= 0 && alike.size() == 2 && std::strcmp(alike[1]->capture, ether.capture) == 0);
        assert(FloorGot(lt_town.state.collected, ether) == 0);
        lt_town.state.collected.chests = {ffr::WorldCollection::ChestKey(ether.chest.map, ether.chest.id)};
        assert(lt_town.state.collected.ChestOpen(ether.chest.map, ether.chest.id) && FloorGot(lt_town.state.collected, ether) == 0);
        assert(lt_pins(lt_with(lt_town, 0, 0)).empty());
        lt_town.state.collected.chests.push_back(ffr::WorldCollection::ChestKey(alike[1]->chest.map, alike[1]->chest.id));
        std::sort(lt_town.state.collected.chests.begin(), lt_town.state.collected.chests.end());
        assert(FloorGot(lt_town.state.collected, ether) == 1 && FloorGot(lt_town.state.collected, *alike[1]) == 1);
        assert(lt_pins(lt_with(lt_town, 0, 0)).empty());
        assert(lt_pins(lt_with(lt_town, 1, 0)).size() == on_capture - 2);
        assert(lt_pins(lt_with(lt_town, 0, 0, true)).size() == 2);
        assert(OnAction(&lt_town, "mark", kMaxMarks) == EDEN_DSMOD_TRUE);
        assert(lt_with(lt_town, 0, 0, true).texts["ffr.map.card_src"] == "module:ffr:loot:CC:1:0:1:Name B");
        assert(lt_with(lt_town, 1, 0).ints["ffr.map.card"] == 0 && !lt_town.loot);
        lt_town.state.collected.chests.clear();
        size_t mapped = 0, none = 0, spotless = 0;  // (pinned with their box, pinned without, the table's others with no spot)
        for (const auto& f : ffr::kFloorCollectibles)
            if (f.item.kind == ffr::kTreasureChests) {
                if (!*f.capture) ++spotless, assert(f.chest.id >= 0);
                else if (f.chest.id >= 0) ++mapped;
                else ++none, assert(FloorGot(lt_town.state.collected, f) == -1);
            } else assert(f.chest.id < 0);
        assert(mapped == 221 && none == 8 && spotless == 12);
    }

    // Search: what the map shows, no more. Its words: case, apostrophes and punctuation aside; every word of the query found, the
    // name itself first, then names starting with it, holding it, the rest
    assert(ffr::SearchText("  Y\u2019shtola's  Sanctum!! ") == "yshtolas sanctum" && ffr::SearchText("") == "");
    {
        const std::vector<ffr::SearchEntry> es = {{"Lanzelt Caves", "Dungeon"}, {"Caves", "Dungeon"}, {"Old Caves Gate", "Town"}, {"Potion", "Lanzelt Caves item"}};
        assert(ffr::SearchMatches(es, "caves") == std::vector<size_t>({1, 0, 2, 3}) && ffr::SearchMatches(es, "  ").empty());
        assert(ffr::SearchMatches(es, "potion lanzelt") == std::vector<size_t>({3}) && ffr::SearchMatches(es, "town").size() == 1);
    }
    auto sr_at = [](const ffr::SearchRect& r) { return int64_t(uint64_t(uint32_t(r.x + r.w / 2)) << 32 | uint32_t(r.y + r.h / 2)); };
    auto sr_type = [&](Instance& in, const std::string& text) {
        for (char ch : text) {
            int64_t at = -1;
            if (ch == ' ') at = sr_at(ffr::kSearchSpace);
            for (int r = 0; r < ffr::kSearchKeyRows; ++r)
                for (int c = 0; c < int(ffr::SearchKeys(r, false).size()); ++c)
                    if (ffr::SearchKeys(r, false)[size_t(c)] == std::toupper(static_cast<unsigned char>(ch))) at = sr_at(ffr::SearchKey(r, c));
            assert(at >= 0 && OnAction(&in, "stap", at) == EDEN_DSMOD_TRUE);
        }
    };
    const EdenDsmodImageSink sr_none = [](void*, uint32_t, uint32_t, const uint8_t*, size_t) {};
    pl_held.card = -1, pl_held.inside_open = false;
    pl_held.frame = Frame(pl_held.state.map, 0, &pl_held.state.collected);
    auto sr = in_with(pl_held, 0);
    assert(sr.ints["ffr.map.search"] == 1 && sr.ints["ffr.map.search_open"] == 0 && sr.texts["ffr.map.search_btn_src"] == "module:ffr:tog:f:0");
    assert(OnAction(&pl_held, "stap", sr_at(ffr::SearchKey(1, 0))) == EDEN_DSMOD_FALSE);  // (shut: no taps)
    pl_held.spoil_open = true;
    assert(OnAction(&pl_held, "search", 0) == EDEN_DSMOD_TRUE && pl_held.search_open && !pl_held.spoil_open);
    sr = in_with(pl_held, 0);
    assert(sr.ints["ffr.map.search"] == 0 && sr.ints["ffr.map.search_open"] == 1);
    const std::string sr_empty = sr.texts["ffr.map.search_src"];
    assert(sr_empty.rfind("module:ffr:search:", 0) == 0 && MapPicture(&pl_held, sr_empty.substr(std::strlen(kKeys)), nullptr, sr_none));
    // (the places the game shows, by name; the one not found is not there to find)
    sr_type(pl_held, "kol");
    assert(pl_held.search_query == "Kol" && pl_held.search_hits.empty());
    sr = in_with(pl_held, kRevealPlaces);
    pl_held.frame = Frame(pl_held.state.map, kRevealPlaces, &pl_held.state.collected);  // (as the next full read does)
    RunSearch(&pl_held, true);
    assert(pl_held.search_hits.size() == 1 && pl_held.search_all[pl_held.search_hits[0]].name == "Kolobos Ruins");
    assert(pl_held.search_all[pl_held.search_hits[0]].what == SearchHit::kPlace && !pl_held.search_all[pl_held.search_hits[0]].known);
    assert(in_with(pl_held, kRevealPlaces).texts["ffr.map.search_src"] != sr_empty);
    // (the shards on, the places off: the ruins hold two, found as an unknown place's, never by its name)
    sr = in_with(pl_held, kRevealShards);
    pl_held.frame = Frame(pl_held.state.map, kRevealShards, &pl_held.state.collected);
    RunSearch(&pl_held, true);
    assert(pl_held.search_hits.empty());
    assert(OnAction(&pl_held, "stap", sr_at(ffr::kSearchClear)) == EDEN_DSMOD_TRUE && pl_held.search_query.empty());
    assert(OnAction(&pl_held, "stap", sr_at(ffr::kSearchErase)) == EDEN_DSMOD_FALSE);  // (nothing to erase)
    sr_type(pl_held, "tablet shard");
    assert(pl_held.search_query == "Tablet Shard" && pl_held.search_hits.size() == 4);
    in_with(pl_held, 0);
    assert(pl_held.search_hits.empty());
    in_with(pl_held, kRevealCollected);
    assert(pl_held.search_hits.size() == 1 && pl_held.search_all[pl_held.search_hits[0]].got == 1);
    in_with(pl_held, kRevealShards | kRevealCollected);
    assert(pl_held.search_hits.size() == 5);
    {
        int lanzelt = 0, unknown = 0, got = 0;
        for (size_t i : pl_held.search_hits) {
            const SearchHit& h = pl_held.search_all[i];
            assert(h.what == SearchHit::kInside && h.name == "Name S");
            lanzelt += h.where.rfind("Lanzelt Caves  \xC2\xB7  Area ", 0) == 0, unknown += h.where == "Unknown place", got += h.got == 1;
        }
        assert(lanzelt == 3 && unknown == 2 && got == 1);
    }
    sr_type(pl_held, " u");  // (and where it is)
    assert(pl_held.search_hits.size() == 2);
    assert(OnAction(&pl_held, "stap", sr_at(ffr::kSearchErase)) == EDEN_DSMOD_TRUE && pl_held.search_query == "Tablet Shard ");
    assert(OnAction(&pl_held, "stap", sr_at(ffr::kSearchSpace)) == EDEN_DSMOD_FALSE);  // (one space between words)
    // (five found, four rows: a second page, and no third)
    assert(OnAction(&pl_held, "stap", sr_at(ffr::kSearchNext)) == EDEN_DSMOD_TRUE && pl_held.search_page == 1);
    assert(OnAction(&pl_held, "stap", sr_at(ffr::kSearchNext)) == EDEN_DSMOD_FALSE);
    sr = in_with(pl_held, kRevealShards);
    assert(MapPicture(&pl_held, sr.texts["ffr.map.search_src"].substr(std::strlen(kKeys)), nullptr, sr_none));
    assert(MapPicture(&pl_held, "tog:f:1", nullptr, sr_none));
    // Turning Collected items off removed the completed shard while the search was open.
    assert(pl_held.search_hits.size() == 4 && pl_held.search_page == 0);  // (and its second page with it)
    assert(OnAction(&pl_held, "stap", sr_at(ffr::SearchRow(3))) == EDEN_DSMOD_TRUE);  // (the last: one of the ruins')
    // a result chosen: the panel shut, its place's card with its Inside list open, the view centred there until Home
    {
        const auto mi = size_t(std::find(pl_held.frame.mark_ids.begin(), pl_held.frame.mark_ids.end(), 3040) - pl_held.frame.mark_ids.begin());
        assert(!pl_held.search_open && pl_held.card == 3040 && pl_held.inside_open && pl_held.inside_for == 3040);
        assert(pl_held.focus_kind == 1 && pl_held.focus_x == pl_held.frame.marks[mi].x && pl_held.pin == 3040);
    }
    sr = in_with(pl_held, kRevealShards);
    assert(sr.ints["ffr.map.world_reset"] == 1 && sr.ints["ffr.map.in_open"] == 1 && sr.ints["ffr.map.search"] == 1);
    assert(sr.texts["ffr.map.search_btn_src"] == "module:ffr:tog:f:1" && sr.texts["ffr.map.card_src"] == "module:ffr:card:U:Place:-1:Unknown place");
    {   // (the result first in its list, under its own heading, and lit there and in its place)
        const std::string src = sr.texts["ffr.map.in_src"];
        assert(src.find(":f|r") != std::string::npos && std::count(src.begin(), src.end(), '*') == 2);
        assert(MapPicture(&pl_held, src.substr(std::strlen(kKeys)), nullptr, sr_none));
        assert(MapPicture(&pl_held, "inf:", nullptr, sr_none) && MapPicture(&pl_held, "inr:0:0:s", nullptr, sr_none));
    }
    {   // (the cursor stays on it while the view eases there, a moment at most)
        GateHost far;
        far.flags["ffr.reveal_shards"] = 1;
        far.values["@map_view_cx:ffr_world"] = pl_held.focus_x + 400, far.values["@map_view_cy:ffr_world"] = pl_held.focus_y, far.values["@map_view_ppw:ffr_world"] = 1;
        assert(pl_held.pin == 3040 && pl_held.pin_settle == 0);  // (the last view was there already: at that scale, within 12 px)
        pl_held.pin_settle = NowMs() + 1500;  // (as just chosen)
        pl_held.ticks = 1;
        Sample(&pl_held, &far.api);
        assert(pl_held.pin == 3040);
        pl_held.pin_settle = 1;
        Sample(&pl_held, &far.api);
        assert(pl_held.pin == -1);
    }
    assert(OnAction(&pl_held, "home", 0) == EDEN_DSMOD_TRUE && pl_held.focus_kind == -1);
    // (Interactive off: no places, no pickups on the map, nothing to find)
    assert(OnAction(&pl_held, "search", 0) == EDEN_DSMOD_TRUE && pl_held.search_open && pl_held.search_query == "Tablet Shard ");  // (its query kept)
    {
        GateHost off;
        off.hide_interactive = 1;
        pl_held.ticks = 1;
        Sample(&pl_held, &off.api);
        RunSearch(&pl_held, true);
        assert(pl_held.search_all.empty() && pl_held.search_hits.empty());
        assert(MapPicture(&pl_held, off.texts["ffr.map.search_src"].substr(std::strlen(kKeys)), nullptr, sr_none));
    }
    // (the other panels make way for each other)
    assert(OnAction(&pl_held, "spoil", 0) == EDEN_DSMOD_TRUE && pl_held.spoil_open && !pl_held.search_open);
    assert(OnAction(&pl_held, "search", 0) == EDEN_DSMOD_TRUE && !pl_held.spoil_open);
    assert(OnAction(&pl_held, "stap", sr_at(ffr::kSearchClose)) == EDEN_DSMOD_TRUE && !pl_held.search_open);
    // A finger on the panel, as the host has it from the moment it lands: its key shown large, following it from key to key; lifted
    // without the host's tap (it rolled too far for one), the key shown is typed; with it, typed once. A swipe over the rows turns
    // the page and picks none. On another page a finger that went far picks nothing.
    {
        Instance fg;
        MapState(fg, true, false, -1);
        fg.frame = Frame(fg.state.map);
        assert(OnAction(&fg, "search", 0) == EDEN_DSMOD_TRUE);
        auto finger = [&](Instance& in, const char* pad, double x, double y, bool down = true) {
            GateHost h;
            static bool on;
            static std::string name;
            static double fx, fy;
            on = down, name = std::string(":ffr_touch_") + pad, fx = x, fy = y;
            h.api.get_i64 = [](void*, const char* k, int64_t fallback) -> int64_t { return "@view_touch_down" + name == k ? on : fallback; };
            h.api.get_f64 = [](void*, const char* k, double fallback) -> double {
                return on && "@view_touch_x" + name == k ? fx : on && "@view_touch_y" + name == k ? fy : fallback;
            };
            in.ticks = 1;
            Sample(&in, &h.api);
            return h;
        };
        const int px = kTouchPads[0].x, py = kTouchPads[0].y;
        auto key = [&](int r, int c) { const auto k = ffr::SearchKey(r, c); return std::pair<double, double>(px + k.x + k.w / 2, py + k.y + k.h / 2); };
        auto [qx, qy] = key(0, 0);
        auto [wx, wy] = key(0, 1);
        auto f1 = finger(fg, "stap", qx, qy);
        assert(f1.ints["ffr.map.skey"] == 1 && f1.texts["ffr.map.skey_src"] == "module:ffr:skey:Q" && fg.search_query.empty());
        assert(f1.ints["ffr.map.skey_y"] < ffr::SearchKey(0, 0).y && f1.ints["ffr.map.skey_x"] >= 0);
        assert(finger(fg, "stap", wx, wy).texts["ffr.map.skey_src"] == "module:ffr:skey:W");
        auto f2 = finger(fg, "stap", 0, 0, false);
        assert(fg.search_query == "W" && f2.texts["ffr.map.skey_src"] == "module:ffr:skey:W");
        finger(fg, "stap", qx, qy);
        assert(OnAction(&fg, "stap", sr_at(ffr::SearchKey(0, 0))) == EDEN_DSMOD_TRUE);
        finger(fg, "stap", 0, 0, false);
        assert(fg.search_query == "Wq");
        // (between two keys, at a row's end, and the 123 key's digits)
        assert(ffr::SearchAt(0, ffr::SearchKey(1, 0).y + 5).column == 0 && ffr::SearchAt(ffr::kSearchW - 1, ffr::SearchKey(1, 0).y + 5).column == 8);
        assert(OnAction(&fg, "stap", sr_at(ffr::kSearchDigits)) == EDEN_DSMOD_TRUE && fg.search_digits);
        assert(OnAction(&fg, "stap", sr_at(ffr::SearchKey(0, 0))) == EDEN_DSMOD_TRUE && fg.search_query == "Wq1");
        for (int y = 0; y < ffr::kSearchH; y += 3)
            for (int x = 0; x < ffr::kSearchW; x += 3) assert(y < 96 || ffr::SearchAt(x, y).kind != ffr::SearchTap::kNone);
        // rows: a swipe up is the next page
        fg.search_hits.assign(6, 0), fg.search_all.assign(1, SearchHit{});
        const auto row = ffr::SearchRow(3);
        finger(fg, "stap", px + 100, py + row.y + 20), finger(fg, "stap", px + 104, py + row.y - 90);
        finger(fg, "stap", 0, 0, false);
        assert(fg.search_open && fg.card == -1);
        // a battle's or a page's area: a finger that rolled a little still picks; one that swept across does not
        Instance qi;
        qi.state = Loaded();
        qi.view.tab = ffr::kTabQuests;
        const double cy = ffr::kQuestCatY - 6, cx = ffr::kW - 100;  // (Side, just above its drawn edge)
        qi.view.quest_cat = 0;
        finger(qi, "qtapc", cx, cy), finger(qi, "qtapc", cx + 30, cy + 20), finger(qi, "qtapc", 0, 0, false);
        assert(qi.view.quest_cat == 1);
        qi.view.quest_cat = 0;
        finger(qi, "qtapc", cx, cy), finger(qi, "qtapc", cx - 300, cy), finger(qi, "qtapc", cx, cy), finger(qi, "qtapc", 0, 0, false);
        assert(qi.view.quest_cat == 0);
    }

    // in a town: its own pickups found there (its map, not the world's); one chosen: its card on the town's map, centred there
    lt_with(lt_town, 1, 0);
    assert(OnAction(&lt_town, "search", 0) == EDEN_DSMOD_TRUE);
    {
        size_t here = 0;
        const SearchHit* ether = nullptr;
        for (const SearchHit& h : lt_town.search_all)
            if (h.what == SearchHit::kHere) ++here, ether = h.name == "Name B" && !ether ? &h : ether;
        assert(here == on_capture && ether && ether->where == "Here  \xC2\xB7  this map");
        lt_town.world_view = true;
        const SearchHit pick = *ether;
        assert(SearchFocus(&lt_town, pick) && !lt_town.world_view && lt_town.loot == pick.item && lt_town.focus_kind == 0 && lt_town.reset == 0);
        auto ts = lt_with(lt_town, 1, 0);
        assert(ts.ints["ffr.map.town_reset"] == 1 && ts.ints["ffr.map.card"] == 1 && ts.texts["ffr.map.card_src"] == "module:ffr:loot:CN:1:0:1:Name B");
        assert(OnAction(&lt_town, "scope", 1) == EDEN_DSMOD_TRUE && lt_town.focus_kind == -1);
    }

    // the Items tab's lists are the host's scroll regions: an inventory of 600 items publishes every row's key and the gate of its own
    // region (one at a time), a tap on the last row chooses it (again: none), a new category goes back to the top; the equipment's
    // choices likewise, Remove first on a worn accessory, a new member or slot back to the top
    Instance bag;
    bag.state = Loaded();
    for (int i = 0; i < 600; ++i) bag.state.inventory.push_back({i + 1, 1 + i % 9});
    bag.view.tab = ffr::kTabItems, bag.view.item_cat = 0;
    auto shelf = Published(bag);
    assert(shelf.ints["ffr.items.use"] == 1 && shelf.ints["ffr.items.eq"] == 0 && shelf.ints["ffr.items.list"] == 0);
    assert(shelf.ints["ffr.items.n"] == 600 && shelf.texts.count("ffr.items.row599") && !shelf.texts.count("ffr.items.row600"));
    assert(shelf.texts["ffr.items.row599"].rfind("module:ffr:ir:u:", 0) == 0 && shelf.texts["ffr.items.row599"] != shelf.texts["ffr.items.row598"]);
    const std::string last = shelf.texts["ffr.items.row599"];
    assert(OnAction(&bag, "irow", 599) == EDEN_DSMOD_TRUE && bag.view.item_sel == 599);
    shelf = Published(bag);
    assert(shelf.texts["ffr.items.row599"] != last && shelf.texts["ffr.items.row0"] == Published(bag).texts["ffr.items.row0"]);  // (that row re-keyed)
    assert(OnAction(&bag, "irow", 599) == EDEN_DSMOD_TRUE && bag.view.item_sel == -1);
    assert(OnAction(&bag, "irow", 600) == EDEN_DSMOD_FALSE);  // (no such row)
    const int64_t top = shelf.ints["ffr.items.reset"];
    assert(OnAction(&bag, "cat", 2) == EDEN_DSMOD_TRUE);
    shelf = Published(bag);
    assert(shelf.ints["ffr.items.reset"] != top && shelf.ints["ffr.items.list"] == 1 && shelf.ints["ffr.items.use"] == 0 && shelf.ints["ffr.items.n"] == 0);
    // Visions: the member's, everyone's, a choice, then Equip and Remove as requests to the game
    Instance cast;
    cast.state = Loaded();
    cast.state.units.clear(), cast.state.party = {1001, 1002};
    for (int id : {1001, 1002}) cast.state.units.emplace_back().id = id;
    cast.state.units[0].vision = 13017;
    cast.state.visions = {{13017, 0, {}}, {13024, 0, {}}};
    cast.view.tab = ffr::kTabItems;
    assert(OnAction(&cast, "cat", 5) == EDEN_DSMOD_FALSE && OnAction(&cast, "cat", ffr::kVisionsCat) == EDEN_DSMOD_TRUE);
    shelf = Published(cast);
    assert(shelf.ints["ffr.items.vis"] == 1 && shelf.ints["ffr.items.visall"] == 0 && shelf.ints["ffr.items.list"] == 0 && shelf.ints["ffr.items.n"] == 2);
    const int64_t button = int64_t(uint64_t(ffr::kVisButtonX + 9) << 32 | uint32_t(ffr::kVisButtonY + 9 - ffr::kItemListY));
    const int64_t everyone = int64_t(uint64_t(40) << 32 | uint32_t(ffr::kEqChipY + 9 - ffr::kItemListY));
    const int64_t second = int64_t(uint64_t(30 + ffr::kVisAllW + 2 * ffr::kVisChipGap + 214 + 9) << 32 | uint32_t(ffr::kEqChipY + 9 - ffr::kItemListY));
    cast.view.act = ffr::View::kActBusy;
    assert(OnAction(&cast, "itap", button) == EDEN_DSMOD_FALSE && cast.job.kind == Instance::Job::kNone);  // (not now)
    cast.view.act = ffr::View::kActNow;
    assert(OnAction(&cast, "itap", button) == EDEN_DSMOD_TRUE && cast.job.kind == Instance::Job::kUnequip && cast.job.item == 13017 && cast.job.unit == 1001);
    assert(OnAction(&cast, "itap", button) == EDEN_DSMOD_FALSE);  // (one request at a time)
    cast.job = Instance::Job{};
    assert(OnAction(&cast, "irow", 1) == EDEN_DSMOD_TRUE && cast.view.vis_sel == 13024 && OnAction(&cast, "irow", 2) == EDEN_DSMOD_FALSE);
    assert(OnAction(&cast, "itap", button) == EDEN_DSMOD_TRUE && cast.job.kind == Instance::Job::kEquip && cast.job.item == 13024 && cast.job.index == 0);
    cast.job = Instance::Job{};
    const int64_t bonuses = int64_t(uint64_t(ffr::kVisTabX + ffr::kVisTabW + 9) << 32 | uint32_t(ffr::kVisTabY + 9 - ffr::kItemListY));
    assert(OnAction(&cast, "itap", bonuses) == EDEN_DSMOD_TRUE && cast.view.vis_tab == 1 && OnAction(&cast, "itap", bonuses) == EDEN_DSMOD_FALSE);
    assert(OnAction(&cast, "itap", everyone) == EDEN_DSMOD_TRUE && cast.view.vis_all && OnAction(&cast, "itap", button) == EDEN_DSMOD_FALSE);
    shelf = Published(cast);
    assert(shelf.ints["ffr.items.vis"] == 0 && shelf.ints["ffr.items.visall"] == 1 && shelf.texts["ffr.items.row0"].rfind("module:ffr:ir:a:", 0) == 0);
    assert(OnAction(&cast, "irow", 0) == EDEN_DSMOD_TRUE && !cast.view.vis_all && cast.view.vis_sel == 13017);  // (a row opens that vision)
    assert(OnAction(&cast, "itap", second) == EDEN_DSMOD_TRUE && cast.view.eq_member == 1 && OnAction(&cast, "itap", second) == EDEN_DSMOD_FALSE);
    Instance elsewhere;  // (another tab: no row keys, every list gate shut)
    elsewhere.state = bag.state;
    elsewhere.view.tab = ffr::kTabParty;
    shelf = Published(elsewhere);
    assert(!shelf.texts.count("ffr.items.row0") && !shelf.ints["ffr.items.use"] && !shelf.ints["ffr.items.eq"] && !shelf.ints["ffr.items.list"]);
    const EdenDsmodImageSink skip = [](void*, uint32_t, uint32_t, const uint8_t*, size_t) {};
    assert(MapPicture(&bag, last.substr(std::strlen(kKeys)), nullptr, skip));  // (its picture, from the page's state)

    // the Logs window: of a log of 2500 lines (varied heights), the newest as the host's strips, their foot followed, a new line moving
    // the follow; Earlier (the first strip only) a window back from its top, which new lines do not move, down to the first line;
    // Latest (always: the module cannot see a reader who left the foot by hand) and the tab back to the foot; elsewhere no strips
    Instance logs;
    logs.state = Loaded();
    for (int i = 0; i < 2500; ++i) logs.talk.seen.push_back({i % 5 ? "Speaker" : "", "L" + std::to_string(i) + std::string(size_t(i % 4), '\n')});
    logs.view.tab = ffr::kTabParty;
    assert(OnAction(&logs, "tab", ffr::kTabDialog) == EDEN_DSMOD_TRUE);
    auto lay = [&logs] { MakeDialogDoc(&logs, logs.state, logs.view, PageArt(&logs)); };
    lay();
    auto logged = Published(logs);
    const int64_t foot = logged.ints["ffr.dlog.h"], strips = logged.ints["ffr.dlog.n"];
    assert(foot > ffr::kDialogDocH && strips == (foot + ffr::kDialogStripH - 1) / ffr::kDialogStripH && strips <= ffr::kDialogStripMax);
    assert(logged.ints["ffr.dlog.follow"] == foot - 1 && logged.ints["ffr.dlog.reset"] == 1 && logs.state.dialog_first == 2300);
    assert(logged.texts.count("ffr.dlog." + std::to_string(strips - 1)) && !logged.texts.count("ffr.dlog." + std::to_string(strips)));
    const std::string strip = logged.texts["ffr.dlog.0"];
    assert(MapPicture(&logs, strip.substr(std::strlen(kKeys)), nullptr, skip));
    logs.talk.seen.push_back({"Speaker", "new"});
    FillDialog(&logs, logs.state);
    lay();
    logged = Published(logs);
    assert(logged.ints["ffr.dlog.follow"] == logged.ints["ffr.dlog.h"] - 1 && logged.texts["ffr.dlog.0"] != strip && logs.state.dialog_first == 2301);
    assert(!MapPicture(&logs, strip.substr(std::strlen(kKeys)), nullptr, skip));  // (a strip of the former picture)
    assert(OnAction(&logs, "dearlier", 1) == EDEN_DSMOD_FALSE);
    assert(OnAction(&logs, "dearlier", 0) == EDEN_DSMOD_TRUE && logs.view.dialog_first == 2301 - ffr::kTalkWindow + ffr::kTalkOverlap);
    lay();
    logged = Published(logs);
    assert(logged.ints["ffr.dlog.follow"] == -1 && logged.ints["ffr.dlog.reset"] == 2);
    const int held = logs.state.dialog_first;
    logs.talk.seen.push_back({"Speaker", "later"});
    FillDialog(&logs, logs.state);
    lay();
    assert(logs.state.dialog_first == held && Published(logs).ints["ffr.dlog.follow"] == -1);
    int earlier = 1;
    while (OnAction(&logs, "dearlier", 0) == EDEN_DSMOD_TRUE) lay(), ++earlier;
    assert(earlier == 12 && logs.state.dialog_first == 0 && logs.state.dialog.front().text == "L0");
    const int64_t reset = Published(logs).ints["ffr.dlog.reset"];
    assert(OnAction(&logs, "dlatest", 0) == EDEN_DSMOD_TRUE && logs.view.dialog_first == -1);
    lay();
    logged = Published(logs);
    assert(logged.ints["ffr.dlog.reset"] == reset + 1 && logged.ints["ffr.dlog.follow"] == logged.ints["ffr.dlog.h"] - 1);
    assert(OnAction(&logs, "dlatest", 0) == EDEN_DSMOD_TRUE && Published(logs).ints["ffr.dlog.reset"] == reset + 2);
    assert(OnAction(&logs, "tab", ffr::kTabParty) == EDEN_DSMOD_TRUE);
    lay();
    logged = Published(logs);
    assert(logged.ints["ffr.dlog.h"] == 0 && logged.ints["ffr.dlog.follow"] == -1 && !logged.texts.count("ffr.dlog.0"));
    assert(OnAction(&logs, "dlatest", 0) == EDEN_DSMOD_FALSE);

    // the Bestiary's list: the module publishes its rows' keys while it shows (with their count and height, always); a tap on a row
    // chooses its entry (again: none), on a header nothing
    Instance list;
    std::vector<ffr::BestiaryEntry> many;
    for (int i = 0; i < 300; ++i) {
        ffr::BestiaryEntry e{i + 1};
        if (i % 16) e.race = {i % 16, "Race" + std::to_string(i % 16)};
        many.push_back(e);
    }
    list.state = Loaded();
    list.state.bestiary = ffr::GroupBestiary(many);
    list.view.tab = ffr::kTabBestiary;
    auto listed = Published(list);
    assert(listed.ints["ffr.dex.n"] == 316 && listed.ints["ffr.dex.h"] == 316 * ffr::kDexRowH && listed.texts.count("ffr.dex.row315"));
    assert(listed.texts["ffr.dex.row1"].rfind("module:ffr:dx:", 0) == 0 && listed.ints["ffr.dex.follow"] == -1);
    list.view.tab = ffr::kTabMap;
    listed = Published(list);
    assert(!listed.texts.count("ffr.dex.row0") && listed.ints["ffr.dex.h"] == 316 * ffr::kDexRowH);
    list.view.tab = ffr::kTabBestiary;
    const int first = list.state.bestiary[0].id;
    assert(OnAction(&list, "drow", 1) == EDEN_DSMOD_TRUE && list.view.dex_sel == first);
    assert(OnAction(&list, "drow", 1) == EDEN_DSMOD_TRUE && list.view.dex_sel == -1);
    assert(OnAction(&list, "drow", 316) == EDEN_DSMOD_FALSE);
    // the rail: a cell per group (all of them published, the rail scrolls), a tap jumps to its group's header and lights its cell
    listed = Published(list);
    assert(listed.ints["ffr.dex.rails"] == 16 && listed.texts.count("ffr.dex.rail15") && listed.texts["ffr.dex.rail0"].rfind("module:ffr:rl:", 0) == 0);
    const auto before_rail = ViewKey(list.view);
    assert(OnAction(&list, "drail", 2) == EDEN_DSMOD_TRUE && list.view.dex_rail == 3 && ViewKey(list.view) != before_rail);
    const auto list_rows = ffr::DexList(list.state, list.view);
    int third = -1;
    for (int i = 0; i < int(list_rows.size()) && third < 0; ++i) if (list_rows[size_t(i)].header && list.state.bestiary[size_t(list_rows[size_t(i)].entry)].race.value == 3) third = i;
    assert(Published(list).ints["ffr.dex.follow"] == ffr::DexJumpTarget(list_rows, third));
    assert(OnAction(&list, "drail", 16) == EDEN_DSMOD_FALSE);
    // a jump to a folded group unfolds it; another game keeps the folds (with the sort and the filters)
    list.view.dex_folded = {3, 4};
    assert(OnAction(&list, "drail", 2) == EDEN_DSMOD_TRUE && list.view.dex_folded == std::vector<int>{4});

    // the filters: each one toggled by its tap, a new page key and the list at its top; the choice moves to the first monster shown
    // when the one chosen is hidden; Here only on a known map; kept when another game starts
    Instance filt;
    filt.state = Loaded();
    filt.state.map.valid = true, filt.state.map.map_id = 2010;
    filt.view.tab = ffr::kTabBestiary;
    ffr::BestiaryEntry boss{7}, small{8};
    boss.boss = true, small.locations[2010] = "";
    filt.state.bestiary = filt.dex.entries = {small, boss};  // (the module's own log too: a sort or Races orders it again)
    filt.view.dex_sel = 8;
    const auto plain = ViewKey(filt.view);
    const int resets = filt.dex_reset;
    assert(OnAction(&filt, "dfilter", 0) == EDEN_DSMOD_TRUE && filt.view.dex_filters == ffr::kDexBoss && ViewKey(filt.view) != plain);
    assert(filt.view.dex_sel == 7 && filt.dex_reset == resets + 1);  // (8 hidden: the first shown)
    assert(OnAction(&filt, "dfilter", 0) == EDEN_DSMOD_TRUE && filt.view.dex_filters == 0 && filt.view.dex_sel == 7);
    assert(OnAction(&filt, "dfilter", 2) == EDEN_DSMOD_FALSE);  // (no Undefeated any more)
    filt.state.map.valid = false;
    assert(OnAction(&filt, "dfilter", 1) == EDEN_DSMOD_FALSE);  // (Here: the map not known)
    filt.state.map.valid = true;
    assert(OnAction(&filt, "dfilter", 1) == EDEN_DSMOD_TRUE && OnAction(&filt, "dfilter", 0) == EDEN_DSMOD_TRUE);
    assert(filt.view.dex_filters == (ffr::kDexHere | ffr::kDexBoss) && ffr::DexList(filt.state, filt.view).empty());  // (Boss and Here)
    assert(OnAction(&filt, "dfilter", 0) == EDEN_DSMOD_TRUE && ffr::DexList(filt.state, filt.view).size() == 2);  // (Here: 8, its header)
    // Races: on (the groups, a header each, the rail), off (the list alone, its own region, no rail), a new page key each time
    auto races = Published(filt);
    assert(filt.view.dex_races && races.ints["ffr.dex.races"] == 1 && races.ints["ffr.dex.flat"] == 0 && races.ints["ffr.dex.rails"] == 1);
    const auto grouped = ViewKey(filt.view);
    const int before = filt.dex_reset;
    assert(OnAction(&filt, "draces", 0) == EDEN_DSMOD_TRUE && !filt.view.dex_races && ViewKey(filt.view) != grouped && filt.dex_reset == before + 1);
    races = Published(filt);
    assert(races.ints["ffr.dex.races"] == 0 && races.ints["ffr.dex.flat"] == 1 && races.ints["ffr.dex.rails"] == 0 && !races.texts.count("ffr.dex.rail0"));
    assert(ffr::DexList(filt.state, filt.view).size() == 1 && !ffr::DexList(filt.state, filt.view)[0].header);  // (Here: 8 alone)
    assert(races.texts["ffr.dex.row0"].rfind("module:ffr:dx:e:1:", 0) == 0);  // (a row as wide as the list's place)
    assert(OnAction(&filt, "draces", 0) == EDEN_DSMOD_TRUE && filt.view.dex_races && ViewKey(filt.view) == grouped);
    filt.view.tab = ffr::kTabParty;
    assert(OnAction(&filt, "draces", 0) == EDEN_DSMOD_FALSE && OnAction(&filt, "dfilter", 0) == EDEN_DSMOD_FALSE);
    // a monster opened from the map's drawer, in either mode: the filters that hide it are lifted, its group unfolded, its row followed
    for (const bool grouping : {true, false}) {
        filt.view.tab = ffr::kTabMap, filt.view.dex_races = grouping;
        filt.view.dex_filters = ffr::kDexHere;  // (7 was not met here)
        filt.view.dex_folded = {0};  // (7 has no race: "Other", folded)
        OpenBestiary(&filt, 7);
        assert(filt.view.dex_filters == 0 && filt.view.dex_sel == 7 && filt.view.dex_folded.empty() && filt.view.dex_races == grouping);
        assert(Published(filt).ints["ffr.dex.follow"] >= 0);
    }
    filt.view.dex_filters = ffr::kDexBoss, filt.view.dex_folded = {5}, filt.view.dex_races = false;
    ffr::GameState later;
    later.in_game = later.save_ok = true, later.play_time = 120;
    ffr::TalkState none_said{true, false, {}};
    StepTalk(&filt, none_said, later);
    later.play_time = 3;
    StepTalk(&filt, none_said, later);
    assert(filt.view.dex_filters == ffr::kDexBoss && filt.view.dex_folded == std::vector<int>{5} && !filt.view.dex_races);  // (kept for the launch)

    // the victory's Rewards / Report: the switch over the results only, a new page key, and each victory opens on the Rewards
    Instance won;
    won.view.tab = ffr::kTabBattle;
    won.state.in_battle = true;
    assert(OnAction(&won, "vview", 1) == EDEN_DSMOD_FALSE);  // (no results yet)
    ffr::GameState results = won.state;
    results.result.showing = true;
    StepResults(&won, results);
    won.state = results;
    const auto rewards = ViewKey(won.view);
    assert(OnAction(&won, "vview", 1) == EDEN_DSMOD_TRUE && won.view.victory_view == 1 && ViewKey(won.view) != rewards);
    assert(OnAction(&won, "vview", 1) == EDEN_DSMOD_FALSE && OnAction(&won, "vview", 2) == EDEN_DSMOD_FALSE);
    StepResults(&won, results);  // (the same results: the choice stays)
    assert(won.view.victory_view == 1);
    ffr::GameState fighting = results;
    fighting.result.showing = false;
    StepResults(&won, fighting);
    won.state = fighting;
    StepResults(&won, results);  // the next victory: the Rewards again
    assert(won.view.victory_view == 0);

    // The sensor's published colour and position feed the ring drawn by the manifest.
    Instance field;
    MapState(field, false, false, -1);
    field.have_live = true;
    field.sensor.level = 1;
    field.sensor.r = field.sensor.g = 1;
    field.sensor.b = 0;
    auto sensed = Published(field);
    assert(sensed.ints["ffr.map.pulse_y"] && !sensed.ints["ffr.map.pulse_g"] && !sensed.ints["ffr.map.pulse_r"]);
    assert(sensed.floats.count("ffr.map.pulse_y0.x") && sensed.floats.count("ffr.map.pulse_y0.y"));
    const std::string source = sensed.texts["ffr.map.pulse_y0.src"];
    assert(source == "module:ffr:pulse:ffff00");
    Pic ring;
    assert(MapPicture(&field, source.substr(std::strlen(kKeys)), &ring, keep));
    assert(ring.w == 256 && ring.h == 256);
    assert(ring.px[(128 * 256 + 128) * 4 + 3] == 0);
    assert(ring.px[(128 * 256 + 10) * 4 + 3] > 200);
    field.pulse_hold_until = NowMs() + 5000;
    assert(!Published(field).ints["ffr.map.pulse_y"]);

    for (const std::string name : {"hud", "hud_off"}) {
        Pic icon;
        assert(MapPicture(&field, "btn:" + name, &icon, keep));
        assert(icon.w == 96 && icon.h == 96);
        bool red = false;
        for (size_t i = 0; i < icon.px.size(); i += 4)
            red |= icon.px[i] > 225 && icon.px[i+1] < 130 && icon.px[i+2] < 120;
        assert(red == (name.find("off") != std::string::npos));
    }
}


void PrintGates() {
    std::vector<std::pair<std::string, std::map<std::string, int64_t>>> states;
    auto tab = [&](const char* name, int t, int member = -1) {
        Instance in;
        in.state = Loaded();
        in.view.tab = t, in.view.member = member;
        states.push_back({name, Gates(in)});
    };
    tab("party", ffr::kTabParty), tab("party_detail", ffr::kTabParty, 0), tab("items", ffr::kTabItems), tab("quests", ffr::kTabQuests);
    for (bool all : {false, true}) {  // its Visions: a member's, everyone's
        Instance in;
        in.state = Loaded();
        in.view.tab = ffr::kTabItems, in.view.item_cat = ffr::kVisionsCat, in.view.vis_all = all;
        states.push_back({all ? "items_visions_all" : "items_visions", Gates(in)});
    }
    for (int cat : {1, 2}) {  // the Items tab's two other layouts: the equipment, a list
        Instance in;
        in.state = Loaded();
        in.view.tab = ffr::kTabItems, in.view.item_cat = cat;
        states.push_back({cat == 1 ? "items_eq" : "items_list", Gates(in)});
    }
    tab("bestiary", ffr::kTabBestiary), tab("logs", ffr::kTabDialog);
    {
        Instance in;
        in.state = Loaded();
        in.view.tab = ffr::kTabBestiary, in.view.dex_races = false;
        states.push_back({"bestiary_flat", Gates(in)});
    }
    {
        Instance in;
        MapState(in, false, false, -1);
        states.push_back({"map_town", Gates(in)});
    }
    {
        Instance in;
        MapState(in, true, false, -1);
        states.push_back({"map_world", Gates(in)});
    }
    {
        Instance in;
        MapState(in, true, false, 3000);
        states.push_back({"map_world_card", Gates(in)});
    }
    {
        Instance in;
        MapState(in, false, true, 3000);
        states.push_back({"map_world_from_town_card", Gates(in)});
    }
    {
        Instance in;
        MapState(in, false, false, -1);
        ffr::BestiaryEntry goblin{5};
        goblin.locations = {{2010, "Kol"}}, goblin.drops.item[0] = 101;
        in.state.bestiary = {goblin};
        in.view.drawer_monsters = in.view.drawer_loot = true;
        states.push_back({"map_town_drawers", Gates(in)});
    }
    {
        Instance in;
        Battle(in, false);
        states.push_back({"commands", Gates(in)});
        states.push_back({"turn_order", Gates(in, 1)});
    }
    {
        Instance in;
        Battle(in, true);
        states.push_back({"victory_rewards", Gates(in)});
        in.view.victory_view = 1;
        states.push_back({"victory_report", Gates(in)});
    }
    std::printf("{");
    for (size_t i = 0; i < states.size(); ++i) {
        std::printf("%s\n\"%s\": {", i ? "," : "", states[i].first.c_str());
        bool first = true;
        for (const auto& [k, v] : states[i].second) std::printf("%s\"%s\": %lld", first ? "" : ", ", k.c_str(), (long long)v), first = false;
        std::printf("}");
    }
    std::printf("\n}\n");
}
