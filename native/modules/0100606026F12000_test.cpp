// SPDX-FileCopyrightText: Copyright 2026 Daniel Vergara
// SPDX-License-Identifier: GPL-3.0-or-later
// FINAL FANTASY RESONANCE companion: synthetic checks (no game files needed).
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "ffr_assets.h"
#include "ffr_minimap.h"
#include "ffr_pages.h"
#include "ffr_reader.h"
#include "ffr_rich.h"

extern "C" const EdenDsmodModuleApi* eden_dsmod_get_module(uint32_t v, uint64_t h);

namespace {

int g_checks = 0;
#define CHECK(x) (++g_checks, assert(x))

void Put32(std::vector<uint8_t>& b, int32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(uint8_t(uint32_t(v) >> (8 * i)));
}
void PutStr(std::vector<uint8_t>& b, const std::string& s) {  // FString, ANSI, NUL-terminated
    Put32(b, int32_t(s.size() + 1));
    b.insert(b.end(), s.begin(), s.end());
    b.push_back(0);
}

void Abi() {
    CHECK(eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION + 1, EDEN_DSMOD_MODULE_ABI_HASH) == nullptr);
    CHECK(eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH ^ 1) == nullptr);
    const EdenDsmodModuleApi* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    CHECK(api && api->title_id == 0x0100606026F12000ull);
    CHECK(api->supports_build("84E182F72EE1DA4F477804BD05B54C1500000000000000000000000000000000") == EDEN_DSMOD_TRUE);
    CHECK(api->supports_build("84E182F72EE1DA4E477804BD05B54C1500000000000000000000000000000000") == EDEN_DSMOD_FALSE);
    CHECK(api->supports_build("84e182f72ee1da4f477804bd05b54c15") == EDEN_DSMOD_TRUE);  // lower case, no padding
    // the same first 8 bytes, another build: refused (the load plan is bound to the exact id)
    CHECK(api->supports_build("84E182F72EE1DA4F477804BD05B54C1600000000000000000000000000000000") == EDEN_DSMOD_FALSE);
    CHECK(api->supports_build("84E182F72EE1DA4F0000000000000000") == EDEN_DSMOD_FALSE);
    CHECK(api->supports_build("84E182F72EE1DA4F477804BD05B54C1500000000000000000000000000000001") == EDEN_DSMOD_FALSE);
    CHECK(api->supports_build("") == EDEN_DSMOD_FALSE);
    CHECK(api->supports_build(nullptr) == EDEN_DSMOD_FALSE);

    // A companion opened outside a playable field must refuse the minimap action.
    const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    CHECK(ext && ext->on_action);
    EdenDsmodHostApi host{};
    void* instance = api->create(&host, "");
    CHECK(instance);
    CHECK(ext->on_action(instance, "hud", 0) == EDEN_DSMOD_FALSE);
    api->destroy(instance);
}

// The game's minimap as the switch sees it, sampled every 200 ms: RS toggles it, the game shows it again by itself
struct MinimapGame {
    ffr::MinimapSwitch hud;
    int map = 10, area = 1, presses = 0;
    uint64_t widget = 100, now = 5000;
    bool hidden = false, free = true, button = true, deaf = false;
    void Run(uint64_t ms) {
        for (const uint64_t end = now + ms; now < end; now += 200)
            if (hud.Observe(free ? map : -1, area, widget, hidden, free, button, now)) {
                ++presses;
                if (!deaf) hidden = !hidden;
            }
    }
    void Rs() { hidden = !hidden; }  // the player's own press
};

void MinimapModes() {
    using S = ffr::MinimapSwitch;
    {  // closed before the field is ready; a tap sends one press
        MinimapGame g;
        CHECK(!g.hud.Tap(g.now) && std::string(g.hud.Icon()) == "btn:hud_na");
        g.Run(5000);
        CHECK(g.presses == 0 && std::string(g.hud.Icon()) == "btn:hud");
        CHECK(g.hud.Tap(g.now) && !g.hud.Tap(g.now));
        g.Run(1000);
        CHECK(g.presses == 1 && g.hidden && g.hud.want_hidden && std::string(g.hud.Icon()) == "btn:hud_off");
        // hidden in every new zone, again and again, until the player shows it
        for (int zone = 11; zone < 16; ++zone) {
            g.map = zone, ++g.widget, g.hidden = false;
            g.Run(5000);
            CHECK(g.hidden && g.hud.want_hidden && g.presses == zone - 9);
        }
        CHECK(g.hud.Tap(g.now));
        g.Run(5000);
        CHECK(!g.hidden && !g.hud.want_hidden && g.presses == 7);
        g.map = 20, ++g.widget;
        g.Run(5000);
        CHECK(!g.hidden && g.presses == 7);  // shown stays shown
    }
    {  // RS hides and shows it as the switch does
        MinimapGame g;
        g.Run(5000);
        g.Rs(), g.Run(600);
        CHECK(g.hud.want_hidden);
        g.map = 11, g.hidden = false;  // the same widget, another map
        g.Run(5000);
        CHECK(g.hidden && g.presses == 1);
        g.Rs(), g.Run(5000);
        CHECK(!g.hidden && !g.hud.want_hidden && g.presses == 1);
    }
    {  // the game shows it again in the same map: after a battle or a scene (with a new widget or not), in another area
        MinimapGame g;
        g.hidden = true;  // (hidden before the companion started: kept)
        g.Run(5000);
        CHECK(g.hud.want_hidden && g.presses == 0);
        g.free = false, g.Run(3000);
        g.free = true, ++g.widget, g.hidden = false;
        g.Run(5000);
        CHECK(g.hidden && g.presses == 1);
        g.free = false, g.Run(1000);
        g.free = true, g.Run(1000);  // the field is back, and only then the game shows it
        g.hidden = false, g.Run(5000);
        CHECK(g.hidden && g.presses == 2);
        g.area = 2, g.hidden = false, g.Run(5000);
        CHECK(g.hidden && g.presses == 3);
        // shown a moment before the area, the map or the scene it belongs to
        g.hidden = false, g.Run(600), g.area = 3, g.Run(5000);
        CHECK(g.hidden && g.presses == 4);
        g.hidden = false, g.Run(600), g.map = 11, g.Run(5000);
        CHECK(g.hidden && g.presses == 5);
        g.hidden = false, g.Run(600), g.free = false, g.Run(2000), g.free = true, g.Run(5000);
        CHECK(g.hidden && g.presses == 6 && g.hud.want_hidden);
    }
    {  // hidden, then a menu or a door right after it: kept
        MinimapGame g;
        g.Run(5000);
        g.Rs(), g.Run(200), g.free = false, g.Run(2000), g.free = true, g.Run(1000);
        CHECK(g.hud.want_hidden && g.hidden && g.presses == 0);
        MinimapGame d;
        d.Run(5000);
        d.Rs(), d.Run(400), d.map = 11, ++d.widget, d.hidden = false, d.Run(5000);
        CHECK(d.hidden && d.presses == 1);
    }
    {  // presses the game does not take: a few, and the choice is not lost
        MinimapGame g;
        g.hud.want_hidden = true;  // (the last session's)
        g.deaf = true, g.Run(60000);
        CHECK(g.presses == S::kMaxTries && g.hud.want_hidden && !g.hidden);
        g.deaf = false, g.map = 11, g.Run(5000);
        CHECK(g.hidden && g.presses == S::kMaxTries + 1);
    }
    {  // no press while another is being sent, or out of the field
        MinimapGame g;
        g.hud.want_hidden = true;
        g.button = false, g.Run(30000);
        CHECK(g.presses == 0);
        g.button = true, g.free = false, g.Run(5000);
        CHECK(g.presses == 0);
        g.free = true, g.Run(3000);
        CHECK(g.presses == 1 && g.hidden);
    }
}

void Strings() {
    std::vector<uint8_t> b;
    PutStr(b, "Rain");
    Put32(b, -2);  // UTF-16: U+00E9, NUL
    b.insert(b.end(), {0xE9, 0x00, 0x00, 0x00});
    size_t o = 0;
    std::string s;
    CHECK(ffr::ReadFString(b.data(), b.size(), o, s) && s == "Rain" && o == 9);
    CHECK(ffr::ReadFString(b.data(), b.size(), o, s) && s == "\xC3\xA9" && o == b.size());
    std::vector<uint8_t> bad;
    Put32(bad, 100);  // longer than the buffer
    o = 0;
    CHECK(!ffr::ReadFString(bad.data(), bad.size(), o, s));
    bad.clear();
    Put32(bad, -(1 << 21));
    o = 0;
    CHECK(!ffr::ReadFString(bad.data(), bad.size(), o, s));
}

void Locres() {
    // Version 2: 16-byte magic, version, string-table offset, namespaces with keys, then the strings.
    std::vector<uint8_t> b(16, 0x0E);
    b.push_back(2);
    const size_t off_at = b.size();
    b.resize(b.size() + 8);
    Put32(b, 1);  // namespaces
    Put32(b, 0), PutStr(b, "ST_VisionName"), Put32(b, 2);
    Put32(b, 0), PutStr(b, "VisionName13017"), Put32(b, 0), Put32(b, 0);
    Put32(b, 0), PutStr(b, "VisionName13024"), Put32(b, 0), Put32(b, 7);  // out of range: skipped
    const uint64_t off = b.size();
    std::memcpy(b.data() + off_at, &off, 8);
    Put32(b, 1), PutStr(b, "Amelia"), Put32(b, 1);
    std::unordered_map<std::string, std::string> loc;
    CHECK(ffr::ParseLocres(b, loc));
    CHECK(loc.size() == 1 && loc["ST_VisionName\x1fVisionName13017"] == "Amelia");
    b[16] = 9;  // unknown version
    loc.clear();
    CHECK(!ffr::ParseLocres(b, loc));
    std::vector<uint8_t> tiny(20, 0);
    CHECK(!ffr::ParseLocres(tiny, loc));
}

ffr::GameState Sample() {
    ffr::GameState s;
    s.in_game = s.save_ok = true;
    s.party = {1002, 1001};
    for (int id : {1001, 1002, 1003, 1004}) {
        ffr::UnitState u;
        u.id = id, u.hp = 100, u.mp = 10, u.weapon = 10100, u.armor = 11000, u.join = id == 1004 ? 1 : 0;
        s.units.push_back(u);
    }
    s.units[0].vision = 13017;
    s.inventory = {{13017, 1}, {1, 4}, {10100, 1}, {30004, 1}, {20001, 1}, {11000, 0}};
    return s;
}

void Lists() {
    const ffr::GameState s = Sample();
    auto r = ffr::Roster(s);  // the party in order, then the others who joined (1004 has not)
    CHECK(r.size() == 3 && r[0]->id == 1002 && r[1]->id == 1001 && r[2]->id == 1003);
    auto eq = ffr::ItemsOf(s, 1);  // visions are equipment; an empty stack is left out
    CHECK(eq.size() == 2 && eq[0].id == 10100 && eq[1].id == 13017);
    CHECK(ffr::ItemsOf(s, 0).size() == 1 && ffr::ItemsOf(s, 2).size() == 1 && ffr::ItemsOf(s, 3).size() == 1);
}

void Hash() {
    const ffr::GameState s = Sample();
    const uint64_t h = s.Hash();
    CHECK(Sample().Hash() == h);
    auto changed = [&](auto edit) { ffr::GameState t = Sample(); edit(t); return t.Hash() != h; };
    CHECK(changed([](ffr::GameState& t) { t.units[1].vision = 13024; }));
    CHECK(changed([](ffr::GameState& t) { t.units[0].accessories = {12000}; }));
    CHECK(changed([](ffr::GameState& t) { t.units[0].stats[2] = 50; }));
    CHECK(changed([](ffr::GameState& t) { t.inventory[1].num = 3; }));
    CHECK(changed([](ffr::GameState& t) { t.guest = 1016; }));
    CHECK(changed([](ffr::GameState& t) { t.units[0].sync_points = 11; }));
    CHECK(changed([](ffr::GameState& t) { t.units[0].sync_next = 20; }));
    CHECK(changed([](ffr::GameState& t) { t.units[0].sync_rank = 2; }));
    CHECK(changed([](ffr::GameState& t) { t.records_ok = true; }));
    CHECK(changed([](ffr::GameState& t) { t.records[101].revealed = 2; }));
    CHECK(changed([](ffr::GameState& t) { t.records[101].analyzed = true; }));
}

ffr::BattleUnit Unit(int id, bool enemy, uint64_t unit) {
    ffr::BattleUnit b;
    b.id = id, b.enemy = enemy, b.hp = b.max_hp = 100, b.unit = unit;
    return b;
}

ffr::GameState Battle() {
    ffr::GameState s = Sample();
    s.in_battle = true;
    s.battle = {Unit(5, true, 10), Unit(6, true, 11), Unit(1001, false, 1), Unit(1002, false, 2), Unit(1016, false, 3)};  // 1016: a guest
    s.menu.valid = s.menu.open = true;
    s.menu.actor = 1001;
    s.menu.entries = {{1, 1}, {1, 400010}, {1, 7}, {2, 1}};
    s.menu.cursor = 0;
    return s;
}

// Every point of the battle page, hit-tested: what each kind and index is reachable at.
std::vector<std::vector<bool>> Reach(const ffr::GameState& s) {
    std::vector<std::vector<bool>> seen(5, std::vector<bool>(16, false));
    for (int y = ffr::kBattleY; y < ffr::kBattleY + ffr::kBattleH; y += 4)
        for (int x = 0; x < ffr::kW; x += 4) {
            const ffr::BattleTap t = ffr::BattleHit(s, x, y);
            if (t.kind != ffr::BattleTap::kNone) {
                assert(t.index >= -1 && t.index < 16);
                if (t.index >= 0) seen[size_t(t.kind)][size_t(t.index)] = true;
            }
        }
    return seen;
}

void Taps() {
    ffr::GameState s = Battle();
    auto old_hash = s.Hash();
    s.battle[0].bp = 7;
    CHECK(s.Hash() != old_hash);  // BP alone must invalidate the image
    ffr::Art art;
    art.text = [](const std::string& ns, const std::string& key) {
        if (ns == "ST_ConsumablesDescription" && key == "ConsumablesDescription1") return std::string("Heal");
        if (ns == "ST_SkillDescription" && key == "SkillDescription400010") return std::string("Guard");
        return std::string();
    };
    s.menu.cursor = 1;
    s.menu.focus = s.menu.entries[1];
    CHECK(ffr::ActionDescription(art, s) == "Guard");
    s.menu.cursor = 3;
    CHECK(ffr::ActionDescription(art, s).empty());
    s.menu.focus = s.menu.entries[3];
    CHECK(ffr::ActionDescription(art, s) == "Heal");
    s.menu.state = 1;
    s.menu.path = {{1, 7}, {2, 1}};
    CHECK(ffr::ActionDescription(art, s) == "Heal");
    s.menu.open = false;
    CHECK(ffr::ActionDescription(art, s).empty());
    s = Battle();
    // A second subcolumn keeps a fifth enemy reachable on the first of four aligned rows.
    for (int i = 0; i < 3; ++i) s.battle.push_back(Unit(7 + i, true, 12 + i));
    CHECK(ffr::BattleHit(s, 330, 180).index == 7);
    CHECK(ffr::BattleHit(s, 650, 180).index == 2);
    s.battle.back().enemy = false;
    s.battle.back().owner = 1;  // 1001's vision: beside it on its row (loop 3; it was below the allies)
    CHECK(ffr::BattleHit(s, 1100, 180).kind == ffr::BattleTap::kNone);
    s.menu.state = 1;
    CHECK(ffr::BattleHit(s, 1100, 180).index == 7);
    s = Battle();
    auto seen = Reach(s);
    for (size_t i = 0; i < s.menu.entries.size(); ++i) CHECK(seen[ffr::BattleTap::kEntry][i]);
    for (size_t i = 0; i < s.battle.size(); ++i) CHECK(seen[ffr::BattleTap::kUnit][i]);
    // The resonance wheel: enabled choices with a direction are tappable, a disabled one is not.
    s.menu.state = 2, s.menu.entries.clear();
    ffr::BattleMenu::Finish a, b, c;
    a.enable = true, a.dir = 0, b.enable = true, b.dir = 2, c.enable = false, c.dir = 1;
    s.menu.finish = {a, b, c};
    seen = Reach(s);
    CHECK(seen[ffr::BattleTap::kFinish][0] && seen[ffr::BattleTap::kFinish][1] && !seen[ffr::BattleTap::kFinish][2]);
    CHECK(!seen[ffr::BattleTap::kEntry][0]);
    s.in_battle = false;  // nothing on the page reacts outside a battle
    CHECK(ffr::BattleHit(s, ffr::kW / 2, ffr::kBattleY + ffr::kBattleH / 2).kind == ffr::BattleTap::kNone);
}

// Each unit's tappable box on the battle page (x0, y0, x1, y1; x0 > x1 when it is not reachable), from one scan of the page
struct Box { int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1; int cx() const { return (x0 + x1) / 2; } int cy() const { return (y0 + y1) / 2; } };
std::vector<Box> Boxes(const ffr::GameState& s) {
    std::vector<Box> out(s.battle.size());
    for (int y = ffr::kBattleY; y < ffr::kBattleY + ffr::kBattleH; y += 4)
        for (int x = 0; x < ffr::kW; x += 4) {
            const ffr::BattleTap t = ffr::BattleHit(s, x, y);
            if (t.kind != ffr::BattleTap::kUnit) continue;
            Box& b = out[size_t(t.index)];
            b.x0 = std::min(b.x0, x), b.y0 = std::min(b.y0, y), b.x1 = std::max(b.x1, x), b.y1 = std::max(b.y1, y);
        }
    return out;
}

// Visions: always on the page, each a smaller card right of its owner on the owner's row; tappable only as a target.
void Visions() {
    auto vision = [](int id, uint64_t unit, uint64_t owner) { ffr::BattleUnit v = Unit(id, false, unit); v.owner = owner; return v; };
    ffr::GameState s = Battle();  // the recipe's case: three allies, each with a vision (the reader puts a vision after its owner)
    s.battle = {Unit(5, true, 10), Unit(6, true, 11), Unit(1001, false, 1), vision(13001, 21, 1), Unit(1002, false, 2),
                vision(13002, 22, 2), Unit(1003, false, 3), vision(13003, 23, 3)};
    s.menu.path = {{1, 400010}};  // (a target is chosen for an action: the reader's state 1 always ends its path in one)
    auto beside = [](const Box& ally, const Box& v) {
        return v.x0 > ally.x1 && v.y0 == ally.y0 && v.y1 == ally.y1 && v.x1 - v.x0 < ally.x1 - ally.x0;
    };
    s.menu.state = 0;  // choosing an action: the visions are drawn, but a tap on one asks nothing of the game
    for (int k = 0; k < 3; ++k) {
        const Box ally = Boxes([&] { ffr::GameState t = s; t.menu.state = 1; return t; }())[size_t(2 + 2 * k)];
        CHECK(ffr::BattleHit(s, ally.cx() + (ally.x1 - ally.x0) / 2 + 60, ally.cy()).kind == ffr::BattleTap::kNone);
    }
    s.menu.state = 1;  // choosing a target: each vision is tappable where it is drawn, beside its owner
    auto box = Boxes(s);
    for (int k = 0; k < 3; ++k) {
        CHECK(beside(box[size_t(2 + 2 * k)], box[size_t(3 + 2 * k)]));
        CHECK(ffr::BattleHit(s, box[size_t(3 + 2 * k)].cx(), box[size_t(3 + 2 * k)].cy()).index == 3 + 2 * k);
    }
    CHECK(box[2].y0 < box[4].y0 && box[4].y0 < box[6].y0);  // one row per ally, in the party's order
    CHECK(box[0].y0 == box[2].y0 && box[1].y0 == box[4].y0);  // the enemies' rows line up with the allies'
    // the page draws each vision in both states: its card is there while an action is chosen, as while a target is
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    auto pixel = [&](const ffr::GameState& t, int x, int y) {
        ffr::View v;
        v.tab = ffr::kTabBattle;
        ffr::Canvas c(ffr::kW, ffr::kH);
        ffr::ComposePage(c, t, v, art);
        uint32_t p;
        std::memcpy(&p, &c.pixels()[(size_t(y) * ffr::kW + size_t(x)) * 4], 4);
        return p;
    };
    ffr::GameState action = s, alone = s;
    action.menu.state = 0;
    alone.menu.state = 0;
    alone.battle.pop_back();
    const Box& last = box[7];
    CHECK(pixel(action, last.cx(), last.y0 + 6) == pixel(s, last.cx(), last.y0 + 6));
    CHECK(pixel(action, last.cx(), last.y0 + 6) != pixel(alone, last.cx(), last.y0 + 6));

    // four allies with four visions, the vision of the first given before the others; an ally without a vision, a guest, a KO ally
    s.battle = {Unit(5, true, 10), vision(13004, 24, 4), Unit(1001, false, 1), vision(13001, 21, 1), Unit(1002, false, 2),
                Unit(1003, false, 3), vision(13003, 23, 3), Unit(1004, false, 4), Unit(1016, false, 6)};
    s.battle[5].hp = 0;  // 1003 is KO: its vision stays beside it
    box = Boxes(s);
    CHECK(beside(box[2], box[3]) && beside(box[5], box[6]) && beside(box[7], box[1]));  // attached by owner, not by order
    CHECK(box[4].x0 < box[4].x1 && box[8].x0 < box[8].x1);           // 1002 (no vision) and the guest keep their rows
    CHECK(box[4].x1 == box[2].x1 && box[8].x1 == box[2].x1);         // and the vision's place stays empty
    CHECK(ffr::BattleHit(s, box[3].cx(), box[4].cy()).kind == ffr::BattleTap::kNone);
    for (size_t i = 0; i < s.battle.size(); ++i) CHECK(box[i].x0 < box[i].x1);  // five rows: everyone reachable
    CHECK(box[0].y0 == box[2].y0);

    // a vision whose owner is not in the battle: on the party's side, it takes a row of its own as an ally would; the reader's
    // shape for it (an owner not among the allies: an enemy) stands with the enemies
    s.battle = {Unit(5, true, 10), Unit(1001, false, 1), vision(13009, 29, 99)};
    box = Boxes(s);
    CHECK(box[2].x1 == box[1].x1 && box[2].y0 > box[1].y0);
    s.battle[2].enemy = true, s.battle[2].owner = 0;
    box = Boxes(s);
    CHECK(box[2].x0 == box[0].x0 && box[2].y0 > box[0].y0);

    // enemies from one to six: four aligned rows, then a second subcolumn; every card reachable up to its edges
    for (int n = 1; n <= 6; ++n) {
        s = Battle();
        s.battle = {Unit(1001, false, 1), vision(13001, 21, 1)};
        for (int i = 0; i < n; ++i) s.battle.push_back(Unit(10 + i, true, 100 + uint64_t(i)));
        s.menu.state = 1;
        box = Boxes(s);
        for (size_t i = 0; i < s.battle.size(); ++i) {
            CHECK(box[i].x0 < box[i].x1);
            CHECK(ffr::BattleHit(s, box[i].x0, box[i].y0).index == int(i) && ffr::BattleHit(s, box[i].x1, box[i].y1).index == int(i));
        }
        CHECK(box[2].y0 == box[0].y0 && beside(box[0], box[1]));
        if (n >= 5) CHECK(box[6].y0 == box[2].y0 && box[6].x0 > box[2].x1);
    }
}

// The Items tab's use page and equipment manager, and the Quests tab: the game's rules as the pages apply them, and every tap
// landing where the page drew it
ffr::GameState Usable() {
    ffr::GameState s = Sample();
    s.units[0].max_hp = 200, s.units[0].hp = 100;             // 1001: hurt
    s.units[1].max_hp = 100, s.units[1].hp = 100;             // 1002: full HP
    s.units[1].max_mp = 50, s.units[1].mp = 10;
    s.consumables[1] = {true, 100010, ffr::ConsumableInfo::kHp, false};
    s.consumables[3] = {true, 100030, ffr::ConsumableInfo::kMp, false};
    s.consumables[4] = {true, 100050, ffr::ConsumableInfo::kRevive, false};
    s.consumables[9] = {false, 100200, ffr::ConsumableInfo::kHp, false};
    s.inventory.push_back({9, 2});
    s.equipment[10100].type = 1, s.equipment[10101].type = 1, s.equipment[11000].type = 2, s.equipment[12000].type = 3;
    s.equipment[10101].params[5] = 12;
    s.inventory.push_back({10101, 1});
    s.inventory.push_back({12000, 2});
    ffr::Quest m, side, done, hidden;
    m.id = 1001, m.cat = 1, m.prog = 2, m.name = "Chapter 1", m.log = {"Began.", "Went on."};
    side.id = 2005, side.cat = 2, side.prog = 1, side.can_track = true, side.name = "A request";
    done.id = 2001, done.cat = 3, done.prog = 3, done.can_track = true, done.name = "Done";
    hidden.id = 2009, hidden.cat = 2, hidden.prog = 0;
    s.quests = {m, side, done, hidden};
    return s;
}

void ItemsAndQuests() {
    const ffr::GameState s = Usable();
    const auto& hp = s.consumables.at(1), &mp = s.consumables.at(3), &rev = s.consumables.at(4), &bomb = s.consumables.at(9);
    ffr::UnitState ko = s.units[0];
    ko.hp = 0;
    CHECK(ffr::UseTargetOk(s.units[0], hp) && !ffr::UseTargetOk(s.units[1], hp));  // full HP: the potion is not wasted
    CHECK(ffr::UseTargetOk(s.units[1], mp) && !ffr::UseTargetOk(ko, hp) && !ffr::UseTargetOk(ko, mp));
    CHECK(ffr::UseTargetOk(ko, rev) && !ffr::UseTargetOk(s.units[0], rev) && !ffr::UseTargetOk(s.units[0], bomb));
    // the use page: rows, then the party's cards (the party only, in its order)
    ffr::View v;
    v.tab = ffr::kTabItems, v.item_cat = 0;
    auto t = ffr::ItemRowTap(s, v, 0);
    CHECK(t.kind == ffr::ItemsTap::kRow && t.index == 0);
    CHECK(ffr::ItemsHit(s, v, 300, ffr::kItemListY + 10).kind == ffr::ItemsTap::kNone);  // (the rows are the host's: ItemRowTap)
    const auto targets = ffr::UseTargets(s);
    CHECK(targets.size() == 2 && targets[0]->id == 1002 && targets[1]->id == 1001);
    std::vector<int> hit;
    for (int x = 0; x < ffr::kW; x += 8) {
        t = ffr::ItemsHit(s, v, x, ffr::kUseCardY + ffr::kUseCardH / 2);
        if (t.kind == ffr::ItemsTap::kTarget && (hit.empty() || hit.back() != t.id)) hit.push_back(t.id);
    }
    CHECK(hit == std::vector<int>({1002, 1001}));
    // equipment: the weapons the player has, the member's slots, a choice, Remove on a worn accessory
    v.item_cat = 1;
    CHECK(ffr::EquipChoices(s, v) == std::vector<int>({10100, 10101}));
    v.eq_slot = 2;
    CHECK(ffr::EquipChoices(s, v) == std::vector<int>({12000}));
    CHECK(ffr::SlotType(0) == 1 && ffr::SlotType(1) == 2 && ffr::SlotType(3) == 3);
    v.eq_slot = 0;
    t = ffr::ItemsHit(s, v, 100, ffr::kEqSlotY + ffr::kEqSlotH + 10);
    CHECK(t.kind == ffr::ItemsTap::kSlot && t.index == 1);
    t = ffr::ItemsHit(s, v, 40, ffr::kEqChipY + 10);
    CHECK(t.kind == ffr::ItemsTap::kMember && t.index == 0);
    v.wearable_known = true, v.wearable = {10101};  // the game said: only this one
    t = ffr::ItemRowTap(s, v, 0);
    CHECK(t.kind == ffr::ItemsTap::kChoice && t.id == 10101);
    CHECK(ffr::ItemRowTap(s, v, 1).kind == ffr::ItemsTap::kNone && ffr::ItemRowKeys(s, v).size() == 1);
    ffr::GameState worn = s;
    worn.units[1].accessories = {12000};  // 1002 (the first member) wears one: Remove comes first
    v.eq_slot = 2, v.wearable = {12000};
    CHECK(ffr::ItemRowTap(worn, v, 0).kind == ffr::ItemsTap::kRemove && ffr::ItemRowTap(worn, v, 1).id == 12000);
    CHECK(ffr::ItemRowKeys(worn, v).size() == 2);
    // quests: the journal's tabs, in progress first, the never-started ones left out; Track only where the game allows it
    auto mains = ffr::QuestsOf(s, 0), sides = ffr::QuestsOf(s, 1);
    CHECK(mains.size() == 1 && sides.size() == 2 && sides[0]->id == 2005 && sides[1]->id == 2001);
    ffr::View q;
    q.tab = ffr::kTabQuests;
    CHECK(ffr::QuestsHit(s, q, ffr::kW - 100, ffr::kQuestCatY + 20).kind == ffr::QuestsTap::kCat);
    CHECK(ffr::QuestsHit(s, q, ffr::kW - 100, ffr::kQuestCatY + 20).index == 1);
    q.quest_cat = 1;
    auto qt = ffr::QuestsHit(s, q, 100, ffr::kQuestListY + ffr::kQuestRowH + 10);
    CHECK(qt.kind == ffr::QuestsTap::kRow && qt.index == 1);
    q.quest_sel = 0;
    CHECK(ffr::QuestsHit(s, q, ffr::kW - 200, ffr::kQuestTrackY + 10).kind == ffr::QuestsTap::kTrack);
    q.quest_sel = 1;  // completed: no Track
    CHECK(ffr::QuestsHit(s, q, ffr::kW - 200, ffr::kQuestTrackY + 10).kind == ffr::QuestsTap::kNone);
    q.quest_cat = 0, q.quest_sel = 0;  // the story quest: the game does not let it be tracked
    CHECK(ffr::QuestsHit(s, q, ffr::kW - 200, ffr::kQuestTrackY + 10).kind == ffr::QuestsTap::kNone);
}

// The conversation log: the game's backlog (its newest 30 lines) read again and again, merged into the companion's own log
std::vector<ffr::TalkLine> Lines(int from, int to) {  // lines "L<from>" .. "L<to - 1>"
    std::vector<ffr::TalkLine> v;
    for (int i = from; i < to; ++i) v.push_back({i % 3 ? "Rain" : "", "L" + std::to_string(i)});
    return v;
}

