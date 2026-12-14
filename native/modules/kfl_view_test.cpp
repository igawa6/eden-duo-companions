// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Kirby and the Forgotten Land page values: synthetic progress and names, no game data.
#include "kfl_view.h"

#include <cassert>
#include <cstdio>
#include <map>

namespace {
struct Out {
    std::map<std::string, long long> n;
    std::map<std::string, std::string> t;
    KflView::Sink Sink() {
        return {[this](const std::string& k, long long v) { n[k] = v; },
                [this](const std::string& k, const std::string& v) { t[k] = v; }};
    }
};

// Downtown Grassland (index 2): cleared, 3 hidden of which 2 rescued, missions done/open/secret.
// The Brawl at the Mall (index 6, boss): cleared, all done. The last stage picked: Level1 stage 1.
KflProgress::Progress Progress() {
    KflProgress::Progress p;
    auto& a = p.stages[2];
    a.unlocked = a.cleared = true;
    a.best = 328;
    a.phase = {2, 1, 0, 2};
    a.rescued = {true, true, false, false, false};
    auto& b = p.stages[6];
    b.unlocked = b.cleared = true;
    b.phase = {2, 2, 2, 2};
    p.stages[3].unlocked = true;
    p.last_category = 1, p.last_level = 2, p.last_index = 0;
    p.ability_gotten[3] = p.ability_gotten[14] = true;
    p.evolved[2] = p.blueprint[2] = p.blueprint[36] = true;
    p.figures_got = 64, p.figures_total = 256;
    p.cstage_cleared = 3, p.cstage_total = 57;
    p.town_level = 2;
    p.unlock[14] = 3;
    p.unlock[16] = 1;
    return p;
}

KflData::Data Data() {
    KflData::Data d;
    d.stages[2].name = "Downtown Grassland";
    d.stages[2].hidden = 3;
    d.stages[2].missions = {"Save the hidden Waddle Dees", "Make 5 tulips bloom", "Break the shutter", "Ride the water"};
    d.stages[2].rescue = 0;
    d.stages[3].name = "Through the Tunnel";
    d.stages[3].hidden = 4;
    d.stages[3].missions = {"a", "b", "c", "d"};
    d.stages[3].rescue = 0;
    d.stages[6].name = "The Brawl at the Mall";
    d.stages[6].missions = {"e", "f", "g", "h"};
    d.worlds[1] = "Natural Plains";
    d.town["Title_AbilityRoom"] = "Waddle Dee's Weapons Shop";
    return d;
}

void FindsTheCurrentStage() {
    auto p = Progress();
    assert(KflView::NowStage(p) == 2);
    p.last_index = 4;
    assert(KflView::NowStage(p) == 6);
    p.last_category = 2; // a Treasure Road
    assert(KflView::NowStage(p) == 0);
    p.last_category = 1, p.last_level = 9;
    assert(KflView::NowStage(p) == 0);
}

void CountsWaddleDees() {
    const auto p = Progress();
    const auto d = Data();
    // 2 hidden rescued + 2 missions + goal 2; of 3 + 4 + 2
    assert(KflView::StageDees(p, d, 2) == std::pair(6, 9));
    // boss stage: 4 missions + goal 3; of 4 + 3
    assert(KflView::StageDees(p, d, 6) == std::pair(7, 7));
    // not cleared, nothing done
    assert(KflView::StageDees(p, d, 3) == std::pair(0, 10));
    // Scale the Cement Summit in the game (ComebackedWaddleDeeCount, headless 2026-12-06): 3 of 4
    // cages, "Save the hidden Waddle Dees" open, the other missions done, cleared = 9 of 10. That
    // mission gives no Waddle Dee of its own (its Dees are the cages); the goal gives 3.
    auto q = p;
    auto& c = q.stages[3];
    c.unlocked = c.cleared = true;
    c.rescued = {true, true, true, false, false};
    c.phase = {1, 2, 2, 2};
    assert(KflView::StageDees(q, d, 3) == std::pair(9, 10));
}

void PublishesTheCurrentStage() {
    const auto p = Progress();
    const auto d = Data();
    Out o;
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.n["kfl.now.ok"] == 1);
    assert(o.t["kfl.now.stage_name"] == "Downtown Grassland" && o.t["kfl.now.world_name"] == "Natural Plains");
    assert(o.t["kfl.now.world_pic"] == "module:kfl:lyt/Wmap/Main/Parts/AreaNameBrushShow^u");
    assert(o.n["kfl.now.best"] == 328);
    assert(o.n["kfl.now.hidden"] == 3 && o.n["kfl.now.h0"] == 2 && o.n["kfl.now.h2"] == 1 && o.n["kfl.now.h3"] == 0);
    assert(o.n["kfl.now.m0"] == 2 && o.t["kfl.now.m0.text"] == "Clear the stage");
    assert(o.n["kfl.now.m1"] == 2 && o.t["kfl.now.m1.text"] == "Save the hidden Waddle Dees");
    assert(o.n["kfl.now.m2"] == 1 && o.t["kfl.now.m2.text"] == "Make 5 tulips bloom");
    assert(o.n["kfl.now.m3"] == 0 && o.t["kfl.now.m3.text"] == "???"); // secret: not shown
    assert(o.n["kfl.now.dees"] == 6 && o.n["kfl.now.dees_max"] == 9);
}

