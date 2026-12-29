// SPDX-FileCopyrightText: Copyright 2026 montotech
// SPDX-License-Identifier: GPL-3.0-or-later

// dsmod-xcom2: the parts that need no running game. The module is one file, so the test includes it:
//   the font advance table (xcom2_font_adv.h) against the package's font, and the text measuring built on it;
//   the unit names (template name to the page's name and head) and the game's text markup;
//   which ability bar entries the page shows (Reader::OnBar);
//   what a hit takes off a target (Reader::Loss) and an enemy row's pips (Reader::RowPips), the secondary weapons' icons;
//   the second screen gone (__aux_present 0): a tick stops steering and reads nothing; an older host counts as present.
#include "xcom2.cpp"

#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>

namespace {

int failures = 0;
void Check(bool ok, const char* what) {
    if (!ok) { std::cerr << "FAIL: " << what << '\n'; ++failures; }
}

std::vector<uint8_t> ReadFile(const char* path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

u32 sink_line_height = 0, sink_count = 0;
void Sink(void*, uint32_t line_height, uint32_t, const EdenDsmodFontGlyph*, uint32_t count) {
    sink_line_height = line_height;
    sink_count = count;
}

void FontTable() {
    // the generated table is the package font's metrics, glyph for glyph (tools/xcom2/design/font/adv_header.py)
    const std::vector<uint8_t> bin = ReadFile(XCOM2_FONT_BIN);
    Check(bin.size() > 16, "the package font is there");
    if (bin.size() <= 16) return;
    Check(DecodeFont(nullptr, bin.data(), bin.size(), nullptr, &Sink) == 1, "DecodeFont takes the package font");
    Check(sink_line_height == u32(FontLineHeight), "line height matches the table");
    Check(g_font.line_height == u32(FontLineHeight) && g_font.first == u32(FontFirst), "line height and first code point");
    Check(sink_count == u32(FontCount) && g_font.advance.size() == size_t(FontCount), "glyph count matches the table");
    bool same = g_font.advance.size() == size_t(FontCount);
    for (size_t k = 0; same && k < g_font.advance.size(); ++k) same = g_font.advance[k] == FontAdvance[k];
    Check(same, "every advance matches the table");
    Check(DecodeFont(nullptr, bin.data(), bin.size() - 1, nullptr, &Sink) == 0, "a short font is refused");

    // the two measures agree (TextPx: the objective rows; FontWidths: the shot and ability names)
    for (const char* t : {"A", "OVERWATCH", "EVACUATE ALL REMAINING SOLDIERS", "Fire Weapon"})
        for (int scale : {3, 4, 6})
            Check(std::abs(TextPx(t, scale) - int(g_font.Measure(t, scale))) <= 1, "TextPx and FontWidths agree");
    const int a = FontAdvance['A' - FontFirst];
    Check(TextPx("AAAA", 4) == int(4.0f * float(a) * 20.0f / float(FontLineHeight)), "TextPx sums the advances at the scale");

    // wrapping as the runtime does: greedy by words, an over-long word by characters
    Check(TextLines("KILL ALL ENEMIES", ObjScale, ObjWrap) == 1, "a short objective is one line");
    Check(TextLines("RECOVER THE ADVENT DATA PACKAGE FROM THE TRAIN", ObjScale, ObjWrap) == 2, "a longer objective wraps once");
    Check(TextLines("RECOVER THE ADVENT DATA PACKAGE FROM THE TRAIN BEFORE IT LEAVES THE STATION", ObjScale, ObjWrap) == 3,
          "a very long one wraps twice");
    Check(TextLines(std::string(60, 'W'), ObjScale, ObjWrap) >= 2, "a word wider than the line breaks by characters");
    Check(g_font.Fits("OVERWATCH", 4, AbilityNameWidth, 2), "an ability name fits under its tile");
    Check(!g_font.Fits("A NAME FAR TOO LONG FOR TWO SHORT LINES UNDER ONE TILE", 4, AbilityNameWidth, 2), "a long name does not");
}

void Names() {
    Check(Reader::Pretty("AdvTrooperM1") == "ADVENT Trooper", "AdvTrooperM1");
    Check(Reader::Pretty("AdvCaptainM2") == "ADVENT Officer", "AdvCaptainM2");
    Check(Reader::Pretty("AdvPsiWitchM3") == "Avatar", "AdvPsiWitchM3");
    Check(Reader::Pretty("Cyberus") == "Codex", "Cyberus");
    Check(Reader::Pretty("SomethingNew") == "SomethingNew", "an unknown template keeps its name");

    const auto head = [](const char* t) { return Reader::EnemyHead(t); };
    Check(head("advtrooperm1") == "file:img/head_advent.png", "ADVENT head");
    Check(head("feralmec_m1") == "file:img/head_advent.png", "a derelict MEC is ADVENT's");
    Check(head("sectoidm1") == "file:img/head_alien.png", "alien head");
    Check(head("chosenassassin") == "file:img/head_chosen.png", "Chosen head");
    Check(head("thelost") == "file:img/head_lost.png", "Lost head");
    Check(head("advturretm1") == "file:img/head_turret.png", "a turret before ADVENT");
    Check(head("civilian") == "file:img/head_civilian.png", "civilian head");
    Check(head("vipcivilian") == "file:img/head_vip.png", "a VIP before a civilian");
    Check(head("mystery") == "file:img/head_generic.png", "anything else");

    Check(Reader::Plain("<font color='#ff0000'>Fire</font>  at\n<br/>a target") == "Fire at a target", "markup and spaces");
    Check(Reader::Plain("  lead") == "lead", "leading space");
    Check(Reader::Plain("<Ability:Damage/>").empty(), "a tag alone");
}

void Bar() {
    // with the game's count (m_nActiveAbilities 5): the first five as the game draws them, greyed ones too
    Check(Reader::OnBar(1, 5, false, 3, false), "a greyed Overwatch stays on the bar");
    Check(Reader::OnBar(4, 5, false, 5, false), "a greyed grenade stays on the bar");
    Check(!Reader::OnBar(5, 5, true, 0, false), "past the count: not on the page");
    Check(Reader::OnBar(5, 5, true, 0, true), "Call Skyranger past the count while it can be called");
    Check(!Reader::OnBar(5, 5, false, 0, true), "Call Skyranger once the zone is down");
    // without the count: the hide-when-unavailable behaviors (2, 3, 5) only when usable
    Check(!Reader::OnBar(1, 0, false, 3, false), "no count: an unavailable hide-if behavior is left out");
    Check(Reader::OnBar(1, 0, true, 3, false), "no count: shown when usable");
    Check(Reader::OnBar(1, 0, false, 1, false), "no count: an always-shown behavior stays");
}

void Targets() {
    const auto takes = [](int damage, int shield, int armor, int s, int h) {
        const Reader::Lost l = Reader::Loss(damage, shield, armor);
        return l.shield == s && l.health == h;
    };
    Check(takes(4, 3, 2, 3, 0), "the shield first, then the armor stops the rest");
    Check(takes(5, 3, 2, 3, 0), "damage equal to shield and armor: no health");
    Check(takes(6, 3, 2, 3, 1), "one past shield and armor: one health");
    Check(takes(2, 3, 0, 2, 0), "a shield bigger than the hit");
    Check(takes(5, 0, 2, 0, 3), "armor alone");
    Check(takes(4, 0, -996, 0, 4), "armor pierced: all of it is health");
    Check(takes(0, 3, 2, 0, 0), "no damage");

    const auto rows = [](int health, int armor, int size, int first, int second) {
        const Reader::PipRows r = Reader::RowPips(health, armor);
        return r.size == size && r.first == first && r.second == second;
    };
    Check(rows(6, 2, 0, 6, 0), "health and armor in one row");
    Check(rows(10, 0, 0, 10, 0), "ten in one row");
    Check(rows(13, 0, 1, 7, 6), "thirteen in two even rows");
    Check(rows(20, 3, 2, 10, 10), "twenty and armor: the small pips");
    bool fits = true;
    for (int health = 0; health <= 30; ++health)
        for (int armor = 0; armor <= 6; ++armor) {
            const Reader::PipRows r = Reader::RowPips(health, armor);
            const int per = r.size == 2 ? 15 : 10, pitch = r.size == 2 ? 13 : 20;
            const int width = r.size == 0 ? (health + armor) * pitch : r.first * pitch + armor * 13;
            fits = fits && width <= 200 && r.second <= per && r.first >= 0 && r.first + r.second <= health;
        }
    Check(fits, "every row stays inside its 200 px");

    const auto icon = [](const char* kind, const char* want) { return std::strcmp(Reader::SecondaryIcon(kind), want) == 0; };
    Check(icon("sword_cv sword", "sword"), "a sword");
    Check(icon("alienhunteraxe_cv sword", "axe"), "an axe before a sword");
    Check(icon("grenadelauncher_cv grenade_launcher", "launcher"), "a grenade launcher");
    Check(icon("sparkbit_cv sparkbit", "gremlin") && icon("gremlin_mg gremlin", "gremlin"), "a GREMLIN and a BIT");
    Check(icon("wristblade_cv wristblade", "ripjack") && icon("reaper_claymore claymore", "claymore"), "ripjack and claymore");
    Check(icon("pistol_cv pistol", "secondary") && icon("sidearm_cv sidearm", "secondary"), "pistols and anything else");
}

// A host with no game memory: every read fails, so a tick that tried to read the game would find nothing
s64 aux_answer = 0;
std::map<std::string, s64> published;
s64 GetI64(void*, const char* name, s64 fallback) {
    return std::strcmp(name, "__aux_present") == 0 ? aux_answer : fallback;
}
EdenDsmodBool NoMap(void*, uint64_t, uint64_t) { return 0; }
EdenDsmodBool NoRead(void*, uint64_t, void*, size_t) { return 0; }
void PubI64(void*, const char* name, int64_t v) { published[name] = v; }
void PubText(void*, const char*, const char*) {}

void Hidden() {
    EdenDsmodHostApi h{};
    h.is_mapped = &NoMap;
    h.read_memory = &NoRead;
    h.publish_i64 = &PubI64;
    h.publish_text = &PubText;
    h.get_i64 = &GetI64;
    Reader r;
    r.st.active = true;   // a tap was being steered
    r.steer_request = 101;
    r.et_armed = Reader::ArmTicks;
    aux_answer = 0;
    Tick(&r, &h);
    Check(!r.aux, "__aux_present 0: the screen is gone");
    Check(!r.st.active && r.steer_request == 0 && r.et_armed == 0, "screen gone: no steering, no tap waiting");
    Check(published.count("steer_active") && published["steer_active"] == 0, "screen gone: steer_active published 0");
    Check(r.calls == 0, "screen gone: no state reads");
    aux_answer = 1;
    Sample(&r, &h);
    Check(r.aux, "__aux_present 1: the screen is there");
    h.get_i64 = nullptr;   // a host older than the query
    Sample(&r, &h);
    Check(r.aux, "a host that cannot say counts as present");
}

}  // namespace

int main() {
    FontTable();
    Names();
    Bar();
    Targets();
    Hidden();
    if (failures) { std::cerr << failures << " failed\n"; return 1; }
    std::cout << "dsmod-xcom2: all checks pass\n";
    return 0;
}