void TalkLogMerge() {
    ffr::TalkLog log;
    CHECK(ffr::MergeTalk(log, {}) == 0 && log.seen.empty());
    CHECK(ffr::MergeTalk(log, Lines(0, 5)) == 5 && log.seen == Lines(0, 5));
    CHECK(ffr::MergeTalk(log, Lines(0, 5)) == 0 && log.seen.size() == 5);  // the same backlog read again: nothing new
    CHECK(ffr::MergeTalk(log, Lines(2, 8)) == 3 && log.seen == Lines(0, 8));  // it moved on: only the lines after the overlap
    // a full backlog that scrolled past its oldest lines
    ffr::MergeTalk(log, Lines(0, 30));
    CHECK(ffr::MergeTalk(log, Lines(4, 34)) == 4 && log.seen == Lines(0, 34));
    // a line said twice in a row is not taken for the join: the window grew, so the repeat is new
    ffr::TalkLog rep;
    const ffr::TalkLine a{"Rain", "Hm."}, b{"Rain", "Go."};
    ffr::MergeTalk(rep, {a, a});
    CHECK(ffr::MergeTalk(rep, {a, a}) == 0);
    CHECK(ffr::MergeTalk(rep, {a, a, b}) == 1 && rep.seen == std::vector<ffr::TalkLine>({a, a, b}));
    CHECK(ffr::TalkOverlap({a, b, a}, {b, a, b}) == 2 && ffr::TalkOverlap({a}, {b}) == 0);
    // the same text from another speaker is another line
    CHECK(ffr::MergeTalk(rep, {a, a, b, {"Aria", "Go."}}) == 1 && rep.seen.size() == 4);
    // a window of one line that is said again (the game's window only grows to 30: it is a new line)
    ffr::TalkLog twice;
    ffr::MergeTalk(twice, {a});
    CHECK(ffr::MergeTalk(twice, {a, a}) == 1 && twice.seen.size() == 2);
    // no overlap: a window that did not shrink with nothing in common with the last one means lines went unread, said so in the log
    CHECK(ffr::MergeTalk(log, Lines(100, 130)) == 31 && log.seen.size() == 34 + 31);
    CHECK(log.seen[34].text == ffr::kTalkGap && log.seen[34].speaker.empty() && log.seen.back().text == "L129");
    // a partial read (the start of the last window, fewer entries) adds nothing, and the next full read adds only what is new
    ffr::TalkLog part;
    ffr::MergeTalk(part, Lines(100, 130));
    CHECK(ffr::MergeTalk(part, Lines(100, 110)) == 0 && part.seen == Lines(100, 130));
    CHECK(ffr::MergeTalk(part, Lines(100, 130)) == 0 && ffr::MergeTalk(part, Lines(101, 131)) == 1 && part.seen == Lines(100, 131));
    // a window that shrank with other content (the game's backlog restarted) is all new, with no marker
    ffr::MergeTalk(log, Lines(200, 203));
    CHECK(log.seen.size() == 65 + 3 && log.seen[65].text == "L200");
    // two scenes, 700 lines in all, read as the game's sliding 30-line window: the log keeps every one (no cap), in order
    ffr::TalkLog whole;
    size_t total = 0;
    for (int end = 1; end <= 700; ++end) total += ffr::MergeTalk(whole, Lines(std::max(0, end - 30), end));
    CHECK(total == 700 && whole.seen == Lines(0, 700));
    // a read now and then (every 10 lines): the same
    ffr::TalkLog sparse;
    for (int end = 10; end <= 700; end += 10) ffr::MergeTalk(sparse, Lines(std::max(0, end - 30), end));
    CHECK(sparse.seen == Lines(0, 700));
    // a bad read the module dropped (no merge) between two good ones: neither lost nor doubled
    ffr::TalkLog gap;
    ffr::MergeTalk(gap, Lines(0, 30));
    ffr::MergeTalk(gap, Lines(12, 42));
    CHECK(gap.seen == Lines(0, 42));
    // a read that lines up with the log's recent lines but not with the last window (a window the log lost track of): joined, no marker
    gap.window.clear();
    gap.window.push_back({"X", "junk"});
    CHECK(ffr::MergeTalk(gap, Lines(20, 50)) == 8 && gap.seen == Lines(0, 50));
    // a new game: another log (and the play time going back does the same)
    CHECK(!ffr::NewGame(whole, false, 100.f) && whole.seen.size() == 700);
    CHECK(!ffr::NewGame(whole, false, 0.f) && whole.seen.size() == 700 && whole.play_time == 100.f);  // 0: not read
    CHECK(!ffr::NewGame(whole, false, 99.5f) && whole.seen.size() == 700);
    CHECK(ffr::NewGame(whole, false, 40.f) && whole.seen.empty() && whole.window.empty() && whole.play_time == 40.f);
    ffr::MergeTalk(whole, Lines(0, 3));
    CHECK(ffr::NewGame(whole, true, 400.f) && whole.seen.empty() && ffr::MergeTalk(whole, Lines(0, 3)) == 3);
    // a second game: the backlog still holds the first one's last lines; they seed the window, and only new lines are the game's own
    ffr::TalkLog two;
    ffr::MergeTalk(two, Lines(0, 30));
    CHECK(ffr::NewGame(two, true, 10.f) && two.seen.empty());
    ffr::SeedTalk(two, Lines(0, 30));
    CHECK(ffr::MergeTalk(two, Lines(0, 30)) == 0 && two.seen.empty());
    CHECK(ffr::MergeTalk(two, Lines(1, 31)) == 1 && two.seen.size() == 1 && two.seen[0].text == "L30");
}

// The Logs page: a window over the log (never the whole log), the newest lines while it follows the log, Earlier back to its first
// line; the window laid out as one picture in strips (more than 2000 lines of varied heights), past the strips the lines farthest
// from the newest left out
void Scrolls() {
    // a fresh canvas clips a fill at its right edge, even before SetClip
    ffr::Canvas clipped(3, 2);
    clipped.Fill(2, 0, 2, 1, ffr::C(0xff102030));
    CHECK(clipped.pixels()[11] == 255 && clipped.pixels()[15] == 0);

    ffr::TalkLog log;
    for (int i = 0; i < 2500; ++i) {
        const std::string text = "L" + std::to_string(i) + std::string(size_t(i % 4), '\n') + (i % 4 ? "end" : "");  // (1 to 4 lines)
        log.seen.push_back({i % 5 ? "Speaker" + std::to_string(i % 3) : "", text});  // (every fifth: narration)
    }
    std::vector<ffr::DialogLine> window;
    CHECK(ffr::TalkWindow(log, -1, window) == 2500 - ffr::kTalkWindow);  // following: the newest lines
    CHECK(int(window.size()) == ffr::kTalkWindow && window.back().text.rfind("L2499", 0) == 0);
    CHECK(ffr::TalkWindow(log, 0, window) == 0 && int(window.size()) == ffr::kTalkWindow && window.front().text == "L0");
    CHECK(ffr::TalkWindow(log, 2450, window) == 2450 && window.size() == 50);
    CHECK(ffr::TalkWindow(log, 9000, window) == 2499 && window.size() == 1);  // (a first past the log: its last line)
    // Earlier: a window back, the last lines seen again at its foot, down to the first line of the game
    int first = 2500 - ffr::kTalkWindow, steps = 0;
    while (first > 0) {
        const int earlier = std::max(0, first - ffr::kTalkWindow + ffr::kTalkOverlap);
        CHECK(earlier + ffr::kTalkWindow > first);
        first = earlier, ++steps;
    }
    CHECK(steps == 12);
    // new lines while the window is held: it keeps its first line
    for (int i = 2500; i < 2510; ++i) log.seen.push_back({"Speaker0", "L" + std::to_string(i)});
    CHECK(ffr::TalkWindow(log, 1000, window) == 1000 && window.front().text.rfind("L1000", 0) == 0);
    ffr::TalkLog none;
    CHECK(ffr::TalkWindow(none, -1, window) == 0 && window.empty());

    // the window's picture: its lines one after another, as tall as their text, Earlier on top while lines come before
    ffr::Font none_font;
    ffr::Art art;
    int busts = 0;  // the Dialog page asks for no portrait (Chara/Face/...)
    art.image = [&busts](const std::string& name) -> const ffr::Image* { busts += name.find("Chara/Face") != std::string::npos; return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none_font;
    ffr::GameState d = Usable();
    d.dialog_total = 2510;
    d.dialog_first = ffr::TalkWindow(log, -1, d.dialog);
    ffr::DialogLayout doc = ffr::DialogDoc(d, art);
    CHECK(doc.first == 2310 && doc.total == 2510 && doc.lines.size() == d.dialog.size() && doc.y.size() == doc.lines.size() + 1);
    CHECK(doc.y.front() == ffr::kDialogEarlierH && doc.h == doc.y.back() + 16 && doc.h <= ffr::kDialogStripMax * ffr::kDialogStripH);
    std::set<int> heights;
    for (size_t i = 0; i + 1 < doc.y.size(); ++i) heights.insert(doc.y[i + 1] - doc.y[i]);
    CHECK(heights.size() >= 4);  // (narration or a speaker, one to four lines)
    ffr::Canvas strip = ffr::DialogStrip(doc, 0, art);
    CHECK(strip.w() == ffr::kW && strip.h() == ffr::kDialogStripH);
    const auto& top = strip.pixels();
    CHECK(top[(size_t(60) * ffr::kW + ffr::kW / 2) * 4 + 3] > 0 && top[3] == 0);  // Earlier in the middle; nothing at the corner
    strip = ffr::DialogStrip(doc, doc.h / ffr::kDialogStripH, art);  // the last strip: the newest line, framed
    CHECK(strip.h() == ffr::kDialogStripH);
    // the newest line's translucent frame crosses the bottom of the first strip
    ffr::DialogLayout split;
    split.lines = {{"Vendor", "Welcome."}};
    split.total = 1;
    split.y = {ffr::kDialogStripH - 12, ffr::kDialogStripH + 62};
    split.h = split.y.back();
    strip = ffr::DialogStrip(split, 0, art);
    CHECK(strip.pixels()[((ffr::kDialogStripH - 1) * ffr::kW + 20) * 4 + 3] > 0);
    strip = ffr::DialogStrip(split, 1, art);
    CHECK(strip.pixels()[20 * 4 + 3] > 0);
    // the first window: no Earlier; a short log sits at the region's foot
    d.dialog_first = ffr::TalkWindow(log, 0, d.dialog);
    doc = ffr::DialogDoc(d, art);
    CHECK(doc.y.front() == 0 && doc.first == 0);
    d.dialog.resize(2), d.dialog_total = 2, d.dialog_first = 0;
    doc = ffr::DialogDoc(d, art);
    CHECK(doc.h == ffr::kDialogDocH && doc.y.back() == ffr::kDialogDocH - 16 && doc.y.front() > 0);
    // past the strips: the oldest lines while the window ends at the newest, else the newest of the window
    d.dialog.assign(ffr::kTalkWindow, {"Speaker", std::string(60, '\n')});
    d.dialog_total = 5000, d.dialog_first = 5000 - ffr::kTalkWindow;
    doc = ffr::DialogDoc(d, art);
    CHECK(doc.first > d.dialog_first && doc.first + int(doc.lines.size()) == 5000 && doc.h <= ffr::kDialogStripMax * ffr::kDialogStripH);
    d.dialog_first = 100;
    doc = ffr::DialogDoc(d, art);
    CHECK(doc.first == 100 && int(doc.lines.size()) < ffr::kTalkWindow && doc.h <= ffr::kDialogStripMax * ffr::kDialogStripH);
    CHECK(ffr::DialogStrip(doc, 0, art).h() == ffr::kDialogStripH);

    // the page under the strips: Latest (with the lines after the window), without failing, nor a portrait
    ffr::Canvas c(ffr::kW, ffr::kH);
    d.dialog_total = 5000;
    ffr::View dv;
    dv.tab = ffr::kTabDialog;
    ffr::ComposePage(c, d, dv, art);
    d.dialog.clear(), d.dialog_total = 0, d.dialog_first = 0;
    ffr::ComposePage(c, d, dv, art);
    CHECK(busts == 0);
    CHECK(ffr::kDialogDocY + ffr::kDialogDocH + 6 == ffr::kTabBarY && ffr::kDialogLatestY > ffr::kDialogDocY && ffr::kDialogLatestY + ffr::kDialogLatestH < ffr::kTabBarY);  // Latest over the log's foot
}

// The Bestiary: the enemies met, one entry per kind, stamped with the last battle; allies, a guest and the party's visions are not enemies
ffr::BattleUnit Foe(int id, int level = 10, bool boss = false) {
    ffr::BattleUnit b;
    b.id = id, b.enemy = true, b.level = level, b.max_hp = 100 * id, b.max_mp = 5, b.max_bp = 30, b.face = id, b.boss = boss;
    return b;
}

void Bestiary() {
    ffr::BestiaryLog log;
    ffr::BattleUnit ally;
    ally.id = 1, ally.enemy = false, ally.level = 50;
    ffr::BattleUnit guest = ally;  // a guest fights beside the party: not an enemy for the reader
    guest.id = 1016;
    ffr::BattleUnit vision = Foe(10003);  // a vision's id range: not a monster
    // the first battle: two of the same kind are one entry, the party is left out
    ffr::NoteEnemies(log, {Foe(5), Foe(5), Foe(7, 20, true), ally, guest, vision}, true);
    CHECK(log.entries.size() == 2 && log.entries[0].id == 5 && log.entries[0].recent == 1 && log.entries[1].id == 7 && log.battles == 1);
    CHECK(log.entries[1].boss && log.entries[1].level == 20 && log.entries[0].max_hp == 500 && log.entries[0].face == 5);
    // read again in the same battle, with a third enemy joining it later (a summon, a new phase)
    ffr::NoteEnemies(log, {Foe(5), Foe(7, 20, true), Foe(9)}, true);
    CHECK(log.entries.size() == 3 && log.entries[0].recent == 1 && log.entries[2].id == 9 && log.entries[2].recent == 1 && log.battles == 1);
    // the battle ends, another begins: its enemies are stamped with it
    ffr::NoteEnemies(log, {}, false);
    ffr::NoteEnemies(log, {Foe(5, 12)}, true);
    CHECK(log.entries.size() == 3 && log.entries[0].recent == 2 && log.entries[0].level == 12 && log.entries[1].recent == 1);
    // a read with no values (-1) keeps what was known
    ffr::BattleUnit blank = Foe(5);
    blank.level = blank.max_hp = -1;
    ffr::NoteEnemies(log, {blank}, true);
    CHECK(log.entries[0].level == 12 && log.entries[0].max_hp == 500 && log.entries[0].recent == 2);

    // the page: empty state, a list longer than its rows, the card of the chosen one, the tap and the scroll
    ffr::Font none_font;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none_font;
    ffr::GameState s = Usable();
    ffr::Canvas c(ffr::kW, ffr::kH);
    ffr::View v;
    v.tab = ffr::kTabBestiary;
    ffr::ComposePage(c, s, v, art);  // empty
    CHECK(ffr::DexEntryAt(s, v, 0) == -1 && ffr::DexRows(s.bestiary).empty());
    for (int id = 1; id <= 15; ++id) s.bestiary.push_back({id, 1, 10, 100, 5, 30, id, false});
    // (changed: no race read, one "Other" group, its header the list's first row)
    CHECK(ffr::DexRows(s.bestiary).size() == 16);
    CHECK(ffr::DexEntryAt(s, v, 0) == -1 && ffr::DexEntryAt(s, v, 1) == 0);
    CHECK(ffr::DexEntryAt(s, v, -1) == -1 && ffr::DexEntryAt(s, v, 16) == -1);  // (a row the list does not have)
    // the host scrolls the list: a tap names its row, whatever the offset; the last rows hold the last entries
    CHECK(ffr::DexEntryAt(s, v, 7) == 6 && ffr::DexEntryAt(s, v, 15) == 14);
    v.dex_sel = 12;  // the card follows the id, not the row
    ffr::ComposePage(c, s, v, art);
    s.bestiary.insert(s.bestiary.begin(), {99, 1, 1, 1, 1, 1, 0, false});  // the list grew above it: still the same enemy
    ffr::ComposePage(c, s, v, art);
    CHECK(s.bestiary[size_t(ffr::DexEntryAt(s, v, 13))].id == 12 && v.dex_sel == 12);
    // Logs is the sixth tab. Battle takes the whole screen.
    CHECK(ffr::kTabCount == 6 && ffr::kTabBestiary == 4 && ffr::kTabDialog == 5 && ffr::kTabBattle == ffr::kTabCount);
    for (int tab = 0; tab < ffr::kTabCount; ++tab) {
        ffr::View tv;
        tv.tab = tab;
        ffr::ComposePage(c, s, tv, art);
    }
}

// A quest's journal: every entry is the story so far, so the page shows each part once
void Story() {
    const std::string a = "In the Kingdom of Grandshelt.", b = a + "\n\nRain receives orders.", d = b + "\n\nThey set out.";
    CHECK(ffr::StoryEntries({a, a, b, b, b, d, d}) == std::vector<std::string>({d}));  // as the game keeps it (seen live)
    CHECK(ffr::StoryEntries({}).empty() && ffr::StoryEntries({a}) == std::vector<std::string>({a}));
    CHECK(ffr::StoryEntries({a, "Another step."}) == std::vector<std::string>({a, "Another step."}));  // separate steps stay
    CHECK(ffr::StoryEntries({b, a}) == std::vector<std::string>({b, a}));  // only a LATER entry that continues one replaces it
    // the detail picture: as wide as the region, whole strips, transparent around the text, its height following the story
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    ffr::Quest q = Usable().quests[1];
    int short_h = 0, long_h = 0, folded_h = 0, huge_h = 0;
    ffr::Canvas pic = ffr::QuestDoc(q, art, &short_h);
    CHECK(pic.w() == ffr::kQuestDocW && pic.h() % ffr::kQuestStripH == 0 && pic.h() >= short_h && short_h > 0);
    CHECK(pic.pixels()[3] == 0 && pic.pixels()[pic.pixels().size() - 1] == 0);  // corners: nothing drawn
    std::string story;
    for (int i = 0; i < 40; ++i) story += (i ? "\n" : "") + std::string("Paragraph ") + std::to_string(i);
    q.log = {story};
    ffr::QuestDoc(q, art, &long_h);
    CHECK(long_h >= short_h + 40 * 32);
    std::vector<std::string> journal(10, story);  // as the game keeps it: the same story again and again
    q.log = ffr::StoryEntries(journal);
    ffr::QuestDoc(q, art, &folded_h);
    CHECK(folded_h == long_h);
    q.log.assign(500, "Line");  // far past the cap: kQuestStripMax strips
    pic = ffr::QuestDoc(q, art, &huge_h);
    CHECK(huge_h == ffr::kQuestStripMax * ffr::kQuestStripH && pic.h() == huge_h);
    // the region sits over the panel, above Track and its feedback line
    CHECK(ffr::kQuestDocY + ffr::kQuestDocH <= ffr::kQuestTrackY - 30 && ffr::kQuestDocX + ffr::kQuestDocW <= ffr::kW - 30);
}

void Pages() {
    // No game files: no art and fonts that failed to load. Every page still draws, opaque.
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    ffr::GameState title;
    const ffr::GameState s = Sample(), btl = Battle();
    std::vector<std::pair<const ffr::GameState*, ffr::View>> views;
    for (int tab = 0; tab <= ffr::kTabBattle; ++tab) {
        ffr::View v;
        v.tab = tab;
        views.push_back({&s, v});
        views.push_back({&btl, v});
    }
    ffr::View detail;
    detail.tab = ffr::kTabParty, detail.member = 0;
    views.push_back({&s, detail});
    detail.member = 99;  // out of range: the list
    views.push_back({&s, detail});
    for (int cat = 0; cat < 4; ++cat) {
        ffr::View v;
        v.tab = ffr::kTabItems, v.item_cat = cat, v.item_sel = 0;
        views.push_back({&s, v});
    }
    views.push_back({&title, ffr::View{}});
    // the use page, the equipment and the quests in each of their states (an item chosen, feedback, busy, no helper)
    static const ffr::GameState u = Usable();
    for (int act = 0; act < 4; ++act) {
        ffr::View v;
        v.tab = ffr::kTabItems, v.act = act, v.item_sel = 0;
        v.fx.push_back({1001, -1, "+120 HP", true});
        v.busy_unit = 1002;
        views.push_back({&u, v});
        v.item_cat = 1, v.wearable_known = act % 2, v.wearable = {10101}, v.eq_slot = act;
        v.fx = {{1002, act, "Equipped", true}};
        views.push_back({&u, v});
        ffr::View q;
        q.tab = ffr::kTabQuests, q.act = act, q.quest_act = act, q.quest_cat = act % 2, q.quest_sel = act / 2 - 1;
        q.fx = {{-2, 2005, "Now tracked", true}};
        views.push_back({&u, q});
    }
    for (auto& [state, v] : views) {
        ffr::Canvas c(ffr::kW, ffr::kH);
        ffr::ComposePage(c, *state, v, art);
        bool opaque = true;
        for (size_t i = 3; i < c.pixels().size(); i += 4 * 997) opaque = opaque && c.pixels()[i] == 255;
        CHECK(opaque);
        // the Items' rows, drawn by the host over the page: each one's picture at its row's size
        for (const std::string& key : v.tab == ffr::kTabItems ? ffr::ItemRowKeys(*state, v) : std::vector<std::string>()) {
            const ffr::Canvas row = ffr::ItemRowPicture(key, *state, art);
            CHECK(row.w() == (v.item_cat == 1 ? ffr::kEqRowW : ffr::kItemListW) && row.h() == (v.item_cat == 1 ? ffr::kEqRowH : ffr::kItemRowH));
        }
    }
}

// The Enemies view with every affinity and condition at once: the icons stay in their cells. Each icon is a flat colour no page uses,
// so the pixels that carry it say where the icons went.
void EnemyIcons() {
    ffr::Font none;
    ffr::Image affinity, condition;
    for (ffr::Image* i : {&affinity, &condition}) i->w = i->h = 8, i->rgba.assign(8 * 8 * 4, 255);
    for (size_t i = 0; i < affinity.rgba.size(); i += 4) affinity.rgba[i + 1] = 0, condition.rgba[i] = 0, condition.rgba[i + 2] = 0;  // magenta, green
    ffr::Art art;
    art.image = [&](const std::string& p) -> const ffr::Image* {
        return p.find("SkillResistIcon") != std::string::npos || p.find("ICON_Menu_") != std::string::npos ? &affinity
             : p.find("ICON_BST_") != std::string::npos ? &condition : nullptr;
    };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    for (int kinds = 1; kinds <= 8; ++kinds) {
        ffr::GameState s = Battle();
        s.enemies.clear();
        ffr::EnemyInfo e;
        e.id = 1, e.count = e.alive = 1, e.hp = e.max_hp = 100, e.analyzed = true, e.units = {{100, 100, false}};
        for (uint8_t el = 1; el <= 8; ++el) e.affinities.push_back({el, uint8_t(el == 1 ? 1 : 2), true});
        for (int st : {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 15, 16, 17, 18}) e.immune.push_back(st);
        s.enemies.assign(size_t(kinds), e);
        ffr::View v;
        v.tab = ffr::kTabBattle, v.battle_view = 2;
        ffr::Canvas c(ffr::kW, ffr::kH);
        ffr::ComposePage(c, s, v, art);
        // a wide card's left side, the single kind's table, or a narrow card (its left column is checked)
        const int x0 = kinds == 1 ? 50 : 30, x1 = kinds == 1 ? 770 : kinds <= 3 ? 30 + 1180 * 46 / 100 : 30 + 575;
        int magenta = 0, green = 0;
        for (int y = ffr::kHeaderH; y < ffr::kH; ++y)
            for (int x = 0; x < (kinds > 3 ? 625 : ffr::kW); ++x) {
                const uint8_t* p = &c.pixels()[(size_t(y) * ffr::kW + size_t(x)) * 4];
                const bool m = p[0] > 240 && p[1] < 10 && p[2] > 240, g = p[0] < 10 && p[1] > 240 && p[2] < 10;
                if (m || g) CHECK(x >= x0 && x < x1);
                magenta += m, green += g;
            }
        CHECK(magenta > 0 && green > 0);
    }
}

// The descriptions' {{EffectNParamM}} tokens take the skill's effect parameters; nothing between braces ever shows raw.
void Descriptions() {
    using ffr::ResolveTokens;
    const ffr::EffectParams ferocity = {{{1, 40, 2}}};  // synthetic: Effect1Param2 = 40
    CHECK(ResolveTokens("Raises ATK by {{Effect1Param2}}%.", &ferocity) == "Raises ATK by 40%.");
    const ffr::EffectParams two = {{{5, -15}}, {{3, 25}, 2}};  // the second lasts 2 turns, the first's turns are not read
    CHECK(ResolveTokens("{{Effect1Param2}} DEF, {{Effect2Param2}}% MAG for {{Effect2Param1}} turns", &two) == "-15 DEF, 25% MAG for 3 turns");
    const std::string mark = ffr::kTokenUnknown;
    CHECK(ResolveTokens("Up {{Effect3Param1}}%", &two) == "Up " + mark + "%");  // no third effect
    CHECK(ResolveTokens("{{Effect1Param9}}", &two) == mark);                     // no ninth parameter
    CHECK(ResolveTokens("{{Turn}} turns", &two) == mark + " turns");             // a token of another kind
    CHECK(ResolveTokens("{{Effect1Param1}}", nullptr) == mark);                    // a skill without effects
    CHECK(ResolveTokens("{{Effect0Param1}}", &two) == mark);
    CHECK(ResolveTokens("Plain text, {braces} hidden.", nullptr) == "Plain text, " + mark + " hidden.");  // (changed: braces never show)
    CHECK(ResolveTokens("Cut {{Effect1Par", &two) == "Cut " + mark);               // an unclosed token
    CHECK(ResolveTokens("", &two).empty());
    // {EffectNTurn}, in single or double braces, and either family in single braces: the effect's turns
    CHECK(ResolveTokens("Poison for {Effect2Turn} turns", &two) == "Poison for 2 turns");
    CHECK(ResolveTokens("Poison for {{Effect2Turn}} turns", &two) == "Poison for 2 turns");
    CHECK(ResolveTokens("{{Effect1Param2}} DEF, {Effect2Param2}% MAG for {Effect2Turn} turns", &two) == "-15 DEF, 25% MAG for 2 turns");
    CHECK(ResolveTokens("{Effect1Turn} turns", &two) == mark + " turns");  // turns not read for this effect
    CHECK(ResolveTokens("{Effect3Turn} turns", &two) == mark + " turns");  // no third effect
    CHECK(ResolveTokens("{Effect2Turn} turns", nullptr) == mark + " turns");
    CHECK(ResolveTokens("{Effect2Turns} / {Effect2Rate} / {Turn}", &two) == mark + " / " + mark + " / " + mark);  // other families
    CHECK(ResolveTokens("Cut {Effect2Tu", &two) == "Cut " + mark);

    // one resolver for the battle banner and the item pages: a skill, a consumable (its skill), a piece of gear (its passives)
    ffr::GameState s;
    auto fx = std::make_shared<ffr::SkillEffects>();
    fx->skills[400110] = ferocity;
    fx->skills[100010] = {{{1, 120}}};
    fx->skills[100020] = {{{1, 30}, 3}};
    fx->skills[400130] = {{{1, 10}, 4}};
    fx->passives[900] = {{{30, 1, 2}}};
    s.effects = fx;
    s.consumables[1].skill = 100010;
    s.consumables[2].skill = 100020;
    s.equipment[10001].passives = {900};
    ffr::Art art;
    const std::string long_text = "Steels the user's resolve, raising ATK by {{Effect1Param2}}% until the end of the battle; "
                                  "the effect stacks with other buffs and cannot be dispelled by the enemy.";
    art.text = [&](const std::string& ns, const std::string& key) {
        if (ns == "ST_SkillDescription" && key == "SkillDescription400110") return long_text;
        if (ns == "ST_SkillDescription" && key == "SkillDescription400120") return std::string("Hits {{Effect1Param1}} times");
        if (ns == "ST_SkillDescription" && key == "SkillDescription400130") return std::string("Poisons for {Effect1Turn} turns.");
        if (ns == "ST_ConsumablesDescription" && key == "ConsumablesDescription1") return std::string("Restores {{Effect1Param2}} HP.");
        if (ns == "ST_ConsumablesDescription" && key == "ConsumablesDescription2") return std::string("Regen {Effect1Param2} for {Effect1Turn} turns.");
        if (ns == "ST_EquipmentDescription" && key == "EquipmentDescription10001") return std::string("Max HP +{{Effect1Param1}}%");
        if (ns == "ST_VisionDescription") return std::string("A vision.");
        return std::string();
    };
    s.menu.valid = s.menu.open = true;
    s.menu.state = 1;
    s.menu.path = {{1, 400110}};
    const std::string banner = ffr::ActionDescription(art, s);
    CHECK(banner.find("raising ATK by 40% until") != std::string::npos && banner.find("{{") == std::string::npos);
    CHECK(banner.size() == long_text.size() - std::string("{{Effect1Param2}}").size() + 2);  // the whole long text, nothing cut
    s.menu.path = {{1, 400120}};  // a skill the tables do not hold
    CHECK(ffr::ActionDescription(art, s) == "Hits " + mark + " times");
    s.menu.path = {{1, 400130}};
    CHECK(ffr::ActionDescription(art, s) == "Poisons for 4 turns.");
    s.menu.path = {{2, 1}};
    CHECK(ffr::ActionDescription(art, s) == "Restores 120 HP.");
    CHECK(ffr::ItemDesc(art, s, 2) == "Regen 30 for 3 turns.");
    CHECK(ffr::ItemDesc(art, s, 1) == "Restores 120 HP.");
    CHECK(ffr::ItemDesc(art, s, 10001) == "Max HP +30%");
    CHECK(ffr::ItemDesc(art, s, 13001) == "A vision.");
    s.effects.reset();  // the tables are not read yet: the mark, and the page redraws once they are
    const auto before = s.Hash();
    CHECK(ffr::ItemDesc(art, s, 1) == "Restores " + mark + " HP.");
    s.effects = fx;
    CHECK(s.Hash() != before);
}

// Every form the game's descriptions use (diagnostic 6, English locres) resolves or goes: never a brace, a "|" or a modifier's name on
// screen. {Arg}|plural(...) shows the form its value picks (English: one for 1, zero and two when given, other else; other when the
// value is unknown); another modifier goes and its argument stays; rich text tags stay for the drawing (ffr_rich.h), the tokens
// resolved first; a backtick escapes a character.
void DescriptionForms() {
    using ffr::ResolveTokens;
    const std::string mark = ffr::kTokenUnknown;
    auto turns = [](int n) { return ffr::EffectParams{{{40, 10}, n}}; };  // synthetic: Param1 40, Param2 10, the effect's turns n
    const auto one = turns(1), three = turns(3), unread = turns(-1);
    const std::string lasting = "Lasts {Effect1Turn} {Effect1Turn}|plural(one=turn,other=turns).";
    CHECK(ResolveTokens(lasting, &one) == "Lasts 1 turn.");
    CHECK(ResolveTokens(lasting, &three) == "Lasts 3 turns.");
    CHECK(ResolveTokens(lasting, &unread) == "Lasts " + mark + " turns.");
    CHECK(ResolveTokens(lasting, nullptr) == "Lasts " + mark + " turns.");
    CHECK(ResolveTokens("{{Effect1Turn}} {{Effect1Turn}}|plural(one=turn,other=turns)", &three) == "3 turns");
    // the forms: quoted, with a token inside, zero and two when given, spaces around
    const std::string quoted = "{Effect1Turn}|plural(one=\"a single turn\", other=\"{Effect1Turn} turns, then \")";
    CHECK(ResolveTokens(quoted, &one) == "a single turn" && ResolveTokens(quoted, &three) == "3 turns, then ");
    const std::string forms = "{Effect1Turn}|plural(zero=none,one=one,two=a pair,few=few,many=many,other=lots)";
    CHECK(ResolveTokens(forms, &one) == "one" && ResolveTokens(forms, &three) == "lots" && ResolveTokens(forms, &unread) == "lots");
    const auto none = turns(0), pair = turns(2);
    CHECK(ResolveTokens(forms, &none) == "none" && ResolveTokens(forms, &pair) == "a pair");
    CHECK(ResolveTokens("{Effect1Turn}|plural(one=turn)", &three).empty());  // no form for it: nothing
    // {EffectNParamMRate}: a factor in percent, shown as what it adds ("Healing Magic +30%" holds 130); below 100 no known rule, the mark
    const ffr::EffectParams factor = {{{130, 40}, -1}};
    CHECK(ResolveTokens("by {Effect1Param1Rate}%", &factor) == "by 30%" && ResolveTokens("by {Effect1Param2Rate}%", &factor) == "by " + mark + "%");
    CHECK(ResolveTokens("by {Effect1Param9Rate}%", &factor) == "by " + mark + "%" && ResolveTokens("by {Effect1Param1Rate}%", nullptr) == "by " + mark + "%");
    // named tokens of the interface and events, with or without a modifier
    CHECK(ResolveTokens("{name} joins the party.", &three) == mark + " joins the party.");
    CHECK(ResolveTokens("{Num} {Num}|plural(one=item,other=items)", nullptr) == mark + " items");
    // another modifier goes, its argument stays
    CHECK(ResolveTokens("{Effect1Param1}|gender(m,f) and {name}|hpp(a,b)", &three) == "40 and " + mark);
    // a modifier left open runs to the end of the text, a parenthesis inside quotes or after a backtick does not close it
    CHECK(ResolveTokens("Lasts {Effect1Turn}|plural(one=turn,other=turns", &three) == "Lasts turns");
    CHECK(ResolveTokens("{Effect1Turn}|plural(one=\"(1)\",other=`) turns) left", &three) == ") turns left");
    // tags: the tokens first, the tags kept for ffr_rich.h, which draws each run in its look (an action's tag reads [Action]); a "<"
    // that is not a tag stays
    const std::string holy = ResolveTokens("<text style=\"italic\">Holy</> light, <text style=\"bold\">{Effect1Param1}</> times.", &three);
    CHECK(holy == "<text style=\"italic\">Holy</> light, <text style=\"bold\">40</> times.");
    using Runs = std::vector<ffr::RichRun>;
    CHECK(ffr::ParseRich(holy) == Runs({{"Holy", ffr::kRichItalic, 0}, {" light, ", 0, 0}, {"40", ffr::kRichBold, 0}, {" times.", 0, 0}}));
    CHECK(ffr::PlainText(ResolveTokens("Ride <IA tag=\"Unit_Ride\"/> now", &three)) == "Ride [Ride] now");
    CHECK(ResolveTokens("HP < 50% and a<b c>d", &three) == "HP < 50% and a<b c>d");
    // escapes: the backtick goes, the character after it stays as the game's own text
    CHECK(ResolveTokens("Press `{A`} or ``", &three) == "Press {A} or `");
    // tokens one after the other, and a "|" that starts no modifier
    CHECK(ResolveTokens("{Effect1Param1}{Effect1Param2}|x", &three) == "4010|x");
    // nothing raw is left on screen, whatever the form (the text as drawn: the tokens filled, then the tags read)
    for (const std::string& t : {lasting, quoted, forms, std::string("{a}|plural(one={b}|plural(one=x,other=y),other=z)"),
                                 std::string("{{Effect9Turn}}|ordinal(one=st,other=th)"), std::string("<text style=\"italic\">{X}|plural(")}) {
        const std::string r = ffr::PlainText(ResolveTokens(t, &three));
        CHECK(r.find('{') == std::string::npos && r.find('}') == std::string::npos && r.find('|') == std::string::npos);
        CHECK(r.find("plural") == std::string::npos && r.find("ordinal") == std::string::npos && r.find('<') == std::string::npos);
    }

    // one resolver for every description: a skill, a passive (through a piece of gear), a consumable, a piece of gear
    ffr::GameState s;
    auto fx = std::make_shared<ffr::SkillEffects>();
    fx->skills[400140] = three;
    fx->skills[100030] = one;
    fx->passives[910] = {{{25}, 2}};
    s.effects = fx;
    s.consumables[3].skill = 100030;
    s.equipment[10002].passives = {910};
    ffr::Art art;
    art.text = [](const std::string& ns, const std::string& key) {
        if (ns == "ST_SkillDescription" && key == "SkillDescription400140") return std::string("<text style=\"italic\">Slow</> for {Effect1Turn} {Effect1Turn}|plural(one=turn,other=turns).");
        if (ns == "ST_ConsumablesDescription" && key == "ConsumablesDescription3") return std::string("Haste for {Effect1Turn} {Effect1Turn}|plural(one=turn,other=turns).");
        if (ns == "ST_EquipmentDescription" && key == "EquipmentDescription10002") return std::string("Regen {Effect1Param1} for {Effect1Turn} {Effect1Turn}|plural(one=turn,other=turns).");
        return std::string();
    };
    s.menu.valid = s.menu.open = true;
    s.menu.state = 1;
    s.menu.path = {{1, 400140}};
    CHECK(ffr::ActionDescription(art, s) == "<text style=\"italic\">Slow</> for 3 turns.");  // (its tag drawn by the banner)
    CHECK(ffr::ItemDesc(art, s, 3) == "Haste for 1 turn.");
    CHECK(ffr::ItemDesc(art, s, 10002) == "Regen 25 for 2 turns.");
}

// The tab bar: six different game icons (Logs: the game's talk bubble), and each tab's own pictogram while its picture is missing
// (or refused by the decoder), whether the tab is the open one, another, or off (no map here)
void TabIcons() {
    ffr::Font none;
    ffr::Art art;
    static const ffr::Image dot{1, 1, {200, 220, 230, 255}};
    bool have = true;
    art.image = [&](const std::string& path) -> const ffr::Image* {
        return have && path.find("/Icon/") != std::string::npos ? &dot : nullptr;
    };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    const ffr::GameState s = Sample();
    auto drawn = [&](int tab, bool map_ok) {  // for each tab: whether something is drawn in its icon's square
        ffr::View v;
        v.tab = tab, v.map_ok = map_ok;
        ffr::Canvas c(ffr::kW, ffr::kH);
        ffr::ComposePage(c, s, v, art);
        std::vector<bool> out;
        for (int i = 0; i < ffr::kTabCount; ++i) {
            const int x = i * ffr::kW / ffr::kTabCount;
            int marks = 0;
            for (int y = ffr::kTabBarY + 26; y < ffr::kTabBarY + 78; ++y) {
                const uint8_t* ref = &c.pixels()[(size_t(y) * ffr::kW + size_t(x + 12)) * 4];
                for (int px = x + 16; px < x + 68; ++px) marks += std::memcmp(&c.pixels()[(size_t(y) * ffr::kW + size_t(px)) * 4], ref, 3) != 0;
            }
            out.push_back(marks > 100);
        }
        return out;
    };
    std::vector<std::string> paths;
    for (int i = 0; i < ffr::kTabCount; ++i)
        if (!ffr::TabIcon(i).empty()) paths.push_back(ffr::TabIcon(i));
    std::sort(paths.begin(), paths.end());
    CHECK(paths.size() == size_t(ffr::kTabCount) && std::adjacent_find(paths.begin(), paths.end()) == paths.end());  // no two tabs share a game icon
    CHECK(ffr::TabIcon(ffr::kTabDialog) == "FFRS/Content/UI/Textures/Icon/HUD/ICON_HUD_Talk.uasset");  // (diagnostic 6)
    CHECK(std::find(paths.begin(), paths.end(), "FFRS/Content/UI/Textures/Icon/Menu/ICON_Battle_Libra.uasset") == paths.end());
    // the Logs talk bubble twice the others' size (recette 30:11): with its picture it reaches below their square, the others do
    // not; its pictogram, without the picture, keeps the usual square
    CHECK(ffr::TabIconSize(ffr::kTabDialog) == 2 * ffr::TabIconSize(ffr::kTabMap));
    for (int i = 0; i < ffr::kTabCount; ++i) CHECK(i == ffr::kTabDialog || ffr::TabIconSize(i) == 52);
    auto page = [&](bool with_art) {
        have = with_art;
        ffr::View v;
        v.tab = ffr::kTabMap;
        ffr::Canvas c(ffr::kW, ffr::kH);
        ffr::ComposePage(c, s, v, art);
        return c.pixels();
    };
    const auto pictures = page(true), glyphs = page(false);
    for (int i = 0; i < ffr::kTabCount; ++i) {
        const int x = i * ffr::kW / ffr::kTabCount;
        int below = 0;  // pixels under the usual square that the picture changes
        for (int y = ffr::kTabBarY + 84; y < ffr::kTabBarY + 100; ++y)
            for (int px = x + 20; px < x + 60; ++px) below += std::memcmp(&pictures[(size_t(y) * ffr::kW + size_t(px)) * 4], &glyphs[(size_t(y) * ffr::kW + size_t(px)) * 4], 3) != 0;
        CHECK((below > 100) == (i == ffr::kTabDialog));
    }
    for (bool with_art : {true, false}) {
        have = with_art;
        for (int tab : {ffr::kTabMap, ffr::kTabBestiary, ffr::kTabDialog})
            for (bool map_ok : {true, false}) {
                const auto d = drawn(tab, map_ok);
                CHECK(std::count(d.begin(), d.end(), true) == ffr::kTabCount);
            }
    }
}

// The Map page's own text under the live map widget: none over a map (the widget's capture is transparent around its picture, so
// a "Loading" line showed through it, and no host state tells the picture is drawn), "No map" where there is none
void MapHints() {
    ffr::MapState m;
    CHECK(ffr::MapHint(m) == "No map for this place.");  // not read yet
    m.valid = true;
    CHECK(ffr::MapHint(m) == "No map for this place.");  // a place without a capture
    m.texture = "Town_01Gra_22_5";
    CHECK(ffr::MapHint(m).empty());
    m.texture.clear(), m.world = true;
    CHECK(ffr::MapHint(m).empty());
}

// The Logs page's header: the place's name, or "Dialog Log" without one, and no overline above it
void LogsHeading() {
    ffr::GameState s;
    CHECK(ffr::DialogHeading(s) == std::vector<std::string>{"Dialog Log"});
    s.map.name = "Kol";
    CHECK(ffr::DialogHeading(s) == std::vector<std::string>{"Kol"});
}

// Every page of a loaded game shows the device block (the time and battery, then the Playtime) at the right of its header, the
// tab bar's pages their gil too (Logs shows no line count); and in a battle the minute still changes the page
void HeaderBlocks() {
    ffr::GameState s = Sample();
    s.clock_minute = 9 * 60 + 5, s.battery_pct = 80, s.charging = true, s.play_time = 3930;  // 1 h 5 min 30 s
    CHECK(ffr::DeviceLines(s) == std::vector<std::string>({"09:05   +80%", "Playtime 1:05"}));
    ffr::GameState unknown = s;
    unknown.clock_minute = -1, unknown.battery_pct = -1;
    CHECK(ffr::DeviceLines(unknown) == std::vector<std::string>({"", "Playtime 1:05"}));  // (an absent value draws nothing)
    s.dialog = {{"A", "line"}}, s.dialog_total = 12;
    for (int tab = 0; tab < ffr::kTabCount; ++tab) {
        ffr::View v;
        v.tab = tab;
        const ffr::HeaderSpec h = ffr::HeaderOf(s, v);
        CHECK(h.device == ffr::DeviceLines(s) && h.gil == (tab != ffr::kTabDialog));
    }
    ffr::GameState b = Battle();
    b.clock_minute = s.clock_minute, b.play_time = s.play_time;
    ffr::View battle;
    battle.tab = ffr::kTabBattle;
    for (int view = 0; view < 3; ++view) {  // the commands, the turn order, the victory
        battle.battle_view = view == 1;
        b.result.showing = view == 2;
        const ffr::HeaderSpec h = ffr::HeaderOf(b, battle);
        CHECK(h.device == ffr::DeviceLines(b) && !h.gil);
        CHECK(h.title == (view == 2 ? "Victory" : "Battle") && h.title_w >= (view == 2 ? 300 : 200));  // (the title keeps its room beside the switch)
    }
    // the device block starts right of the separator; the battle's switch ends before it
    CHECK(ffr::kHeaderSepX < ffr::kDeviceRight - ffr::kDeviceW);
    CHECK(ffr::kViewSwitchX + 2 * ffr::kViewSwitchW + 8 < ffr::kHeaderSepX);
    CHECK(ffr::kViewSwitch3X + 3 * ffr::kViewSwitch3W + 16 < ffr::kHeaderSepX);
    // in a battle, the Playtime's minute, the time and the battery change the page (one more page a minute at most)
    const uint64_t h = b.Hash();
    auto changed = [&](auto edit) { ffr::GameState t = b; edit(t); return t.Hash() != h; };
    CHECK(changed([](ffr::GameState& t) { t.play_time += 60; }));
    CHECK(changed([](ffr::GameState& t) { t.clock_minute += 1; }));
    CHECK(changed([](ffr::GameState& t) { t.battery_pct -= 1; }));
    CHECK(!changed([](ffr::GameState& t) { t.play_time += 10; }));  // (seconds: not drawn)
}

// The offset of a reflected struct's array of another struct, found through the game's reflection (a synthetic memory image):
// by the property's type, in the struct or its parents, -1 when there is none
void Reflection() {
    std::map<uint64_t, uint8_t> mem;
    auto put = [&](uint64_t at, uint64_t v, int n) { for (int i = 0; i < n; ++i) mem[at + uint64_t(i)] = uint8_t(v >> (8 * i)); };
    const std::vector<std::string> names = {"None", "IntProperty", "ArrayProperty", "StructProperty", "SKILL_EFFECT_BUNDLE",
                                            "PASSIVE_SKILL_DATA", "SKILL_DATA", "OTHER", "SKILL_BASE", "effectBundleList",
                                            "skillId", "otherList", "IsAnalyzed", "BoolProperty"};
    auto id = [&](const std::string& n) { return uint64_t(std::find(names.begin(), names.end(), n) - names.begin()); };
    auto cls = [&](uint64_t at, const std::string& n) { put(at, id(n), 4); return at; };
    const uint64_t int_c = cls(0x100, "IntProperty"), arr_c = cls(0x110, "ArrayProperty"), st_c = cls(0x120, "StructProperty");
    auto ustruct = [&](uint64_t at, const std::string& n, uint64_t super, uint64_t first) {
        put(at + 0x18, id(n), 4), put(at + 0x40, super, 8), put(at + 0x50, first, 8);
        return at;
    };
    auto field = [&](uint64_t at, uint64_t c, uint64_t next, int offset) { put(at + 8, c, 8), put(at + 0x18, next, 8), put(at + 0x44, uint64_t(uint32_t(offset)), 4); return at; };
    const uint64_t bundle = ustruct(0x1000, "SKILL_EFFECT_BUNDLE", 0, 0), other = ustruct(0x1100, "OTHER", 0, 0);
    // PASSIVE_SKILL_DATA: an int, an array of OTHER, then effectBundleList (an array of SKILL_EFFECT_BUNDLE) at 0x50
    const uint64_t in1 = field(0x2300, st_c, 0, 0), in2 = field(0x2400, st_c, 0, 0);
    put(in1 + 0x70, other, 8), put(in2 + 0x70, bundle, 8);
    const uint64_t f3 = field(0x2200, arr_c, 0, 0x50), f2 = field(0x2100, arr_c, f3, 0x20), f1 = field(0x2000, int_c, f2, 8);
    put(f2 + 0x78, in1, 8), put(f3 + 0x78, in2, 8);
    const uint64_t passive = ustruct(0x3000, "PASSIVE_SKILL_DATA", 0, f1);
    // SKILL_DATA: its own int only, the array in its parent SKILL_BASE (at 0x88)
    const uint64_t in3 = field(0x2600, st_c, 0, 0);
    put(in3 + 0x70, bundle, 8);
    const uint64_t g1 = field(0x2500, arr_c, 0, 0x88);
    put(g1 + 0x78, in3, 8);
    const uint64_t base = ustruct(0x3100, "SKILL_BASE", 0, g1);
    const uint64_t skill = ustruct(0x3200, "SKILL_DATA", base, field(0x2700, int_c, 0, 8));
    const uint64_t loop = ustruct(0x3300, "OTHER", 0, 0x2800);
    field(0x2800, int_c, 0x2800, 4);  // a field list that points back at itself: the walk still ends
    // the fields' names and sizes (FField Name +0x20, ElementSize +0x30)
    auto named = [&](uint64_t f, const std::string& n, int size) { put(f + 0x20, id(n), 4), put(f + 0x30, uint64_t(size), 4); };
    named(f2, "otherList", 0x10), named(f3, "effectBundleList", 0x10), named(g1, "effectBundleList", 0x10), named(0x2700, "skillId", 4);
    // a bool after the int in SKILL_DATA (a bitfield bool shares its byte)
    const uint64_t b1 = field(0x2900, cls(0x130, "BoolProperty"), 0, 0xc);
    put(0x2700 + 0x18, b1, 8), named(b1, "IsAnalyzed", 1);

    const ffr::MemRead read = [&](uint64_t at, void* out, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            auto it = mem.find(at + i);
            static_cast<uint8_t*>(out)[i] = it == mem.end() ? 0 : it->second;
        }
        return at != 0;
    };
    const ffr::NameOf name = [&](uint32_t i) { return i < names.size() ? names[i] : std::string(); };
    CHECK(ffr::StructArrayOffset(passive, "SKILL_EFFECT_BUNDLE", read, name) == 0x50);
    CHECK(ffr::StructArrayOffset(passive, "OTHER", read, name) == 0x20);
    CHECK(ffr::StructArrayOffset(skill, "SKILL_EFFECT_BUNDLE", read, name) == 0x88);
    CHECK(ffr::StructArrayOffset(skill, "NOT_THERE", read, name) == -1);
    CHECK(ffr::StructArrayOffset(loop, "SKILL_EFFECT_BUNDLE", read, name) == -1);
    CHECK(ffr::StructArrayOffset(0, "SKILL_EFFECT_BUNDLE", read, name) == -1);

    // by name: in the struct, then its parents
    auto p = ffr::FindProperty(skill, "skillId", read, name);
    CHECK(p.field == 0x2700 && p.cls == "IntProperty" && p.offset == 8 && p.size == 4);
    p = ffr::FindProperty(skill, "effectBundleList", read, name);
    CHECK(p.field == g1 && p.cls == "ArrayProperty" && p.offset == 0x88 && p.size == 0x10);
    p = ffr::FindProperty(skill, "IsAnalyzed", read, name);
    CHECK(p.field == b1 && p.cls == "BoolProperty" && p.offset == 0xc && p.size == 1);
    CHECK(ffr::FindProperty(passive, "effectBundleList", read, name).offset == 0x50);
    CHECK(ffr::FindProperty(passive, "skillId", read, name).field == 0);  // not in this struct
    p = ffr::FindProperty(skill, "NOT_THERE", read, name);
    CHECK(p.field == 0 && p.offset == -1 && p.cls.empty());
    CHECK(ffr::FindProperty(loop, "skillId", read, name).offset == -1);
    CHECK(ffr::FindProperty(0, "skillId", read, name).offset == -1);
}