void PrefersTheStageBeingPlayed() {
    auto p = Progress();
    p.place = 4, p.live_level = 1, p.live_stage = 2; // in Through the Tunnel; the map still says stage 1
    assert(KflView::NowStage(p) == 3);
    const auto d = Data();
    Out o;
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.t["kfl.now.stage_name"] == "Through the Tunnel" && o.t["kfl.now.mode"] == "PLAYING NOW");
    p.place = 1; // back in town: the last stage, marked as such
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.t["kfl.now.stage_name"] == "Downtown Grassland" && o.t["kfl.now.mode"] == "LAST PLAYED");
    p.place = 4, p.live_level = 9; // no such stage: the last one
    assert(KflView::NowStage(p) == 2);
}

void ShowsTheStageBeingPlayedLive() {
    // in Downtown Grassland: the tulips and the third cage done just now, the save not written yet
    auto p = Progress();
    p.place = 4, p.live_level = 1, p.live_stage = 1;
    p.live_ok = true;
    p.live_phase = {2, 2, 0, 2};
    p.live_rescued = {true, true, true, false, false};
    const auto d = Data();
    Out o;
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.n["kfl.now.m2"] == 2 && o.n["kfl.now.h2"] == 2);
    assert(o.n["kfl.now.dees"] == 3 + 2 + 3 && o.n["kfl.now.dees_max"] == 9);
    assert(o.t["kfl.row0.dees"] == "8/9");
    p.live_phase = {0, 0, 0, 0}; // live never takes back what the save has
    p.live_rescued = {};
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.n["kfl.now.m2"] == 1 && o.n["kfl.now.h0"] == 2 && o.n["kfl.now.dees"] == 6);
    p.place = 2; // on the world map the live values are old: not used
    p.live_phase = {2, 2, 2, 2};
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.n["kfl.now.m2"] == 1);
}

void ShowsHowFarAMissionIs() {
    // in Downtown Grassland, "Make 5 tulips bloom" open with 2 done: "2/5" beside it, live only
    auto p = Progress();
    p.place = 4, p.live_level = 1, p.live_stage = 1;
    p.live_ok = true;
    p.live_phase = {1, 1, 1, 0};
    p.live_count = {1, 2, 0, 0};
    auto d = Data();
    d.stages[2].target = {3, 5, 0, 0};
    Out o;
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.t["kfl.now.m2.count"] == "2/5");
    assert(o.t["kfl.now.m1.count"].empty()); // the cages show as Waddle Dees already
    assert(o.t["kfl.now.m3.count"].empty()); // no goal number
    assert(o.t["kfl.now.m4.count"].empty()); // not unlocked yet
    p.live_phase = {1, 2, 1, 0}; // done: the star says it
    p.live_count = {1, 5, 0, 0};
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.t["kfl.now.m2.count"].empty());
    p.place = 2; // left the stage: the run's counts are gone
    p.live_phase = {1, 1, 1, 0}, p.live_count = {1, 2, 0, 0};
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.t["kfl.now.m2.count"].empty());
}

