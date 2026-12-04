// SPDX-FileCopyrightText: Copyright 2026 Daniel Vergara
// SPDX-License-Identifier: GPL-3.0-or-later
// FINAL FANTASY RESONANCE companion: synthetic checks (no game files needed).
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "ffr_assets.h"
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
    auto t = ffr::ItemsHit(s, v, 300, ffr::kItemListY + 10);
    CHECK(t.kind == ffr::ItemsTap::kRow && t.index == 0);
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
    t = ffr::ItemsHit(s, v, ffr::kEqListX + 100, ffr::kEqListY + 10);
    CHECK(t.kind == ffr::ItemsTap::kChoice && t.id == 10101);
    CHECK(ffr::ItemsHit(s, v, ffr::kEqListX + 100, ffr::kEqListY + ffr::kEqRowH + 10).kind == ffr::ItemsTap::kNone);
    ffr::GameState worn = s;
    worn.units[1].accessories = {12000};  // 1002 (the first member) wears one: Remove comes first
    v.eq_slot = 2, v.wearable = {12000};
    CHECK(ffr::ItemsHit(worn, v, ffr::kEqListX + 100, ffr::kEqListY + 10).kind == ffr::ItemsTap::kRemove);
    CHECK(ffr::ListCount(worn, v) == 2);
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
    CHECK(ffr::MergeTalk(log, Lines(0, 5)) == 5 && log.seen == Lines(0, 5) && log.portraits.size() == 5);
    CHECK(ffr::MergeTalk(log, Lines(0, 5)) == 0 && log.seen.size() == 5);  // the same backlog read again: nothing new
    CHECK(ffr::MergeTalk(log, Lines(2, 8)) == 3 && log.seen == Lines(0, 8));  // it moved on: only the lines after the overlap
    // a full backlog that scrolled past its oldest lines
    ffr::MergeTalk(log, Lines(0, 30));
    CHECK(ffr::MergeTalk(log, Lines(4, 34)) == 4 && log.seen == Lines(0, 34));
    // the longest overlap wins: a line said twice in a row is not taken for the join
    ffr::TalkLog rep;
    const ffr::TalkLine a{"Rain", "Hm."}, b{"Rain", "Go."};
    ffr::MergeTalk(rep, {a, a});
    CHECK(ffr::MergeTalk(rep, {a, a, b}) == 1 && rep.seen == std::vector<ffr::TalkLine>({a, a, b}));
    CHECK(ffr::TalkOverlap({a, b, a}, {b, a, b}) == 2 && ffr::TalkOverlap({a}, {b}) == 0);
    // the same text from another speaker is another line
    CHECK(ffr::MergeTalk(rep, {a, a, b, {"Aria", "Go."}}) == 1 && rep.seen.size() == 4);
    // no overlap (a new scene, or more than a whole backlog went by): every line is new
    CHECK(ffr::MergeTalk(log, Lines(100, 130)) == 30 && log.seen.size() == 64 && log.seen.back().text == "L129");
    // the cap: past kTalkLogMax lines the oldest go, down to kTalkLogKeep, and `from` (the conversation's first line) follows them
    CHECK(ffr::kTalkLogMax == 600 && ffr::kTalkLogKeep == 500);  // the values themselves, not only the names
    ffr::TalkLog big;
    for (int i = 0; i + 30 <= int(ffr::kTalkLogMax); i += 30) ffr::MergeTalk(big, Lines(i, i + 30));
    big.portraits[ffr::kTalkLogMax - 1] = "face";
    big.from = 550;
    CHECK(big.seen.size() == ffr::kTalkLogMax);  // at the cap: still whole
    CHECK(ffr::MergeTalk(big, Lines(int(ffr::kTalkLogMax) - 29, int(ffr::kTalkLogMax) + 1)) == 1);
    CHECK(big.seen.size() == ffr::kTalkLogKeep && big.portraits.size() == ffr::kTalkLogKeep);
    const size_t dropped = ffr::kTalkLogMax + 1 - ffr::kTalkLogKeep;
    CHECK(big.seen.front().text == "L" + std::to_string(dropped) && big.seen.back().text == "L" + std::to_string(ffr::kTalkLogMax));
    CHECK(big.from == 550 - dropped && big.portraits[big.portraits.size() - 2] == "face");
    big.from = 20;  // a conversation that began among the lines that went: it now starts at the oldest kept
    ffr::MergeTalk(big, Lines(int(ffr::kTalkLogMax) + 1, int(ffr::kTalkLogMax) + 102));
    CHECK(big.seen.size() == ffr::kTalkLogKeep && big.from == 0);
    // and after the cap the merge still joins on the overlap
    const std::string last = big.seen.back().text;
    CHECK(ffr::MergeTalk(big, Lines(int(ffr::kTalkLogMax) + 80, int(ffr::kTalkLogMax) + 103)) == 1 && big.seen.size() == ffr::kTalkLogKeep + 1);
    CHECK(big.seen[big.seen.size() - 2].text == last);
}

// The scrolls: the Dialog page's (lines hidden below the view, 0..n-1) and the chosen quest's text (0..the page's max)
void Scrolls() {
    CHECK(ffr::ClampScroll(0, 2, 10) == 2 && ffr::ClampScroll(9, 2, 10) == 10 && ffr::ClampScroll(1, -2, 10) == 0);
    CHECK(ffr::ClampScroll(0, 6, 0) == 0 && ffr::ClampScroll(0, 2, -1) == 0 && ffr::ClampScroll(3, -6, -1) == 0);
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    ffr::GameState s = Usable();
    ffr::Canvas c(ffr::kW, ffr::kH);
    // the Dialog page with a scroll past its lines still draws, and the scroll clamps to the oldest line (n-1)
    ffr::GameState d = s;
    d.in_dialog = true;
    for (int i = 0; i < 5; ++i) d.dialog.push_back({"Rain", "Line " + std::to_string(i), ""});
    ffr::View dv;
    dv.tab = ffr::kTabDialog, dv.dialog_scroll = 40;
    ffr::ComposePage(c, d, dv, art);
    CHECK(ffr::ClampScroll(dv.dialog_scroll, 2, int(d.dialog.size()) - 1) == 4);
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
        v.tab = ffr::kTabItems, v.item_cat = cat, v.item_sel = 0, v.item_scroll = 5;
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
    }
}

}  // namespace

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

int main() {
    Abi();
    Strings();
    Locres();
    Lists();
    Hash();
    Taps();
    ItemsAndQuests();
    TalkLogMerge();
    Scrolls();
    Goals();
    Story();
    Rich();
    Conditions();
    Pages();
    std::printf("ffr: %d checks passed\n", g_checks);
    return 0;
}