// A synthetic memory image of the game's reflection and data (the UE 5.6 layout of tools/ffr/NOTES.md)
struct Image {
    std::map<uint64_t, uint8_t> mem;
    std::map<uint32_t, std::string> names = {{0, "None"}};
    std::map<std::string, uint64_t> classes;
    uint64_t next = 0x10000;

    void put(uint64_t at, uint64_t v, int n) { for (int i = 0; i < n; ++i) mem[at + uint64_t(i)] = uint8_t(v >> (8 * i)); }
    uint64_t id(const std::string& n) {
        for (const auto& [id, name] : names)
            if (name == n) return id;
        const auto& [last_id, last_name] = *names.rbegin();
        const auto id = last_id + uint32_t((last_name.size() + 3) / 2);
        names.emplace(id, n);
        return id;
    }
    uint64_t alloc(size_t n) {
        const uint64_t at = next;
        next += (n + 0xf) & ~size_t(0xf);
        return at;
    }
    // a property: its class (an FFieldClass named so), name, Offset and ElementSize
    uint64_t prop(const std::string& cls, const std::string& n, int offset, int size) {
        if (!classes.count(cls)) classes[cls] = alloc(0x10), put(classes[cls], id(cls), 4);
        const uint64_t f = alloc(0x80);
        put(f + 8, classes[cls], 8), put(f + 0x20, id(n), 4), put(f + 0x30, uint64_t(size), 4), put(f + 0x44, uint64_t(offset), 4);
        return f;
    }
    uint64_t ustruct(const std::string& n, const std::vector<uint64_t>& fields) {
        const uint64_t at = alloc(0x60);
        put(at + 0x18, id(n), 4), put(at + 0x50, fields.empty() ? 0 : fields[0], 8);
        for (size_t i = 0; i + 1 < fields.size(); ++i) put(fields[i] + 0x18, fields[i + 1], 8);
        return at;
    }
    uint64_t uenum(const std::vector<std::pair<std::string, int64_t>>& entries) {
        const uint64_t data = alloc(16 * entries.size()), at = alloc(0x50);
        for (size_t i = 0; i < entries.size(); ++i) put(data + 16 * i, id(entries[i].first), 4), put(data + 16 * i + 8, uint64_t(entries[i].second), 8);
        put(at + 0x40, data, 8), put(at + 0x48, entries.size(), 4), put(at + 0x4c, entries.size(), 4);
        return at;
    }
    uint64_t array(const std::string& n, int offset, uint64_t element, int element_size) {  // a TArray of structs
        const uint64_t inner = prop("StructProperty", n, 0, element_size), f = prop("ArrayProperty", n, offset, 0x10);
        put(inner + 0x70, element, 8), put(f + 0x78, inner, 8);
        return f;
    }
    uint64_t boolean(const std::string& n, int offset, int byte, uint8_t mask) {  // size, byte offset, byte mask, field mask
        const uint64_t f = prop("BoolProperty", n, offset, 1);
        put(f + 0x70, 1u | uint64_t(byte) << 8 | uint64_t(mask) << 16 | uint64_t(mask) << 24, 4);
        return f;
    }
    // a TMap of elements of `stride` bytes, the key at +0 and the value at value_at, without holes
    void tmap(uint64_t at, int stride, int value_at, const std::vector<std::pair<int64_t, int64_t>>& kv, int key_size, int value_size) {
        const uint64_t data = alloc(size_t(stride) * kv.size());
        for (size_t i = 0; i < kv.size(); ++i)
            put(data + stride * i, uint64_t(kv[i].first), key_size), put(data + stride * i + value_at, uint64_t(kv[i].second), value_size);
        put(at, data, 8), put(at + 8, kv.size(), 4), put(at + 0xc, kv.size(), 4);
    }
    ffr::MemRead read() {
        return [this](uint64_t at, void* out, size_t n) {
            for (size_t i = 0; i < n; ++i) {
                const auto it = mem.find(at + i);
                static_cast<uint8_t*>(out)[i] = it == mem.end() ? 0 : it->second;
            }
            return at != 0;
        };
    }
    ffr::NameOf name() {
        return [this](uint32_t i) {
            const auto it = names.find(i);
            return it == names.end() ? std::string() : it->second;
        };
    }
};


void BattleLocations() {
    ffr::BestiaryLog dex;
    ffr::MapState map;
    map.map_id = 12;
    map.name = "Cave";
    ffr::BattleUnit wolf;
    wolf.id = 42;
    wolf.enemy = true;
    ffr::BattleUnit bat;
    bat.id = 43;
    bat.enemy = true;
    ffr::NoteEnemies(dex, {}, false, map);
    ffr::NoteEnemies(dex, {wolf}, true);
    CHECK(dex.entries[0].locations.count(12) == 1);
    CHECK(dex.entries[0].locations.at(12) == "Cave");
    map.map_id = 13;
    map.name = "Hill";
    ffr::NoteEnemies(dex, {wolf, bat}, true, map);
    CHECK(dex.entries[1].locations.count(12) == 1 && dex.entries[1].locations.count(13) == 0);
    ffr::NoteEnemies(dex, {}, false, map);
    ffr::NoteEnemies(dex, {wolf, wolf}, true, map);
    CHECK(dex.entries[0].locations.size() == 2 && dex.entries[0].recent == dex.battles && dex.entries[1].recent < dex.battles);
    ffr::GameState state;
    const auto card = ffr::BestiaryCard(dex.entries[0], state);
    CHECK(card.back().first == "Seen in" && card.back().second == "Cave · Hill");
    Image m;
    const auto kind = m.prop("ByteProperty", "MapType", 0x101, 1);
    const auto rs = m.ustruct("MAP_DATA", {m.prop("IntProperty", "ID", 8, 4), kind,
                                           m.prop("IntProperty", "DangerLevel", 0xf0, 4)});
    CHECK(ffr::MapDangerProperty(rs, m.read(), m.name()).offset == 0xf0);
    m.put(kind + 0x44, 0x102, 4);
    CHECK(ffr::MapDangerProperty(rs, m.read(), m.name()).offset == -1);
}

void BattleDamageLog() {
    ffr::BattleChanges log;
    ffr::GameState s;
    s.in_battle = true;
    s.acting = 0;
    s.battle.resize(2);
    s.battle[0].unit = 0x1000;
    s.battle[0].id = 41;
    auto& target = s.battle[1];
    target.unit = 0x2000;
    target.id = 42;
    target.hp = 80;
    target.mp = 20;
    ffr::NoteBattleChanges(log, s);
    CHECK(s.changes.empty());
    const auto key = s.Hash();
    target.hp = 5;
    target.mp = 12;
    ffr::NoteBattleChanges(log, s);
    CHECK(s.changes.size() == 1 && s.changes[0].hp == -75 && s.changes[0].mp == -8);
    CHECK(s.changes[0].actor_id == 41 && s.changes[0].target_id == 42 && s.Hash() != key);
    target.hp = 0;
    ffr::NoteBattleChanges(log, s);
    ffr::NoteBattleChanges(log, s);
    CHECK(s.changes.size() == 1 && s.changes[0].hp == -80 && s.changes[0].ko);
    target.hp = 30;
    ffr::NoteBattleChanges(log, s);
    CHECK(s.changes.size() == 2 && s.changes[1].hp == 30 && !s.changes[1].ko);
    s.acting_phase = 1;
    target.hp = 50;
    ffr::NoteBattleChanges(log, s);
    CHECK(s.changes.size() == 3 && s.changes[2].hp == 20);
    s.in_battle = false;
    ffr::NoteBattleChanges(log, s);
    CHECK(log.rows.empty() && s.changes.empty());
}

void TargetReaction() {
    ffr::GameState s;
    ffr::Art a;
    a.text = [](const std::string&, const std::string&) { return std::string(); };
    a.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    s.battle.resize(1);
    auto& enemy = s.battle.front();
    enemy.id = 71;
    enemy.unit = 0x1000;
    enemy.enemy = true;
    enemy.aff.ok = true;
    enemy.aff.of[2] = 1;
    s.records_ok = true;
    s.menu.valid = s.menu.open = true;
    s.menu.state = 1;
    s.menu.path = {{1, 43210}};
    s.menu.targets = {enemy.unit};
    auto details = std::make_shared<ffr::SkillDetails>();
    (*details)[43210].element = 2;
    s.skill_details = details;
    auto reaction = [&]() { return ffr::TargetOf(a, s, 0).reaction; };
    CHECK(reaction().empty());
    s.records[71].revealed = 1 << 2;
    CHECK(reaction() == "Weak");
    s.records[71].revealed = 0;
    s.records[71].analyzed = true;
    enemy.aff.of[2] = 2;
    CHECK(reaction() == "Resist");
    enemy.aff.of[2] = 3;
    CHECK(reaction() == "Null");
    enemy.aff.of[2] = 4;
    CHECK(reaction() == "Absorb");
    enemy.aff.of[2] = 5;
    CHECK(reaction().empty());
    (*details)[43210].element = 0;
    CHECK(reaction().empty());
}

void SkillDescriptionDetails() {
    Image m;
    const auto fire = m.uenum({{"eElement::None", 0}, {"eElement::Fire", 33}});
    const auto status = m.uenum({{"eUnitStatusCondition::Poison", 12}});
    m.put(fire + 0x18, m.id("eElement"), 4);
    m.put(status + 0x18, m.id("eUnitStatusCondition"), 4);
    const auto element = m.prop("ByteProperty", "element", 0x7e, 1);
    const auto condition = m.prop("ByteProperty", "statusCondition", 0x9c, 1);
    m.put(element + 0x70, fire, 8);
    m.put(condition + 0x70, status, 8);
    const auto effects = m.array("effectBundleList", 0xc8, m.ustruct("SKILL_EFFECT_BUNDLE", {}), 0x18);
    const auto cost = m.prop("IntProperty", "Cost", 0x88, 4);
    const auto hits = m.prop("IntProperty", "hitCount", 0xa0, 4);
    const auto row_class = m.ustruct("SKILL_DATA", {effects, cost, hits, element, condition});
    const auto table = m.alloc(0x80);
    const auto row = m.alloc(0xe0);
    m.put(table + 0x28, row_class, 8);
    m.tmap(table + 0x30, 0x18, 8, {{0, row}}, 8, 8);
    m.put(row + 8, 43210, 4);
    m.put(row + 0x88, 17, 4);
    m.put(row + 0xa0, 2, 4);
    m.put(row + 0x7e, 33, 1);
    m.put(row + 0x9c, 12, 1);
    const auto details = ffr::ReadSkillDetails(table, m.read(), m.name());
    CHECK(details.count(43210) == 1);
    const auto& skill = details.at(43210);
    CHECK(skill.cost == 17 && skill.hits == 2 && skill.element == 1 && skill.status == "Poison");
    CHECK(skill.power == -1 && skill.critical == -1 && skill.accuracy == -1);
    ffr::GameState s;
    s.menu.valid = s.menu.open = true;
    s.menu.state = 1;
    s.menu.path = {{1, 43210}};
    const auto before = s.Hash();
    s.skill_details = std::make_shared<ffr::SkillDetails>(details);
    CHECK(ffr::ActionDetails(s) == "MP 17 · Hits 2 · Fire · Poison");
    CHECK(s.Hash() != before);
    s.menu.path = {{2, 43210}};
    CHECK(ffr::ActionDetails(s).empty());
    m.put(effects + 0x44, 0xc4, 4);
    CHECK(ffr::ReadSkillDetails(table, m.read(), m.name()).empty());
}

// SKILL_EFFECT_DATA's duration: effectEndActionNum (Int, +0x10, diagnostic 6: no field is named like "turn"), found by name when the
// same walk gives ParamList at +0x38; refused elsewhere, of another type, or when the caution fails
void EffectDuration() {
    Image m;
    auto row = [&](const std::string& cls, int end_at, int params_at) {
        return m.ustruct("SKILL_EFFECT_DATA", {m.prop("IntProperty", "ID", 8, 4), m.prop(cls, "effectEndActionNum", end_at, 4),
                                               m.prop("IntProperty", "isUnremovable", 0x14, 4), m.prop("ArrayProperty", "ParamList", params_at, 0x10)});
    };
    const auto read = m.read();
    const auto name = m.name();
    CHECK(ffr::EffectDurationOffset(row("IntProperty", 0x10, 0x38), read, name) == 0x10);
    CHECK(ffr::EffectDurationOffset(row("IntProperty", 0x10, 0x40), read, name) == -1);   // the caution fails
    CHECK(ffr::EffectDurationOffset(row("IntProperty", 0x14, 0x38), read, name) == -1);   // not where it was read
    CHECK(ffr::EffectDurationOffset(row("ByteProperty", 0x10, 0x38), read, name) == -1);  // not an Int
    const uint64_t turn = m.ustruct("SKILL_EFFECT_DATA", {m.prop("IntProperty", "ContinueTurn", 0x10, 4), m.prop("ArrayProperty", "ParamList", 0x38, 0x10)});
    CHECK(ffr::EffectDurationOffset(turn, read, name) == -1);  // another name, even at +0x10
    CHECK(ffr::EffectDurationOffset(0, read, name) == -1);
}