void CountsAMissionDoneOnceItsGoalIsReached() {
    // "Make 5 tulips bloom" with 5 done in this run: done at once, before the game's own result
    auto p = Progress();
    p.place = 4, p.live_level = 1, p.live_stage = 1;
    p.live_ok = true;
    p.live_phase = {1, 1, 0, 0};
    p.live_count = {0, 5, 0, 0};
    auto d = Data();
    d.stages[2].target = {3, 5, 0, 0};
    Out o;
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.n["kfl.now.m2"] == 2);
    p.live_count = {0, 4, 0, 0}; // one short: still open
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.n["kfl.now.m2"] == 1 && o.t["kfl.now.m2.count"] == "4/5");
}

void KeepsTheStageJustLeft() {
    // Concrete Isles was last on the map; the player plays Downtown Grassland, then leaves it. Until the
    // game writes the map entry (a moment later) NOW must stay on Downtown Grassland.
    auto p = Progress();
    p.last_index = 1; // Through the Tunnel on the map
    KflView::Recent r;
    p.place = 4, p.live_level = 1, p.live_stage = 1;
    KflView::Track(r, p);
    assert(KflView::NowStage(p) == 2);
    p.place = 2, p.live_level = p.live_stage = -1; // world map, entry not written yet
    KflView::Track(r, p);
    assert(KflView::NowStage(p) == 2 && p.recent_level == 1 && p.recent_stage == 1);
    p.last_index = 0; // the game wrote it
    KflView::Track(r, p);
    assert(p.recent_level == -1 && KflView::NowStage(p) == 2);
    p.last_index = 1; // picked another stage on the map: that one
    KflView::Track(r, p);
    assert(KflView::NowStage(p) == 3);
}

void HoldsTheStageThroughALoadingScreen() {
    // device 0.14.11: a loading screen inside a stage dropped NOW to the save's values, as if outside
    auto p = Progress();
    KflView::Held h;
    p.place = 4, p.live_level = 1, p.live_stage = 1, p.live_ok = true;
    p.live_phase = {2, 1, 0, 0}, p.live_rescued = {true, false, false, false, false}, p.live_count = {0, 3, 0, 0};
    KflView::Hold(h, p);
    for (const int place : {0, 4}) { // loading: no place yet, or the stage with nothing live
        auto q = Progress();
        q.place = place, q.live_level = place ? 1 : -1, q.live_stage = place ? 1 : -1;
        KflView::Hold(h, q);
        assert(q.place == 4 && q.live_level == 1 && q.live_stage == 1 && q.live_ok);
        assert(q.live_phase == p.live_phase && q.live_rescued == p.live_rescued && q.live_count == p.live_count);
    }
    auto map = Progress(); // left for the world map: no longer held
    map.place = 2;
    KflView::Hold(h, map);
    assert(map.place == 2 && !map.live_ok);
    auto later = Progress(); // and a later loading screen is not this stage's any more
    KflView::Hold(h, later);
    assert(later.place == 0 && !later.live_ok);
    auto other = Progress(); // another stage replaces it at once
    KflView::Hold(h, p);
    other.place = 4, other.live_level = 1, other.live_stage = 2;
    KflView::Hold(h, other);
    assert(other.live_stage == 2 && !other.live_ok);
}

