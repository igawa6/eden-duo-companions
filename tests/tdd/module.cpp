// Compile the native callback implementation into this host-only test translation unit.
#include "0100606026F12000.cpp"
#include <cassert>

void SessionChecks() {
    ffr::MapState map;
    map.valid = true;
    map.texture = "town";
    map.bw = map.bh = 100;
    map.icons = {{2, 3, "shop"}, {2, 3, "shop"}, {2, 3, "inn"}};
    assert(Frame(map).icons.size() == 2);
    map.icons.clear();
    assert(Frame(map).icons.empty());
    map.valid = false;
    assert(Frame(map).mode == 0);
    Instance in;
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

    // the common background carries the derived logo (ffr_logo.inc), not only the base color
    ffr::Canvas page(ffr::kW, ffr::kH);
    ffr::Background(page);
    const auto& px = page.pixels();
    size_t marked = 0;
    for (size_t i = 0; i < px.size(); i += 4) marked += px[i] != px[0] || px[i + 1] != px[1] || px[i + 2] != px[2];
    assert(marked > 10000);
}