// A card's status row: the statuses by name (their pills coloured by kind), "+n" when the room runs out; the cards keep their places.
void Statuses() {
    // the card's row: names, then "+n" when the room runs out
    using ffr::StatusPills;
    const std::vector<ffr::UnitStatus> many = {{"Poison", ffr::kStatusBad}, {"Sleep", ffr::kStatusBad}, {"AttackUp", ffr::kStatusBonus},
                                               {"AttackDown", ffr::kStatusDebuff}, {"DefenceDown", ffr::kStatusDebuff}};
    CHECK(StatusPills({}, 4).empty());
    CHECK(StatusPills({{"Poison", ffr::kStatusBad}}, 4) == std::vector<std::string>({"Poison"}));
    CHECK(StatusPills(many, 5) == std::vector<std::string>({"Poison", "Sleep", "AttackUp", "AttackDown", "DefenceDown"}));
    CHECK(StatusPills(many, 3) == std::vector<std::string>({"Poison", "Sleep", "+3"}));
    CHECK(StatusPills(many, 1) == std::vector<std::string>({"+5"}));
    CHECK(StatusPills(many, 0).empty());
    // the game shows 5 at most (CPP_DA_UI_StatusCondition.MaxNumDisplay): then "+n", however wide the row
    std::vector<ffr::UnitStatus> seven = many;
    seven.push_back({"Shell", ffr::kStatusBonus}), seven.push_back({"Protect", ffr::kStatusBonus});
    CHECK(StatusPills(seven, 9) == std::vector<std::string>({"Poison", "Sleep", "AttackUp", "AttackDown", "DefenceDown", "+2"}));
    CHECK(StatusPills(seven, 6) == std::vector<std::string>({"Poison", "Sleep", "AttackUp", "AttackDown", "DefenceDown", "+2"}));
    CHECK(StatusPills(seven, 3) == std::vector<std::string>({"Poison", "Sleep", "+5"}));
    CHECK(StatusPills(many, 9).size() == 5);

    // the page: the row changes no card's place or tap area, and the state's key follows it
    ffr::GameState t = Battle();
    t.menu.state = 1, t.menu.path = {{1, 400010}};
    const auto before = Boxes(t);
    const auto key = t.Hash();
    t.battle[0].status = many, t.battle[0].status_ok = true;
    t.battle[2].status = {{"Poison", ffr::kStatusBad}}, t.battle[2].status_ok = true;
    CHECK(t.Hash() != key);
    const auto after = Boxes(t);
    for (size_t i = 0; i < before.size(); ++i) CHECK(after[i].x0 == before[i].x0 && after[i].y0 == before[i].y0 && after[i].x1 == before[i].x1);
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };  // (no icon: text pills)
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    ffr::View v;
    v.tab = ffr::kTabBattle;
    ffr::Canvas a(ffr::kW, ffr::kH), b(ffr::kW, ffr::kH);
    ffr::ComposePage(a, t, v, art);
    t.battle[0].status_ok = false;  // a refused read: no pill (the page as without statuses)
    t.battle[2].status_ok = false;
    ffr::ComposePage(b, t, v, art);
    CHECK(a.pixels() != b.pixels());
    t.battle[0].status.clear(), t.battle[2].status.clear();
    ffr::Canvas c(ffr::kW, ffr::kH);
    ffr::ComposePage(c, t, v, art);
    CHECK(b.pixels() == c.pixels());
}

// A synthetic battle view model and its gauges (VM_UnitParamPoint_C): ParamPointVMMap +0xb0 keyed by eUnitParameterType (made-up
// raw values, named HitPoint and LimitBurstPoint), each gauge's CurrentPoint +0xb8, MaxPoint +0xbc, ParamType +0xd8, its levels
struct GaugeImage {
    Image m;
    uint64_t params = 0, vm_cls = 0, point_cls = 0, pred_cls = 0;
    uint64_t enum_prop(const std::string& n, int at, uint64_t e) { const uint64_t f = m.prop("EnumProperty", n, at, 1); m.put(f + 0x78, e, 8); return f; }
    explicit GaugeImage(int cur_at = 0xb8, int uid_at = 0x198) {
        params = m.uenum({{"eUnitParameterType::None", 0}, {"eUnitParameterType::HitPoint", 3}, {"eUnitParameterType::MagicPoint", 5},
                          {"eUnitParameterType::LimitBurstPoint", 7}});
        m.put(params + 0x18, m.id("eUnitParameterType"), 4);
        const uint64_t map = m.prop("MapProperty", "ParamPointVMMap", 0xb0, 0x50);
        m.put(map + 0x70, enum_prop("k", 0, params), 8), m.put(map + 0x78, m.prop("ObjectProperty", "v", 0, 8), 8);
        vm_cls = m.ustruct("CPP_VM_BtlUnitParam", {m.prop("IntProperty", "UniqueID", uid_at, 4), enum_prop("TargetSelectState", 0x1ba, params), map});
        point_cls = m.ustruct("VM_UnitParamPoint_C", {m.prop("IntProperty", "CurrentLevel", 0xa8, 4), m.prop("IntProperty", "MaxLevel", 0xac, 4),
                                                       m.prop("IntProperty", "CurrentPoint", cur_at, 4), m.prop("IntProperty", "MaxPoint", 0xbc, 4),
                                                       m.prop("ObjectProperty", "PredictPointVM", 0xc0, 8), m.boolean("bEnablePredict", 0xc8, 0, 0x01),
                                                       enum_prop("ParamType", 0xd8, params)});
        pred_cls = m.ustruct("CPP_VM_Point", {m.prop("IntProperty", "MaxPoint", 0x30, 4), m.prop("IntProperty", "Point", 0x34, 4)});
    }
    // a gauge object: its class, values and prediction (a CPP_VM_Point holding `predicted`, or none)
    uint64_t gauge(int type, int cur, int max, int level, int max_level, bool predict = false, int predicted = -1) {
        const uint64_t g = m.alloc(0x100);
        m.put(g + 0x10, point_cls, 8), m.put(g + 0xa8, uint64_t(level), 4), m.put(g + 0xac, uint64_t(max_level), 4);
        m.put(g + 0xb8, uint64_t(uint32_t(cur)), 4), m.put(g + 0xbc, uint64_t(max), 4), m.put(g + 0xd8, uint64_t(type), 1), m.put(g + 0xc8, predict ? 1 : 0, 1);
        if (predicted >= 0) {
            const uint64_t p = m.alloc(0x40);
            m.put(p + 0x10, pred_cls, 8), m.put(p + 0x30, uint64_t(max), 4), m.put(p + 0x34, uint64_t(uint32_t(predicted)), 4);
            m.put(g + 0xc0, p, 8);
        }
        return g;
    }
    // a view model whose map holds these gauges (type -> object)
    uint64_t vm(const std::vector<std::pair<int64_t, int64_t>>& gauges) {
        const uint64_t at = m.alloc(0x200);
        m.put(at + 0x10, vm_cls, 8);
        m.tmap(at + 0xb0, ffr::MapStride(1, 8), 8, gauges, 1, 8);
        return at;
    }
};

void ReserveExperience() {
    const std::vector<int> curve = {0, 100, 260, 500};
    ffr::UnitState reserve;
    reserve.xp = 192;
    reserve.level = ffr::SavedExpLevel(reserve.xp, curve);
    CHECK(reserve.level == 2 && ffr::ExpProgress(reserve, curve).text == "68 EXP remaining");
    reserve.xp = 515;
    reserve.level = ffr::SavedExpLevel(reserve.xp, curve);
    CHECK(reserve.level == 4 && ffr::ExpProgress(reserve, curve).text == "EXP 515 · MAX");
    CHECK(ffr::SavedExpLevel(-1, curve) == -1);
    CHECK(ffr::SavedExpLevel(500, {}) == -1);
    CHECK(ffr::SavedExpLevel(260, curve) == 3);
}

void TargetHpPreview() {
    GaugeImage gi;
    const auto read = gi.m.read();
    const auto name = gi.m.name();
    const auto layout = ffr::PointLayoutOf(gi.vm_cls, gi.point_cls, read, name);
    auto predicted = [&](bool enabled, int hp) {
        const auto gauge = gi.gauge(3, 300, 500, 0, 0, enabled, hp);
        return ffr::PredictedHp(gi.vm({{3, gauge}}), layout, read, name);
    };
    CHECK(predicted(true, 161) == 161);
    CHECK(predicted(true, 0) == 0);
    CHECK(predicted(true, 501) == -1);
    CHECK(predicted(false, 161) == -1);
    CHECK(predicted(true, -1) == -1);
    ffr::GameState s;
    ffr::Art a;
    a.text = [](const std::string&, const std::string&) { return std::string(); };
    a.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    s.battle.resize(1);
    auto& enemy = s.battle.front();
    enemy.id = 71;
    enemy.unit = 0x1000;
    enemy.enemy = true;
    enemy.hp = 300;
    enemy.max_hp = 500;
    s.menu.valid = s.menu.open = true;
    s.menu.state = 1;
    s.menu.targets = {enemy.unit};
    enemy.predicted_hp = 161;
    CHECK(ffr::TargetOf(a, s, 0).hp == "HP ?");  // (not scanned: its numbers and the hit's are the game's Libra's to show)
    enemy.predicted_hp = -1;
    s.records_ok = true, s.records[71].analyzed = true;
    const auto key = s.Hash();
    enemy.predicted_hp = 161;
    CHECK(ffr::TargetOf(a, s, 0).hp == "HP 300 > 161" && s.Hash() != key);
    s.menu.targets.clear();
    CHECK(ffr::TargetOf(a, s, 0).hp == "HP 300 / 500");
    const auto point = ffr::FindProperty(gi.pred_cls, "Point", read, name);
    const auto other = gi.m.prop("IntProperty", "OtherPoint", 0x38, 4);
    gi.m.put(point.field + 0x18, other, 8);
    CHECK(predicted(true, 161) == -1);
}

// Battle: an ally's Limit Burst gauge (ParamPoint[LimitBurstPoint], diagnostic 5: 51 / 100, MaxLevel 1, CurrentLevel 0), a small bar
// under its MP, gold once full
void LimitBurst() {
    GaugeImage gi;
    const auto read = gi.m.read();
    const auto name = gi.m.name();
    const ffr::PointLayout l = ffr::PointLayoutOf(gi.vm_cls, gi.point_cls, read, name);
    CHECK(l.ok && l.hp == 3 && l.lb == 7 && l.level == 0xa8 && l.max_level == 0xac && l.stride == 0x18);
    ffr::Gauge g;
    CHECK(ffr::ReadGauge(gi.vm({{3, int64_t(gi.gauge(3, 300, 500, 0, 0))}, {7, int64_t(gi.gauge(7, 51, 100, 0, 1))}}), l.lb, l, read, g));
    CHECK(g.cur == 51 && g.max == 100 && g.level == 0 && g.max_level == 1 && !g.Full());
    CHECK(ffr::ReadGauge(gi.vm({{7, int64_t(gi.gauge(7, 100, 100, 0, 1))}}), l.lb, l, read, g) && g.Full());  // full by its points
    CHECK(ffr::ReadGauge(gi.vm({{7, int64_t(gi.gauge(7, 0, 100, 1, 1))}}), l.lb, l, read, g) && g.Full());    // or by its level
    CHECK(!ffr::ReadGauge(gi.vm({{3, int64_t(gi.gauge(3, 300, 500, 0, 0))}}), l.lb, l, read, g) && g.cur == -1);  // no LB gauge
    CHECK(!ffr::ReadGauge(gi.vm({{7, int64_t(gi.gauge(3, 51, 100, 0, 1))}}), l.lb, l, read, g));  // the gauge says it is another type
    CHECK(!ffr::ReadGauge(gi.vm({{7, 0}}), l.lb, l, read, g) && !ffr::ReadGauge(gi.vm({}), l.lb, l, read, g));
    CHECK(!ffr::ReadGauge(gi.vm({{7, int64_t(gi.gauge(7, 51, 100, 0, 1))}}), l.lb, ffr::PointLayout{}, read, g));
    // refused: a caution elsewhere (the gauge's CurrentPoint, the view model's UniqueID)
    GaugeImage moved(0xb4), uid(0xb8, 0x190);
    CHECK(!ffr::PointLayoutOf(moved.vm_cls, moved.point_cls, moved.m.read(), moved.m.name()).ok);
    CHECK(!ffr::PointLayoutOf(uid.vm_cls, uid.point_cls, uid.m.read(), uid.m.name()).ok);

    // the card: a small LB bar under the MP, gold when full; the card's place and tap area unchanged; the state's key follows it
    ffr::GameState t = Battle();
    t.battle[2].mp = 40, t.battle[2].max_mp = 80;
    const auto before = Boxes(t);
    const auto key = t.Hash();
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    ffr::View v;
    v.tab = ffr::kTabBattle;
    auto page = [&] { ffr::Canvas c(ffr::kW, ffr::kH); ffr::ComposePage(c, t, v, art); return c.pixels(); };
    const auto without = page();
    t.battle[2].lb = {51, 100, 0, 1};
    CHECK(t.Hash() != key && page() != without);
    const auto partial = page();
    t.battle[2].lb = {100, 100, 0, 1};
    CHECK(page() != partial);
    const auto after = Boxes(t);
    for (size_t i = 0; i < before.size(); ++i) CHECK(after[i].x0 == before[i].x0 && after[i].y0 == before[i].y0 && after[i].x1 == before[i].x1 && after[i].y1 == before[i].y1);
}

// Battle: the affinities as the game shows them. Its view model's ElemResistDataList marks the elements the player has seen
// (bIsAnalyzed, diagnostic 1: Wind weak not seen, Ice weak seen): a second source that reveals them on the card and in the Bestiary.
void BattleResists() {
    Image m;
    const uint64_t elements = m.uenum({{"eElement::None", 0}, {"eElement::Fire", 1}, {"eElement::Ice", 2}, {"eElement::Wind", 3},
                                       {"eElement::Earth", 4}, {"eElement::Dark", 8}});
    const uint64_t reactions = m.uenum({{"eResistance::None", 0}, {"eResistance::Weakness", 1}, {"eResistance::Halved", 2}});
    auto enum_prop = [&](const std::string& n, int at, uint64_t e) { const uint64_t f = m.prop("EnumProperty", n, at, 1); m.put(f + 0x78, e, 8); return f; };
    // the view model: UniqueID, TargetSelectState, then the list (each element: element +0, resistance +1, bIsAnalyzed +2)
    auto vm_cls = [&](int list_at, int uid_at, const std::string& analyzed = "bIsAnalyzed") {
        const uint64_t data = m.ustruct("UIUnitElemResistData", {enum_prop("element", 0, elements), enum_prop("resistance", 1, reactions), m.boolean(analyzed, 2, 0, 0x01)});
        return m.ustruct("CPP_VM_BtlUnitParam", {m.prop("IntProperty", "UniqueID", uid_at, 4), enum_prop("TargetSelectState", 0x1ba, reactions),
                                                 m.array("ElemResistDataList", list_at, data, 3)});
    };
    const auto read = m.read();
    const auto name = m.name();
    const ffr::ResistLayout l = ffr::ResistLayoutOf(vm_cls(0x100, 0x198), read, name);
    CHECK(l.ok && l.stride == 3 && l.element == 0 && l.analyzed == 2 && l.analyzed_mask == 0x01);
    auto vm = [&](const std::vector<std::array<int, 3>>& list) {  // {element, resistance, analyzed}
        const uint64_t at = m.alloc(0x200), data = m.alloc(3 * list.size() + 8);
        for (size_t i = 0; i < list.size(); ++i)
            m.put(data + 3 * i, uint64_t(list[i][0]), 1), m.put(data + 3 * i + 1, uint64_t(list[i][1]), 1), m.put(data + 3 * i + 2, uint64_t(list[i][2] | 0x10), 1);
        m.put(at + 0x100, data, 8), m.put(at + 0x108, list.size(), 4), m.put(at + 0x10c, list.size(), 4);
        return at;
    };
    CHECK(ffr::ReadRevealed(vm({{3, 1, 0}, {2, 1, 1}}), l, read) == 1u << 2);  // Ice seen, Wind not
    CHECK(ffr::ReadRevealed(vm({{1, 2, 1}, {8, 0, 1}, {5, 1, 1}}), l, read) == (1u << 1 | 1u << 8));  // (5: no such entry, left out)
    CHECK(ffr::ReadRevealed(vm({}), l, read) == 0 && ffr::ReadRevealed(vm({{2, 1, 1}}), ffr::ResistLayout{}, read) == 0);
    // refused: the list elsewhere, a caution elsewhere, no bIsAnalyzed
    CHECK(!ffr::ResistLayoutOf(vm_cls(0x108, 0x198), read, name).ok && !ffr::ResistLayoutOf(vm_cls(0x100, 0x190), read, name).ok);
    CHECK(!ffr::ResistLayoutOf(vm_cls(0x100, 0x198, "bSeen"), read, name).ok);

    // the card and the Bestiary: what the game marks seen is revealed, the rest stays "?"
    ffr::Affinities table;
    table.ok = true, table.of[2] = 1, table.of[3] = 1;  // Ice and Wind weak
    ffr::GameState s = Battle();
    s.records_ok = true, s.table_enemies[5].aff = table;
    CHECK(ffr::AffinityLine(ffr::EnemyAffinities(s.battle[0].aff, s, 5), s, 5) == "Not analyzed");
    s.records[5].revealed |= ffr::ReadRevealed(vm({{3, 1, 0}, {2, 1, 1}}), l, read);
    CHECK(ffr::AffinityLine(ffr::EnemyAffinities(s.battle[0].aff, s, 5), s, 5) == "Weak Ice · ?");
}

// Battle: the statuses a unit carries (ailments, buffs and debuffs are all eUnitStatusCondition), from its CPP_BtlUnitParameter's
// list at +0x2b0 (diagnostic 4: the element's first int32). The element's size is unknown: chosen by fit, refused when in doubt.
// Named by the enum UNIT_STATUSCONDITION_DETAIL_DATA's statusCondition names, each value's kind from its isBadStatus and isDebuff.
void StatusList() {
    Image m;
    const uint64_t cond = m.uenum({{"eUnitStatusCondition::None", 0}, {"eUnitStatusCondition::Poison", 1}, {"eUnitStatusCondition::Sleep", 2},
                                   {"eUnitStatusCondition::AttackDown", 5}, {"eUnitStatusCondition::MindUp", 7}, {"eUnitStatusCondition::Taunt", 9},
                                   {"eUnitStatusCondition::Shell", 11}, {"eUnitStatusCondition::eUnitStatusCondition_MAX", 12}});
    m.put(cond + 0x18, m.id("eUnitStatusCondition"), 4);
    const uint64_t other = m.uenum({{"eElement::Fire", 1}});
    m.put(other + 0x18, m.id("eElement"), 4);
    // UNIT_STATUSCONDITION_DETAIL_DATA: statusCondition (a byte enum), isBadStatus, isDebuff (bitfield bools); one row per value
    auto detail = [&](int cond_at, int bad_at, int debuff_at, uint64_t e, const std::string& st = "UNIT_STATUSCONDITION_DETAIL_DATA") {
        const uint64_t c = m.prop("EnumProperty", "statusCondition", cond_at, 1);
        m.put(c + 0x78, e, 8);
        const uint64_t dt = m.alloc(0x80), rs = m.ustruct(st, {c, m.boolean("isBadStatus", bad_at, 0, 0x01), m.boolean("isDebuff", debuff_at, 0, 0x01)});
        m.put(dt + 0x28, rs, 8);
        // Poison an ailment; AttackDown flagged bad and debuff (a debuff); MindUp, Shell bonuses; Taunt a debuff; Sleep no row
        const std::vector<std::array<int, 3>> rows = {{1, 1, 0}, {5, 1, 1}, {7, 0, 0}, {9, 0, 1}, {11, 0, 0}};
        const uint64_t data = m.alloc(0x18 * rows.size());
        for (size_t i = 0; i < rows.size(); ++i) {
            const uint64_t row = m.alloc(0x20);
            m.put(row + 8, uint64_t(rows[i][0]), 1), m.put(row + 9, uint64_t(rows[i][1] | 0x80), 1), m.put(row + 0xa, uint64_t(rows[i][2] | 0x40), 1);
            m.put(data + 0x18 * i, m.id("s" + std::to_string(i)), 4), m.put(data + 0x18 * i + 8, row, 8);
        }
        m.put(dt + 0x30, data, 8), m.put(dt + 0x38, rows.size(), 4), m.put(dt + 0x3c, rows.size(), 4);
        return dt;
    };
    const auto read = m.read();
    const auto name = m.name();
    const ffr::StatusInfo info = ffr::StatusInfoOf(detail(8, 9, 0xa, cond), read, name);
    CHECK(info.names.size() == 7 && info.names.at(0).empty() && info.names.at(7) == "MindUp" && !info.names.count(12));
    CHECK(info.kind.at(1) == ffr::kStatusBad && info.kind.at(5) == ffr::kStatusDebuff && info.kind.at(7) == ffr::kStatusBonus &&
          info.kind.at(9) == ffr::kStatusDebuff && !info.kind.count(2));
    // the table's cautions: its columns where the diagnostics read them, its enum, its name
    for (const ffr::StatusInfo& bad : {ffr::StatusInfoOf(detail(0xc, 9, 0xa, cond), read, name), ffr::StatusInfoOf(detail(8, 0xa, 0xb, cond), read, name),
                                       ffr::StatusInfoOf(detail(8, 9, 0xb, cond), read, name), ffr::StatusInfoOf(detail(8, 9, 0xa, other), read, name),
                                       ffr::StatusInfoOf(detail(8, 9, 0xa, cond, "OTHER"), read, name), ffr::StatusInfoOf(0, read, name)})
        CHECK(bad.names.empty() && bad.kind.empty());

    // a unit's parameter object: its list at +0x2b0 (data, num, max), the elements' words as given
    auto unit = [&](int num, const std::vector<int32_t>& words, int max = 4) {
        const uint64_t at = m.alloc(0x300), data = m.alloc(4 * words.size() + 0x40);
        for (size_t i = 0; i < words.size(); ++i) m.put(data + 4 * i, uint64_t(uint32_t(words[i])), 4);
        m.put(at + 0x2b0, data, 8), m.put(at + 0x2b8, uint64_t(num), 4), m.put(at + 0x2bc, uint64_t(max), 4);
        return at;
    };
    using St = std::vector<ffr::UnitStatus>;
    std::vector<ffr::UnitStatus> st;
    int stride = 0;
    CHECK(ffr::ReadStatusList(unit(0, {}), info, stride, read, st) && st.empty());  // none
    CHECK(ffr::ReadStatusList(unit(1, {7, 20, -1, 0, 30, 31, 32, 33}), info, stride, read, st) && st == St({{"MindUp", ffr::kStatusBonus}}));
    CHECK(stride == 0);  // (one element: its size not known yet)
    CHECK(ffr::ReadStatusList(unit(1, {2, 20, -1, 0}), info, stride, read, st) && st == St({{"Sleep", ffr::kStatusUnknown}}));  // no row
    // two elements of 0xc: only that size reads two names; then it stays for the launch
    CHECK(ffr::ReadStatusList(unit(2, {1, 40, -1, 9, 40, -1}), info, stride, read, st) &&
          st == St({{"Poison", ffr::kStatusBad}, {"Taunt", ffr::kStatusDebuff}}) && stride == 0xc);
    CHECK(ffr::ReadStatusList(unit(3, {7, 40, -1, 5, 40, -1, 11, 40, -1}), info, stride, read, st) &&
          st == St({{"MindUp", ffr::kStatusBonus}, {"AttackDown", ffr::kStatusDebuff}, {"Shell", ffr::kStatusBonus}}));
    CHECK(!ffr::ReadStatusList(unit(2, {7, 40, -1, 3, 40, -1}), info, stride, read, st) && st.empty());  // a value without a name
    // two elements of 0x20 (a launch of its own)
    int s20 = 0;
    CHECK(ffr::ReadStatusList(unit(2, {7, 20, -1, 0, 30, 31, 32, 33, 9, 15, -1, 0, 30, 31, 32, 33}), info, s20, read, st) &&
          st == St({{"MindUp", ffr::kStatusBonus}, {"Taunt", ffr::kStatusDebuff}}) && s20 == 0x20);
    // a doubt: sizes 0x10, 0x18 and 0x20 all read names, three lists: refused, no size kept
    int sd = 0;
    CHECK(!ffr::ReadStatusList(unit(2, {7, 20, -1, 0, 2, 5, 1, 9, 9, 15, -1, 0, 2, 5, 1, 9}), info, sd, read, st) && st.empty() && sd == 0);
    // two sizes reading the same list: shown, the size still unknown
    CHECK(ffr::ReadStatusList(unit(2, {7, 20, -1, 0, 9, 31, 32, 33, 9, 15, -1, 0}), info, sd, read, st) &&
          st == St({{"MindUp", ffr::kStatusBonus}, {"Taunt", ffr::kStatusDebuff}}) && sd == 0);
    // refused: no size fits, a value without a name, -1 alone, past 16 elements, more than the list holds, no names read
    int sn = 0;
    CHECK(!ffr::ReadStatusList(unit(2, {7, 0, 0, 0, 0, 0, 0, 0, 0, 0}), info, sn, read, st) && sn == 0);
    CHECK(!ffr::ReadStatusList(unit(1, {3, 20, -1, 0}), info, sn, read, st) && !ffr::ReadStatusList(unit(1, {-1, 20, -1, 0}), info, sn, read, st));
    CHECK(!ffr::ReadStatusList(unit(17, std::vector<int32_t>(17 * 8, 7), 32), info, sn, read, st) && st.empty());
    CHECK(!ffr::ReadStatusList(unit(3, {7, 7, 7}, 2), info, sn, read, st));
    CHECK(!ffr::ReadStatusList(unit(1, {7}), ffr::StatusInfo{}, sn, read, st) && st.empty());

    // the cards: a pill's colour tells a bonus, an ailment and a debuff apart; the state's key follows the kind
    ffr::GameState t = Battle();
    t.battle[0].status = {{"Shell", ffr::kStatusBonus}}, t.battle[0].status_ok = true;
    const auto key = t.Hash();
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    ffr::View v;
    v.tab = ffr::kTabBattle;
    auto page = [&] { ffr::Canvas c(ffr::kW, ffr::kH); ffr::ComposePage(c, t, v, art); return c.pixels(); };
    const auto bonus = page();
    t.battle[0].status[0].kind = ffr::kStatusDebuff;
    CHECK(t.Hash() != key && page() != bonus);
    const auto debuff = page();
    t.battle[0].status[0].kind = ffr::kStatusBad;
    CHECK(page() != bonus && page() != debuff);
}

// The enemies' affinities and the save's records of them, found by name in the game's reflection (no checked offsets for them)
// and read only when the same walk gives offsets checked on a device. The enums' raw values are matched by their names.
void SaveAffinities() {
    CHECK(ffr::MapStride(1, 1) == 0xc && ffr::MapStride(1, 4) == 0x10 && ffr::MapStride(1, 8) == 0x18 && ffr::MapStride(4, 4) == 0x10);

    Image m;
    const uint64_t elements = m.uenum({{"eElement::None", 0}, {"eElement::Ice", 1}, {"eElement::Fire", 2}, {"eElement::Wind", 3},
                                       {"eElement::Earth", 4}, {"eElement::Thunder", 5}, {"eElement::Water", 6}, {"eElement::Light", 7},
                                       {"eElement::Dark", 8}, {"eElement::MAX", 9}});
    const uint64_t reactions = m.uenum({{"eResistance::None", 0}, {"eResistance::Absorb", 1}, {"eResistance::Weakness", 2},
                                        {"eResistance::Halved", 3}, {"eResistance::Invalid", 4}, {"eResistance::Reflect", 5},
                                        {"eResistance::Strange", 6}});
    auto enum_prop = [&](const std::string& cls, uint64_t e) {  // an enum key or value (EnumProperty: +0x78, ByteProperty: +0x70)
        const uint64_t f = m.prop(cls, "", 0, 1);
        m.put(f + (cls == "EnumProperty" ? 0x78 : 0x70), e, 8);
        return f;
    };
    auto map_prop = [&](const std::string& cls, const std::string& n, int offset, uint64_t key, uint64_t value) {
        const uint64_t f = m.prop(cls, n, offset, 0x50);
        m.put(f + 0x70, key, 8), m.put(f + 0x78, value, 8);
        return f;
    };

    // the manager and the save object's classes; each argument moves one checked offset (or the map's value type) to break it
    struct Classes { uint64_t manager, save; };
    auto classes = [&](int save_at, int player_at, int difficulty_at, int units_at, const std::string& seen_cls) {
        const uint64_t manager = m.ustruct("CPP_MuchaSaveDataManager", {m.prop("ObjectProperty", "m_pGameSaveData", save_at, 8)});
        const uint64_t player = m.ustruct("SaveData_Player", {m.prop("IntProperty", "currentMoney", 0, 4), m.prop("ByteProperty", "GameDifficulty", difficulty_at, 1)});
        const uint64_t player_f = m.prop("StructProperty", "Player", player_at, 0x38);
        m.put(player_f + 0x70, player, 8);
        // a record: SaveId, IsAnalyzed (a bitfield: mask 0x02 of the byte at +4), defeatNum, analyzedElments Map<eElement, bool>
        const uint64_t seen = map_prop("MapProperty", "analyzedElments", 0x10, enum_prop("EnumProperty", elements), m.boolean("", 0, 0, 0xff));
        if (seen_cls != "BoolProperty") m.put(seen + 0x78, m.prop(seen_cls, "", 0, 1), 8);  // another value type
        const uint64_t record = m.ustruct("SaveData_Unit", {m.prop("IntProperty", "SaveId", 0, 4), m.boolean("IsAnalyzed", 4, 0, 0x02),
                                                            m.prop("IntProperty", "defeatNum", 8, 4), seen});
        const uint64_t save = m.ustruct("CPP_MuchaGameSaveData", {player_f, m.array("UnitParameterList", units_at, m.ustruct("SaveData_UnitParameter", {}), 0xa0),
                                                                  m.array("unitList", 0x1f0, record, 0x68)});
        return Classes{manager, save};
    };
    const Classes c = classes(0x60, 0x28, 0x20, 0x60, "BoolProperty");
    const ffr::RecordLayout l = ffr::RecordLayoutOf(c.manager, c.save, m.read(), m.name());
    CHECK(l.ok && l.list == 0x1f0 && l.stride == 0x68 && l.id == 0 && l.analyzed == 4 && l.analyzed_mask == 0x02 && l.defeats == 8 &&
          l.elements == 0x10 && l.map_stride == 0xc);

    // a save with three records: an enemy scanned (and won against twice), one with Fire seen (Ice listed, not seen), a party member
    const uint64_t save = m.alloc(0x400), data = m.alloc(3 * 0x68);
    m.put(save + 0x1f0, data, 8), m.put(save + 0x1f8, 3, 4), m.put(save + 0x1fc, 3, 4);
    m.put(data, 101, 4), m.put(data + 4, 0x03, 1), m.put(data + 8, 2, 4);
    m.put(data + 0x68, 102, 4), m.put(data + 0x68 + 4, 0x01, 1);  // (another bitfield in IsAnalyzed's byte: still not scanned)
    m.tmap(data + 0x68 + 0x10, 0xc, 1, {{2, 1}, {1, 0}}, 1, 1);
    m.put(data + 0xd0, 1001, 4);
    auto r = ffr::ReadRecords(save, l, m.read());
    CHECK(r.size() == 3 && r.at(101).analyzed && r.at(101).defeats == 2 && r.at(101).revealed == 0);
    CHECK(!r.at(102).analyzed && r.at(102).defeats == 0 && r.at(102).revealed == 1u << 1);  // Fire: kElements[1], whatever its raw value
    CHECK(!r.at(1001).analyzed && r.at(1001).revealed == 0);
    // refused when a checked offset is not where the walk finds it, or the record is not the shape read
    for (const Classes& bad : {classes(0x68, 0x28, 0x20, 0x60, "BoolProperty"), classes(0x60, 0x30, 0x20, 0x60, "BoolProperty"),
                               classes(0x60, 0x28, 0x21, 0x60, "BoolProperty"), classes(0x60, 0x28, 0x20, 0x70, "BoolProperty"),
                               classes(0x60, 0x28, 0x20, 0x60, "IntProperty")})
        CHECK(!ffr::RecordLayoutOf(bad.manager, bad.save, m.read(), m.name()).ok);
    CHECK(!ffr::RecordLayoutOf(c.manager, m.ustruct("CPP_MuchaGameSaveData", {}), m.read(), m.name()).ok);
    CHECK(ffr::ReadRecords(save, ffr::RecordLayout{}, m.read()).empty());

    // UNIT_PARAMETER: its ElementResistanceList Map<eElement, eResistance>, vouched by FaceIconId +0x188 and IsBoss +0x150
    auto unit_param = [&](int face_at, const std::string& list_cls, int bp_at = 0x60) {
        const uint64_t list = map_prop(list_cls, "ElementResistanceList", 0x1a0, enum_prop("EnumProperty", elements), enum_prop("ByteProperty", reactions));
        return m.ustruct("UNIT_PARAMETER", {m.prop("IntProperty", "Level", 0x38, 4), m.boolean("IsBoss", 0x150, 0, 0x01),
                                            m.prop("IntProperty", "FaceIconId", face_at, 4), m.prop("IntProperty", "MaxMagicPoint", 0x5c, 4),
                                            m.prop("IntProperty", "MaxBreakPoint", bp_at, 4), list});
    };
    const ffr::AffinityLayout al = ffr::AffinityLayoutOf(unit_param(0x188, "MapProperty"), m.read(), m.name());
    CHECK(al.ok && al.offset == 0x1a0 && al.stride == 0xc && al.value_offset == 1);
    const uint64_t row = m.alloc(0x200);  // Fire weak, Ice absorbed, Dark halved, Wind normal
    m.tmap(row + 0x1a0, 0xc, 1, {{2, 2}, {1, 1}, {8, 3}, {3, 0}}, 1, 1);
    auto a = ffr::ReadAffinities(row, al, m.read());
    CHECK(a.ok && a.of[1] == 1 && a.of[2] == 4 && a.of[8] == 2 && a.of[3] == 0 && a.of[4] == 0 && a.of[5] == 0);
    const uint64_t none = m.alloc(0x200);  // no entries: every element normal
    a = ffr::ReadAffinities(none, al, m.read());
    CHECK(a.ok && std::count(std::begin(a.of), std::end(a.of), 0) == 9);
    const uint64_t odd = m.alloc(0x200);  // a reaction this screen does not know: nothing shown rather than a guess
    m.tmap(odd + 0x1a0, 0xc, 1, {{2, 2}, {1, 6}}, 1, 1);
    CHECK(!ffr::ReadAffinities(odd, al, m.read()).ok);
    CHECK(!ffr::ReadAffinities(row, ffr::AffinityLayout{}, m.read()).ok);
    CHECK(!ffr::AffinityLayoutOf(unit_param(0x18c, "MapProperty"), m.read(), m.name()).ok);  // FaceIconId elsewhere
    const ffr::AffinityLayout no_list = ffr::AffinityLayoutOf(unit_param(0x188, "ArrayProperty"), m.read(), m.name());
    CHECK(!no_list.ok && no_list.boss_mask == 0x01);  // not a map: no affinities, the row's identity still vouched

    // the Bestiary's table rows: trusted when a live unit's row copies its table row; HP on Normal only, where it was found
    auto unit_row = [&](int id, int level, int face, uint8_t boss) {
        const uint64_t at = m.alloc(0x200);
        m.put(at + 0x30, uint64_t(id), 4), m.put(at + 0x38, uint64_t(level), 4), m.put(at + 0x58, 1200, 4);
        m.put(at + 0x5c, 80, 4), m.put(at + 0x60, 12, 4);  // MaxMagicPoint, MaxBreakPoint
        m.put(at + 0x188, uint64_t(face), 4), m.put(at + 0x150, boss, 1);
        m.tmap(at + 0x1a0, 0xc, 1, {{2, 2}}, 1, 1);  // Fire weak
        return at;
    };
    const uint64_t table_row = unit_row(5, 12, 33, 0x01);
    CHECK(ffr::RowMatches(unit_row(5, 12, 33, 0x01), table_row, al, m.read()));
    CHECK(ffr::RowMatches(unit_row(5, 12, 33, 0x81), table_row, al, m.read()));  // another bit in IsBoss's byte
    CHECK(!ffr::RowMatches(unit_row(5, 13, 33, 0x01), table_row, al, m.read()));  // another level
    CHECK(!ffr::RowMatches(unit_row(6, 12, 33, 0x01), table_row, al, m.read()));  // another unit
    CHECK(!ffr::RowMatches(unit_row(5, 12, 34, 0x01), table_row, al, m.read()) && !ffr::RowMatches(unit_row(5, 12, 33, 0), table_row, al, m.read()));
    CHECK(ffr::RowMatches(unit_row(5, 12, 33, 0x01), table_row, no_list, m.read()));  // (the affinities refused: the guard holds)
    auto e = ffr::TableEnemy(5, table_row, al, true, 1, m.read());
    CHECK(e.id == 5 && e.level == 12 && e.face == 33 && e.boss && e.max_hp == 1200 && e.aff.ok && e.aff.of[1] == 1 && e.recent == 0);
    CHECK(ffr::TableEnemy(5, table_row, al, true, 2, m.read()).max_hp == -1);   // Expert: the battle's HP is not the table's
    CHECK(ffr::TableEnemy(5, table_row, al, false, 1, m.read()).max_hp == -1);  // MaxHitPoint not where it should be
    // its MP and break gauge likewise (MaxMagicPoint +0x5c, MaxBreakPoint +0x60, diagnostic 6): Normal only, each where it was found
    CHECK(al.points[0] && al.points[1] && e.max_mp == 80 && e.max_bp == 12);
    const ffr::BestiaryEntry expert = ffr::TableEnemy(5, table_row, al, true, 2, m.read());
    CHECK(expert.max_hp == -1 && expert.max_mp == -1 && expert.max_bp == -1);  // (not the battle's on Expert)
    CHECK(expert.base_hp == 1200 && expert.base_mp == 80 && expert.base_bp == 12);  // its table values, as base values
    CHECK(e.base_hp == 1200 && e.base_mp == 80 && e.base_bp == 12);
    const ffr::AffinityLayout moved_bp = ffr::AffinityLayoutOf(unit_param(0x188, "MapProperty", 0x64), m.read(), m.name());
    CHECK(moved_bp.points[0] && !moved_bp.points[1]);
    e = ffr::TableEnemy(5, table_row, moved_bp, true, 1, m.read());
    CHECK(e.max_mp == 80 && e.max_bp == -1);
    e = ffr::TableEnemy(7, 0, al, true, 1, m.read());  // no row for this id
    CHECK(e.id == 7 && e.level == -1 && e.max_hp == -1 && !e.aff.ok);
}

