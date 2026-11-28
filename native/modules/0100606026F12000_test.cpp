// SPDX-FileCopyrightText: Copyright 2026 Daniel Vergara
// SPDX-License-Identifier: GPL-3.0-or-later
// FINAL FANTASY RESONANCE companion: synthetic checks (no game files needed).
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "ffr_assets.h"
#include "ffr_pages.h"
#include "ffr_reader.h"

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
    // the quest page sets the max as it draws: a short text has nothing to scroll, a long one does, and a scroll past it is held
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    ffr::GameState s = Usable();
    ffr::View q;
    q.tab = ffr::kTabQuests, q.quest_cat = 1, q.quest_sel = 0;  // side quest 2005: no text yet
    ffr::Canvas c(ffr::kW, ffr::kH);
    q.quest_text_max = 99;
    ffr::ComposePage(c, s, q, art);
    CHECK(q.quest_text_max == 0 && ffr::ClampScroll(q.quest_text, 6, q.quest_text_max) == 0);
    for (int i = 0; i < 60; ++i) s.quests[1].log.push_back("Entry " + std::to_string(i));
    ffr::ComposePage(c, s, q, art);
    const int max = q.quest_text_max;  // pixels: 60 lines of 32 px and the paragraph gaps, less the panel
    CHECK(max > 60 * 32 - ffr::kH && max < 60 * 46);
    int pos = 0;
    for (int i = 0; i < 400; ++i) pos = ffr::ClampScroll(pos, 6, max);
    CHECK(pos == max);
    q.quest_text = max / 2;  // half way: the page still draws, and the max stays
    ffr::ComposePage(c, s, q, art);
    CHECK(q.quest_text_max == max);
    q.quest_text = max + 50;  // a stale scroll (the text got shorter): the page still draws, and the max is the same
    ffr::ComposePage(c, s, q, art);
    CHECK(q.quest_text_max == max);
    // the Dialog page with a scroll past its lines draws the oldest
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
    // and the quest page draws the story once: the long journal scrolls no further than the one entry does
    ffr::Font none;
    ffr::Art art;
    art.image = [](const std::string&) -> const ffr::Image* { return nullptr; };
    art.text = [](const std::string&, const std::string&) { return std::string(); };
    art.regular = art.bold = art.title = &none;
    std::string story;
    for (int i = 0; i < 40; ++i) story += (i ? "\n" : "") + std::string("Paragraph ") + std::to_string(i);
    ffr::GameState s = Usable(), one = s;
    s.quests[1].log.clear();
    for (int i = 0; i < 10; ++i) s.quests[1].log.push_back(story);
    s.quests[1].log = ffr::StoryEntries(s.quests[1].log);
    one.quests[1].log = {story};
    ffr::View q, q1;
    q.tab = q1.tab = ffr::kTabQuests, q.quest_cat = q1.quest_cat = 1, q.quest_sel = q1.quest_sel = 0;
    ffr::Canvas c(ffr::kW, ffr::kH);
    ffr::ComposePage(c, s, q, art);
    ffr::ComposePage(c, one, q1, art);
    CHECK(q.quest_text_max > 0 && q.quest_text_max == q1.quest_text_max);
}

// The quest text under the finger: a drag moves it by the finger's pixels, a flick glides on and slows down, the ends hold it
void Drag() {
    ffr::QuestTextDrag d;
    int pos = 100;
    uint64_t t = 1000;
    CHECK(d.Drag(pos, -10, 500, t) && pos == 110);  // the finger goes up: later text comes up with it
    CHECK(d.speed == 0);                             // (the first move of a drag: no speed yet)
    for (int i = 0; i < 5; ++i) d.Drag(pos, -16, 500, t += 16);  // a flick: 1 px/ms
    CHECK(pos == 190 && d.speed > 0.9 && d.speed <= 1.0);
    CHECK(!d.Glide(pos, 500, t + 20) && pos == 190);  // the finger may still be down: no glide yet
    int last = pos, steps = 0;
    uint64_t now = t + d.kLiftMs;
    double prev_step = 1e9;
    bool slowing = true;
    while (d.speed != 0 && steps < 1000) {
        now += 16, ++steps;
        d.Glide(pos, 1000, now);
        if (pos - last > prev_step + 1) slowing = false;
        prev_step = pos - last, last = pos;
    }
    CHECK(steps < 1000 && slowing && pos > 190 + 250 && pos < 190 + 340);  // it went on ~325 px and stopped by itself
    // a flick towards the end stops there
    ffr::QuestTextDrag e;
    pos = 450, t = 5000;
    for (int i = 0; i < 5; ++i) e.Drag(pos, -16, 500, t += 16);
    for (int i = 0; i < 200 && e.speed != 0; ++i) e.Glide(pos, 500, t += 16);
    CHECK(pos == 500 && e.speed == 0);
    CHECK(!e.Drag(pos, -20, 500, t += 300) && pos == 500);  // at the end: nothing further
    CHECK(e.Drag(pos, 30, 500, t += 16) && pos == 470);    // and back down
    // a pause before the next move: a new drag, no speed carried over
    ffr::QuestTextDrag f;
    pos = 0, t = 9000;
    f.Drag(pos, -40, 500, t), f.Drag(pos, -40, 500, t + 16);
    f.Drag(pos, -2, 500, t + 16 + f.kNewGestureMs);
    CHECK(f.speed == 0 && !f.Glide(pos, 500, t + 1000));
    // Stop (another quest chosen, another tab): the glide ends at once
    ffr::QuestTextDrag g;
    pos = 0, t = 0;
    for (int i = 0; i < 5; ++i) g.Drag(pos, -16, 500, t += 16);
    g.Stop();
    CHECK(!g.Glide(pos, 500, t + 100) && pos == 80);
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
    Story();
    Drag();
    Pages();
    std::printf("ffr: %d checks passed\n", g_checks);
    return 0;
}