void CountsOnlyTheWorldsWaddleDees() {
    // the game's own total (99 in the pause menu, headless save copy 2026-12-07) is the worlds' sum:
    // the first Waddle Dee (Point of Arrival) is already one of world 1's, so no extra one
    auto p = Progress();
    const auto d = Data();
    Out o;
    KflView::Publish(p, &d, {}, o.Sink());
    const auto without = o.n["kfl.town.dees"], max = o.n["kfl.town.dees_max"];
    p.stages[1].cleared = true; // Point of Arrival
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.n["kfl.town.dees"] == without && o.n["kfl.town.dees_max"] == max);
}

void ShowsOnlyWorldsReached() {
    auto p = Progress(); // stages of world 1 only
    const auto d = Data();
    Out o;
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.n["kfl.w1.open"] == 1 && o.n["kfl.w2.open"] == 0 && o.n["kfl.w6.open"] == 0);
    p.stages[KflData::StageIndex(2, 1)].unlocked = true;
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.n["kfl.w2.open"] == 1);
}

void PublishesTheAbilityDetail() {
    auto p = Progress(); // Bomb and Tornado gotten; Chain Bomb evolved; Storm Tornado: blueprint only
    auto d = Data();
    d.abilities[1] = {"Bomb", "Boom.", 3, 3};
    d.abilities[2] = {"Chain Bomb", "Bombs in a chain.", 6, 3};
    d.abilities[33] = {"Morpho Knight Sword", "Legend.", 10, 10};
    d.abilities[36] = {"Storm Tornado", "Whoosh.", 8, 7};
    Out o;
    KflView::Publish(p, &d, {.ability = 2}, o.Sink());
    assert(o.n["kfl.ab.s1"] == 2 && o.n["kfl.ab.s2"] == 2 && o.n["kfl.ab.s36"] == 1 && o.n["kfl.ab.s33"] == 0);
    assert(o.n["kfl.ab.sel"] == 2 && o.n["kfl.ab.known"] == 1);
    assert(o.t["kfl.ab.name"] == "Chain Bomb" && o.t["kfl.ab.detail"] == "Bombs in a chain.");
    assert(o.t["kfl.ab.icon"] == "module:kfl:lyt/AbilityList/Parts/AbilityListChainBomb^u");
    // stars: 2 full, 1 half, 0 empty
    assert(o.n["kfl.ab.atk0"] == 2 && o.n["kfl.ab.atk2"] == 2 && o.n["kfl.ab.atk3"] == 0);
    assert(o.n["kfl.ab.rap0"] == 2 && o.n["kfl.ab.rap1"] == 1 && o.n["kfl.ab.rap2"] == 0);
    KflView::Publish(p, &d, {.ability = 33}, o.Sink()); // not found yet: no spoiler
    assert(o.n["kfl.ab.known"] == 0 && o.t["kfl.ab.name"] == "???" && o.t["kfl.ab.detail"].empty());
    KflView::Publish(p, &d, {.ability = 36}, o.Sink()); // a blueprint: shown like in the shop
    assert(o.n["kfl.ab.known"] == 1 && o.t["kfl.ab.name"] == "Storm Tornado");
}

void PublishesTheFigureList() {
    auto p = Progress();
    p.figure_got[5] = true;
    auto d = Data();
    d.figures[5] = "Sword";
    d.figures[1] = "Kirby";
    Out o;
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.n["kfl.fig.count"] == 256);
    // element 4 = FigureKind 5: yours; element 0 (Kirby): not yet, only a question mark
    assert(o.t["kfl.fig4.img"] == "module:kfl:f5" && o.t["kfl.fig4.name"] == "Sword");
    assert(o.t["kfl.fig0.img"] == "module:kfl:q" && o.t["kfl.fig0.name"] == "???");
    assert(o.n.count("kfl.fig4.got") == 0); // one picture key per figure carries the state
    // the short picture keys and what they load
    assert(KflView::FigureImage("f5") == "lyt/Figure/List/Parts/FigImg_KirbySword^u");
    assert(KflView::FigureImage("q") == "lyt/Figure/List/Parts/FigureListQuestionmark^t");
    assert(KflView::FigureImage("f0").empty() && KflView::FigureImage("f257").empty());
    assert(KflView::FigureImage("fx").empty() && KflView::FigureImage("lyt/x").empty());
}