// The Bestiary by race: UNIT_PARAMETER.Race (+0x41, one byte, eRace: diagnostic 6) found by name under the affinities' cautions,
// named by its enum; the list grouped under a header per race (by the enum's order, "Other" last), the met order kept in a group
void BestiaryRaces() {
    Image m;
    const uint64_t elements = m.uenum({{"eElement::None", 0}, {"eElement::Fire", 1}, {"eElement::MAX", 2}});
    const uint64_t reactions = m.uenum({{"eResistance::None", 0}, {"eResistance::Weakness", 1}});
    const uint64_t races = m.uenum({{"eRace::None", 0}, {"eRace::Animal", 1}, {"eRace::Avian", 2}, {"eRace::Demon", 4}, {"eRace::MAX", 16}});
    auto enum_prop = [&](const std::string& cls, const std::string& n, int offset, uint64_t e) {
        const uint64_t f = m.prop(cls, n, offset, 1);
        m.put(f + (cls == "EnumProperty" ? 0x78 : 0x70), e, 8);
        return f;
    };
    auto unit_param = [&](int race_at, int face_at) {
        const uint64_t list = m.prop("MapProperty", "ElementResistanceList", 0x80, 0x50);
        m.put(list + 0x70, enum_prop("EnumProperty", "", 0, elements), 8), m.put(list + 0x78, enum_prop("ByteProperty", "", 0, reactions), 8);
        return m.ustruct("UNIT_PARAMETER", {m.prop("IntProperty", "Level", 0x38, 4), enum_prop("EnumProperty", "Race", race_at, races),
                                            m.boolean("IsBoss", 0x150, 0, 0x01), m.prop("IntProperty", "FaceIconId", face_at, 4), list});
    };
    const ffr::AffinityLayout l = ffr::AffinityLayoutOf(unit_param(0x41, 0x188), m.read(), m.name());
    CHECK(l.ok && l.race_names.size() == 4 && l.race_names.at(1) == "Animal" && l.race_names.at(0).empty());
    const ffr::AffinityLayout moved = ffr::AffinityLayoutOf(unit_param(0x42, 0x188), m.read(), m.name());
    CHECK(moved.ok && moved.race_names.empty());  // Race elsewhere: no race, the affinities still read
    CHECK(ffr::AffinityLayoutOf(unit_param(0x41, 0x18c), m.read(), m.name()).race_names.empty());  // a caution broken: nothing
    auto row = [&](int race) {
        const uint64_t at = m.alloc(0x200);
        m.put(at + 0x30, 5, 4), m.put(at + 0x38, 12, 4), m.put(at + 0x41, uint64_t(race), 1);
        return at;
    };
    auto race = ffr::ReadRace(row(4), l, m.read());
    CHECK(race.value == 4 && race.name == "Demon");
    race = ffr::ReadRace(row(0), l, m.read());
    CHECK(race.value == 0 && race.name.empty());  // None: no race
    race = ffr::ReadRace(row(9), l, m.read());
    CHECK(race.value == 0 && race.name.empty());  // a value without a name: not read
    CHECK(ffr::ReadRace(row(4), moved, m.read()).name.empty());
    CHECK(ffr::TableEnemy(5, row(2), l, true, 1, m.read()).race.name == "Avian");

    // the race of an enemy met then fled (no record, gone from the table's list after the battle) stays with its entry
    ffr::BestiaryLog log;
    ffr::BattleUnit wolf = Foe(5);
    wolf.race = {1, "Animal"};
    ffr::NoteEnemies(log, {wolf}, true);
    ffr::NoteEnemies(log, {}, false);
    ffr::GameState s;
    CHECK(ffr::MergeBestiary(log.entries, s)[0].race.value == 0);  // (not scanned: its type is the game's Libra's to show)
    ffr::EnemyInfo scanned_now;
    scanned_now.id = 5, scanned_now.analyzed = true;  // (Libra in this battle)
    s.enemies = {scanned_now};
    CHECK(ffr::MergeBestiary(log.entries, s)[0].race.name == "Animal");
    // a met enemy whose battle did not read its race takes the table's
    s.records_ok = true;
    s.table_enemies[7].race = {4, "Demon"};
    ffr::BestiaryEntry m7{7};
    CHECK(ffr::MergeBestiary({m7}, s)[0].race.value == 0);
    s.records[7].analyzed = true;
    CHECK(ffr::MergeBestiary({m7}, s)[0].race.name == "Demon");

    // the groups: by the enum's order, "Other" (None or not read) last, the met order kept within each
    auto entry = [](int id, int value, const std::string& name) { ffr::BestiaryEntry e{id}; e.race = {value, name}; return e; };
    const std::vector<ffr::BestiaryEntry> met = {entry(1, 4, "Demon"), entry(2, 0, ""), entry(3, 1, "Animal"), entry(4, 4, "Demon"), entry(5, 1, "Animal")};
    const auto grouped = ffr::GroupBestiary(met);
    std::vector<int> order;
    for (auto& e : grouped) order.push_back(e.id);
    CHECK(order == std::vector<int>({3, 5, 1, 4, 2}));
    const auto rows = ffr::DexRows(grouped);  // a header above each group
    CHECK(rows.size() == 8 && rows[0].header && rows[0].entry == 0 && !rows[1].header && rows[1].entry == 0 && rows[3].header &&
          rows[3].entry == 2 && rows[6].header && rows[6].entry == 4 && rows[7].entry == 4 && !rows[7].header);
    CHECK(ffr::DexRows({}).empty());

    // the labels: the game's text (ST_UI_Libra), else the entry's name, "Other" without a race
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string& ns, const std::string& key) {
        return std::string(ns == "ST_UI_Libra" && key == "UI_Libra_Race_Animal" ? "Beasts of the field" : key == "UI_Libra_Race_Avian" ? "None" : "");
    };
    art.regular = art.bold = art.title = &none;
    CHECK(ffr::RaceLabel(art, {1, "Animal"}) == "Beasts of the field");
    CHECK(ffr::RaceLabel(art, {4, "Demon"}) == "Demon" && ffr::RaceLabel(art, {2, "Avian"}) == "Avian" && ffr::RaceLabel(art, {}) == "Other");

    // the page: a tap on a header chooses nothing, a tap on a row its entry; the scroll counts the headers; the key follows the race
    ffr::GameState t = Usable();
    t.bestiary = grouped;
    ffr::View v;
    v.tab = ffr::kTabBestiary;
    CHECK(ffr::DexRows(t.bestiary).size() == 8);
    CHECK(ffr::DexEntryAt(t, v, 0) == -1 && ffr::DexEntryAt(t, v, 1) == 0 && ffr::DexEntryAt(t, v, 3) == -1);
    CHECK(ffr::DexEntryAt(t, v, 7) == 4 && ffr::DexEntryAt(t, v, 8) == -1);
    CHECK(ffr::DexEntryAt(t, v, 3) == -1 && ffr::DexEntryAt(t, v, 4) == 2);
    v.dex_sel = 4;
    ffr::Canvas c(ffr::kW, ffr::kH);
    ffr::ComposePage(c, t, v, art);
    CHECK(c.pixels()[3] == 255);
    const auto key = t.Hash();
    t.bestiary[0].race = {2, "Avian"};
    CHECK(t.Hash() != key);
}

// The Bestiary's sorts, cycled by the selector under the list: the order met, the name, the level (lowest first), the wins (most
// first); in each, the groups stay by race and the bosses lead their group
void BestiarySorts() {
    auto entry = [](int id, int race, int level, int wins, bool boss) {
        ffr::BestiaryEntry e{id};
        e.race = {race, race ? "Race" + std::to_string(race) : ""};
        e.level = level, e.defeats = wins, e.boss = boss;
        return e;
    };
    // met in this order: two Animals (a boss among them), three Demons, one without a race
    const std::vector<ffr::BestiaryEntry> met = {entry(30, 4, 20, 2, false), entry(10, 1, 5, -1, false), entry(20, 4, -1, 7, false),
                                                 entry(40, 0, 9, 1, false), entry(50, 1, 40, 0, true), entry(60, 4, 12, 0, true)};
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string& ns, const std::string& key) {  // names: 10 Zu, 20 Bomb, 30 Ahriman, 40 Goblin, 50 Behemoth (60 none)
        static const std::map<std::string, std::string> names = {{"UnitName10", "Zu"}, {"UnitName20", "Bomb"}, {"UnitName30", "Ahriman"},
                                                                 {"UnitName40", "Goblin"}, {"UnitName50", "Behemoth"}};
        const auto it = names.find(key);
        return ns == "ST_UnitName" && it != names.end() ? it->second : std::string();
    };
    art.regular = art.bold = art.title = &none;
    ffr::View grouped;
    auto ids = [&](int sort, bool reverse = false) {
        std::vector<int> out;
        grouped.dex_sort = sort, grouped.dex_reverse = reverse;
        for (auto& e : ffr::DexOrder(met, grouped, art)) out.push_back(e.id);
        return out;
    };
    CHECK(ffr::kDexSortCount == 4 && std::string(ffr::kDexSortNames[ffr::kDexByRecent]) == "Recent");
    CHECK(ids(ffr::kDexByRecent) == std::vector<int>({50, 10, 60, 30, 20, 40}));  // (no battle seen: the order met)
    CHECK(ids(ffr::kDexByName) == std::vector<int>({50, 10, 60, 30, 20, 40}));  // Behemoth, Zu | (boss "Unit 60"), Ahriman, Bomb | Goblin
    CHECK(ids(ffr::kDexByLevel) == std::vector<int>({50, 10, 60, 30, 20, 40}));  // 40, 5 | 12, 20, (unknown last) | 9
    CHECK(ids(ffr::kDexByWins) == std::vector<int>({50, 10, 60, 20, 30, 40}));   // 0, (no record last) | 0, 7, 2 | 1
    // the other way round: in each group, the bosses first still, then the sort reversed; unknown values last either way
    CHECK(ids(ffr::kDexByRecent, true) == std::vector<int>({50, 10, 60, 30, 20, 40}));  // (no battle dated: the order met)
    CHECK(ids(ffr::kDexByName, true) == std::vector<int>({50, 10, 60, 20, 30, 40}));    // Behemoth, Zu | (boss), Bomb, Ahriman | Goblin
    CHECK(ids(ffr::kDexByLevel, true) == std::vector<int>({50, 10, 60, 30, 20, 40}));   // 40, 5 | 12, 20, (unknown last) | 9
    CHECK(ids(ffr::kDexByWins, true) == std::vector<int>({50, 10, 60, 30, 20, 40}));    // 0, (no record last) | 0, 2, 7 | 1
    // the same list without a boss: each sort's own order shows
    std::vector<ffr::BestiaryEntry> plain = met;
    for (auto& e : plain) e.boss = false;
    auto plain_ids = [&](int sort, bool reverse = false) {
        std::vector<int> out;
        grouped.dex_sort = sort, grouped.dex_reverse = reverse;
        for (auto& e : ffr::DexOrder(plain, grouped, art)) out.push_back(e.id);
        return out;
    };
    CHECK(plain_ids(ffr::kDexByRecent) == std::vector<int>({10, 50, 30, 20, 60, 40}));
    CHECK(plain_ids(ffr::kDexByName) == std::vector<int>({50, 10, 30, 20, 60, 40}));
    CHECK(plain_ids(ffr::kDexByLevel) == std::vector<int>({10, 50, 60, 30, 20, 40}));
    CHECK(plain_ids(ffr::kDexByWins) == std::vector<int>({50, 10, 20, 30, 60, 40}));
    CHECK(plain_ids(ffr::kDexByRecent, true) == std::vector<int>({10, 50, 30, 20, 60, 40}));
    CHECK(plain_ids(ffr::kDexByName, true) == std::vector<int>({10, 50, 20, 30, 60, 40}));
    CHECK(plain_ids(ffr::kDexByLevel, true) == std::vector<int>({50, 10, 30, 60, 20, 40}));
    CHECK(plain_ids(ffr::kDexByWins, true) == std::vector<int>({50, 10, 60, 30, 20, 40}));
    // an unknown sort is the order met
    CHECK(plain_ids(9) == plain_ids(ffr::kDexByRecent));
    // Races off: one list in the sort's order alone (no groups, the bosses where their key puts them)
    ffr::View flat;
    flat.dex_races = false;
    auto flat_ids = [&](int sort, bool reverse = false) {
        std::vector<int> out;
        flat.dex_sort = sort, flat.dex_reverse = reverse;
        for (auto& e : ffr::DexOrder(met, flat, art)) out.push_back(e.id);
        return out;
    };
    CHECK(flat_ids(ffr::kDexByRecent) == std::vector<int>({30, 10, 20, 40, 50, 60}));  // (the order met)
    CHECK(flat_ids(ffr::kDexByName) == std::vector<int>({30, 50, 20, 40, 10, 60}));    // Ahriman, Behemoth, Bomb, Goblin, Zu, (no name last)
    CHECK(flat_ids(ffr::kDexByLevel) == std::vector<int>({10, 40, 60, 30, 50, 20}));   // 5, 9, 12, 20, 40, (unknown last)
    CHECK(flat_ids(ffr::kDexByWins) == std::vector<int>({20, 30, 40, 50, 60, 10}));    // 7, 2, 1, 0, 0, (no record last)
    CHECK(flat_ids(ffr::kDexByRecent, true) == std::vector<int>({30, 10, 20, 40, 50, 60}));
    CHECK(flat_ids(ffr::kDexByName, true) == std::vector<int>({10, 40, 20, 50, 30, 60}));  // Zu, Goblin, Bomb, Behemoth, Ahriman, (none)
    CHECK(flat_ids(ffr::kDexByLevel, true) == std::vector<int>({50, 30, 60, 40, 10, 20}));  // 40, 20, 12, 9, 5, (unknown last)
    CHECK(flat_ids(ffr::kDexByWins, true) == std::vector<int>({50, 60, 40, 30, 20, 10}));   // 0, 0 (in their order), 1, 2, 7, (none)
    flat.dex_reverse = false;
    ffr::GameState shown;
    shown.bestiary = ffr::DexOrder(met, flat, art);
    const auto flat_rows = ffr::DexList(shown, flat);
    CHECK(flat_rows.size() == 6 && std::none_of(flat_rows.begin(), flat_rows.end(), [](const ffr::DexRow& r) { return r.header; }));
    CHECK(ffr::DexRaces(shown, flat).empty());  // (no rail)
    // Recent: the monsters of the last battle seen first, then those of the one before, and so on; those known from the save only
    // after them, in the save's order. Three battles: 10 and 20, then 30, then 20 again with 40
    ffr::BestiaryLog log;
    for (const std::vector<int>& battle : std::vector<std::vector<int>>{{10, 20}, {30}, {20, 40}}) {
        std::vector<ffr::BattleUnit> units;
        for (int id : battle) units.push_back(Foe(id));
        ffr::NoteEnemies(log, units, true);
        ffr::NoteEnemies(log, units, true);  // (read again in the same battle)
        ffr::NoteEnemies(log, {}, false);
    }
    ffr::GameState saved;
    saved.records_ok = true;
    saved.records[90].defeats = 1, saved.records[70].defeats = 2;  // (known from the save only)
    std::vector<int> recent;
    flat.dex_sort = ffr::kDexByRecent;
    for (auto& e : ffr::DexOrder(ffr::MergeBestiary(log.entries, saved), flat, art)) recent.push_back(e.id);
    CHECK(recent == std::vector<int>({20, 40, 30, 10, 70, 90}));
    flat.dex_reverse = true;  // the oldest battle first, those never dated in this launch last still
    recent.clear();
    for (auto& e : ffr::DexOrder(ffr::MergeBestiary(log.entries, saved), flat, art)) recent.push_back(e.id);
    CHECK(recent == std::vector<int>({10, 30, 20, 40, 70, 90}));
    flat.dex_reverse = false;

    // the selector sits under the list, inside the page, clear of the list's rows and of the tab bar; the page draws each sort
    // (four tabs above the list, each at least 64 px, clear of the list's region; the list above the tab bar)
    CHECK(ffr::kDexTabW * ffr::kDexSortCount == ffr::kDexW && ffr::kDexTabW >= 64 && ffr::kDexTabH >= 64);
    CHECK(ffr::kDexTabY + ffr::kDexTabH <= ffr::kDexInfoY && ffr::kDexInfoY + ffr::kDexInfoH <= ffr::kDexListY && ffr::kDexListY + ffr::kDexListH <= ffr::kTabBarY);
    ffr::GameState t = Usable();
    ffr::View v;
    v.tab = ffr::kTabBestiary, v.dex_sort = ffr::kDexByName;
    t.bestiary = ffr::SortBestiary(met, v, art);
    // the applied sort's tab carries an arrow, drawn (not a glyph the font may lack): it turns with the order
    auto page = [&](bool reverse) {
        v.dex_reverse = reverse;
        ffr::Canvas c(ffr::kW, ffr::kH);
        ffr::ComposePage(c, t, v, art);
        return c.pixels();
    };
    CHECK(page(false) != page(true));
    v.dex_reverse = false;
    for (int sort = 0; sort < ffr::kDexSortCount; ++sort) {
        v.dex_sort = sort;
        ffr::Canvas c(ffr::kW, ffr::kH);
        ffr::ComposePage(c, t, v, art);
        CHECK(c.pixels()[3] == 255);
    }
}

// An enemy's gil and EXP: UNIT_PARAMETER.Experience (+0x154) and Money (+0x158), two Int (diagnostic 6), found by name under the
// affinities' cautions, from the unit table's row only (the table's values: "(base)"); refused, or negative, "Not readable yet"
void BestiaryRewards() {
    Image m;
    const uint64_t elements = m.uenum({{"eElement::None", 0}, {"eElement::Fire", 1}});
    const uint64_t reactions = m.uenum({{"eResistance::None", 0}, {"eResistance::Weakness", 1}});
    auto enum_prop = [&](const std::string& cls, uint64_t e) {
        const uint64_t f = m.prop(cls, "", 0, 1);
        m.put(f + (cls == "EnumProperty" ? 0x78 : 0x70), e, 8);
        return f;
    };
    auto unit_param = [&](int exp_at, int gil_at, const std::string& exp_cls) {
        const uint64_t list = m.prop("MapProperty", "ElementResistanceList", 0x80, 0x50);
        m.put(list + 0x70, enum_prop("EnumProperty", elements), 8), m.put(list + 0x78, enum_prop("ByteProperty", reactions), 8);
        return m.ustruct("UNIT_PARAMETER", {m.boolean("IsBoss", 0x150, 0, 0x01), m.prop(exp_cls, "Experience", exp_at, 4),
                                            m.prop("IntProperty", "Money", gil_at, 4), m.prop("IntProperty", "FaceIconId", 0x188, 4), list});
    };
    const ffr::AffinityLayout l = ffr::AffinityLayoutOf(unit_param(0x154, 0x158, "IntProperty"), m.read(), m.name());
    CHECK(l.ok && l.rewards);
    CHECK(!ffr::AffinityLayoutOf(unit_param(0x154, 0x15c, "IntProperty"), m.read(), m.name()).rewards);   // Money elsewhere
    CHECK(!ffr::AffinityLayoutOf(unit_param(0x154, 0x158, "FloatProperty"), m.read(), m.name()).rewards);  // not an Int
    CHECK(ffr::AffinityLayoutOf(unit_param(0x154, 0x15c, "IntProperty"), m.read(), m.name()).ok);  // the affinities still read
    auto row = [&](int exp, int gil) {
        const uint64_t at = m.alloc(0x200);
        m.put(at + 0x38, 9, 4), m.put(at + 0x154, uint64_t(uint32_t(exp)), 4), m.put(at + 0x158, uint64_t(uint32_t(gil)), 4);
        return at;
    };
    auto e = ffr::TableEnemy(5, row(35, 80), l, true, 1, m.read());
    CHECK(e.exp == 35 && e.gil == 80);
    e = ffr::TableEnemy(5, row(35, 80), l, true, 2, m.read());  // (the table's values, whatever the difficulty)
    CHECK(e.exp == 35 && e.gil == 80);
    e = ffr::TableEnemy(5, row(0, -4), l, true, 1, m.read());
    CHECK(e.exp == 0 && e.gil == -1);  // 0 is a value; a negative one is not read
    CHECK(ffr::TableEnemy(5, row(35, 80), ffr::AffinityLayout{}, true, 1, m.read()).exp == -1);

    // an enemy met then fled keeps the values its battle gave it; a met enemy without them takes the table's
    ffr::BestiaryLog log;
    ffr::BattleUnit foe = Foe(5);
    foe.exp = 35, foe.gil = 80;
    ffr::NoteEnemies(log, {foe}, true);
    ffr::NoteEnemies(log, {Foe(5)}, true);  // (a read without them keeps them)
    ffr::NoteEnemies(log, {}, false);
    ffr::GameState s;
    CHECK(log.entries[0].exp == 35 && log.entries[0].gil == 80);
    s.records_ok = true;
    s.table_enemies[7].exp = 12, s.table_enemies[7].gil = 0;
    ffr::BestiaryEntry m7{7};
    const auto merged = ffr::MergeBestiary({m7}, s);
    CHECK(merged[0].exp == 12 && merged[0].gil == 0);

    // the card: base values, 0 shown as 0, unread as unread; the state's key follows them
    auto card = [&](const ffr::BestiaryEntry& x) {
        std::map<std::string, std::string> rows;
        for (auto& [k, v] : ffr::BestiaryCard(x, s)) rows[k] = v;
        return rows;
    };
    auto c7 = card(merged[0]);
    CHECK(c7["EXP (base)"] == "12" && c7["Gil (base)"] == "0" && !c7.count("Gil") && !c7.count("EXP"));
    auto c9 = card(ffr::BestiaryEntry{9});
    CHECK(c9["EXP (base)"] == "Not readable yet" && c9["Gil (base)"] == "Not readable yet");
    ffr::GameState t;
    t.bestiary = merged;
    const auto key = t.Hash();
    t.bestiary[0].gil = 5;
    CHECK(t.Hash() != key);
}

// The Bestiary's list in the host's scroll region: one picture per row (a header or an entry), keyed by what it shows, so a new choice
// changes two rows' keys alone; a tap names its row; a jump's target (a pixel of the region's 1 px rows, applied right after a reset)
// puts a row at the top, its group's header with it when both fit, and stops at the list's end
void DexScroll() {
    // 300 monsters in 16 groups (15 races and "Other"): 316 rows, within the manifest's repeat
    std::vector<ffr::BestiaryEntry> big;
    for (int i = 0; i < 300; ++i) {
        ffr::BestiaryEntry e{i + 1};
        if (i % 16) e.race = {i % 16, "Race" + std::to_string(i % 16)};
        big.push_back(e);
    }
    ffr::GameState s;
    s.bestiary = ffr::GroupBestiary(big);
    const auto rows = ffr::DexRows(s.bestiary);
    CHECK(rows.size() == 316 && int(rows.size()) <= ffr::kDexMaxRows);
    ffr::View v;
    v.dex_sel = s.bestiary[5].id;
    std::vector<std::string> before, after;
    for (const auto& r : rows) before.push_back(ffr::DexRowKey(s, v, r));
    v.dex_sel = s.bestiary[40].id;
    for (const auto& r : rows) after.push_back(ffr::DexRowKey(s, v, r));
    int changed = 0;
    for (size_t i = 0; i < rows.size(); ++i) changed += before[i] != after[i];
    CHECK(changed == 2 && std::set<std::string>(after.begin(), after.end()).size() == rows.size());
    CHECK(ffr::DexEntryAt(s, v, 0) == -1 && ffr::DexEntryAt(s, v, 1) == 0 && ffr::DexEntryAt(s, v, 315) == 299 && ffr::DexEntryAt(s, v, 316) == -1);
    // the jump: a row in its header's first view brings the header to the top; one further down comes to the top itself; the end
    constexpr int rh = ffr::kDexRowH, view = ffr::kDexListH, end = 316 * rh - 1;
    CHECK(ffr::DexJumpTarget(rows, 3) == view - 1);                    // (the first group's header, row 0, at the top)
    CHECK(ffr::DexJumpTarget(rows, 20) == 20 * rh + view - 1);         // (row 20: the second group's header)
    CHECK(ffr::DexJumpTarget(rows, 36) == 36 * rh + view - 1);         // (16 rows below its header: itself at the top)
    CHECK(ffr::DexJumpTarget(rows, 315) == end && ffr::DexJumpTarget(rows, 310) == end);  // (the last view: the end)
    CHECK(ffr::DexJumpTarget(rows, 400) == -1 && ffr::DexJumpTarget({}, 0) == -1);
    // the rows' pictures draw at the row's size
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    for (const std::string& key : {after[0], after[41]}) {
        const ffr::Canvas c = ffr::DexRowPicture(key, art);
        CHECK(c.w() == ffr::kDexListW && c.h() == ffr::kDexRowH);
    }
    CHECK(ffr::DexRowPicture("dx:?", art).w() == ffr::kDexListW);  // (a key it cannot read: a blank row)

    // the rail: a cell per group shown (16 here, more than its height holds: the rail scrolls), the one jumped to lit; a cell's label
    // is the game's own when short, else the entry name cut short
    const auto races = ffr::DexRaces(s, v);
    CHECK(races.size() == 16 && races[0].value == 1 && races[15].value == 0 && 16 * ffr::kDexRailH > ffr::kDexListH);
    v.dex_rail = 1;
    CHECK(ffr::RailKey(races[0], v) != ffr::RailKey(races[0], ffr::View{}) && ffr::RailKey(races[1], v) == ffr::RailKey(races[1], ffr::View{}));
    CHECK(ffr::RailPicture(ffr::RailKey(races[0], v), art).w() == ffr::kDexRailW);
    ffr::Art words = art;
    words.text = [](const std::string& ns, const std::string& k) {
        return ns == "ST_UI_Libra" && k == "UI_Libra_Race_Animal" ? std::string("Beasts of the field") : k == "UI_Libra_Race_Avian" ? std::string("Birds") : std::string();
    };
    CHECK(ffr::RailLabel(words, {1, "Animal"}) == "Anim." && ffr::RailLabel(words, {2, "Avian"}) == "Birds");
    CHECK(ffr::RailLabel(words, {11, "Plantoid"}) == "Plan." && ffr::RailLabel(words, {7, "Dragon"}) == "Dragon" && ffr::RailLabel(words, {}) == "Other");
    // the rail and the list side by side in the left column, the rail's cells at least 64 px
    CHECK(ffr::kDexRailW >= 64 && ffr::kDexRailH >= 64 && ffr::kDexX + ffr::kDexRailW < ffr::kDexListX && ffr::kDexListX + ffr::kDexListW == ffr::kDexX + ffr::kDexW);
}

