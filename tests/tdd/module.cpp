// Compile the native callback implementation into this host-only test translation unit.
#include "0100606026F12000.cpp"
#include <cassert>
#include <set>

// ---- The gates per state ----
// What the module publishes in each representative state, from its own Sample: tests/tdd/test_manifest.py runs
// `dsmod-ffr-test gates` and checks the manifest's tap areas against them, state by state.
namespace {
struct GateHost {
    EdenDsmodHostApi api{};
    std::map<std::string, int64_t> ints;
    std::map<std::string, std::string> texts;
    std::set<std::string> floats;
    int64_t turn_view = 0, markers = 1;

    GateHost() {
        api.userdata = this;
        api.publish_i64 = [](void* p, const char* k, int64_t v) { static_cast<GateHost*>(p)->ints[k] = v; };
        api.publish_f64 = [](void* p, const char* k, double) { static_cast<GateHost*>(p)->floats.insert(k); };
        api.publish_text = [](void* p, const char* k, const char* v) { static_cast<GateHost*>(p)->texts[k] = v; };
        api.read_memory = [](void*, uint64_t, void*, size_t) -> EdenDsmodBool { return EDEN_DSMOD_FALSE; };
        api.get_i64 = [](void* p, const char* k, int64_t fallback) -> int64_t {
            const auto* h = static_cast<GateHost*>(p);
            return std::strcmp(k, "@flag:ffr.turn_view") == 0 ? h->turn_view : std::strcmp(k, "@flag:ffr.markers") == 0 ? h->markers : fallback;
        };
    }
};

// Everything one sample publishes, with the Markers box as given
GateHost Published(Instance& in, int64_t markers) {
    GateHost h;
    h.markers = markers;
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


void SessionChecks() {
    ffr::MapState map;
    map.valid = true;
    map.texture = "town";
    map.bw = map.bh = 100;
    map.icons = {{2, 3, "shop"}, {2, 3, "shop"}, {2, 3, "inn"}};
    assert(Frame(map).icons.size() == 2);
    map.icons.clear();
    assert(Frame(map).icons.empty());
    // a dense town: more raw entries than the manifest's markers, many of them the same marker read twice; the frame keeps
    // kMaxIcons distinct ones and every objective
    for (int i = 0; i < 90; ++i) {
        map.icons.push_back({double(i % 10), double(i / 10), "shop"});
        map.icons.push_back({double(i % 10), double(i / 10), "shop"});
    }
    map.goals = {{5, 5, true, false}, {1, 9, false, true}};
    const MapFrame dense = Frame(map);
    assert(int(dense.icons.size()) == kMaxIcons && dense.goal.size() == 2);
    for (size_t i = 0; i < dense.icons.size(); ++i)
        for (size_t j = i + 1; j < dense.icons.size(); ++j)
            assert(dense.icons[i].x != dense.icons[j].x || dense.icons[i].y != dense.icons[j].y);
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
    StepTalk(&scene, talk, game);
    assert(scene.view.tab == ffr::kTabDialog && scene.talk.automatic);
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

    // the common background carries the derived logo (ffr_logo.inc) once a game is loaded, not only the base color
    auto marks = [](const ffr::Canvas& page) {
        const auto& px = page.pixels();
        size_t marked = 0;
        for (size_t i = 0; i < px.size(); i += 4) marked += px[i] != px[0] || px[i + 1] != px[1] || px[i + 2] != px[2];
        return marked;
    };
    ffr::Canvas page(ffr::kW, ffr::kH);
    ffr::Background(page, true);
    assert(marks(page) > 10000);
    ffr::Background(page, false);  // before a game is loaded the game shows its own logo: the same tint, no logo
    assert(marks(page) == 0);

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

    // the quest pin follows the same map projection as the game's other markers
    ffr::MapState town;
    town.valid = true;
    town.texture = "Test";
    town.bw = town.bh = 100;
    town.icons = {{0, 0, "!"}, {0, 0, "!"}};
    const auto frame = Frame(town);
    assert(frame.icons.size() == 1 && frame.icons[0].src == "module:ffr:goal:available");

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
    assert(OnAction(&dex, "dsort", ffr::kDexByName) == EDEN_DSMOD_FALSE && OnAction(&dex, "dsort", ffr::kDexSortCount) == EDEN_DSMOD_FALSE);
    assert(OnAction(&dex, "dsort", ffr::kDexByLevel) == EDEN_DSMOD_TRUE && dex.view.dex_sort == ffr::kDexByLevel);
    assert((order() == std::vector<int>{30, 20, 10}) && dex.view.dex_sel == 10);
    assert(OnAction(&dex, "dsort", ffr::kDexByEncounter) == EDEN_DSMOD_TRUE);
    assert(dex.view.dex_sort == ffr::kDexByEncounter && (order() == std::vector<int>{30, 10, 20}));
    // a tap on the header folds its group (the choice stays), again unfolds it; off the Bestiary, the tabs do nothing
    const auto unfolded = ViewKey(dex.view);
    assert(OnAction(&dex, "drow", 0) == EDEN_DSMOD_TRUE && dex.view.dex_folded == std::vector<int>{0} && dex.view.dex_sel == 10);
    assert(ViewKey(dex.view) != unfolded && ffr::DexList(dex.state, dex.view).size() == 1);
    assert(OnAction(&dex, "drow", 0) == EDEN_DSMOD_TRUE && dex.view.dex_folded.empty());
    dex.view.tab = ffr::kTabParty;
    assert(OnAction(&dex, "dsort", ffr::kDexByWins) == EDEN_DSMOD_FALSE && dex.view.dex_sort == ffr::kDexByEncounter);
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
    const int64_t second = int64_t(ffr::kDrawerHeadH + ffr::kDrawerRowH + 10);  // (the bat's row; x 0 in the panel)
    assert(OnAction(&maps, "mtap", int64_t(ffr::kDrawerHeadH - 10)) == EDEN_DSMOD_FALSE);  // (its header)
    assert(OnAction(&maps, "mtap", second) == EDEN_DSMOD_TRUE && maps.view.tab == ffr::kTabBestiary && maps.view.dex_sel == 6);
    const auto rows = ffr::DexRows(maps.state.bestiary);
    int bat_row = -1;
    for (int i = 0; i < int(rows.size()); ++i) if (!rows[size_t(i)].header && maps.state.bestiary[size_t(rows[size_t(i)].entry)].id == 6) bat_row = i;
    auto jumped = Published(maps, 1);  // (the list scrolls to its row: a reset, then the follow target, held a moment)
    assert(jumped.ints["ffr.dex.follow"] == ffr::DexJumpTarget(rows, bat_row) && jumped.ints["ffr.dex.reset"] == 1);
    assert(Published(maps, 1).ints["ffr.dex.follow"] == ffr::DexJumpTarget(rows, bat_row));
    maps.dex_follow_until = 0;  // (the moment past: the list is the finger's again)
    assert(Published(maps, 1).ints["ffr.dex.follow"] == -1);
    maps.view.tab = ffr::kTabMap;
    OnAction(&maps, "drawer", 0);
    assert(!maps.view.drawer_monsters && OnAction(&maps, "mtap", second) == EDEN_DSMOD_FALSE);  // (closed: nothing to tap)

    // the Markers box unticked: every marker goes but the player (icons and NPC marks, objectives, edge arrows, the world's pins and
    // their names), the islands stay; the box's own picture says it, and the page key follows it
    Instance marked;
    MapState(marked, false, false, -1);
    marked.state.map.icons = {{1, 1, "ICON_MAP_L_Shop"}, {2, 2, "!"}};
    marked.state.map.goals = {{1, 2, true, false}};
    marked.frame = Frame(marked.state.map);
    auto on = Published(marked, 1);
    assert(on.texts.count("ffr.map.icon0.src") && on.texts.count("ffr.map.icon1.src") && on.texts.count("ffr.map.goal0.src"));
    assert(on.ints["ffr.map.markers"] == 1 && on.texts["ffr.map.markers_src"] == "module:ffr:chk:1" && marked.view.markers);
    const auto shown = ViewKey(marked.view);
    auto off = Published(marked, 0);
    assert(!off.texts.count("ffr.map.icon0.src") && !off.texts.count("ffr.map.goal0.src") && off.floats.count("ffr.map.px") == on.floats.count("ffr.map.px"));
    assert(off.texts["ffr.map.markers_src"] == "module:ffr:chk:0" && !marked.view.markers && ViewKey(marked.view) != shown);
    Instance world;
    MapState(world, true, false, -1);
    on = Published(world, 1), off = Published(world, 0);
    assert(on.texts.count("ffr.map.lm0.src") && !off.texts.count("ffr.map.lm0.src") && !off.texts.count("ffr.map.lmn0.src"));
    assert(on.texts.count("ffr.map.isl0_0.src") && off.texts.count("ffr.map.isl0_0.src"));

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
    auto listed = Published(list, 1);
    assert(listed.ints["ffr.dex.n"] == 316 && listed.ints["ffr.dex.h"] == 316 * ffr::kDexRowH && listed.texts.count("ffr.dex.row315"));
    assert(listed.texts["ffr.dex.row1"].rfind("module:ffr:dx:", 0) == 0 && listed.ints["ffr.dex.follow"] == -1);
    list.view.tab = ffr::kTabMap;
    listed = Published(list, 1);
    assert(!listed.texts.count("ffr.dex.row0") && listed.ints["ffr.dex.h"] == 316 * ffr::kDexRowH);
    list.view.tab = ffr::kTabBestiary;
    const int first = list.state.bestiary[0].id;
    assert(OnAction(&list, "drow", 1) == EDEN_DSMOD_TRUE && list.view.dex_sel == first);
    assert(OnAction(&list, "drow", 1) == EDEN_DSMOD_TRUE && list.view.dex_sel == -1);
    assert(OnAction(&list, "drow", 316) == EDEN_DSMOD_FALSE);
    // the rail: a cell per group (all of them published, the rail scrolls), a tap jumps to its group's header and lights its cell
    listed = Published(list, 1);
    assert(listed.ints["ffr.dex.rails"] == 16 && listed.texts.count("ffr.dex.rail15") && listed.texts["ffr.dex.rail0"].rfind("module:ffr:rl:", 0) == 0);
    const auto before_rail = ViewKey(list.view);
    assert(OnAction(&list, "drail", 2) == EDEN_DSMOD_TRUE && list.view.dex_rail == 3 && ViewKey(list.view) != before_rail);
    const auto list_rows = ffr::DexList(list.state, list.view);
    int third = -1;
    for (int i = 0; i < int(list_rows.size()) && third < 0; ++i) if (list_rows[size_t(i)].header && list.state.bestiary[size_t(list_rows[size_t(i)].entry)].race.value == 3) third = i;
    assert(Published(list, 1).ints["ffr.dex.follow"] == ffr::DexJumpTarget(list_rows, third));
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
    filt.state.bestiary = {small, boss};
    filt.view.dex_sel = 8;
    const auto plain = ViewKey(filt.view);
    const int resets = filt.dex_reset;
    assert(OnAction(&filt, "dfilter", 0) == EDEN_DSMOD_TRUE && filt.view.dex_filters == ffr::kDexBoss && ViewKey(filt.view) != plain);
    assert(filt.view.dex_sel == 7 && filt.dex_reset == resets + 1);  // (8 hidden: the first shown)
    assert(OnAction(&filt, "dfilter", 0) == EDEN_DSMOD_TRUE && filt.view.dex_filters == 0 && filt.view.dex_sel == 7);
    assert(OnAction(&filt, "dfilter", 3) == EDEN_DSMOD_FALSE);
    filt.state.map.valid = false;
    assert(OnAction(&filt, "dfilter", 1) == EDEN_DSMOD_FALSE);  // (Here: the map not known)
    filt.state.map.valid = true;
    assert(OnAction(&filt, "dfilter", 2) == EDEN_DSMOD_TRUE && OnAction(&filt, "dfilter", 1) == EDEN_DSMOD_TRUE);
    assert(filt.view.dex_filters == (ffr::kDexHere | ffr::kDexUndefeated));
    // a monster opened from the map's drawer: the filters that hide it are lifted
    filt.state.bestiary[1].defeats = 2;
    filt.view.tab = ffr::kTabMap;
    filt.view.dex_folded = {0};  // (7 has no race: "Other", folded)
    OpenBestiary(&filt, 7);
    assert(filt.view.dex_filters == 0 && filt.view.dex_sel == 7 && filt.view.dex_folded.empty());
    filt.view.dex_filters = ffr::kDexBoss, filt.view.dex_folded = {5};
    ffr::GameState later;
    later.in_game = later.save_ok = true, later.play_time = 120;
    ffr::TalkState none_said{true, false, {}};
    StepTalk(&filt, none_said, later);
    later.play_time = 3;
    StepTalk(&filt, none_said, later);
    assert(filt.view.dex_filters == ffr::kDexBoss && filt.view.dex_folded == std::vector<int>{5});  // (kept for the launch)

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
    tab("bestiary", ffr::kTabBestiary), tab("logs", ffr::kTabDialog);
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