void RecoloursTheShopStar() {
    // the game's star is a blue shape the shop colours; 2x1 px: opaque, then transparent
    KirbyAssets::Image star{4, 1, {0, 170, 240, 255, 0, 170, 240, 255, 0, 170, 240, 255, 0, 0, 0, 0}};
    const auto full = KflView::Recolour(star, KflView::StarFill::Full);
    assert(full.rgba[3] == 255 && full.rgba[15] == 0);
    assert(full.rgba[0] == KflView::StarGold[0] && full.rgba[1] == KflView::StarGold[1]);
    const auto empty = KflView::Recolour(star, KflView::StarFill::Empty);
    assert(empty.rgba[0] == KflView::StarEmpty[0] && empty.rgba[2] == KflView::StarEmpty[2]);
    const auto half = KflView::Recolour(star, KflView::StarFill::Half); // left half gold, right half empty
    assert(half.rgba[0] == KflView::StarGold[0] && half.rgba[8] == KflView::StarEmpty[0]);
    assert(KflView::StarKey("gen/star/half") == KflView::StarFill::Half && !KflView::StarKey("gen/star/x"));
}

void PublishesTheRoadList() {
    auto p = Progress(); // world 1 reached, world 2 not
    auto d = Data();
    d.world_roads[1] = {6, 1};
    d.world_roads[2] = {7};
    d.roads[6] = {"Slice!", "Cutter Road"};
    d.roads[1] = {"Boom!", "Bomb Road"};
    p.cstages[6] = {true, true, 83450};
    Out o;
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.n["kfl.road.count"] == 3);
    assert(o.n["kfl.road0.kind"] == 0 && o.t["kfl.road0.text"] == "Natural Plains");
    assert(o.n["kfl.road1.kind"] == 1 && o.t["kfl.road1.text"] == "Cutter Road" && o.t["kfl.road1.sub"] == "Slice!");
    assert(o.n["kfl.road1.state"] == 2 && o.t["kfl.road1.time"] == "1:23.45");
    assert(o.t["kfl.road2.text"] == "???" && o.t["kfl.road2.sub"].empty() && o.n["kfl.road2.state"] == 0);
    assert(o.t["kfl.road2.time"].empty());
}

void PublishesNoStageOnATreasureRoad() {
    auto p = Progress();
    p.last_category = 2;
    const auto d = Data();
    Out o;
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.n["kfl.now.ok"] == 0);
}

void PublishesTheSelectedWorld() {
    const auto p = Progress();
    const auto d = Data();
    Out o;
    KflView::Publish(p, &d, {}, o.Sink()); // follows the current stage
    assert(o.n["kfl.sel.world"] == 1 && o.n["kfl.sel.stage"] == 1);
    assert(o.n["kfl.row0.show"] == 1 && o.n["kfl.row4.show"] == 1 && o.n["kfl.row5.show"] == 0);
    assert(o.n["kfl.row0.state"] == 2 && o.n["kfl.row1.state"] == 1 && o.n["kfl.row2.state"] == 0);
    assert(o.t["kfl.row0.name"] == "Downtown Grassland" && o.n["kfl.row0.sel"] == 1);
    assert(o.t["kfl.row0.dees"] == "6/9" && o.t["kfl.row0.missions"] == "3/5");
    assert(o.t["kfl.row2.name"] == "???"); // locked: no name
    assert(o.t["kfl.sd.stage_name"] == "Downtown Grassland" && o.n["kfl.sd.m2"] == 1);
    Out o2;
    KflView::Publish(p, &d, {1, 5}, o2.Sink());
    assert(o2.n["kfl.sel.stage"] == 5 && o2.t["kfl.sd.stage_name"] == "The Brawl at the Mall" && o2.n["kfl.sd.hidden"] == 0);
    Out o3;
    KflView::Publish(p, &d, {6, 0}, o3.Sink());
    assert(o3.n["kfl.sel.world"] == 6 && o3.n["kfl.sel.stage"] == 1 && o3.n["kfl.row5.show"] == 1);
}