// The Bestiary's filters, combined: the bosses, the monsters met on the player's map (no effect while it is not known); with Races the
// list keeps its groups, a group with nothing shown has no header; without, one list, no header
void DexFilters() {
    ffr::GameState s;
    s.map.valid = true, s.map.map_id = 2010;
    auto entry = [](int id, int race, bool boss, int defeats, int map) {
        ffr::BestiaryEntry e{id};
        e.race = {race, "R" + std::to_string(race)}, e.boss = boss, e.defeats = defeats;
        if (map) e.locations[map] = "";
        return e;
    };
    s.bestiary = {entry(1, 1, true, 3, 2010), entry(2, 1, false, 0, 2010), entry(3, 2, false, -1, 0), entry(4, 2, true, 0, 1000)};
    ffr::View v;
    CHECK(ffr::DexList(s, v).size() == 6 && ffr::DexHiding(s.bestiary[0], s, 0) == 0);
    auto ids = [&](int filters) {
        v.dex_filters = filters;
        std::vector<int> out;
        for (const auto& r : ffr::DexList(s, v)) out.push_back(r.header ? -s.bestiary[size_t(r.entry)].race.value : s.bestiary[size_t(r.entry)].id);
        return out;
    };
    CHECK(ids(ffr::kDexBoss) == std::vector<int>({-1, 1, -2, 4}));
    CHECK(ids(ffr::kDexHere) == std::vector<int>({-1, 1, 2}));  // (race 2's header goes with its monsters)
    CHECK(ids(ffr::kDexBoss | ffr::kDexHere) == std::vector<int>({-1, 1}));
    CHECK(ffr::DexHiding(s.bestiary[1], s, ffr::kDexBoss | ffr::kDexHere) == ffr::kDexBoss);
    v.dex_races = false;  // (Races off: the same filters over one list)
    CHECK(ids(0) == std::vector<int>({1, 2, 3, 4}) && ids(ffr::kDexBoss) == std::vector<int>({1, 4}) && ids(ffr::kDexHere) == std::vector<int>({1, 2}));
    CHECK(ids(ffr::kDexBoss | ffr::kDexHere) == std::vector<int>({1}));
    v.dex_folded = {1};  // (nothing folds without groups)
    CHECK(ids(0).size() == 4);
    v.dex_races = true, v.dex_folded.clear();
    // the map not known: Here does nothing
    s.map.valid = false;
    CHECK(ids(ffr::kDexHere).size() == 6 && !ffr::DexHereKnown(s));
    // a tap names the row of the list as it shows; the header counts what it shows
    s.map.valid = true;
    v.dex_filters = 0;
    CHECK(ffr::DexEntryAt(s, v, 1) == 0 && ffr::DexEntryAt(s, v, 4) == 2);
    CHECK(ffr::DexRowKey(s, v, ffr::DexList(s, v)[3]).rfind("dx:h:0:2:", 0) == 0);
    // a folded group shows its header alone (▶, its count), and its key says so
    const std::string open_key = ffr::DexRowKey(s, v, ffr::DexList(s, v)[3]);
    v.dex_folded = {2};
    const auto folded = ffr::DexList(s, v);
    CHECK(folded.size() == 4 && folded[3].header && ffr::DexEntryAt(s, v, 3) == -1);
    CHECK(ffr::DexRowKey(s, v, folded[3]).rfind("dx:h:1:2:", 0) == 0 && ffr::DexRowKey(s, v, folded[3]) != open_key);
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    CHECK(ffr::DexRowPicture(ffr::DexRowKey(s, v, folded[3]), art).pixels() != ffr::DexRowPicture(open_key, art).pixels());  // (▶ / ▼)
    // an entry's row: beside the rail, or as wide as the list's place without it
    CHECK(ffr::DexRowPicture(ffr::DexRowKey(s, v, folded[1]), art).w() == ffr::kDexListW);
    v.dex_races = false;
    CHECK(ffr::DexRowPicture(ffr::DexRowKey(s, v, ffr::DexList(s, v)[0]), art).w() == ffr::kDexW);
}

// The map's drawers: the monsters met on the map shown (this launch's battles: their locations), and what they drop (UNIT_PARAMETER's
// DropNormalItem +0x15c, DropNormalItemRate +0x160, DropRareItem +0x164, DropRareItemRate +0x168, read by name column by column,
// diagnostic 6), grouped by item: an item 0 is none, an item not read is left out, a rate not read says so, a rate has no unit
void MapDrawers() {
    Image m;
    auto unit_param = [&](int rare_at) {
        return m.ustruct("UNIT_PARAMETER", {m.boolean("IsBoss", 0x150, 0, 0x01), m.prop("IntProperty", "FaceIconId", 0x188, 4),
                                            m.prop("IntProperty", "DropNormalItem", 0x15c, 4), m.prop("IntProperty", "DropNormalItemRate", 0x160, 4),
                                            m.prop("IntProperty", "DropRareItem", rare_at, 4), m.prop("IntProperty", "DropRareItemRate", 0x168, 4)});
    };
    const ffr::AffinityLayout l = ffr::AffinityLayoutOf(unit_param(0x164), m.read(), m.name());
    CHECK(l.drops[0] && l.drops[1] && l.drops[2] && l.drops[3] && !l.ok);  // (no affinities in this struct: the drops stand apart)
    const ffr::AffinityLayout moved = ffr::AffinityLayoutOf(unit_param(0x16c), m.read(), m.name());
    CHECK(moved.drops[0] && moved.drops[1] && !moved.drops[2] && moved.drops[3]);
    auto row = [&](int normal, int normal_rate, int rare, int rare_rate) {
        const uint64_t at = m.alloc(0x200);
        m.put(at + 0x38, 9, 4), m.put(at + 0x15c, uint64_t(normal), 4), m.put(at + 0x160, uint64_t(normal_rate), 4);
        m.put(at + 0x164, uint64_t(rare), 4), m.put(at + 0x168, uint64_t(rare_rate), 4);
        return at;
    };
    auto e = ffr::TableEnemy(5, row(101, 25, 102, 5), l, true, 1, m.read());
    CHECK(e.drops.item[0] == 101 && e.drops.rate[0] == 25 && e.drops.item[1] == 102 && e.drops.rate[1] == 5);
    e = ffr::TableEnemy(5, row(101, 25, 102, 5), moved, true, 1, m.read());
    CHECK(e.drops.item[0] == 101 && e.drops.item[1] == -1 && e.drops.rate[1] == 5);  // (the rare item's column refused alone)
    CHECK(ffr::TableEnemy(5, row(101, 25, 102, 5), ffr::AffinityLayout{}, true, 1, m.read()).drops.item[0] == -1);
    // a met enemy keeps the drops its battle gave it; the Bestiary takes the table's for one without them
    ffr::BestiaryLog log;
    ffr::BattleUnit foe = Foe(5);
    foe.drops = e.drops;
    ffr::NoteEnemies(log, {foe}, true);
    CHECK(log.entries[0].drops.item[0] == 101);
    ffr::GameState t;
    t.records_ok = true;
    t.table_enemies[7].drops.item[0] = 103;
    CHECK(ffr::MergeBestiary({ffr::BestiaryEntry{7}}, t)[0].drops.item[0] == 103);

    // the drawers on map 2010: 5 and 6 met there (and 8, whose drops are not read), 7 only out in the world
    ffr::GameState s;
    ffr::BestiaryEntry a{5}, b{6}, c{7}, d{8};
    a.locations = {{2010, "Kol"}}, b.locations = {{2010, "Kol"}, {1000, ""}}, c.locations = {{1000, ""}}, d.locations = {{2010, "Kol"}};
    a.drops.item[0] = 101, a.drops.rate[0] = 25, a.drops.item[1] = 102, a.drops.rate[1] = 5;
    b.drops.item[0] = 101, b.drops.rate[0] = 40, b.drops.item[1] = 0, b.drops.rate[1] = 0;  // (no rare item)
    c.drops.item[0] = 103, c.drops.rate[0] = -1;
    s.bestiary = {a, b, c, d};
    const auto here = ffr::DrawerMonsters(s, 2010);
    CHECK(here.size() == 3 && here[0]->id == 5 && here[1]->id == 6 && here[2]->id == 8);
    CHECK(ffr::DrawerLoot(s, 2010).empty());  // (nothing scanned yet: no items to show)
    s.records_ok = true;
    for (int id : {5, 6, 7, 8}) s.records[id].analyzed = true;
    const auto loot = ffr::DrawerLoot(s, 2010);
    CHECK(loot.size() == 2 && loot[0].item == 101 && loot[0].from.size() == 2 && loot[1].item == 102 && loot[1].from.size() == 1);
    CHECK(loot[0].from[1].monster == 6 && !loot[0].from[1].rare && loot[0].from[1].rate == 40 && loot[1].from[0].rare);
    const auto world = ffr::DrawerLoot(s, 1000);
    CHECK(world.size() == 2 && world[0].item == 101 && world[1].item == 103);
    CHECK(ffr::DrawerMonsters(s, 3000).empty() && ffr::DrawerLoot(s, 3000).empty());
    ffr::Art art;
    art.text = [](const std::string& ns, const std::string& k) { return ns == "ST_UnitName" && k == "UnitName5" ? std::string("Goblin") : std::string(); };
    CHECK(ffr::LootLine(loot[1].from[0], art) == "Goblin · Rare · rate 5");
    CHECK(ffr::LootLine(world[1].from[0], art) == "Unit 7 · Normal · rate ?");  // (no unit: never a % before the recette)
    // the panels and the handles draw; the drops are part of the page's key
    ffr::Font none;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.regular = art.bold = art.title = &none;
    CHECK(ffr::MonsterDrawer(s, 2010, art).w() == ffr::kDrawerW && ffr::LootDrawer(s, 2010, art).h() == ffr::kDrawerH);
    // each row its own picture (the host scrolls them under the header); the monsters' title says what it lists: those seen here
    CHECK(ffr::MonsterDrawerRow(*here[0], s, art).w() == ffr::kDrawerRowW && ffr::LootDrawerRow(loot[0], s, art).h() == ffr::kDrawerRowH);
    CHECK(std::string(ffr::kDrawerMonstersTitle) == "Monsters seen here" && ffr::kDrawerListH == ffr::kDrawerH - ffr::kDrawerHeadH - 2);
    CHECK(ffr::DrawerHandle(nullptr, true, false).w() == ffr::kHandleW);
    // each handle shows the game's icon of its tab (the Bestiary's beast), or the bag, the drawn one when it cannot be read;
    // its arrow still turns as it opens
    static const ffr::Image icon{1, 1, {200, 60, 40, 255}};
    CHECK(ffr::TabIcon(ffr::kTabBestiary).find("ICON_MAP_L_Beast") != std::string::npos && ffr::TabIcon(ffr::kTabItems).find("ICON_Battle_Guard") != std::string::npos && std::string(ffr::kLootIcon).find("ICON_Battle_Item") != std::string::npos);
    CHECK(ffr::DrawerHandle(&icon, true, false).pixels() != ffr::DrawerHandle(nullptr, true, false).pixels());
    CHECK(ffr::DrawerHandle(&icon, true, false).pixels() != ffr::DrawerHandle(&icon, true, true).pixels());
    CHECK(ffr::DrawerHandle(&icon, false, false).h() == ffr::kHandleH);

    // a selected monster draws only the known items, with the same icon and name lookups as the drawer
    std::vector<std::string> names;
    int icons = 0;
    art.text = [&](const std::string& ns, const std::string& k) {
        if (ns == "ST_ConsumablesName") names.push_back(k);
        return std::string();
    };
    art.image = [&](const std::string& path) -> const ffr::Image* {
        if (path.find("ICON_Battle_Item") != std::string::npos) ++icons;
        return nullptr;
    };
    s.in_game = s.save_ok = true;
    ffr::View v;
    v.tab = ffr::kTabBestiary;
    ffr::Canvas card(ffr::kW, ffr::kH);
    ffr::ComposePage(card, s, v, art);
    const int nav_icons = icons;
    icons = 0;
    v.dex_sel = 5;
    ffr::ComposePage(card, s, v, art);
    CHECK((names == std::vector<std::string>{"ConsumablesName101", "ConsumablesName102"}) && icons - nav_icons == 2);
    names.clear();
    icons = 0;
    v.dex_sel = 6;
    ffr::ComposePage(card, s, v, art);
    CHECK((names == std::vector<std::string>{"ConsumablesName101"}) && icons - nav_icons == 1);
    names.clear();
    icons = 0;
    v.dex_sel = 8;
    ffr::ComposePage(card, s, v, art);
    CHECK(names.empty() && icons == nav_icons);
    s.bestiary[3].steal = {{111, 112}, {25, 25}};
    icons = 0;
    ffr::ComposePage(card, s, v, art);
    CHECK((names == std::vector<std::string>{"ConsumablesName111", "ConsumablesName112"}) && icons - nav_icons == 2);

    const uint64_t key = s.Hash();
    s.bestiary[0].drops.rate[0] = 30;
    CHECK(s.Hash() != key);
    // the handles at the middle of the map's edges, the panels clear of the map's other controls
    CHECK(ffr::kHandleY + ffr::kHandleH / 2 == ffr::kMapY + ffr::kMapH / 2 && ffr::kDrawerLeftX + ffr::kDrawerW < ffr::kDrawerRightX);
}

void BestiarySteal() {
    Image m;
    const uint64_t row = m.alloc(0x200);
    m.put(row + 0x16c, 111, 4), m.put(row + 0x170, 112, 4), m.put(row + 0x174, 25, 4);
    const char* const names[] = {"StealNormalItem", "StealRareItem", "StealItemRate"};
    for (int refused = -1; refused < 3; ++refused) {
        const uint64_t unit = m.ustruct("UNIT_PARAMETER", {
            m.boolean("IsBoss", 0x150, 0, 0x01), m.prop("IntProperty", "FaceIconId", 0x188, 4),
            m.prop("IntProperty", names[0], refused == 0 ? 0x178 : 0x16c, 4),
            m.prop("IntProperty", names[1], refused == 1 ? 0x178 : 0x170, 4),
            m.prop("IntProperty", names[2], refused == 2 ? 0x178 : 0x174, 4),
        });
        const auto layout = ffr::AffinityLayoutOf(unit, m.read(), m.name());
        const auto enemy = ffr::TableEnemy(5, row, layout, true, 2, m.read());
        CHECK(enemy.steal.item[0] == (refused == 0 ? -1 : 111));
        CHECK(enemy.steal.item[1] == (refused == 1 ? -1 : 112));
        CHECK(enemy.steal.rate[0] == (refused == 2 ? -1 : 25) && enemy.steal.rate[1] == enemy.steal.rate[0]);
    }
    CHECK(ffr::TableEnemy(5, row, {}, true, 1, m.read()).steal.item[0] == -1);

    ffr::GameState s;
    s.records_ok = true;
    s.table_enemies[5].steal = {{0, 112}, {25, 25}};
    s.bestiary = ffr::MergeBestiary({ffr::BestiaryEntry{5}}, s);
    CHECK(s.bestiary[0].steal.item[0] == 0 && s.bestiary[0].steal.item[1] == 112);
    const uint64_t hash = s.Hash();
    s.bestiary[0].steal.rate[1] = 5;
    CHECK(s.Hash() != hash);
}

void BestiaryDescriptions() {
    Image m;
    const uint64_t vouched = m.ustruct("UNIT_PARAMETER", {
        m.boolean("IsBoss", 0x150, 0, 0x01), m.prop("IntProperty", "FaceIconId", 0x188, 4),
        m.prop("TextProperty", "Description", 0x20, 0x18),
    });
    const uint64_t misplaced = m.ustruct("UNIT_PARAMETER", {
        m.boolean("IsBoss", 0x150, 0, 0x01), m.prop("IntProperty", "FaceIconId", 0x188, 4),
        m.prop("TextProperty", "Description", 0x24, 0x18),
    });
    CHECK(ffr::AffinityLayoutOf(vouched, m.read(), m.name()).description);
    CHECK(!ffr::AffinityLayoutOf(misplaced, m.read(), m.name()).description);

    ffr::Font none;
    ffr::Art art;
    art.regular = art.bold = &none;
    art.source_text = [](const std::string& ns, const std::string& src) {
        if (ns != "SyntheticText" || src != "Synthetic source") return std::string();
        return std::string("<text style=\"italic\">A small creature.</>\nLine two.\nLine three.\nLine four.\nLine five.\nLine six.");
    };
    ffr::GameState s;
    s.records_ok = true;
    s.table_enemies[5].description_ns = "SyntheticText";
    s.table_enemies[5].description_src = "Synthetic source";
    s.bestiary = ffr::MergeBestiary({ffr::BestiaryEntry{5}}, s);
    auto& e = s.bestiary[0];
    const auto lines = ffr::BestiaryDescription(e, art, 500);
    CHECK(lines.size() == 4 && lines[0][0].style == ffr::kRichItalic && lines[0][0].text == "A small creature.");
    CHECK(lines.back().back().text == " ...");

    const uint64_t hash = s.Hash();
    e.description_src = "Unknown source";
    CHECK(ffr::BestiaryDescription(e, art, 500).empty() && s.Hash() != hash);
    e.description = "<text style=\"bold\">A creature with {Unknown} eyes.</>";
    const auto direct = ffr::BestiaryDescription(e, art, 500);
    CHECK(direct.size() == 1 && direct[0][0].style == ffr::kRichBold && direct[0][0].text.find('{') == std::string::npos);
    const uint64_t with_desc = s.Hash();
    e.max_mp = 10;
    CHECK(s.Hash() != with_desc);
    const uint64_t with_mp = s.Hash();
    e.max_bp = 20;
    CHECK(s.Hash() != with_mp);
}

// The Bestiary through the Reader: a save-only entry and a session encounter, Normal and Hard, each column refused on its own,
// and a live row that does not match its table row (every enemy's table data withheld)
void BestiaryReaderCards() {
    Image m;

    // a loaded save with a party member, a defeated enemy and an undiscovered record
    const auto manager_class = m.ustruct("CPP_MuchaSaveDataManager", {m.prop("ObjectProperty", "m_pGameSaveData", 0x60, 8)});
    const auto player = m.ustruct("SaveData_Player", {m.prop("ByteProperty", "GameDifficulty", 0x20, 1)});
    const auto player_field = m.prop("StructProperty", "Player", 0x28, 0x38);
    m.put(player_field + 0x70, player, 8);
    const auto elements = m.uenum({{"eElement::None", 0}, {"eElement::Fire", 1}});
    const auto element = m.prop("EnumProperty", "", 0, 1);
    m.put(element + 0x78, elements, 8);
    const auto seen = m.prop("MapProperty", "analyzedElments", 0x10, 0x50);
    m.put(seen + 0x70, element, 8);
    m.put(seen + 0x78, m.boolean("", 0, 0, 0xff), 8);
    const auto record = m.ustruct("SaveData_Unit", {m.prop("IntProperty", "SaveId", 0, 4), m.boolean("IsAnalyzed", 4, 0, 1),
                                                     m.prop("IntProperty", "defeatNum", 8, 4), seen});
    const auto records_field = m.array("unitList", 0x1f0, record, 0x68);
    const auto save_class = m.ustruct("CPP_MuchaGameSaveData", {player_field, records_field,
        m.array("UnitParameterList", 0x60, m.ustruct("SaveData_UnitParameter", {}), 0xa0)});
    const auto save = m.alloc(0x400);
    m.put(save + 0x10, save_class, 8);
    const auto units = m.alloc(0xa0);
    m.put(units, 1001, 4);
    m.put(save + 0x60, units, 8);
    m.put(save + 0x68, 1, 4);
    const auto records = m.alloc(2 * 0x68);
    m.put(records, 5, 4);
    m.put(records + 8, 3, 4);
    m.put(records + 0x68, 6, 4);
    m.put(save + 0x1f0, records, 8);
    m.put(save + 0x1f8, 2, 4);

    // two unit table rows and a directly readable FText
    const auto description = m.prop("TextProperty", "Description", 0x20, 0x10);
    const auto max_bp = m.prop("IntProperty", "MaxBreakPoint", 0x60, 4);
    const auto row_class = m.ustruct("UNIT_PARAMETER", {description, max_bp, m.prop("IntProperty", "MaxHitPoint", 0x58, 4),
        m.prop("IntProperty", "MaxMagicPoint", 0x5c, 4), m.boolean("IsBoss", 0x150, 0, 1), m.prop("IntProperty", "FaceIconId", 0x188, 4)});
    constexpr char16_t good_text[] = u"A silt walker.";
    const auto text_data = m.alloc(0x40);
    const auto chars = m.alloc(sizeof good_text);
    for (size_t i = 0; i < std::size(good_text); ++i) m.put(chars + 2 * i, good_text[i], 2);
    m.put(text_data + 0x18, chars, 8);
    m.put(text_data + 0x20, std::size(good_text), 4);
    m.put(text_data + 0x24, std::size(good_text), 4);
    auto unit_row = [&](int id) {
        const auto row = m.alloc(0x200);
        m.put(row + 0x20, text_data, 8);
        m.put(row + 0x30, id, 4);
        m.put(row + 0x38, 12, 4);
        m.put(row + 0x58, 1200, 4);
        m.put(row + 0x5c, 80, 4);
        m.put(row + 0x60, 12, 4);
        m.put(row + 0x188, 33, 4);
        return row;
    };
    const auto saved_row = unit_row(5);
    const auto new_row = unit_row(6);
    const auto table = m.alloc(0x90);
    m.put(table + 0x28, row_class, 8);
    m.tmap(table + 0x30, 0x18, 8, {{5, saved_row}, {6, new_row}}, 4, 8);

    // the object array and name pool consumed by Reader::Init and the regular scan
    constexpr uint64_t main_base = 0x80000000;
    const auto objects = m.alloc(8);
    const auto chunk = m.alloc(1001 * 0x18);
    m.put(objects, chunk, 8);
    const auto root = main_base + 0x7c8e6a0;
    m.put(root, objects, 8);
    m.put(root + 16, 0x10000, 4);
    m.put(root + 20, 1001, 4);
    m.put(root + 28, 1, 4);
    auto object = [&](uint32_t index, uint64_t cls, size_t size) {
        const auto addr = m.alloc(size);
        m.put(chunk + index * 0x18, addr, 8);
        m.put(addr + 0xc, index, 4);
        m.put(addr + 0x10, cls, 8);
        m.put(addr + 0x18, m.id("FixtureObject"), 4);
        return addr;
    };
    const auto manager = object(1, manager_class, 0x70);
    m.put(manager + 0x60, save, 8);
    object(2, m.ustruct("CPP_MuchaGameModeField", {}), 0x30);
    const auto assets = object(3, m.ustruct("CPP_AppAssetManager", {}), 0x130);
    m.tmap(assets + 0xd0, 0x18, 8, {{1, table}}, 1, 8);
    const auto battle = object(4, m.ustruct("CPP_BtlManager", {}), 0x58);

    // the two other forms of a Description: localized (the display string the game looked up, TextData +0x20 -> +0x40) and a
    // string table entry not looked up yet (its table FName +0x20 and key index +0x28), resolved from a loaded UStringTable
    auto fstring = [&](const std::u16string& s) {
        const auto at = m.alloc(0x10), chars = m.alloc(2 * (s.size() + 1));
        for (size_t i = 0; i < s.size(); ++i) m.put(chars + 2 * i, s[i], 2);
        m.put(at, chars, 8), m.put(at + 8, s.size() + 1, 4), m.put(at + 12, s.size() + 1, 4);
        return at;
    };
    const auto shown_text = m.alloc(0x40), shown_ref = m.alloc(0x48);
    m.put(shown_text + 0x20, shown_ref, 8);
    m.put(shown_ref + 0x40, fstring(u"A shown silt walker.") - 8, 8);  // (the display string's FString at +8)
    const auto table_text = m.alloc(0x40), table_ref = m.alloc(0x48);
    m.put(table_text + 0x20, table_ref, 8);
    m.put(table_ref + 0x20, m.id("/Game/Text/ST_UnitDescription.ST_UnitDescription"), 4);
    m.put(table_ref + 0x28, 7, 4);
    const auto string_table = object(5, m.ustruct("StringTable", {}), 0x40);
    m.put(string_table + 0x18, m.id("ST_UnitDescription"), 4);
    const auto entries = m.alloc(2 * 0x20), keyed = m.alloc(0x20);
    m.put(entries, 6, 4), m.put(entries + 8, m.alloc(0x20), 8);  // (another key first)
    m.put(entries + 0x20, 7, 4), m.put(entries + 0x28, keyed, 8);
    const auto source = fstring(u"Silt source");
    for (int i = 0; i < 16; ++i) m.put(keyed + 0x10 + uint64_t(i), m.mem[source + uint64_t(i)], 1);
    const auto st = m.alloc(0x30);
    m.put(st + 0x20, entries, 8), m.put(st + 0x28, 2, 4), m.put(st + 0x2c, 2, 4);
    const auto string_table_data = st;
    const auto name_pool = m.alloc(0x1000);
    m.put(main_base + 0x7c54978, name_pool, 8);
    for (const auto& [id, name] : m.names) {
        const auto at = name_pool + 2 * id;
        m.put(at, name.size() << 6, 2);
        for (size_t i = 0; i < name.size(); ++i) m.put(at + 2 + i, uint8_t(name[i]), 1);
    }

    // the battle starts when the manager exposes its unit list
    const auto param = m.alloc(0x400);
    m.put(param + 0xf8, 6, 4);
    m.put(param + 0x100, 12, 4);
    m.put(param + 0x10c, 2300, 4);
    m.put(param + 0x120, 2400, 4);
    m.put(param + 0x128, 24, 4);
    m.put(param + 0x250, 33, 4);
    const auto enemy = m.alloc(0x840);
    m.put(enemy + 0x838, param, 8);
    const auto lineup = m.alloc(8);
    m.put(lineup, enemy, 8);
    const auto battle_units = m.alloc(0x40);
    m.put(battle_units + 0x28, lineup, 8);
    m.put(battle_units + 0x30, 1, 4);

    // take regular Reader snapshots and pass them through the card's data and text
    uint64_t refused = 0;
    const auto read = m.read();
    ffr::MemRead read_memory = [&](uint64_t at, void* out, size_t n) {
        return (refused < at || refused - at >= n) && read(at, out, n);
    };
    EdenDsmodHostApi host{};
    host.main_base = main_base;
    host.userdata = &read_memory;
    host.read_memory = [](void* data, uint64_t at, void* out, size_t n) -> EdenDsmodBool {
        return (*static_cast<ffr::MemRead*>(data))(at, out, n) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    };
    auto init = [&] {
        ffr::Reader reader;
        std::string error;
        CHECK(reader.Init(&host, "84E182F72EE1DA4F", error));
        return reader;
    };
    auto reader = init();
    ffr::BestiaryLog log;
    auto sample = [&](int difficulty) {
        m.put(save + 0x48, difficulty, 1);
        ffr::GameState state;
        reader.Update(&host, state);
        CHECK(state.save_ok && state.difficulty == difficulty);
        ffr::NoteEnemies(log, state.battle, state.in_battle);
        state.bestiary = ffr::MergeBestiary(log.entries, state);
        return state;
    };
    ffr::Font none;
    ffr::Art art;
    art.regular = art.bold = &none;
    using Points = std::array<std::string, 3>;
    auto card = [&](const ffr::GameState& state, int id, const Points& points, const std::string& text) {
        const auto it = std::find_if(state.bestiary.begin(), state.bestiary.end(), [&](const auto& e) { return e.id == id; });
        CHECK(it != state.bestiary.end());
        ffr::GameState scanned = state;  // (the points show once the monster is scanned: Scanned)
        scanned.records[id].analyzed = true;
        const auto rows = ffr::BestiaryCard(*it, scanned);
        const auto stats = std::map<std::string, std::string>(rows.begin(), rows.end());
        auto point = [&](const std::string& label, const std::string& base_label) {  // (a base value: under its own label)
            return stats.count(label) ? stats.at(label) : stats.count(base_label) ? stats.at(base_label) + " (base)" : std::string("?");
        };
        CHECK((Points{point("HP", "HP (base)"), point("MP", "MP (base)"), point("Break gauge", "Break (base)")} == points));
        const auto lines = ffr::BestiaryDescription(*it, art, 500);
        if (text.empty()) CHECK(lines.empty());
        else CHECK(lines.size() == 1 && lines[0].size() == 1 && lines[0][0].text == text);
    };
    const std::string text = "A silt walker.";

    // a valid description survives a difficulty switch on a save-only entry
    const auto normal = sample(1);
    CHECK(normal.records_ok && normal.records.at(5).defeats == 3 && normal.bestiary.size() == 1 && normal.bestiary.front().recent == 0);
    card(normal, 5, {"1200", "80", "12"}, text);
    {  // not scanned: the HP and MP are the game's Libra's to show, the break gauge shows in any battle
        const auto rows = ffr::BestiaryCard(normal.bestiary.front(), normal);
        const auto stats = std::map<std::string, std::string>(rows.begin(), rows.end());
        CHECK(stats.at("HP") == "?" && stats.at("MP") == "?" && stats.at("Break gauge") == "12");
    }
    card(sample(2), 5, {"1200 (base)", "80 (base)", "12 (base)"}, text);  // Hard: the table's values, marked as base values

    // the first encounter gets live stats and the description while it has a record
    m.put(battle + 0x48, battle_units, 8);
    const auto normal_battle = sample(1);
    CHECK(normal_battle.in_battle && log.entries.size() == 1 && log.entries.front().recent > 0);
    CHECK(normal_battle.table_enemies.at(6).max_mp == 80);
    card(normal_battle, 6, {"2400", "80", "24"}, text);  // the battle's values first, the table's for the MP it did not read
    card(sample(2), 6, {"2400", "80 (base)", "24"}, text);
    m.put(battle + 0x48, 0, 8);
    const auto after = sample(2);
    CHECK(!after.in_battle && !after.table_enemies.count(6));
    card(after, 6, {"2400", "-", "24"}, "");

    // a text field with the wrong offset and a displaced break point are refused independently
    m.put(description + 0x44, 0x24, 4);
    reader = init();
    card(sample(1), 5, {"1200", "80", "12"}, "");
    m.put(description + 0x44, 0x20, 4);
    m.put(max_bp + 0x44, 0x64, 4);
    reader = init();
    card(sample(1), 5, {"1200", "80", "-"}, text);
    m.put(max_bp + 0x44, 0x60, 4);

    // readable reflection, unreadable payloads: the text, the paired point read, and the mandatory HP read
    refused = saved_row + 0x20;
    reader = init();
    card(sample(2), 5, {"1200 (base)", "80 (base)", "12 (base)"}, "");
    refused = saved_row + 0x5c;
    reader = init();
    card(sample(1), 5, {"1200", "-", "12"}, text);  // each column on its own
    refused = saved_row + 0x58;
    reader = init();
    card(sample(1), 5, {"-", "80", "12"}, text);
    refused = 0;

    // a real zero (a monster without MP) is a value, not a missing one
    m.put(saved_row + 0x5c, 0, 4);
    reader = init();
    card(sample(1), 5, {"1200", "0", "12"}, text);
    card(sample(2), 5, {"1200 (base)", "0 (base)", "12 (base)"}, text);
    m.put(saved_row + 0x5c, 80, 4);

    // one mismatched live row stops publishing table data for every enemy
    reader = init();
    card(sample(1), 5, {"1200", "80", "12"}, text);
    m.put(battle + 0x48, battle_units, 8);
    m.put(param + 0x100, 13, 4);
    const auto mismatch = sample(1);
    CHECK(mismatch.records_ok && mismatch.table_enemies.empty());
    card(mismatch, 5, {"-", "-", "-"}, "");
    card(mismatch, 6, {"2400", "-", "24"}, "");
    m.put(param + 0x100, 12, 4);
    CHECK(sample(1).table_enemies.empty());

    // the localized form, then the string table form (resolved through the game's localization) and its table not loaded
    art.source_text = [](const std::string& ns, const std::string& src) {
        return ns == "ST_UnitDescription" && src == "Silt source" ? std::string("A silt walker, from its table.") : std::string();
    };
    m.put(saved_row + 0x20, shown_text, 8);
    reader = init();
    card(sample(2), 5, {"1200 (base)", "80 (base)", "12 (base)"}, "A shown silt walker.");
    m.put(saved_row + 0x20, table_text, 8);
    m.put(string_table + 0x28, 0, 8);
    reader = init();
    card(sample(2), 5, {"1200 (base)", "80 (base)", "12 (base)"}, "");  // (no loaded table: no text, never its key)
    m.put(string_table + 0x28, string_table_data, 8);
    reader = init();
    card(sample(2), 5, {"1200 (base)", "80 (base)", "12 (base)"}, "A silt walker, from its table.");
    m.put(saved_row + 0x20, text_data, 8);
    art.source_text = nullptr;

    // a refused record layout keeps the session entry; a refused payload leaves the layout valid
    m.put(records_field + 0x78, 0, 8);
    reader = init();
    const auto bad_layout = sample(1);
    CHECK(!bad_layout.records_ok && bad_layout.bestiary.size() == 1 && bad_layout.bestiary.front().id == 6);
    m.put(save + 0x10, save_class, 8);
}

// Battle: an enemy card shows only the affinities the player has revealed (scanned, or seen in a battle: the save's record) and "?"
// for the rest, as the game does; "Not analyzed" before any, a mark when a read was refused. The cards keep their places.
void Weaknesses() {
    ffr::Affinities a;
    a.ok = true, a.of[1] = 1, a.of[2] = 4, a.of[8] = 2;  // Fire weak, Ice absorbed, Dark halved
    ffr::GameState s;
    s.records_ok = true;
    s.records[101].analyzed = true, s.records[101].defeats = 3;
    CHECK(ffr::AffinityLine(a, s, 101) == "Weak Fire · Res Dark · Abs Ice");  // scanned: every element
    s.records[102] = {};  // a record, nothing seen
    CHECK(ffr::AffinityLine(a, s, 102) == "Not analyzed");
    CHECK(ffr::AffinityLine(a, s, 103) == "Not analyzed");  // no record in the save
    s.records[104].revealed = 1u << 1 | 1u << 3;  // Fire and Wind seen
    CHECK(ffr::AffinityLine(a, s, 104) == "Weak Fire · ?");
    s.records[105].revealed = 1u << 3;  // only Wind seen, a normal reaction
    CHECK(ffr::AffinityLine(a, s, 105) == "Weak ?");
    s.records[106].revealed = 1u << 2 | 1u << 8;  // Ice and Dark
    CHECK(ffr::AffinityLine(a, s, 106) == "Res Dark · Abs Ice · ?");
    ffr::Affinities plain;
    plain.ok = true;
    CHECK(ffr::AffinityLine(plain, s, 101) == "No weakness");
    // the game reveals only the reactions that are not neutral: "?" while one of them is hidden, none once all are seen
    ffr::Affinities ice;
    ice.ok = true, ice.of[2] = 1;  // Ice weak alone (the Goblin seen 5 times: no "?")
    s.records[107].revealed = 1u << 2, s.records[107].defeats = 5;
    CHECK(ffr::AffinityLine(ice, s, 107) == "Weak Ice");
    ffr::Affinities two = ice;
    two.of[7] = 3;  // and Light nullified, not seen
    CHECK(ffr::AffinityLine(two, s, 107) == "Weak Ice · ?");
    s.records[107].revealed |= 1u << 7;
    CHECK(ffr::AffinityLine(two, s, 107) == "Weak Ice · Null Light");
    CHECK(ffr::AffinityLine(ice, s, 102) == "Not analyzed");  // (nothing seen, a reaction to reveal)
    CHECK(ffr::AffinityLine(plain, s, 102) == "No weakness" && ffr::AffinityLine(plain, s, 103) == "No weakness");  // (nothing to reveal)
    CHECK(ffr::AffinityLine(ffr::Affinities{}, s, 101) == "Affinities n/a");  // the row's read refused
    s.records_ok = false;
    CHECK(ffr::AffinityLine(a, s, 101) == "Affinities n/a");  // the save's records refused

    // narrow cards (two and three subcolumns): the same places and tap areas, and the page draws
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    for (int n : {5, 9}) {
        ffr::GameState t = Battle();
        t.battle.clear();
        for (int i = 0; i < n; ++i) t.battle.push_back(Unit(100 + i, true, uint64_t(10 + i)));
        t.battle.push_back(Unit(1001, false, 1));
        t.menu.state = 1, t.menu.path = {{1, 400010}};
        const auto before = Boxes(t);
        t.records_ok = true;
        for (auto& b : t.battle)
            if (b.enemy) b.aff = a, t.records[b.id].analyzed = true;
        const auto after = Boxes(t);
        for (size_t i = 0; i < before.size(); ++i)
            CHECK(after[i].x0 == before[i].x0 && after[i].y0 == before[i].y0 && after[i].x1 == before[i].x1 && after[i].y1 == before[i].y1 && after[i].x1 > 0);
        ffr::View v;
        v.tab = ffr::kTabBattle;
        ffr::Canvas c(ffr::kW, ffr::kH);
        ffr::ComposePage(c, t, v, art);
        CHECK(c.pixels()[3] == 255);
    }
}

// The Bestiary from the save: every monster the save knows (scanned, or won against) besides the enemies met in this launch, one
// entry per id, the save being the source (nothing kept between launches); its card shows the record's wins and what it reveals.
void SavedBestiary() {
    auto ids = [](const std::vector<ffr::BestiaryEntry>& d) { std::vector<int> v; for (auto& e : d) v.push_back(e.id); return v; };
    ffr::GameState s;
    s.units.resize(1), s.units[0].id = 1001, s.guest = 1016;
    s.records_ok = true;
    s.records[5].defeats = 3;
    s.records[7].analyzed = true;
    s.records[8] = {};  // listed, neither scanned nor won against: not met
    s.records[1001].defeats = 1, s.records[1016].defeats = 1, s.records[10003].analyzed = true;  // an ally, the guest, a vision
    s.records[20].defeats = 1, s.records[20].revealed = 1u << 1;
    ffr::BestiaryEntry t5{5}, t20{20};
    t5.level = 10, t5.max_hp = 500, t5.face = 5;
    t20.level = 30, t20.aff.ok = true, t20.aff.of[1] = 1;  // Fire weak
    s.table_enemies = {{5, t5}, {20, t20}, {99, ffr::BestiaryEntry{99}}};  // table-only entry must stay hidden

    // a save with three monsters, nothing met yet in this launch
    auto d = ffr::MergeBestiary({}, s);
    CHECK(ids(d) == std::vector<int>({5, 7, 20}));
    CHECK(d[0].level == 10 && d[0].max_hp == 500 && d[0].defeats == 3 && d[0].recent == 0 && d[1].level == -1 && d[1].defeats == 0);
    // with enemies met: those first, in that order, no id twice; the record's wins on them too
    ffr::BestiaryEntry m7{7}, m9{9};
    m7.recent = 2, m7.level = 12, m9.recent = 1;
    d = ffr::MergeBestiary({m7, m9}, s);
    CHECK(ids(d) == std::vector<int>({7, 9, 5, 20}));
    CHECK(d[0].recent == 2 && d[0].level == 12 && d[0].defeats == 0 && d[1].defeats == -1);
    // the records not readable: the enemies met alone; another save: its own monsters
    ffr::GameState other = s;
    other.records_ok = false;
    CHECK(ids(ffr::MergeBestiary({m9}, other)) == std::vector<int>({9}));
    other.records_ok = true, other.records = {{30, {true, 0, 0}}}, other.table_enemies.clear();
    CHECK(ids(ffr::MergeBestiary({}, other)) == std::vector<int>({30}));
    // a SaveId shared by two units (its record under both): the saved list shows the one standing for it, once; a variant met in
    // this launch stands for it instead
    other.records = {{700, {false, 2, 0, 50, false}}, {701, {false, 2, 0, 50, true}}};
    CHECK(ids(ffr::MergeBestiary({}, other)) == std::vector<int>({701}));
    CHECK(ids(ffr::MergeBestiary({ffr::BestiaryEntry{700}}, other)) == std::vector<int>({700}));

    // the card: the record's wins, the affinities it reveals, gil and EXP not readable
    auto card = [&](const ffr::BestiaryEntry& e) {
        std::map<std::string, std::string> rows;
        for (auto& [k, v] : ffr::BestiaryCard(e, s)) rows[k] = v;
        return rows;
    };
    auto c20 = card(ffr::MergeBestiary({}, s)[2]);
    CHECK(c20["Level"] == "30" && c20["HP"] == "?" && c20["Defeated"] == "1" && c20["Affinities"] == "Weak Fire");
    CHECK(c20["Gil (base)"] == "Not readable yet" && c20["EXP (base)"] == "Not readable yet" && !c20.count("Libra"));
    auto c9 = card(m9);  // met in this launch, no record in the save
    CHECK(c9["Defeated"] == "-" && !c9.count("Battles") && c9["Affinities"] == "Affinities n/a");  // (no count of this launch's battles)
    CHECK(card(ffr::MergeBestiary({}, s)[1])["Affinities"] == "Affinities n/a");  // scanned, but the row was not read

    // a long list scrolls and draws; the card follows the id
    for (int id = 100; id < 160; ++id) s.records[id].defeats = 1;
    s.bestiary = ffr::MergeBestiary({m7}, s);
    CHECK(s.bestiary.size() == 63 && s.bestiary[0].id == 7);
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    ffr::View v;
    v.tab = ffr::kTabBestiary, v.dex_sel = 159;  // (the "Other" header above them)
    CHECK(ffr::DexRows(s.bestiary).size() == 64 && s.bestiary[size_t(ffr::DexEntryAt(s, v, 63))].id == 159);
    ffr::Canvas c(ffr::kW, ffr::kH);
    ffr::ComposePage(c, s, v, art);
    CHECK(c.pixels()[3] == 255);
}

// The enemy cards in a battle show the same revealed affinities as the Bestiary card of the same id. Diagnosis of the recette (no
// affinities on the cards while the Bestiary showed them): the cards are wide enough for the line with 1 to 8 enemies, and the
// save's records are read in a battle as out of one; the cards took only the live row's read, the Bestiary fell back on the table.
void BattleAffinities() {
    // the width: the line shows on cards of 245 px and more, 1 to 6 enemies included
    for (int n = 1; n <= 6; ++n) {
        ffr::GameState t = Battle();
        t.battle.clear();
        for (int i = 0; i < n; ++i) t.battle.push_back(Unit(100 + i, true, uint64_t(10 + i)));
        t.battle.push_back(Unit(1001, false, 1));
        t.menu.state = 1, t.menu.path = {{1, 400010}};
        const auto box = Boxes(t);
        for (int i = 0; i < n; ++i) CHECK(box[size_t(i)].x1 - box[size_t(i)].x0 + 4 >= 245);
    }

    // the same text as the Bestiary card: live row read, refused (the table's then), scanned, partly seen, not seen
    ffr::Affinities table;
    table.ok = true, table.of[1] = 1, table.of[2] = 4;  // Fire weak, Ice absorbed
    ffr::GameState s = Battle();
    s.records_ok = true;
    s.records[5].analyzed = true;                       // scanned
    s.records[6].revealed = 1u << 1;                    // Fire seen
    for (int id : {5, 6, 7}) s.table_enemies[id].aff = table;
    s.battle = {Unit(5, true, 10), Unit(6, true, 11), Unit(7, true, 12), Unit(8, true, 13), Unit(1001, false, 1)};
    s.battle[2].aff = table;                            // 7: its live row read, nothing seen
    ffr::BestiaryLog log;
    ffr::NoteEnemies(log, s.battle, true);
    const auto dex = ffr::MergeBestiary(log.entries, s);
    auto bestiary = [&](int id) {
        for (const auto& e : dex)
            if (e.id == id)
                for (auto& [k, v] : ffr::BestiaryCard(e, s)) if (k == "Affinities") return v;
        return std::string("none");
    };
    auto card = [&](const ffr::BattleUnit& b) { return ffr::AffinityLine(ffr::EnemyAffinities(b.aff, s, b.id), s, b.id); };
    CHECK(card(s.battle[0]) == "Weak Fire · Abs Ice" && card(s.battle[0]) == bestiary(5));
    CHECK(card(s.battle[1]) == "Weak Fire · ?" && card(s.battle[1]) == bestiary(6));
    CHECK(card(s.battle[2]) == "Not analyzed" && card(s.battle[2]) == bestiary(7));
    CHECK(card(s.battle[3]) == "Affinities n/a" && card(s.battle[3]) == bestiary(8));  // no read, no table row
    s.battle[0].aff.ok = true;                          // a live read wins over the table
    CHECK(card(s.battle[0]) == "No weakness");
    s.records_ok = false;                               // the records refused: nothing revealed
    CHECK(card(s.battle[1]) == "Affinities n/a");
}

// Choosing a target: when the pointer is on an enemy, the command window's left side shows that enemy (its face, else text only)
// instead of the acting character; an ally target, or no target choice, keeps the character's view.
void TargetCard() {
    ffr::GameState s = Battle();  // enemies 5 (unit 10) and 6 (unit 11), allies 1001, 1002, 1016
    s.records_ok = true, s.records[5].analyzed = true;
    s.battle[0].level = 12, s.battle[0].boss = true, s.battle[0].hp = 300, s.battle[0].max_hp = 500, s.battle[0].bp = 3, s.battle[0].max_bp = 10;
    s.battle[0].face = 42, s.battle[0].aff.ok = true, s.battle[0].aff.of[1] = 1;
    s.battle[0].status = {{"Poison", ffr::kStatusBad}, {"AttackDown", ffr::kStatusDebuff}}, s.battle[0].status_ok = true;
    s.battle[1].staggered = true;
    s.menu.path = {{1, 400010}};
    CHECK(ffr::TargetedEnemy(s) == -1);                // a list: the character's view
    s.menu.state = 1;
    CHECK(ffr::TargetedEnemy(s) == -1);                // no pointer yet
    s.menu.targets = {10};
    CHECK(ffr::TargetedEnemy(s) == 0);
    s.menu.targets = {11};                             // the pointer moves: the sheet follows
    CHECK(ffr::TargetedEnemy(s) == 1);
    s.menu.targets = {1};                              // an ally (a heal, an item): the character's view
    CHECK(ffr::TargetedEnemy(s) == -1);
    s.menu.targets = {10}, s.menu.open = false;        // the window closes: nothing to choose
    CHECK(ffr::TargetedEnemy(s) == -1);
    s.menu.open = true;

    static const ffr::Image dot{1, 1, {200, 220, 230, 255}};
    ffr::Font none;
    ffr::Art art;
    std::string face_path;
    art.image = [&](const std::string& p) -> const ffr::Image* { return p == face_path ? &dot : nullptr; };
    art.text = [](const std::string& ns, const std::string& key) { return ns == "ST_UnitName" && key == "UnitName5" ? std::string("Goblin") : std::string(); };
    art.regular = art.bold = art.title = &none;
    face_path = "FFRS/Content/UI/Textures/Icon/Unit_Face_Timeline/ICON_UnitFace_mons0042.uasset";
    auto t = ffr::TargetOf(art, s, 0);
    CHECK(t.picture == &dot && t.name == "Goblin" && t.level == "Lv 12 · Boss" && t.hp == "HP 300 / 500" && t.gauge == "BP 3 / 10");
    CHECK(t.affinities == "Weak Fire" && t.status == std::vector<std::string>({"Poison", "AttackDown"}) && t.others.empty());
    face_path.clear();                                 // no face either: text only
    t = ffr::TargetOf(art, s, 1);
    CHECK(!t.picture && t.gauge == "Staggered" && t.level.empty() && t.affinities == "Affinities n/a" && t.status.empty());
    s.records_ok = true, s.battle[1].aff.ok = true;
    CHECK(ffr::TargetOf(art, s, 1).affinities == "No weakness");  // every reaction neutral: nothing for the game to reveal
    s.battle[1].aff.of[2] = 1;
    CHECK(ffr::TargetOf(art, s, 1).affinities == "Not analyzed");  // not scanned: nothing revealed
    s.battle[0].status.resize(7, {"Shell", ffr::kStatusBonus});  // past the game's 5: "+n", which has no kind
    t = ffr::TargetOf(art, s, 0);
    CHECK(t.status.size() == 6 && t.status.back() == "+2" && t.kinds.size() == 5 && t.kinds[0] == ffr::kStatusBad);
    s.battle[0].status.resize(2);
    s.menu.sub = {11, 1};                              // an area action: the main target and how many more
    CHECK(ffr::TargetOf(art, s, 0).others == "+2 other targets");
    s.menu.sub = {11};
    CHECK(ffr::TargetOf(art, s, 0).others == "+1 other target");

    // the page: taps as before, the sheet redraws as the pointer moves, and an ally target draws as without a sheet
    s.menu.sub.clear();
    auto draw = [&](const ffr::GameState& t) {  // the window's left side (the portrait or the sheet)
        ffr::View v;
        v.tab = ffr::kTabBattle;
        ffr::Canvas c(ffr::kW, ffr::kH);
        ffr::ComposePage(c, t, v, art);
        std::vector<uint8_t> side;
        for (int y = 612; y < ffr::kH - 120; ++y)
            side.insert(side.end(), c.pixels().begin() + (y * ffr::kW + 40) * 4, c.pixels().begin() + (y * ffr::kW + 380) * 4);
        return side;
    };
    ffr::GameState ally = s, enemy = s, other = s;
    ally.menu.targets = {1}, other.menu.targets = {11};
    CHECK(Reach(ally) == Reach(enemy));
    CHECK(enemy.Hash() != other.Hash() && enemy.Hash() != ally.Hash());
    face_path = "FFRS/Content/UI/Textures/Icon/Unit_Face_Timeline/ICON_UnitFace_mons0042.uasset";
    CHECK(draw(enemy) != draw(ally));
    ffr::GameState list = ally;                        // the list again: the character's view, the same as with an ally target
    list.menu.state = 0, list.menu.targets.clear(), list.menu.path = {{1, 1}};
    CHECK(draw(ally) == draw(list) && draw(enemy) != draw(other));
}

// Party: each character's own EXP curve (diagnostics 2 and 3): its UNIT_PARAMETER row's LevelParamId, the UNIT_LEVEL_PARAMETER_LIST
// row of that ID, that row's DataTable of steps (RequiredExperience from the level before). Made-up steps; the recette's points only:
// 2,412 EXP at level 9 with level 10 at 3,139 is 727 remaining, 2,472 is 667.
void ExpCurves() {
    Image m;
    // a DataTable: its row struct (+0x28) of int columns (or an object column) and its rows (+0x30: FName -> row)
    struct Col { std::string cls, name; int at; };
    auto table = [&](const std::string& row_struct, const std::vector<Col>& cols, const std::vector<std::vector<uint64_t>>& rows) {
        std::vector<uint64_t> fields;
        for (const Col& c : cols) fields.push_back(m.prop(c.cls, c.name, c.at, c.cls == "ObjectProperty" ? 8 : 4));
        const uint64_t dt = m.alloc(0x80), data = m.alloc(0x18 * rows.size());
        m.put(dt + 0x28, m.ustruct(row_struct, fields), 8);
        for (size_t i = 0; i < rows.size(); ++i) {
            const uint64_t row = m.alloc(0x80);
            for (size_t k = 0; k < cols.size(); ++k) m.put(row + uint64_t(cols[k].at), rows[i][k], cols[k].cls == "ObjectProperty" ? 8 : 4);
            m.put(data + 0x18 * i, m.id("r" + std::to_string(i)), 4), m.put(data + 0x18 * i + 8, row, 8);
        }
        m.put(dt + 0x30, data, 8), m.put(dt + 0x38, rows.size(), 4), m.put(dt + 0x3c, rows.size(), 4);
        return dt;
    };
    // a character's level table: (level, step) rows, here in another order than the levels
    auto rows_of = [&](const std::vector<std::pair<int, int>>& lv, int step_at = 0xc, const std::string& st = "UNIT_LEVEL_PARAMETER") {
        std::vector<std::vector<uint64_t>> rows;
        for (size_t i = lv.size(); i-- > 0;) rows.push_back({uint64_t(lv[i].first), uint64_t(uint32_t(lv[i].second))});
        return table(st, {{"IntProperty", "Level", 8}, {"IntProperty", "RequiredExperience", step_at}}, rows);
    };
    auto levels = [&](const std::vector<int>& steps) {  // from level 1 on
        std::vector<std::pair<int, int>> lv;
        for (size_t i = 0; i < steps.size(); ++i) lv.push_back({int(i) + 1, steps[i]});
        return rows_of(lv);
    };
    const std::vector<int> rain = {0, 100, 150, 200, 250, 300, 350, 300, 450, 1039, 1200, 1500};  // level 9 at 2,100, level 10 at 3,139
    const std::vector<int> lasswell = {0, 60, 80, 120, 160, 400, 900};
    const uint64_t rain_t = levels(rain), lasswell_t = levels(lasswell);
    auto list = [&](int id_at, int table_at, const std::string& st = "UNIT_LEVEL_PARAMETER_LIST") {
        return table(st, {{"IntProperty", "ID", id_at}, {"ObjectProperty", "DataTable", table_at}},
                     {{1, rain_t}, {2, lasswell_t}, {3, 0},
                      {4, rows_of({{1, 0}, {2, 50}, {2, 60}, {3, 70}})},           // a level twice
                      {5, rows_of({{1, 0}, {2, 50}, {3, 70}}, 0x10)},              // RequiredExperience elsewhere
                      {6, rows_of({{1, 0}, {2, 50}, {4, 70}})},                    // a level missing
                      {7, rows_of({{1, 0}, {2, 50}, {3, 70}}, 0xc, "OTHER")},      // another row struct
                      {8, rows_of({{1, 30}, {2, 50}, {3, 70}})},                   // level 1 needing EXP
                      {10, rows_of({{1, 0}, {2, 0}, {3, 70}})}});                  // a level needing nothing more
    };
    const uint64_t lists = list(8, 0x10);
    auto units = [&](int id_at, int level_at) {  // UNIT_PARAMETER: 1001 -> list 1, 1002 -> 2, 1003 -> 3 (no table), 1004 -> 9 (no list row)
        return table("UNIT_PARAMETER", {{"IntProperty", "ID", id_at}, {"IntProperty", "Level", level_at}, {"IntProperty", "LevelParamId", 0x3c}},
                     {{1001, 1, 1}, {1002, 1, 2}, {1003, 1, 3}, {1004, 1, 9}, {1005, 1, 4}, {1006, 1, 5}, {1007, 1, 6}, {1008, 1, 7},
                      {1009, 1, 8}, {1010, 1, 10}});
    };
    const uint64_t unit_t = units(8, 0x38);
    const auto read = m.read();
    const auto name = m.name();
    auto curve = [&](uint64_t u, int id, uint64_t l) { return ffr::ExpCurve(u, id, l, read, name); };

    // the recette: Rain at level 9, 2,412 then 2,472 EXP
    const std::vector<int> rain_totals = curve(unit_t, 1001, lists);
    CHECK(rain_totals == std::vector<int>({0, 100, 250, 450, 700, 1000, 1350, 1650, 2100, 3139, 4339, 5839}));
    ffr::UnitState u;
    u.level = 9, u.xp = 2412;
    CHECK(ffr::Brackets(rain_totals, 9, 2412) && ffr::ExpProgress(u, rain_totals).text == "727 EXP remaining");
    u.xp = 2472;
    const auto e = ffr::ExpProgress(u, rain_totals);
    CHECK(e.text == "667 EXP remaining" && e.fill == 372 && e.span == 1039);
    // two characters, two curves
    const std::vector<int> lasswell_totals = curve(unit_t, 1002, lists);
    CHECK(lasswell_totals == std::vector<int>({0, 60, 140, 260, 420, 820, 1720}) && lasswell_totals != rain_totals);
    u.level = 5, u.xp = 500;
    CHECK(ffr::Brackets(lasswell_totals, 5, 500) && ffr::ExpProgress(u, lasswell_totals).text == "320 EXP remaining");
    // the last level: bracketed from its own threshold on, shown as MAX
    u.level = 7, u.xp = 9999;
    CHECK(ffr::Brackets(lasswell_totals, 7, 9999) && ffr::ExpProgress(u, lasswell_totals).text == "EXP 9,999 · MAX");
    // a level and EXP its curve does not bracket: refused (nothing shown rather than a wrong rest)
    CHECK(!ffr::Brackets(rain_totals, 9, 3139) && !ffr::Brackets(rain_totals, 9, 2099) && !ffr::Brackets(rain_totals, 13, 9000));
    CHECK(!ffr::Brackets(rain_totals, 0, 0) && !ffr::Brackets({}, 1, 0));
    // no table, no list row, no unit row, no list table: no curve
    CHECK(curve(unit_t, 1003, lists).empty() && curve(unit_t, 1004, lists).empty() && curve(unit_t, 4242, lists).empty());
    CHECK(curve(unit_t, 1001, 0).empty() && curve(0, 1001, lists).empty());
    // a broken level table: a level twice, a column elsewhere, a level missing, another row struct, level 1 or a later one not rising
    for (int id : {1005, 1006, 1007, 1008, 1009, 1010}) CHECK(curve(unit_t, id, lists).empty());
    // the walks' cautions: UNIT_PARAMETER's ID or Level elsewhere, the list's columns elsewhere, another struct name
    CHECK(curve(units(0xc, 0x38), 1001, lists).empty() && curve(units(8, 0x40), 1001, lists).empty());
    CHECK(curve(unit_t, 1001, list(0xc, 0x10)).empty() && curve(unit_t, 1001, list(8, 0x18)).empty());
    CHECK(curve(unit_t, 1001, list(8, 0x10, "OTHER")).empty());

    // the Party page: each member's own curve, the state's key follows it
    ffr::GameState s = Sample();
    const auto key = s.Hash();
    s.units[0].level = 9, s.units[0].xp = 2412, s.units[0].exp_curve = rain_totals;
    CHECK(s.Hash() != key);
    const auto with = s.Hash();
    s.units[0].exp_curve = lasswell_totals;
    CHECK(s.Hash() != with);
    ffr::Font none;  // (no font: the bar alone tells the pages apart)
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    ffr::View v;
    v.tab = ffr::kTabParty;
    auto page = [&](const ffr::GameState& t) { ffr::Canvas c(ffr::kW, ffr::kH); ffr::ComposePage(c, t, v, art); return c.pixels(); };
    s.units[0].exp_curve = rain_totals;
    const auto drawn = page(s);
    s.units[0].exp_curve.clear();
    CHECK(page(s) != drawn);  // the member's own curve draws its bar
}

// Party: a Vision's Mastery Rank and the points to the next one, in the game's words ("MR 1", "Next Rank: 19 MRP", "Master" at the top).
// The rank is the mastery table's own level (0 to 9): 16 points, between the rows at 10 and 35, are MR 1.
void Synchro() {
    const std::vector<int> table = {0, 10, 35, 95, 195, 395, 695, 1195, 2195, 4195};  // the game's
    auto at = [&](int pts, const std::vector<int>& t) {
        ffr::UnitState u;
        u.vision = 13001, u.sync_points = pts;
        ffr::SynchroMilestones(t, u);
        return u;
    };
    ffr::UnitState u = at(16, table);
    CHECK(u.sync_rank == 1 && u.sync_floor == 10 && u.sync_next == 35);
    auto e = ffr::SynchroProgress(u);
    CHECK(e.text == "MR 1 · Next Rank: 19 MRP" && e.fill == 6 && e.span == 25);
    e = ffr::SynchroProgress(at(0, table));
    CHECK(e.text == "MR 0 · Next Rank: 10 MRP" && e.fill == 0 && e.span == 10);
    CHECK(ffr::SynchroProgress(at(34, table)).text == "MR 1 · Next Rank: 1 MRP");  // just under
    u = at(35, table);  // exactly on it
    CHECK(u.sync_rank == 2 && ffr::SynchroProgress(u).fill == 0);
    CHECK(at(95, {0, 10, 10, 35, 95, 195}).sync_rank == 3);  // repeated rows count once
    u = at(4195, table);  // the top
    e = ffr::SynchroProgress(u);
    CHECK(u.sync_rank == 9 && e.text == "Master" && e.span > 0 && e.fill == e.span);
    CHECK(ffr::SynchroProgress(at(9999, table)).text == "Master");
    CHECK(ffr::SynchroProgress(at(1234567, {35, 2000000})).text == "MR 1 · Next Rank: 765,433 MRP");  // long numbers

    ffr::UnitState k;  // the mastery table not read: no rank, the points alone
    k.vision = 13001, k.sync_points = 16;
    e = ffr::SynchroProgress(k);
    CHECK(e.text == "16 MRP" && e.span == 0);
    k.sync_points = -1;  // points unknown
    e = ffr::SynchroProgress(k);
    CHECK(e.text == "Mastery unknown" && e.span == 0);
    CHECK(ffr::SynchroProgress(ffr::UnitState{}).text == "No vision equipped");
}