void PublishesTheCollectionAndTown() {
    const auto p = Progress();
    const auto d = Data();
    Out o;
    KflView::Publish(p, &d, {}, o.Sink());
    assert(o.n["kfl.col.ab0"] == 1 && o.n["kfl.col.ab1"] == 0 && o.n["kfl.col.ab11"] == 1 && o.n["kfl.col.abilities"] == 2);
    assert(o.n["kfl.col.evo0"] == 2 && o.n["kfl.col.evo23"] == 1 && o.n["kfl.col.evo1"] == 0);
    assert(o.n["kfl.col.evolved"] == 1 && o.n["kfl.col.blueprints"] == 2);
    assert(o.n["kfl.col.figures"] == 64 && o.n["kfl.col.fig_pct"] == 25 && o.n["kfl.col.roads"] == 3);
    assert(o.n["kfl.town.f0"] == 1 && o.n["kfl.town.f1"] == 1 && o.n["kfl.town.f2"] == 0);
    assert(o.t["kfl.town.f0.name"] == "Waddle Dee's Weapons Shop" && o.t["kfl.town.f2.name"] == "???");
    assert(o.n["kfl.town.level"] == 3);
    assert(o.n["kfl.town.dees"] == 13 && o.n["kfl.town.dees_max"] == 9 + 10 + 7); // 300 with the real game data
}

void PublishesWithoutTheGameNames() {
    const auto p = Progress();
    Out o;
    KflView::Publish(p, nullptr, {}, o.Sink());
    assert(o.n["kfl.now.ok"] == 1 && o.t["kfl.now.stage_name"].empty());
    assert(o.n["kfl.col.abilities"] == 2);
}

void GeneratesRoundBoxes() {
    const auto box = KflView::Generate("round/100/40/20");
    assert(box && box->width == 100 && box->height == 40 && box->rgba.size() == 100 * 40 * 4);
    const auto alpha = [&](int x, int y) { return box->rgba[(static_cast<std::size_t>(y) * 100 + x) * 4 + 3]; };
    assert(alpha(50, 20) == 255);            // inside
    assert(alpha(0, 0) == 0);                // outside the rounded corner
    assert(alpha(50, 0) > 128);              // the straight top edge
    assert(box->rgba[(20 * 100 + 50) * 4] == 255); // white
    const auto sky = KflView::Generate("sky/10/100");
    assert(sky && sky->rgba[3] == 255 && sky->rgba[2] > sky->rgba[0]); // opaque, blue
    assert(!KflView::Generate("round/0/40/20") && !KflView::Generate("round/5000/40/2") && !KflView::Generate("disc/1"));
    assert(!KflView::Generate("round/10/x/2"));
}
} // namespace

int main() {
    HoldsTheStageThroughALoadingScreen();
    FindsTheCurrentStage();
    CountsWaddleDees();
    PublishesTheCurrentStage();
    PrefersTheStageBeingPlayed();
    ShowsTheStageBeingPlayedLive();
    ShowsHowFarAMissionIs();
    CountsAMissionDoneOnceItsGoalIsReached();
    KeepsTheStageJustLeft();
    CountsOnlyTheWorldsWaddleDees();
    ShowsOnlyWorldsReached();
    PublishesTheAbilityDetail();
    PublishesTheFigureList();
    RecoloursTheShopStar();
    PublishesTheRoadList();
    PublishesNoStageOnATreasureRoad();
    PublishesTheSelectedWorld();
    PublishesTheCollectionAndTown();
    PublishesWithoutTheGameNames();
    GeneratesRoundBoxes();
    std::puts("kfl_view_test: all passed");
    return 0;
}