// The Visions of the Items tab: ranks, stats with another vision on, the rows, the taps and the abilities' picture
void VisionsTab() {
    using T = ffr::ItemsTap;
    ffr::GameState s;
    s.in_game = s.save_ok = true, s.party = {1001, 1002};
    auto table = std::make_shared<ffr::VisionTable>();
    auto& am = (*table)[13017];
    am.awakening = {{0, 0, {220010}, {1377}, {}, {}, {}}, {1, 1, {}, {1317}, {}, {}, {}}};
    am.mastery = {{0, 0, {}, {}, {}, {}, {}}, {1, 10, {}, {1380}, {}, {}, {}}, {2, 35, {}, {}, {}, {}, {{2, 10}}}, {3, 95, {}, {}, {}, {1301700}, {{11, 8}}}};
    auto& tr = (*table)[13024];
    tr.awakening = {{0, 0, {}, {1380}, {}, {}, {}}};
    tr.mastery = {{0, 0, {}, {}, {}, {}, {}}, {1, 10, {}, {}, {}, {}, {{7, 15}}}};
    auto ab = std::make_shared<ffr::AbilityInfo>();
    ab->passive_pct = {{1377, {{1, 10}}}, {1317, {{9, 20}}}, {1380, {{2, 10}}}};
    ab->master_vision = {{1301700, 13017}}, ab->cost = {{1380, 20}, {1301700, 100}};
    s.vision_table = table, s.abilities = ab;
    s.visions = {{13017, 0, {{1001, 40}, {1002, 95}}}, {13024, 0, {{1001, 10}}}, {13027, 2, {}}};
    for (int id : {1001, 1002}) {
        ffr::UnitState u;
        u.id = id, u.level = 5, u.base[1] = 268, u.base[2] = 68, u.base[5] = 20, u.base[7] = 30, u.base[9] = 51, u.skills = {-1};
        s.units.push_back(u);
    }
    ffr::UnitState &rain = s.units[0], &other = s.units[1];
    rain.vision = 13024, other.vision = 13017;

    // the ranks, and the table's ladder
    auto m = ffr::MasteryOf(s, 13017, 1001);
    CHECK(m.rank == 2 && m.points == 40 && m.floor == 35 && m.next == 95 && ffr::MasteryLabel(m) == "MR 2");
    CHECK(ffr::MasteryLabel(ffr::MasteryOf(s, 13017, 1002)) == "Master");
    CHECK(ffr::MasteryLabel(ffr::MasteryOf(s, 13017, 1099)) == "MR 0");   // never worn
    CHECK(ffr::MasteryLabel(ffr::MasteryOf(s, 13027, 1001)).empty());     // no table for it
    CHECK(ffr::MasteryOf(s, 13099, 1001).rank == -1);                     // not owned

    // the stats: every vision's mastery adds to the character (Magic +15, MP +10), whichever is on; its passives only while it is on
    auto now = ffr::StatsWith(s, rain, 13024);
    CHECK(now.ok && now.max_hp == 268 && now.max_mp == 78 + 7 && now.stats[2] == 45 && now.stats[5] == 51);
    auto with = ffr::StatsWith(s, rain, 13017);  // HP +10% (awakening), MP +10% (its MR 1); Speed +20% still locked
    CHECK(with.max_hp == 268 + 26 && with.max_mp == 78 + 7 && with.stats[2] == 45 && with.stats[5] == 51);
    s.visions[0].awakening = 1;
    CHECK(ffr::StatsWith(s, rain, 13017).stats[5] == 51 + 10);
    s.visions[0].awakening = 0;
    CHECK(ffr::StatsWith(s, rain, -1).max_mp == 78);
    rain.skills = {1380};  // MP +10% as an equipped ability: the game takes it off when its own vision goes on, and it stacks with another's
    CHECK(ffr::StatsWith(s, rain, 13017).max_mp == 78 + 7 && ffr::StatsWith(s, rain, 13024).max_mp == 78 + 14);
    rain.skills = {1301700};  // the Mastery Ability stands for its vision's mastery passives
    CHECK(ffr::StatsWith(s, rain, -1).max_mp == 78 + 7);
    rain.skills.clear(), rain.seeds[1] = 5, rain.innate = {1377};
    CHECK(ffr::StatsWith(s, rain, -1).max_hp == 273 + 27);
    rain.seeds[1] = 0, rain.innate.clear();
    CHECK(!ffr::StatsWith(s, ffr::UnitState{}, 13017).ok);

    // the page's state changes with a vision's points
    const uint64_t h = s.Hash();
    s.visions[1].points[1002] = 3;
    CHECK(s.Hash() != h);
    s.visions[1].points.erase(1002);

    // the rows and their taps; the member's own vision first
    ffr::View v;
    v.tab = ffr::kTabItems, v.item_cat = ffr::kVisionsCat;
    CHECK(ffr::VisionShown(s, v) == 13024);
    const auto mine = ffr::ItemRowKeys(s, v);
    CHECK(mine.size() == 3 && ffr::ItemRowTap(s, v, 0).kind == T::kVision && ffr::ItemRowTap(s, v, 0).id == 13017 && ffr::ItemRowTap(s, v, 3).kind == T::kNone);
    v.vis_sel = 13017;
    CHECK(ffr::VisionShown(s, v) == 13017);
    const auto chosen = ffr::ItemRowKeys(s, v);
    CHECK(chosen[0] != mine[0] && chosen[1] != mine[1] && chosen[2] == mine[2]);  // (only the two rows of the choice)
    const auto wear = ffr::ItemsHit(s, v, ffr::kVisButtonX + 5, ffr::kVisButtonY + 5);
    CHECK(wear.kind == T::kWearVision && wear.id == 13017);
    CHECK(ffr::ItemsHit(s, v, 40, ffr::kEqChipY + 5).kind == T::kAllVisions);
    const int chip = 30 + ffr::kVisAllW + ffr::kVisChipGap;
    CHECK(ffr::ItemsHit(s, v, chip + 5, ffr::kEqChipY + 5).index == 0 && ffr::ItemsHit(s, v, chip + 214 + ffr::kVisChipGap + 5, ffr::kEqChipY + 5).index == 1);

    ffr::Font none;
    ffr::Art a;
    a.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    a.text = [](const std::string&, const std::string&) { return std::string(); };
    a.regular = a.bold = a.title = &none;
    for (bool all : {false, true}) {
        v.vis_all = all;
        for (auto& key : ffr::ItemRowKeys(s, v)) {
            const ffr::Canvas row = ffr::ItemRowPicture(key, s, a);
            CHECK(row.w() == (all ? ffr::kItemListW : ffr::kVisRowW) && row.h() == (all ? ffr::kVisAllRowH : ffr::kVisRowH));
        }
        if (all) CHECK(ffr::ItemsHit(s, v, ffr::kVisButtonX + 5, ffr::kVisButtonY + 5).kind == T::kNone);
        ffr::Canvas c(ffr::kW, ffr::kH);
        ffr::ComposePage(c, s, v, a);
    }

    // the abilities: a whole number of strips; what a higher Awakening Level brings shows only once the game's own list does
    int low = 0, high = 0;
    const ffr::Canvas doc = ffr::VisionDoc(s, 1001, 13017, 0, a, &low);
    CHECK(doc.w() == ffr::kVisDocW && doc.h() % ffr::kQuestStripH == 0 && low > 100 && low <= doc.h());
    s.awakening_preview = true;
    ffr::VisionDoc(s, 1001, 13017, 0, a, &high);
    CHECK(high > low);
    // the mastery's bonuses under their own tab: the awakening changes nothing there
    int bonuses = 0, again = 0;
    ffr::VisionDoc(s, 1001, 13017, 1, a, &bonuses);
    s.awakening_preview = false;
    ffr::VisionDoc(s, 1001, 13017, 1, a, &again);
    CHECK(bonuses > 100 && bonuses == again);
    v.vis_all = false;
    for (int i : {0, 1}) {
        const auto tab = ffr::ItemsHit(s, v, ffr::kVisTabX + i * ffr::kVisTabW + 5, ffr::kVisTabY + 5);
        CHECK(tab.kind == T::kVisionTab && tab.index == i);
    }

    // nothing to show: no visions, no tables, no party
    s.visions.clear(), s.vision_table = nullptr, s.abilities = nullptr, v.vis_all = false;
    CHECK(ffr::VisionShown(s, v) == -1 && ffr::ItemRowKeys(s, v).empty() && ffr::ItemsHit(s, v, ffr::kVisButtonX + 5, ffr::kVisButtonY + 5).kind == T::kNone);
    ffr::Canvas c(ffr::kW, ffr::kH);
    ffr::ComposePage(c, s, v, a);
    ffr::ComposePage(c, ffr::GameState{}, v, a);
}

// Party: a member's EXP to the next level from the game's table (cumulative EXP per level), its bar between this level's threshold
// and the next's; without the table the EXP alone, no bar
void Experience() {
    const std::vector<int> table = {0, 100, 250, 13579, 20000};  // synthetic: levels 1-5, 5 the last
    ffr::UnitState u;
    u.level = 3, u.xp = 250;  // exactly this level's threshold
    auto e = ffr::ExpProgress(u, table);
    CHECK(e.text == "13,329 EXP remaining" && e.fill == 0 && e.span == 13329);
    u.xp = 13578;  // just under the next
    e = ffr::ExpProgress(u, table);
    CHECK(e.text == "1 EXP remaining" && e.fill == 13328 && e.span == 13329);
    u.xp = 14000;  // the EXP went past it before the level was read again: nothing left, the bar full
    e = ffr::ExpProgress(u, table);
    CHECK(e.fill == e.span && e.text == "0 EXP remaining");
    u.level = 4;  // the level is up: the next step
    e = ffr::ExpProgress(u, table);
    CHECK(e.text == "6,000 EXP remaining" && e.fill == 421 && e.span == 6421);
    u.level = 5, u.xp = 21000;  // the last level
    e = ffr::ExpProgress(u, table);
    CHECK(e.text == "EXP 21,000 · MAX" && e.fill == 1 && e.span == 1);
    u.level = 99;
    CHECK(ffr::ExpProgress(u, table).text == "EXP 21,000 · MAX");
    e = ffr::ExpProgress(u, {});  // no table: the EXP alone, no threshold made up
    CHECK(e.text == "EXP 21,000" && e.span == 0);
    u.level = -1;  // level not read
    e = ffr::ExpProgress(u, table);
    CHECK(e.text == "EXP 21,000" && e.span == 0);
    u.level = 2, u.xp = 1234567890;  // long numbers stay one short line
    CHECK(ffr::ExpProgress(u, {0, 100, 2000000000}).text == "765,432,110 EXP remaining");
    CHECK(ffr::ExpProgress(u, {}).text == "EXP 1,234,567,890");

    // four members on the Party page, with and without their curves, draw
    ffr::GameState s = Sample();
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    ffr::View v;
    v.tab = ffr::kTabParty;
    ffr::Canvas c(ffr::kW, ffr::kH);
    ffr::ComposePage(c, s, v, art);
    for (auto& m : s.units) m.exp_curve = table;
    ffr::ComposePage(c, s, v, art);
    const auto h = s.Hash();
    for (auto& m : s.units) m.exp_curve.clear();
    CHECK(s.Hash() != h);  // the curves being read draw a new page
}

// What each level adds (UNIT_LEVEL_PARAMETER's Add* columns, beside the EXP steps), read column by column where the diagnostics read
// them; and what the victory's Rewards make of it: the sum over the levels gained, the skills by name or counted
void LevelGains() {
    Image m;
    auto ints = [&](const std::vector<int>& v) {  // a TArray<int>'s data
        const uint64_t at = m.alloc(4 * v.size() + 4);
        for (size_t i = 0; i < v.size(); ++i) m.put(at + 4 * i, uint64_t(uint32_t(v[i])), 4);
        return at;
    };
    static const char* const kCols[8] = {"AddMaxHitPoint", "AddMaxMagicPoint", "AddAttack", "AddDefence",
                                         "AddIntelligence", "AddMind", "AddAgility", "AddSkillEquipCost"};
    // a level table: levels 1-4 (invented gains), AddAttack at attack_at, AddSkills' element of inner class
    auto level_table = [&](int attack_at, const std::string& inner) {
        std::vector<uint64_t> fields = {m.prop("IntProperty", "Level", 8, 4), m.prop("IntProperty", "RequiredExperience", 0xc, 4)};
        for (int k = 0; k < 8; ++k) fields.push_back(m.prop("IntProperty", kCols[k], k == 2 ? attack_at : 0x10 + 4 * k, 4));
        const uint64_t element = m.prop(inner, "AddSkills", 0, 4), skills = m.prop("ArrayProperty", "AddSkills", 0x30, 0x10);
        m.put(skills + 0x78, element, 8);
        fields.push_back(skills);
        const uint64_t dt = m.alloc(0x80), data = m.alloc(0x18 * 4);
        m.put(dt + 0x28, m.ustruct("UNIT_LEVEL_PARAMETER", fields), 8);
        const std::vector<std::vector<int>> learnt = {{}, {}, {700}, {701, 702}};
        for (int i = 0; i < 4; ++i) {
            const uint64_t row = m.alloc(0x80);
            m.put(row + 8, uint64_t(i + 1), 4), m.put(row + 0xc, uint64_t(i ? 100 : 0), 4);
            for (int k = 0; k < 8; ++k) m.put(row + 0x10 + 4 * uint64_t(k), uint64_t(10 * (k + 1) + i), 4);
            m.put(row + 0x30, ints(learnt[size_t(i)]), 8), m.put(row + 0x38, learnt[size_t(i)].size(), 4);
            m.put(data + 0x18 * uint64_t(i), m.id("r" + std::to_string(i)), 4), m.put(data + 0x18 * uint64_t(i) + 8, row, 8);
        }
        m.put(dt + 0x30, data, 8), m.put(dt + 0x38, 4, 4), m.put(dt + 0x3c, 4, 4);
        return dt;
    };
    // UNIT_PARAMETER (1001 -> list 1, 1002 -> 2, 1003 -> 3) and UNIT_LEVEL_PARAMETER_LIST (1, 2: a column moved, 3: skills of floats)
    auto table = [&](const std::string& rs, const std::vector<std::pair<std::string, int>>& cols, const std::vector<std::vector<uint64_t>>& rows) {
        std::vector<uint64_t> fields;
        for (auto& [n, at] : cols) fields.push_back(m.prop(n == "DataTable" ? "ObjectProperty" : "IntProperty", n, at, n == "DataTable" ? 8 : 4));
        const uint64_t dt = m.alloc(0x80), data = m.alloc(0x18 * rows.size());
        m.put(dt + 0x28, m.ustruct(rs, fields), 8);
        for (size_t i = 0; i < rows.size(); ++i) {
            const uint64_t row = m.alloc(0x80);
            for (size_t k = 0; k < cols.size(); ++k) m.put(row + uint64_t(cols[k].second), rows[i][k], cols[k].first == "DataTable" ? 8 : 4);
            m.put(data + 0x18 * i, m.id("u" + std::to_string(i)), 4), m.put(data + 0x18 * i + 8, row, 8);
        }
        m.put(dt + 0x30, data, 8), m.put(dt + 0x38, rows.size(), 4), m.put(dt + 0x3c, rows.size(), 4);
        return dt;
    };
    const uint64_t units = table("UNIT_PARAMETER", {{"ID", 8}, {"Level", 0x38}, {"LevelParamId", 0x3c}}, {{1001, 1, 1}, {1002, 1, 2}, {1003, 1, 3}});
    const uint64_t lists = table("UNIT_LEVEL_PARAMETER_LIST", {{"ID", 8}, {"DataTable", 0x10}},
                                 {{1, level_table(0x18, "IntProperty")}, {2, level_table(0x40, "IntProperty")}, {3, level_table(0x18, "FloatProperty")}});
    const auto read = m.read();
    const auto name = m.name();
    const ffr::LevelGains g = ffr::ReadLevelGains(units, 1001, lists, read, name);
    CHECK(g.stats.size() == 4 && g.skills_ok && g.skills.size() == 4);
    CHECK((g.stats[2] == std::array<int, 8>{12, 22, 32, 42, 52, 62, 72, 82}) && (g.skills[3] == std::vector<int>{701, 702}));
    // AddAttack where it was not read: that column alone refused; AddSkills of another element type: the skills not read
    const ffr::LevelGains moved = ffr::ReadLevelGains(units, 1002, lists, read, name);
    CHECK(moved.stats.size() == 4 && moved.stats[1][2] == -1 && moved.stats[1][0] == 11 && moved.skills_ok);
    const ffr::LevelGains floats = ffr::ReadLevelGains(units, 1003, lists, read, name);
    CHECK(floats.stats.size() == 4 && floats.stats[3][6] == 73 && !floats.skills_ok);
    CHECK(ffr::ReadLevelGains(units, 4242, lists, read, name).stats.empty());  // no row: nothing

    // the Rewards line: levels 2 to 4 gained (2 + 3 + 4), a refused column left out, skills by name, a name not found counted
    ffr::Art art;
    art.text = [](const std::string& ns, const std::string& k) { return ns == "ST_SkillName" && k == "SkillName701" ? std::string("Firaga") : std::string(); };
    CHECK(ffr::LevelUpGains(g, 1, 4, art) == "HP +36 · MP +66 · ATK +96 · DEF +126 · MAG +156 · SPR +186 · AGI +216 · Skill Cost +246 · Firaga · +2 skills");
    CHECK(ffr::LevelUpGains(moved, 1, 2, art) == "HP +11 · MP +21 · DEF +41 · MAG +51 · SPR +61 · AGI +71 · Skill Cost +81");
    CHECK(ffr::LevelUpGains(floats, 2, 3, art) == "HP +12 · MP +22 · ATK +32 · DEF +42 · MAG +52 · SPR +62 · AGI +72 · Skill Cost +82");
    CHECK(ffr::LevelUpGains(g, 3, 3, art).empty() && ffr::LevelUpGains(g, 3, 9, art).empty() && ffr::LevelUpGains({}, 1, 2, art).empty());
    ffr::LevelGains zero = g;
    for (auto& st : zero.stats) st.fill(0);
    CHECK(ffr::LevelUpGains(zero, 1, 2, art).empty());  // (nothing gained: no line)
}

// The victory's Rewards: each member's bar on its own curve (the part held before, the part the battle brought, the rest), several
// levels at once on the final level's bar, none without a curve that brackets the EXP before and after; the Visions' rank bar only
// when the member's synchro agrees with the results; and the page holds four members, six Visions and the items
void Rewards() {
    const std::vector<int> curve = {0, 100, 250, 450, 700};  // synthetic: levels 1-5
    ffr::BattleResult::Unit u{1001, 120, 180, 2, 2, 5, false};
    auto bar = ffr::RewardBarOf(u, curve);
    CHECK(bar.before == 20 && bar.gained == 60 && bar.span == 150 && bar.text == "70 EXP remaining");
    u = {1001, 120, 500, 2, 4, 5, false};  // two levels at once: the level 4 bar, all of it this battle's
    bar = ffr::RewardBarOf(u, curve);
    CHECK(bar.before == 0 && bar.gained == 50 && bar.span == 250 && bar.text == "200 EXP remaining");
    u = {1001, 650, 900, 4, 5, 5, false};  // the last level
    bar = ffr::RewardBarOf(u, curve);
    CHECK(bar.span == 1 && bar.text == "MAX");
    u = {1001, 120, 180, 2, 2, 5, false};
    CHECK(ffr::RewardBarOf(u, {}).span == 0);                              // no curve
    CHECK(ffr::RewardBarOf({1001, 120, 180, 3, 3, 5, false}, curve).span == 0);  // a level its EXP does not reach: refused
    CHECK(ffr::RewardBarOf({1001, 120, 260, 2, 2, 5, false}, curve).span == 0);  // the EXP after past the level: refused

    ffr::GameState s = Sample();
    s.units[0].vision = 13017, s.units[0].sync_points = 16, s.units[0].sync_floor = 0, s.units[0].sync_next = 35, s.units[0].sync_rank = 1;
    const ffr::BattleResult::Vision w{13017, 1001, 4, 1, 1};
    CHECK(ffr::VisionRankBar(s, w).span == 35);
    CHECK(ffr::VisionRankBar(s, {13017, 1001, 4, 1, 2}).span == 0);  // a rank the member's synchro does not show: no bar
    CHECK(ffr::VisionRankBar(s, {13024, 1001, 4, 1, 1}).span == 0);  // another Vision than the member's

    ffr::BattleResult r;
    r.units.assign(4, {1001, 0, 10, 1, 1, 0, false});
    r.visions.assign(6, w);
    r.items = {{1, 2}};
    const ffr::RewardsGeom geo = ffr::RewardsLayout(r);
    CHECK(geo.items_y + ffr::kRewardsItemH <= ffr::kH && geo.visions_y > geo.party_y && geo.items_y > geo.visions_y);
    // the curves and the gains are part of the page
    const uint64_t h = s.Hash();
    s.exp_curves[1001] = curve;
    CHECK(s.Hash() != h);
    const uint64_t with = s.Hash();
    s.level_gains[1001].stats = {{1, 2, 3, 4, 5, 6, 7, 8}};
    CHECK(s.Hash() != with);
    // the page draws, a level up with its gains, a KO, no curve for the others
    s.in_battle = s.result.showing = true;
    s.result = r;
    s.result.showing = true;
    s.result.units[0] = {1001, 20, 120, 1, 2, 5, false}, s.result.units[1].dead = true;
    s.level_gains[1001].stats.push_back({1, 2, 3, 4, 5, 6, 7, 8});
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    ffr::View v;
    v.tab = ffr::kTabBattle;
    ffr::Canvas c(ffr::kW, ffr::kH);
    ffr::ComposePage(c, s, v, art);
    CHECK(c.pixels()[3] == 255);
}

// The victory's Report: the enemies defeated (BtlResultData.enemyDataList, an array of ids found through the reflection, else the
// battle's own enemies), each counted, NEW for a first win (no record, or none won, as the battle started), their base gil and EXP
// summed; and the battle's own record: damage taken and healing received per member (exact), damage dealt and KOs (given to the unit
// acting), from the battle's start to the results, partial when its start was not seen
void BattleReport() {
    Image m;
    auto result_vm = [&](int enemies_at, const std::string& inner, int base_at) {
        const uint64_t element = m.prop(inner, "enemyDataList", 0, 4), enemies = m.prop("ArrayProperty", "enemyDataList", enemies_at, 0x10);
        m.put(enemies + 0x78, element, 8);
        const uint64_t data = m.ustruct("BTL_RESULT_DATA", {m.prop("ArrayProperty", "unitDataList", 0x10, 0x10), enemies,
                                                            m.prop("IntProperty", "baseExperience", base_at, 4)});
        const uint64_t field = m.prop("StructProperty", "BtlResultData", 0x68, 0x78);
        m.put(field + 0x70, data, 8);
        return m.ustruct("CPP_VM_BattleResult", {field});
    };
    const auto read = m.read();
    const auto name = m.name();
    CHECK(ffr::EnemyListOffset(result_vm(0x20, "IntProperty", 0x40), read, name) == 0x88);
    CHECK(ffr::EnemyListOffset(result_vm(0x20, "StructProperty", 0x40), read, name) == -1);  // another element type: refused
    CHECK(ffr::EnemyListOffset(result_vm(0x28, "IntProperty", 0x40), read, name) == -1);     // not where it was read
    CHECK(ffr::EnemyListOffset(result_vm(0x20, "IntProperty", 0x44), read, name) == -1);     // the caution fails

    // the enemies: counted by id in the order met, NEW where the save had no win as the battle started, their base values
    ffr::GameState s = Battle();  // (enemies 5 and 6 in the battle)
    s.result.showing = true;
    s.result.enemies = {6, 5, 6}, s.result.enemies_ok = true;
    s.result.exp = 50, s.result.gil = 70;
    ffr::BestiaryEntry five{5}, six{6};
    five.exp = 10, five.gil = 20, five.face = 12, six.exp = 7, six.gil = 9, six.boss = true;
    s.bestiary = {five, six};
    s.stats.records_ok = true, s.stats.wins_before = {{5, 3}, {6, 0}};
    auto foes = ffr::ReportFoes(s);
    CHECK(foes.size() == 2 && foes[0].id == 6 && foes[0].count == 2 && foes[0].fresh && foes[0].boss);
    CHECK(foes[1].id == 5 && foes[1].count == 1 && !foes[1].fresh && foes[1].face == 12 && foes[1].exp == 10 && foes[1].gil == 20);
    CHECK((ffr::BaseTotals(foes) == std::pair<int, int>{24, 38}));  // (2 x 7 + 10 EXP, 2 x 9 + 20 gil)
    s.stats.wins_before.erase(5);
    CHECK(ffr::ReportFoes(s)[1].fresh);   // no record as it started: NEW
    s.stats.records_ok = false;
    CHECK(!ffr::ReportFoes(s)[0].fresh);  // the records not read: nothing NEW
    s.bestiary[1].exp = -1;
    CHECK(ffr::BaseTotals(ffr::ReportFoes(s)).first == -1);  // a base not read: no sum
    // the list refused: the battle's own enemies (each unit once)
    s.result.enemies_ok = false;
    foes = ffr::ReportFoes(s);
    CHECK(foes.size() == 2 && foes[0].id == 5 && foes[0].count == 1 && foes[1].id == 6);

    // the battle's record
    ffr::GameState b = Battle();
    b.battle[1].hp = 50;  // (unit 11, enemy 6)
    b.acting = 2;         // 1001 acts
    ffr::BattleStats st;
    ffr::NoteBattleStats(st, b, 1000, true);
    CHECK(st.on && !st.partial && st.start_ms == 1000 && st.members.size() == 3);  // (1001, 1002 and the guest 1016)
    b.battle[0].hp = 70;           // enemy 5: -30, dealt by 1001
    b.battle[1].hp = 0;            // enemy 6: -50 and a KO
    b.battle[2].hp = 60;           // 1001 takes 40
    ffr::NoteBattleStats(st, b, 1500, true);
    ffr::NoteBattleStats(st, b, 1600, true);  // (the same read again counts nothing)
    b.battle[2].hp = 90;           // healed 30
    b.acting = 0;                  // an enemy acts: its damage is nobody's
    b.battle[0].hp = 60;
    ffr::NoteBattleStats(st, b, 2000, true);
    const auto& me = st.members[0];
    CHECK(me.id == 1001 && me.dealt == 80 && me.kos == 1 && me.taken == 40 && me.healed == 30);
    b.result.showing = true;
    ffr::NoteBattleStats(st, b, 5000, true);
    b.battle[2].hp = 10;
    ffr::NoteBattleStats(st, b, 6000, true);  // (the results: nothing more counts)
    CHECK(st.end_ms == 5000 && st.members[0].taken == 40);
    b.in_battle = false;
    ffr::NoteBattleStats(st, b, 7000, true);
    CHECK(!st.on && st.members.empty());  // the results closed: the next battle starts over
    b.in_battle = true, b.result.showing = false;
    ffr::NoteBattleStats(st, b, 8000, false);
    CHECK(st.on && st.partial && st.members[0].taken == 0);  // its start not seen
    // the page's key follows the record
    const uint64_t h = b.Hash();
    b.stats = st;
    b.stats.members[0].dealt = 5;
    CHECK(b.Hash() != h);
    // the Report draws (the list given, then the battle's own enemies)
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    ffr::View v;
    v.tab = ffr::kTabBattle, v.victory_view = 1;
    s.stats = b.stats, s.result.units = {{1001, 0, 10, 1, 1, 0, false}};
    ffr::Canvas c(ffr::kW, ffr::kH);
    ffr::ComposePage(c, s, v, art);
    CHECK(c.pixels()[3] == 255);
}

}  // namespace

void SessionChecks();
void PrintGates();

// The map's objectives: the tracked quest's marker is kept when there are more than the map can draw, and one spot is one marker
void Goals() {
    using G = ffr::MapState::Goal;
    std::vector<G> g;
    for (int i = 0; i < 20; ++i) ffr::AddGoal(g, 1000.0 * i, 0, 2, false);  // twenty side quests' places
    ffr::AddGoal(g, 0, 5000, 1, false);                                    // the story's
    ffr::AddGoal(g, 0, 9000, 2, true);                                     // the tracked side quest's, read last
    CHECK(g.size() == 22);
    ffr::RankGoals(g, 16);
    CHECK(g.size() == 16);
    int tracked = 0, main = 0;
    for (auto& x : g) tracked += x.tracked && x.side && x.y == 9000, main += x.main;
    CHECK(tracked == 1 && main == 1);
    CHECK(g.front().main);  // the story's first (drawn over the others)
    // a place the story and the tracked side quest share: one marker, both colours
    std::vector<G> h;
    ffr::AddGoal(h, 100, 100, 1, false);
    ffr::AddGoal(h, 120, 90, 2, true);
    CHECK(h.size() == 1 && h[0].main && h[0].side && h[0].tracked);
    // the world view from a town: a town's kept entry and its table row, a few hundred units apart, are one place
    std::vector<G> w;
    ffr::AddGoal(w, 15000, -12775, 2, true, 600);
    ffr::AddGoal(w, 15300, -12500, 2, false, 600);
    CHECK(w.size() == 1 && w[0].tracked);
}

// The field objects' visibility conditions (as the game's list writes them; the five dwellings' and the other shapes in it)
void Conditions() {
    auto prog = [](int i) { return i == 13 ? 10 : i == 45 ? 50 : i == 16 ? 30 : 0; };
    auto flag = [](int i) { return i == 326; };
    auto ev = [&](const std::string& e, bool& ok) { return ffr::EvalCondition(e, prog, flag, ok); };
    bool ok = false;
    CHECK(ev("{progress:13}==10", ok) && ok);
    CHECK(!ev("{progress:12}==10", ok) && ok);
    CHECK(!ev("{flag:326}&{progress:45}!=50", ok) && ok);
    CHECK(ev("{flag:326}&{progress:45}>=50", ok) && ok);
    CHECK(ev("{progress:16}==30&!{flag:219}", ok) && ok);
    CHECK(!ev("!{flag:326}&{progress:16}>=10&{progress:16}<40", ok) && ok);
    CHECK(ev("(!{flag:1}&{progress:16}==10)|(!{flag:2}&{progress:16}>=20)", ok) && ok);  // (& before |)
    CHECK(ev("{progress:1}==0|{progress:13}==10&{flag:326}", ok) && ok);
    CHECK(ev("", ok) && ok);  // no condition: always
    CHECK(!ev("{progress:13}=10", ok) && !ok);  // what does not parse shows nothing
    CHECK(!ev("{progress:13", ok) && !ok);
    CHECK(!ev("({flag:326}", ok) && !ok);
}

// The markup in the game's texts (seen live: I <text style="italic">told</> you)
void Rich() {
    using R = std::vector<ffr::RichRun>;
    const uint8_t I = ffr::kRichItalic, B = ffr::kRichBold;
    CHECK(ffr::ParseRich("I <text style=\"italic\">told</> you;") == R({{"I ", 0, 0}, {"told", I, 0}, {" you;", 0, 0}}));
    CHECK(ffr::PlainText("A knight? With <text style=\"italic\">that</> flashy hat") == "A knight? With that flashy hat");
    CHECK(ffr::ParseRich("plain") == R({{"plain", 0, 0}}) && ffr::ParseRich("").empty());
    // bold, both, nesting, named closers, Unreal-style names
    CHECK(ffr::ParseRich("<text style=\"bold\">a</>b") == R({{"a", B, 0}, {"b", 0, 0}}));
    CHECK(ffr::ParseRich("<text style=\"BoldItalic\">x</>") == R({{"x", B | I, 0}}));
    CHECK(ffr::ParseRich("<b>a<i>b</i>c</b>d") == R({{"a", B, 0}, {"b", B | I, 0}, {"c", B, 0}, {"d", 0, 0}}));
    CHECK(ffr::ParseRich("<Emphasis>e</>") == R({{"e", I, 0}}) && ffr::ParseRich("<RichText.Bold>w</>") == R({{"w", B, 0}}));
    // colour, unknown tags and lone tags drop out, line breaks, escapes, a '<' that is not a tag
    CHECK(ffr::ParseRich("<text color=\"#FF8000\">hot</>") == R({{"hot", 0, 0xFFFF8000u}}));
    CHECK(ffr::ParseRich("<text color=\"#11223380\">c</>") == R({{"c", 0, 0x80112233u}}));
    CHECK(ffr::PlainText("<text style=\"Default\">a</><img id=\"Button_B\"/>b<br/>c") == "ab\nc");
    CHECK(ffr::ParseRich("<img id=\"Button_B\"/>x") == R({{"x", 0, 0}}));  // (an image's id is not a look)
    CHECK(ffr::PlainText("1 &lt; 2 &amp;&amp; 3 &gt; 2") == "1 < 2 && 3 > 2");
    CHECK(ffr::PlainText("a < b, c<d") == "a < b, c<d");
    CHECK(ffr::PlainText("</>stray</> close") == "stray close");  // (more closers than tags: ignored)
    CHECK(ffr::PlainText("<text style=\"italic\">unclosed") == "unclosed");
    CHECK(ffr::PlainText("Press <IA tag=\"Unit_Ride\"/> to ride. <IA tag=\"UI_MainMenu\"/>") == "Press [Ride] to ride. [Main Menu]");
    std::map<std::string, int> tags;
    ffr::CollectTags("I <text style=\"italic\">x</> <text style=\"italic\">y</><br/>", tags);
    CHECK(tags.size() == 2 && tags["text style=italic"] == 2 && tags["br/"] == 1);
}

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "gates") == 0) {  // the gates per state, for ffr_manifest_test.py
        PrintGates();
        return 0;
    }
    SessionChecks();
    Abi();
    MinimapModes();
    Strings();
    Locres();
    Lists();
    Hash();
    Taps();
    ItemsAndQuests();
    TalkLogMerge();
    Scrolls();
    Bestiary();
    BattleLocations();
    Goals();
    Story();
    Rich();
    Conditions();
    Pages();
    EnemyIcons();
    Descriptions();
    DescriptionForms();
    EffectDuration();
    SkillDescriptionDetails();
    Visions();
    TabIcons();
    MapHints();
    LogsHeading();
    HeaderBlocks();
    Synchro();
    VisionsTab();
    SaveAffinities();
    BestiaryRaces();
    BestiarySorts();
    BestiaryRewards();
    MapDrawers();
    BestiarySteal();
    BestiaryDescriptions();
    BestiaryReaderCards();
    DexScroll();
    DexFilters();
    Weaknesses();
    BattleAffinities();
    Statuses();
    StatusList();
    LimitBurst();
    TargetHpPreview();
    BattleResists();
    TargetCard();
    TargetReaction();
    BattleDamageLog();
    SavedBestiary();
    ExpCurves();
    Reflection();
    Experience();
    LevelGains();
    Rewards();
    BattleReport();
    ReserveExperience();
    std::printf("ffr: %d checks passed\n", g_checks);
    return 0;
}
