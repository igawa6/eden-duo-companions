// SPDX-FileCopyrightText: Copyright 2026 montotech
// SPDX-License-Identifier: GPL-3.0-or-later

// XCOM 2 / War of the Chosen dual-screen module: the tactical state, read from the game's own UE3 reflection, and the
// immersive mode that hides chosen parts of the top-screen HUD.
//
// Reading: the same walk as the desktop memory probe used to find it, run in the game's process:
//   GEngine (main + build offset) -> XComEngine.GameStateHistory -> History[] frames -> GameStates[] -> newest copy per ObjectID
// Every game-state and UI field is resolved by name through the class's reflection (UStruct Children / SuperField, UProperty
// Offset), so only the engine layout below is per build.
//
// Writing (immersive mode only): the HUD is Scaleform. Each HUD element is a GFx display object whose flag word at +0xe8 holds
// the visible bit (bit 0). For each element the player chose to hide, the module clears that bit (and keeps it cleared, as the
// game shows elements again on its own), and puts back what the game wants when the element is released: the UI panel's own
// bIsVisible where the element has one, else the bit as it was when it was taken. Only that one bit of the chosen elements is
// ever written, and only after the object is checked to still be that element (its name and its parent). Found live on the
// Thor, 2026-12-15.
//
// Published (the snapshot is rebuilt every tick, so everything is published on every call): see Publish().
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "core/mods/dsmod_module_extensions.h"
#include "xcom2_font_adv.h"

using namespace dsmod_sdk::int_types;

#ifndef XCOM_TITLE_ID
#error "build with -DXCOM_TITLE_ID=0x0100D0B00FB74001 (XCOM 2) or 0x0100D0B00FB74002 (War of the Chosen)"
#endif

namespace {

struct Build {
    const char* build;   // the main module's build id, first 16 hex digits
    const char* title;
    u64 names, engine;   // FName::Names, GEngine (main offsets)
    u64 objects;         // GObjObjects (main offset): templates by name (the Chosen's traits, covert action risks)
    u64 prop_offset, bool_mask;   // UProperty::Offset, UBoolProperty::BitMask
};
// Found live on the Thor, 2026-12-15. Only the build of this module's title is accepted.
constexpr Build Builds[] = {
#if XCOM_TITLE_ID == 0x0100D0B00FB74001
    {"D76A84B068F61C70", "XCOM 2 1.0.3", 0x2435ab8, 0x2528a40, 0x2435b10, 0x7c, 0x98},
#else
    {"2AA620F5ACDA9754", "War of the Chosen 1.0.3", 0x2a25ae8, 0x2b302d8, 0x2a25b40, 0x84, 0xa0},
#endif
};
constexpr u64 O_NAME = 0x48, O_CLASS = 0x50, F_NEXT = 0x60, S_SUPER = 0x68, S_CHILDREN = 0x70, P_DIM = 0x68, P_SIZE = 0x6c;
// Scaleform display objects (the same library in both programs; checked in War of the Chosen)
constexpr u64 GFX_ROOT_A = 0x40, GFX_ROOT_B = 0x50;   // pMovie -> +0x40 -> +0x50 = _level0
constexpr u64 DO_PARENT = 0x30, DO_NAME = 0xd0, DO_FLAGS = 0xe8, DO_KIDS = 0x128, DO_NKIDS = 0x130;
// The color transform just before the matrix, a (multiply, add) pair per channel: the alpha multiply at +0x50 (read live 2026-12-17:
// 1.0 on the HUD's panels, 0.80 on the translucent concealment banner)
constexpr u64 DO_ALPHA = 0x50;
constexpr float ParkY = -30000.0f;   // twips: 1500 px above the top, where a parked HUD element sits
constexpr u64 DO_TY = 0x58 + 5 * 4;   // the display object's 2x3 matrix (sx, shx, tx; shy, sy, ty) at +0x58: ty, in twips
constexpr size_t MaxHqObjectives = 3;   // make_package.py HQ_OB_ROWS
constexpr int MaxSquad = 12, MaxEnemies = 24, MaxAbilities = 16, MaxObjectives = 3, MaxRoster = 48, MaxProjects = 16, MaxDark = 12;   // events and dark events scroll on the Avenger page (montotech, 1.0.1)

// Text measured as the bottom screen's runtime does it (Canvas::MeasureText, LayoutLines: greedy by words, a word wider than a
// line broken by characters), with the companion font's advances: the objective rows move down when one above wraps
inline int TextPx(const std::string& t, int scale) {
    const float wanted = float(scale) * 5.0f, ratio = wanted / float(FontLineHeight);
    float pen = 0;
    for (size_t i = 0; i < t.size();) {
        const unsigned char c = (unsigned char)t[i];
        unsigned cp = c;
        size_t len = 1;
        if (c >= 0xF0) { cp = c & 7; len = 4; } else if (c >= 0xE0) { cp = c & 15; len = 3; } else if (c >= 0xC0) { cp = c & 31; len = 2; }
        for (size_t k = 1; k < len && i + k < t.size(); ++k) cp = cp << 6 | ((unsigned char)t[i + k] & 63);
        i += len;
        if (cp == '\n') continue;
        pen += cp >= unsigned(FontFirst) && cp < unsigned(FontFirst + FontCount) ? float(FontAdvance[cp - FontFirst]) * ratio : wanted * 0.5f;
    }
    return int(pen);
}
inline int TextLines(const std::string& t, int scale, int wrap) {
    int lines = 0;
    std::string cur;
    bool has = false;
    size_t p = 0;
    while (true) {
        const size_t sp = t.find(' ', p);
        const std::string word = t.substr(p, sp == std::string::npos ? std::string::npos : sp - p);
        if (has) {
            const std::string cand = cur + ' ' + word;
            if (TextPx(cand, scale) > wrap) { ++lines; cur.clear(); has = false; continue; }
            cur = cand;
        } else if (TextPx(word, scale) <= wrap) {
            cur = word;
            has = true;
        } else {   // by character
            std::string piece;
            for (char ch : word) {
                if (!piece.empty() && TextPx(piece + ch, scale) > wrap) { ++lines; piece = ch; }
                else piece += ch;
            }
            cur = piece;
            has = true;
        }
        if (sp == std::string::npos) break;
        p = sp + 1;
    }
    return lines + 1;
}
constexpr int ObjWrap = 434, ObjScale = 4, ObjLinesRoom = 4;   // make_package.py objective_page: wrap, text scale, lines the box holds
constexpr int RefreshEvery = 8;   // module calls between state reads (the host calls at 60 Hz: ~7.5 reads a second)
enum Stat { StatHP = 2, StatOffense = 3, StatDefense = 4, StatMobility = 5, StatWill = 6, StatHacking = 7, StatDodge = 12,
            StatArmor = 14, StatPsi = 16, StatCrit = 20, StatShield = 26 };   // ECharStatType, read live on War of the Chosen 2026-12-15 (XCOM 2 assumed the same)
// The objective page's map: positions are published on a 0..MapSpan square (make_package.py scales it to the board), turned
// so that up on the board is the way the game's overhead camera looks
constexpr int MapSpan = 1000, MapPad = 70, MaxMarks = 3;
constexpr double TileUnits = 96.0;   // one floor tile in world units (checked live: unit pawn x = tile x * 96 + a per-map origin)

// The package font's advances (DecodeFont keeps them), to tell whether an ability's name fits under its tile at the bar's text size
struct FontWidths {
    u32 line_height = 0, first = 32;
    std::vector<u16> advance;
    // the width at text_scale `scale`, as the runtime measures it (mod_ui_text.cpp, MeasureText); without the font, ~0.68 em a letter
    double Measure(const std::string& t, int scale) const {
        const double cap = scale * 5.0;
        double w = 0;
        for (unsigned char c : t)
            w += line_height && c >= first && c - first < advance.size() ? advance[c - first] * cap / line_height : cap * 0.68;
        return w;
    }
    // whether `t` wraps into at most `lines` lines of `width` without breaking a word
    bool Fits(const std::string& t, int scale, double width, int lines) const {
        int used = 1;
        std::string line, word;
        for (size_t k = 0; k <= t.size(); ++k) {
            if (k < t.size() && t[k] != ' ') { word += t[k]; continue; }
            if (word.empty()) continue;
            if (Measure(word, scale) > width) return false;
            const std::string cand = line.empty() ? word : line + " " + word;
            if (Measure(cand, scale) <= width) line = cand;
            else { ++used; line = word; }
            word.clear();
        }
        return used <= lines;
    }
};
FontWidths g_font;
constexpr double ShotHelpWidth = 632 - 70;   // make_package.py shot_panel: the help text's wrap width on the narrower right panel
constexpr double ShotNameWidth = 632 - 120 - 140;   // make_package.py shot_panel: the name plate label on the narrower right panel
constexpr double AbilityNameWidth = 126;   // make_package.py: the ability name's wrap width (min(SLOTS) - 2)

struct Prop {
    u64 offset = 0, field = 0;
    u32 dim = 0, size = 0;
    bool ok = false;
};

std::string Lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return s;
}
std::string Upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
    return s;
}

struct GearRow { std::string slot, name, note, icon; };
struct Unit {
    s32 id = 0;
    std::string name, cls, tag, item, weapon, weapon_damage, emblem, head;
    int hp = 0, hp_max = 0, ammo = -1, clip = 0, actions = 0, rank = 0;
    s32 weapon_id = 0;   // the primary weapon's item (its ammo is the one the game's ammo bar shows)
    int aim = 0, mobility = 0, will = 0, will_max = 0, defense = 0, hack = 0, dodge = 0, armor = 0, psi = 0, crit = 0, shield = 0;
    int will_state = -1;   // the Will bar's colour: 0 ready, 1 tired, 2 shaken; -1 no bar (XCOM 2, a unit without Will)
    bool chosen = false;   // a Chosen (War of the Chosen): its row in ENEMIES opens its profile
    bool lost = false;     // one of the Lost (TheLost*): its head in the game's Lost green
    int cover = -1;   // 0 none, 1 low, 2 high (XGUnit.m_eCoverState); -1 not known
    std::vector<GearRow> gear;
    int tx = 0, ty = 0, tz = 0;
    bool has_evac = false;   // the Evac ability is one of its own
    int tag_color = 0;   // 0 cyan, 1 gold, 2 red
    bool concealed = false, dead = false;
    int extra = 0;   // abilities it can still use with no action points left (Evac in the zone): the game's own cache, see FreeActions
};
struct Ability {
    std::string name, icon, help, damage, hotkey;
    u64 tmpl = 0, weapon = 0;   // its X2AbilityTemplate and its source weapon's item template: the damage again for an aimed target
    int heal = 0;   // the health it gives a squadmate (AbilityHeal: a medikit, the GREMLIN's Medical Protocol); 0 none
    int ammo_pierce = 0;        // the armor its weapon's loaded ammo ignores (AP Rounds 5, Stiletto Rounds 4: AmmoPierce)
    int cooldown = 0, charges = -1;
    int ammo_cost = 0;   // rounds it takes from ammo_item (X2AbilityCost_Ammo that is not free; 999: all of them)
    s32 ammo_item = 0;
    int tint = 1;   // the icon's colour on the game's bar (Tint): 1 normal, 2 perk, 3 objective / commander, 4 psionic, 5 debuff
    int bar = 0;   // its place on the game's bar (m_arrAbilities index, what m_iCurrentIndex counts)
    bool ready = false;
    bool rs = false;   // not on the game's bar: its own button, pressed with the right stick (Call Skyranger, PlaceEvacZone)
};
struct Trait { std::string name, text; };
// A Chosen's profile (make_package.py chosen_page, montotech 1.0.0): its unit on the map and its XComGameState_AdventChosen
struct ChosenCard {
    bool on = false;
    s32 id = 0;
    std::string name, sub, know, status, note;
    int hp = 0, hp_max = 0, armor = 0, shield = 0;
    std::vector<Trait> weak, strong;   // revealed, then one row for the ones not revealed yet
    int weak_known = 0, strong_known = 0, weak_unknown = 0, strong_unknown = 0;
};
struct Objective {
    std::string text;
    int state = 0;   // 0 open, 1 done, 2 failed
    bool header = false;   // the Avenger's list: a heading line (ShowHeader), the others under it with a checkbox
    // a counter row (the game's "CounterLabel" entry, drawn as icons and numbers: a rescue's civilians rescued of the
    // minimum, still waiting, killed; read live 2026-12-21): have of min, available, lost; civ when its pictures are civilians'
    bool counter = false, civ = false;
    int have = 0, min = -1, avail = 0, lost = 0;
};

// The HUD elements the player can hide, by group. Group g is hidden when (base ^ @flag:sw_<g> ^ ref bit g) is 1, where
// @flag:hud_preset holds ref (bits 0-15, the switches as they were when a preset button was tapped) and base (bit 16: the
// preset was "hide all"). The preset buttons store the published preset_hide_all / preset_show_all, so one tap resets every
// switch while each switch stays a plain toggle, and all of it is kept by the runtime's persisted flags. A path is the child names below theInterfaceMgr: the first is a screen
// ("UITacticalHUD" matches UITacticalHUD_<n>), the rest are exact.
// c: a third level, exact or <name>_<digits>. A b of "@<prop>" is the child named by the Geoscape screen's (StrategyMap2D) panel
// <prop>, its MCPath's last part: a UIPanel_<n> whose number changes from run to run
struct HudPath { const char* screen; const char* a; const char* b; const char* c = nullptr; };
struct HudGroup { const char* flag; HudPath paths[8]; };
constexpr HudGroup Groups[] = {
#if XCOM_TITLE_ID == 0x0100D0B00FB74001
    // XCOM 2 (read live 2026-12-16): the bar shown is abilityContainer (AbilityContainerMC is there too, hidden), the heads row is
    // enemyTargets, and there is no EndTurn button; War of the Chosen's names are kept as well
    {"abilities", {{"UITacticalHUD", "theTacticalHUD", "abilityContainer"}, {"UITacticalHUD", "theTacticalHUD", "AbilityContainerMC"}}},
#else
    {"abilities", {{"UITacticalHUD", "theTacticalHUD", "AbilityContainerMC"}}},
#endif
    {"soldier", {{"UITacticalHUD", "theTacticalHUD", "soldierInfo"}, {"UITacticalHUD", "theTacticalHUD", "perkContainer"}}},
    {"weapon", {{"UITacticalHUD", "theTacticalHUD", "inventoryMC"}}},
    {"objectives", {{"UITacticalHUD", "theTacticalHUD", "UIObjectiveList"}}},   // UIObjectiveList_<n>: _1 in XCOM 2, _0 in War of the Chosen
    {"timer", {{"UISpecialMissionHUD", "theSpecialMissionHUD", nullptr}}},
    {"flags", {{"UIUnitFlagManager", "theUnitFlagManager", nullptr}}},
#if XCOM_TITLE_ID == 0x0100D0B00FB74001
    {"enemies", {{"UITacticalHUD", "theTacticalHUD", "enemyTargets"}, {"UITacticalHUD", "theTacticalHUD", "EnemyTargetsMC"},
                 {"UITacticalHUD", "theTacticalHUD", "EnemyTargetsPreviewMC"}}},
#else
    {"enemies", {{"UITacticalHUD", "theTacticalHUD", "EnemyTargetsMC"}, {"UITacticalHUD", "theTacticalHUD", "EnemyTargetsPreviewMC"}}},
#endif
    {"concealment", {{"UITacticalHUD", "theTacticalHUD", "concealmentHUD"}, {"UITacticalHUD", "theTacticalHUD", "squadConcealmentHUD"}}},
    {"buttons", {{"UITacticalHUD", "theTacticalHUD", "CharInfo"}, {"UITacticalHUD", "theTacticalHUD", "EndTurn"},
                      {"UITacticalHUD", "theTacticalHUD", "SkyrangerButton"}}},
    {"shot", {{"UITacticalHUD", "theTacticalHUD", "shotHUD"}, {"UITacticalHUD", "theTacticalHUD", "shotWingsMC"}}},
    // the talking head on the right while someone speaks (Bradford, a Chosen's taunt): UINarrativeCommLink_<n>.theCommLink, the
    // same screen in a mission and on the Avenger (read live on the Avenger, 1.0.2). Last of its set: the presets' bits keep their places
    {"comms", {{"UINarrativeCommLink", "theCommLink", nullptr}}},
#if XCOM_TITLE_ID == 0x0100D0B00FB74002
    // the SITREP box on the left (read live, 1.0.3): War of the Chosen only. After "comms", the presets' bits keep their places
    {"sitrep", {{"UITacticalHUD", "theTacticalHUD", "SitRepInfoPanel"}}},
#endif
    // the Avenger's HUD (0.4.9; read live on the Avenger): UIAvengerHUD_<n>.theScreen, each child exact or <name>_<digits>
    {"av_resources", {{"UIAvengerHUD", "theScreen", "ResourceContainer"}}},
    // the clock and the events below it are one UIEventQueue, split by its children (montotech, 1.0.0: a switch each; read live):
    // the clock is its backing, the date and the digits, the events its list and EXPAND
    {"av_clock", {{"UIAvengerHUD", "theScreen", "UIEventQueue", "bg"}, {"UIAvengerHUD", "theScreen", "UIEventQueue", "theDate"},
                  {"UIAvengerHUD", "theScreen", "UIEventQueue", "suffixField"}, {"UIAvengerHUD", "theScreen", "UIEventQueue", "hour0"},
                  {"UIAvengerHUD", "theScreen", "UIEventQueue", "hour1"}, {"UIAvengerHUD", "theScreen", "UIEventQueue", "min0"},
                  {"UIAvengerHUD", "theScreen", "UIEventQueue", "min1"}, {"UIAvengerHUD", "theScreen", "UIEventQueue", "colon"}}},
    {"av_objectives", {{"UIAvengerHUD", "theScreen", "UIObjectiveList"}}},
    {"av_todo", {{"UIAvengerHUD", "theScreen", "ToDoWidget"}}},
    {"av_tabs", {{"UIAvengerHUD", "theScreen", "UIAvengerShortcuts"}}},
    {"av_buttons", {{"UIAvengerHUD", "theScreen", "helpBarMC"}}},
    // the Avatar Project's meter at the Geoscape's top and the countdown that takes its place when it fills (read live, 1.0.0)
    {"av_avatar", {{"UIStrategyMap", "theScreen", "UIStrategyMap_HUD", "doomMeter"}, {"UIStrategyMap", "theScreen", "UIStrategyMap_HUD", "doomCounter"},
                   {"UIStrategyMap", "theScreen", "@DarkEventsContainer"}}},   // the DARK EVENTS button under the meter (montotech, 1.0.0)
    {"av_events", {{"UIAvengerHUD", "theScreen", "UIEventQueue", "UIList"}, {"UIAvengerHUD", "theScreen", "UIEventQueue", "ExpandButtonMC"}}},
    {"av_comms", {{"UINarrativeCommLink", "theCommLink", nullptr}}},   // the talking head, as "comms" in a mission (montotech, 1.0.2)
};
constexpr int NumGroups = int(sizeof(Groups) / sizeof(Groups[0]));
// Two sets with their own presets and switches: the mission's HUD (groups 0..TacGroups-1, @flag:hud_preset) and the Avenger's
// (the rest, @flag:hqhud_preset). A set's preset bits count from its first group
#if XCOM_TITLE_ID == 0x0100D0B00FB74002
constexpr int TacGroups = 12;   // with the SITREP
#else
constexpr int TacGroups = 11;
#endif
constexpr int SetFirst[3] = {0, TacGroups, NumGroups};
constexpr const char* SetFlag[2] = {"hud_preset", "hqhud_preset"};
constexpr const char* SetPub[2] = {"hud_", "hqhud_"};        // hud_hidden, hud_short, ... / hqhud_hidden, ...
constexpr const char* SetPresetPub[2] = {"preset_", "hqpreset_"};
constexpr s64 SetAll(int k) { return (s64(1) << (SetFirst[k + 1] - SetFirst[k])) - 1; }   // every group of set k
static_assert(NumGroups - TacGroups <= 16 && TacGroups <= 16, "a set's switches take bits 0-15 of its preset flag");

struct Held {   // a HUD element whose visible bit the module took
    u64 parent = 0;
    std::string name;
    u64 panel = 0;          // the UI panel that drives it (its bIsVisible is the game's wish), or 0
    bool was_visible = false;
    bool seen = false;      // found again on this pass
    bool seen_once = false; // hidden at least once already
    float alpha = 1;        // its alpha multiply when taken (set to 0 while held, given back on release)
    struct Kid { u64 o; bool vis; float alpha; };
    std::vector<Kid> kids;  // its children, hidden too (the shot HUD), with their visibility and alpha when taken
    bool shot = false;      // the shot HUD: shown again only while the game is aiming
    bool parked = false;    // moved off the screen as well (park): its y when taken, given back on release
    float ty = 0;
    bool told_again = false;   // "shown again by the game" logged once
    int missing = 0;           // passes in a row it was not in the live tree
};

struct Reader {
    const EdenDsmodHostApi* host = nullptr;
    const Build* b = nullptr;
    u64 base = 0;
    std::unordered_map<s32, std::string> names;
    std::unordered_map<u64, std::string> class_names;   // class object -> its name
    std::unordered_map<u64, std::unordered_map<std::string, Prop>> props;   // class/struct object -> lower-cased name -> property

    // incremental history walk
    u64 history = 0;
    u64 frames_data = 0;            // History's array when last read: moved = start over
    int refreshes = 0;
    std::vector<u64> frames_seen;   // frame pointers already folded into `current`
    std::unordered_map<s32, u64> current;   // ObjectID -> newest state object
    // a unit's last few states with their frames' HistoryIndex, oldest first: Build_ shows each unit as its health bar on the top screen
    // does (UIUnitFlag.VisualizedHistoryIndex), not as committed (montotech, 1.0.0: a grenade's kill and damage showed as its animation began)
    std::unordered_map<s32, std::vector<std::pair<s32, u64>>> unit_copies;
    // the state objects Build_ looks at, by kind, kept while walking (state objects never change class): Build_ then reads
    // none of the thousands of other objects on every refresh
    enum Kind : u8 { KOther, KUnit, KGroup, KBattle, KTimer, KObjectives, KPlayer, KArrow,
                     KHQ, KAlien, KTime, KCampaign, KMission, KFaction, KChosen, KRegion, KCovert, KResHQ, KGoal, KEvac };   // the K* after KArrow: the Avenger (strategy)
    std::unordered_map<s32, std::pair<u64, Kind>> kept;

    // Guest reads go through a cache of 512-byte lines, emptied every tick and on every write: one host call per line touched
    // instead of one per field (each host read takes a fault guard, a lock and two mapping checks; field-by-field reads were
    // ~5% of a core on the Thor). Guest mappings are page-sized, so a line is wholly readable or not at all
    static constexpr u64 Line = 512;
    std::unordered_map<u64, u32> lines;   // line address -> slot in line_data, or NoLine when unreadable
    static constexpr u32 NoLine = ~0u;
    std::vector<u8> line_data;
    u32 line_used = 0;
    void NewTick() { lines.clear(); line_used = 0; }
    const u8* LineAt(u64 la) {
        auto [it, fresh] = lines.try_emplace(la, NoLine);
        if (!fresh) return it->second == NoLine ? nullptr : line_data.data() + u64(it->second) * Line;
        if (line_data.size() < u64(line_used + 1) * Line) line_data.resize(std::max<u64>(2 * line_data.size(), 256 * Line));
        u8* dst = line_data.data() + u64(line_used) * Line;
        if (!host->read_memory(host->userdata, la, dst, Line)) return nullptr;
        it->second = line_used++;
        return dst;
    }
    bool Read(u64 at, void* out, size_t n) {
        if (at < 0x1000 || n == 0 || at > ~u64(0) - n) return false;
        if (n > 4 * Line) return host->read_memory(host->userdata, at, out, n);   // big blocks: one call, no copy into the cache
        u8* o = static_cast<u8*>(out);
        for (u64 a = at, end = at + n; a < end;) {
            const u64 la = a & ~(Line - 1);
            const u8* l = LineAt(la);
            if (!l) return false;
            const u64 take = std::min(end, la + Line) - a;
            std::memcpy(o, l + (a - la), take);
            o += take;
            a += take;
        }
        return true;
    }
    bool Write(u64 at, const void* in, size_t n) {
        const bool ok = host->write_memory(host->userdata, at, in, n);
        for (u64 la = at & ~(Line - 1); la < at + n; la += Line) lines.erase(la);
        return ok;
    }

    int calls = 0;
    std::string diag, hud_diag;

    // ---- the Avenger (strategy): read from the same game-state history as a mission (XComGameState_HeadquartersXCom and friends)
    struct Proj { std::string kind, name; s32 focus = 0; int hours = -1; };   // hours -1: paused or not known
    struct Crew { std::string name, cls, emblem, status; int rank = 0, tone = 0, hours = -1; };   // hours: till healed / done, -1 none   // tone 0 ready, 1 busy, 2 hurt, 3 away
    struct Fac { std::string name, tmpl, staff_text, built, status; int staff = 0, slots = 0, power = 0; };   // staff_text, built, status: the Avenger Report's columns
    struct Goal { std::string title, desc; std::vector<std::pair<std::string, std::string>> subs; };   // the command room's Objectives: a main objective, its sub objectives (title, text)
    struct Site { std::string kind, name, region, icon; int hours = -1; };
    struct Strat {
        bool ok = false;
        std::string date, time;      // local to where the Avenger is, as the game's clock shows it
        int supplies = 0, intel = 0, alloys = 0, elerium = 0, cores = 0, engineers = 0, scientists = 0;
        int power_made = 0, power_used = 0, income = 0, contacts = 0;
        std::vector<std::string> techs_done;   // research completed, the latest first
        int techs_count = 0;
        std::vector<Fac> facilities;           // built, in the game's order
        std::vector<Site> missions;            // on the Geoscape now
        std::vector<Proj> covert;              // covert actions under way (hours) or on offer (hours -1)
        Proj research;               // kind empty: nothing being researched
        std::vector<Proj> projects;  // everything else under way (builds, infirmary, training, the proving ground ...)
        std::vector<Crew> roster;    // the soldiers, in the game's crew order
        int doom = 0, doom_max = 12;
        bool doom_seen = false;   // the game has shown its Avatar Project meter (AlienHQ.bHasSeenDoomMeter)
        std::vector<Proj> dark;      // the active dark events
        std::vector<Goal> goals;     // the main objectives under way (XCOM 2's Command page)
        std::vector<std::pair<std::string, int>> factions, chosen;   // met only: influence 0-2 / knowledge level
        std::vector<std::string> faction_orders;   // per met faction: its resistance orders, "EMPTY SLOT" for an open one
        std::vector<std::string> chosen_strong, chosen_weak, chosen_info;   // per met Chosen
        bool cv_on = false;                        // a covert action under way: its soldiers, reward and risks
        std::string cv_name, cv_staff, cv_reward, cv_risks;
        int cv_hours = -1;
    };

    struct State {
        bool in_mission = false, squad_concealed = false;
        std::string rules;      // the tactical rules' state (X2TacticalGameRuleset), for the load log
        bool hud_up = false, load_movie = false;   // the tactical HUD's bIsVisible; XComEngine.bStartedLoadMapMovie
        bool keep_shown = false;   // not a mission page to show yet, but the same mission as the one on screen: keep that one
        bool aar = false;   // the After Action Report is open (UIAfterAction on the strategy screen stack)
        int result = 0;   // the mission's end (its summary, the After Action Report): 1 won, 2 failed or aborted
        std::vector<Unit> squad, enemies;
        int enemies_dead = 0, enemies_unseen = 0, enemies_seen = 0;   // seen: all in sight, rows or not
        std::string op_name, op_place;
        std::vector<std::string> hl_abilities;   // XComGameState_BattleData.HighlightedObjectiveAbilities, lower case: drawn green
        int turn = 0, timer = -1;
        std::string timer_cap = "TURNS LEFT";
        int timer_tone = 0;   // the page's colour for it: 0 gold, 1 green, 2 red, 3 orange (make_package.py TIMER_TONES)   // what the game's counter counts (DisplayMsgSubtitle): SOLDIERS LEFT on an extraction
        int outcome = 0;      // the battle data's result, whenever there is one (1 won, 2 failed): see Settle
        bool hq_side = false;   // the Avenger's controller (XComHeadquartersController)
        bool hq_control = false;   // ... and the player is on the base or the Geoscape (that screen has the focus)
        std::vector<Objective> objectives;
        std::vector<Objective> hq_objectives;   // the Avenger's objective list (the entries kept out of missions: HideInTactical)
        std::vector<Ability> abilities;
        // the units the selected soldier's abilities can take now (every bar entry's AvailableTargets: a shot, a pistol, a sword,
        // squadsight); an enemy in none of them is dimmed on the page (montotech, 1.0.0: which ones can I shoot?). Grenades and
        // Overwatch list no enemy (read live: a grenade none, Overwatch the soldier itself). reach_known: the bar was read
        std::vector<s32> reach;
        bool reach_known = false;
        int bar_len = 0;   // the game's own bar: how many slots m_iCurrentIndex steps over (wraps at), shown on the bar or not
        s32 active = 0;   // the unit the game has selected
        std::vector<std::pair<double, double>> marks;   // the objective markers (the game's blue arrows), in tiles
        double yaw = 48.5;   // the overhead camera's yaw, degrees (X2Camera_FollowCursor.CurrentRotation)
        Strat hq;            // the Avenger, outside a mission
        ChosenCard chosen;   // the Chosen on this mission's map (War of the Chosen): its profile page
    };
    State now, shown;
    // What the page shows: the last reading taken as true. A save load builds a short-lived history with units and no players, which
    // read as a mission for ~100 ms (the squad page flashed while loading); and one bad reading mid-mission must not blank the page.
    // So the page goes to the mission after Debounce steady readings in a row (~1 s) and back to standby after as many without one
    static constexpr int Debounce = 8;
    int good = 0, bad = 0, hq_good = 0, hq_bad = 0;
    s32 picked = 0, picked_when_active = 0;   // a soldier tapped on the bottom screen, until the game selects another

    // immersive mode
    std::vector<u64> evac_zones;   // XComGameState_EvacZone in play (Build_), for FreeActions
    std::unordered_map<u64, Held> held;   // display object -> what was taken
    bool can_write = false;
    // The second screen is there (the host's __aux_present; an older host that cannot say counts as there). Without it nothing
    // hides the HUD: the SDK rule, so a companion closed, ejected or switched off leaves the game its own HUD
    bool aux = true;
    double world_x = 0, world_y = 0;   // world position of tile 0, 0 (kept between readings)
    bool world_ok = false;

    // the last mission's end, held through the load to the Avenger (the reads between have no game to read): 1 won, 2 failed
    int last_result = 0;
    bool aar_seen = false;   // the After Action Report of last_result has been open
    int result_hq_reads = 0;
    int control_reads = 0;      // reads in a row with the player in control of the base while the card is up
    static constexpr int ControlReads = 24;   // ~3 s
    std::string last_op;
    bool mission_on = false;    // a mission's page has been on screen since its end was last seen (Settle)
    int mission_wait = 0;       // reads on the Avenger's side since, looking for its battle data
    std::string mission_op;     // its operation's name

    // A load empties the game's history and fills it again over several reads, and the tactical HUD can be up before the units
    // are: the bottom screen showed the half-loaded state, wrong action points, cover and abilities (montotech, 0.4.34). After a reset
    // the mission page waits until a reading has stayed the same for LoadStable reads (~1 s) with every standing squad member's
    // cover known (its visualizer is up), or LoadStable reads in a row after LoadGiveUp (~10 s) whatever the cover says
    bool loading = true;
    int load_reads = 0, load_stable = 0;
    std::string load_sig;
    static constexpr int LoadStable = 8, LoadGiveUp = 75;
    std::string Signature(const State& st) {
        std::string sg = std::to_string(st.active) + "|" + std::to_string(st.abilities.size()) + "|" + std::to_string(st.turn);
        for (const Unit& u : st.squad)
            sg += "|" + std::to_string(u.id) + "," + std::to_string(u.actions) + "," + std::to_string(u.cover) + "," + std::to_string(u.hp) +
                  "," + std::to_string(u.extra) + "," + std::to_string(u.tx) + "," + std::to_string(u.ty) + "," + u.tag;
        return sg;
    }
    int keep_reads = 0;
    static constexpr int KeepMax = 150;
    static bool SameSquad(const State& a, const State& b) {   // the same mission: the same squad members, in order
        if (!b.in_mission || a.squad.empty() || a.squad.size() != b.squad.size()) return false;
        for (size_t k = 0; k < a.squad.size(); ++k)
            if (a.squad[k].id != b.squad[k].id) return false;
        return true;
    }
    void LoadLog(const char* what) {   // each read held after a load (a few dozen lines a load), to see what the game does there
        if (!host || !host->log) return;
        int ap = 0, cov = 0;
        for (const Unit& u : now.squad) { ap += u.actions; cov += u.cover; }
        char line[240];
        std::snprintf(line, sizeof line, "xcom load: read %d %s, rules %s, hud %d, movie %d, squad %d (ap %d, cover sum %d), active %d, stable %d",
                      load_reads, what, now.rules.c_str(), int(now.hud_up), int(now.load_movie), int(now.squad.size()), ap, cov, now.active, load_stable);
        host->log(host->userdata, 2, line);
    }
    void HoldWhileLoading() {
        if (!loading) return;
        if (!now.in_mission) {   // the map is not up yet (or this is the Avenger): nothing to hold
            if (load_stable || !load_sig.empty()) LoadLog("map not up");
            load_stable = 0;
            load_sig.clear();
            return;
        }
        ++load_reads;
        std::string sg = Signature(now);
        // the game resets its history more than once in a load: after the first settled, a second reset for the same mission put
        // AWAITING DEPLOYMENT back over correct figures for a moment (montotech, 0.4.36). What reads the same as the page on screen needs
        // no waiting: a different save (or a half-filled history) differs in positions, actions or cover and is still held
        if (shown.in_mission && sg == Signature(shown)) {
            loading = false;
            LoadLog("same as shown");
            return;
        }
        if (sg == load_sig) ++load_stable;
        else { load_sig = std::move(sg); load_stable = 0; }
        bool synced = true;
        for (const Unit& u : now.squad)
            if (!u.dead && u.tag != "UNCONSCIOUS" && u.tag != "BLEEDING OUT" && u.cover < 0) synced = false;
        LoadLog(synced ? "synced" : "cover unknown");
        // the engine's load-map movie may still be up over a map that is in place: held for it as well, up to the same give-up
        if (load_stable >= LoadStable && ((synced && !now.load_movie) || load_reads >= LoadGiveUp)) {
            loading = false;
            if (host && host->log)
                host->log(host->userdata, 2, ("xcom load: settled after " + std::to_string(load_reads) + " reads" +
                                              (synced ? "" : ", cover not known for every soldier") +
                                              (now.load_movie ? ", load movie flag still up" : "")).c_str());
            return;
        }
        now.in_mission = false;   // AWAITING DEPLOYMENT until it settles
        // ... unless the page on screen is this same mission (a second reset in one load, montotech 0.4.37): it stays until the reread
        // settles and then changes straight to it. A load from the Avenger or the menu has no such page and waits on AWAITING
        now.keep_shown = SameSquad(now, shown);
    }

    void Settle() {
        HoldWhileLoading();
        // The result card stays from the mission's summary to the end of the After Action Report. Back on the Avenger the squad's
        // walk-in plays before the report opens, and the Avenger page showed there (montotech, 0.4.35): the card is now given up only
        // once the report has been open and closed again, or a new mission starts, or (no report seen) after ~2 minutes on the Avenger
        // a mission can end with no summary screen on the map (all the squad extracted: the Skyranger's flight home played with the
        // Avenger page under it, montotech 1.0.0): back on the Avenger's side with the battle data of the mission just shown, the
        // card comes up as if the summary had been seen
        if (shown.in_mission) { mission_on = true; mission_op = shown.op_name; }
        if (mission_on && now.hq_side && now.result == 0 && last_result == 0 && now.outcome > 0 && !now.op_name.empty() &&
            now.op_name == mission_op) {
            last_result = now.outcome;
            last_op = now.op_name;
            aar_seen = false;
            result_hq_reads = 0;
            mission_on = false;
        }
        // the Avenger's history fills over a few seconds and the mission's battle data can come in after the first full reads: keep
        // looking for ~40 s on the Avenger's side (not until the Avenger page first shows, which missed it once)
        if (mission_on && now.hq_side && ++mission_wait > 300) mission_on = false;
        if (!mission_on) mission_wait = 0;
        if (now.result > 0) {
            mission_on = false;
            last_result = now.result;
            last_op = now.op_name;
            if (now.aar) aar_seen = true;
            result_hq_reads = 0;
        } else if (now.in_mission) {
            last_result = 0;
            aar_seen = false;
        } else if (now.hq.ok && last_result > 0 && (aar_seen || (control_reads = now.hq_control ? control_reads + 1 : 0) > ControlReads ||
                                                    ++result_hq_reads > 900)) {
            // (a save made on the Avenger, loaded after its mission: no report opens, and the card stayed ~2 minutes over the base the
            // player was already walking: montotech, 1.3.3)
            control_reads = 0;
            last_result = 0;
            aar_seen = false;
        }
        if (now.in_mission) {
            bad = 0;
            keep_reads = 0;
            if (shown.in_mission || ++good >= Debounce) {
                // each squad member's cover as it changes, with the tile: a "no cover" behind full cover (montotech, 0.4.4) can be timed
                if (shown.in_mission && host && host->log)
                    for (const Unit& u : now.squad)
                        for (const Unit& o : shown.squad)
                            if (o.id == u.id && o.cover != u.cover) {
                                char line[160];
                                std::snprintf(line, sizeof line, "xcom cover: %s %d -> %d at tile %d, %d", u.name.c_str(), o.cover, u.cover, u.tx, u.ty);
                                host->log(host->userdata, 2, line);
                            }
                shown = now;
            }
        } else {
            good = 0;
            if (shown.in_mission && now.keep_shown && ++keep_reads <= KeepMax) {
                bad = 0;   // the same mission, settling: its page stays as it is (for up to ~20 s)
            } else if (shown.in_mission) {
                if (++bad >= Debounce) shown = {};
            } else if (now.hq.ok) {   // the Avenger: on after Debounce steady readings, then each reading
                hq_bad = 0;
                if (shown.hq.ok || ++hq_good >= Debounce) shown = now;
            } else {
                hq_good = 0;
                if (++hq_bad >= Debounce) {   // a missed reading is held for up to ~1 s
                    hq_bad = 0;
                    shown = now;
                }
            }
        }
        if (picked && shown.active != picked_when_active) picked = 0;   // the player moved on in the game: follow it again
    }

    template <class T> bool Get(u64 at, T& out) {
        return Read(at, &out, sizeof(T));
    }
    u64 Q(u64 at) { u64 v = 0; return Get(at, v) ? v : 0; }
    s32 I(u64 at) { s32 v = 0; return Get(at, v) ? v : 0; }
    u8 B(u64 at) { u8 v = 0; return Get(at, v) ? v : 0; }
    float F(u64 at) { float v = 0; return Get(at, v) ? v : 0; }
    bool Ptr(u64 p) { return p > 0x1000000 && (p & 7) == 0; }   // a UObject
    static bool Addr(u64 p) { return p > 0x1000000; }            // name entries and string data are packed: any alignment

    const std::string& Name(s32 index) {
        auto it = names.find(index);
        if (it != names.end()) return it->second;
        std::string s;
        const u64 table = base + b->names;
        const u64 data = Q(table);
        const s32 num = I(table + 8);
        if (index >= 0 && index < num) {
            if (const u64 e = Q(data + 8 * u64(index)); Addr(e)) {
                const bool wide = I(e + 8) & 1;
                for (u64 k = 0; k < 128; ++k) {
                    u16 c = 0;
                    if (wide ? !Get(e + 0x18 + 2 * k, c) : !Get(e + 0x18 + k, *reinterpret_cast<u8*>(&c))) break;
                    if (!c) break;
                    s += c < 0x80 ? char(c) : '?';
                }
            }
        }
        // names only grow while the game runs: a name that is not there yet is not cached
        if (s.empty()) { static const std::string none; return none; }
        return names.emplace(index, std::move(s)).first->second;
    }
    std::string ObjName(u64 obj) { return Ptr(obj) ? Name(I(obj + O_NAME)) : std::string{}; }
    // The state the tactical rules are in (X2TacticalGameRuleset, WorldInfo.Game.GameRuleset): UObject.StateFrame (0x20), its StateNode
    // (0x70), named. "" when any link is missing
    std::string RulesetState(u64 pc) {
        const u64 rules = Obj(Obj(Obj(pc, "WorldInfo"), "Game"), "GameRuleset");
        const u64 frame = Ptr(rules) ? Q(rules + 0x20) : 0;
        const u64 st = Ptr(frame) ? Q(frame + 0x70) : 0;
        return Ptr(st) && ClassName(st) == "State" ? ObjName(st) : std::string{};
    }
    // Templates by their name (FName index), from GObjObjects: every object whose class ends in "Template", gathered once, the
    // first time one is wanted (the Chosen's traits and covert action risks are kept as names only)
    std::unordered_map<s32, u64> templates;
    bool templates_read = false;
    u64 CharTemplate(u64 unit) {   // a unit state's character template, by name until the game has linked it
        if (const u64 t = Obj(unit, "m_CharTemplate")) return t;
        const Prop tn = P(unit, "m_TemplateName");
        return tn.ok ? TemplateNamed(I(unit + tn.offset)) : 0;
    }
    u64 TemplateNamed(s32 name_index) {
        if (!templates_read) {
            templates_read = true;
            const u64 at = base + b->objects;
            const u64 data = Q(at);
            const s32 num = I(at + 8);
            for (s32 k = 0; Ptr(data) && k < num && k < 2000000; ++k) {
                const u64 o = Q(data + 8 * u64(k));
                if (!Ptr(o)) continue;
                const std::string& c = ClassName(o);
                if (c.size() > 8 && c.compare(c.size() - 8, 8, "Template") == 0) templates.emplace(I(o + O_NAME), o);
            }
        }
        const auto it = templates.find(name_index);
        return it == templates.end() ? 0 : it->second;
    }
    const std::string& ClassName(u64 obj) {
        static const std::string none;
        const u64 c = Ptr(obj) ? Q(obj + O_CLASS) : 0;
        if (!Ptr(c)) return none;
        auto it = class_names.find(c);
        if (it != class_names.end()) return it->second;
        std::string n = ObjName(c);
        if (n.empty()) return none;
        return class_names.emplace(c, std::move(n)).first->second;
    }

    // a class's (or struct's) properties and its supers', by lower-cased name (UE3 names ignore case; WotC stores ICooldown)
    const std::unordered_map<std::string, Prop>& Props(u64 cls) {
        auto it = props.find(cls);
        if (it != props.end()) return it->second;
        std::unordered_map<std::string, Prop> out;
        int guard = 0;
        for (u64 s = cls; Ptr(s) && guard < 64; s = Q(s + S_SUPER), ++guard) {
            int n = 0;
            for (u64 f = Q(s + S_CHILDREN); Ptr(f) && n < 4096; f = Q(f + F_NEXT), ++n) {
                const std::string& t = ClassName(f);
                if (t.size() < 8 || t.compare(t.size() - 8, 8, "Property") != 0) continue;
                Prop p{u64(u32(I(f + b->prop_offset))), f, u32(I(f + P_DIM)), u32(I(f + P_SIZE)), true};
                out.emplace(Lower(ObjName(f)), p);   // the subclass's own field wins
            }
        }
        return props.emplace(cls, std::move(out)).first->second;
    }
    Prop P(u64 obj, const char* name) {
        if (!Ptr(obj)) return {};
        const auto& m = Props(Q(obj + O_CLASS));
        auto it = m.find(Lower(name));
        return it == m.end() ? Prop{} : it->second;
    }
    Prop SP(u64 strct, const char* name) {   // a member of a ScriptStruct
        const auto& m = Props(strct);
        auto it = m.find(Lower(name));
        return it == m.end() ? Prop{} : it->second;
    }
    bool Flag(u64 obj, const char* name) {
        const Prop p = P(obj, name);
        return p.ok && (I(obj + p.offset) & I(p.field + b->bool_mask));
    }
    bool FlagAt(u64 at, const Prop& p) { return p.ok && (I(at + p.offset) & I(p.field + b->bool_mask)); }
    u64 Obj(u64 obj, const char* name) { const Prop p = P(obj, name); return p.ok ? Q(obj + p.offset) : 0; }
    s32 Int(u64 obj, const char* name) { const Prop p = P(obj, name); return p.ok ? I(obj + p.offset) : 0; }
    std::string NameOf(u64 obj, const char* name) { const Prop p = P(obj, name); return p.ok ? Name(I(obj + p.offset)) : std::string{}; }
    std::string Str(u64 obj, const char* name, s32 max = 96) { const Prop p = P(obj, name); return p.ok ? FString(obj + p.offset, max) : std::string{}; }
    // Text without its markup (<font ...>, <Ability:.../>, <br/>), spaces collapsed
    static std::string Plain(const std::string& in) {
        std::string out;
        bool tag = false, space = false;
        for (char c : in) {
            if (c == '<') { tag = true; continue; }
            if (tag) { if (c == '>') tag = false; continue; }
            if (c == '\n' || c == '\r' || c == '\t' || c == ' ') { space = true; continue; }
            if (space && !out.empty()) out += ' ';
            space = false;
            out += c;
        }
        return out;
    }
    // A StructProperty's ScriptStruct: the first pointer after the UProperty fields that is one
    u64 StructOf(const Prop& p) {
        if (!p.ok) return 0;
        for (u64 o = 0x80; o < 0xc8; o += 8) {
            const u64 st = Q(p.field + o);
            if (Ptr(st) && ClassName(st) == "ScriptStruct") return st;
        }
        return 0;
    }
    // A weapon template's BaseDamage (WeaponDamageValue) as the game prints it: "3-5" (Damage +- Spread, +1 when PlusOne)
    std::string DamageText(u64 tmpl) {
        const Prop bd = P(tmpl, "BaseDamage");
        const u64 st = StructOf(bd);
        if (!st) return {};
        const Prop dm = SP(st, "Damage"), sp = SP(st, "Spread"), po = SP(st, "PlusOne");
        if (!dm.ok) return {};
        const u64 at = tmpl + bd.offset;
        const int d = I(at + dm.offset), spread = sp.ok ? I(at + sp.offset) : 0, plus = po.ok && I(at + po.offset) > 0;
        if (d <= 0) return {};
        const int lo = std::max(0, d - spread), hi = d + spread + plus;
        return lo == hi ? std::to_string(lo) : std::to_string(lo) + "-" + std::to_string(hi);
    }
    // An ability's damage as the game's effects add it up (X2Effect_ApplyWeaponDamage): each damage effect that lands on a hit
    // and whose X2Condition_UnitProperty lets the target in (robots or organics only, psionic targets only or never) adds
    // the weapon's BaseDamage (unless bIgnoreBaseDamage), its own EffectDamageValue and the weapon's ExtraDamage entries tagged
    // with its DamageTag. Combat Protocol is the gremlin's 2 plus CombatProtocol_Robotic's 2-3 on a robot: the bar showed 2 on
    // a MEC where the game showed 5 (montotech, 1.0.4). Capacitor Discharge and Bombard use only their tagged entries.
    // Empty when the template has no damage effect (grenades take theirs from the grenade): the caller keeps the weapon's.
    // Not added: upgrades, ammo, and the target's or shooter's effects (Holo Targeting, Rupture...), which the game adds itself.
    // shred (montotech, 1.1.0): the armor the hit takes away, from the same entries' Shred, and for a shooter with the Shredder
    // perk the standard shot's X2Effect_Shredder adds its ConventionalShred / MagneticShred / BeamShred by the weapon's tech.
    std::string AbilityDamage(u64 t, u64 wt, bool robotic, int* shred = nullptr, bool shredder = false, int* pierce = nullptr,
                              bool* past_shield = nullptr, bool psionic = false) {
        if (!t || Flag(t, "bUseThrownGrenadeEffects") || Flag(t, "bUseLaunchedGrenadeEffects")) return {};
        const Prop bd = wt ? P(wt, "BaseDamage") : Prop{};
        const u64 st = StructOf(bd);
        if (!st) return {};
        const Prop dm = SP(st, "Damage"), sp = SP(st, "Spread"), po = SP(st, "PlusOne"), tg = SP(st, "Tag"), sr = SP(st, "Shred"), pc = SP(st, "Pierce");
        const u32 esize = bd.size;   // the struct's size (UProperty ElementSize): the ExtraDamage stride
        if (!dm.ok || !tg.ok || esize < 0x20 || esize > 0x100) return {};
        int lo = 0, hi = 0, shr = 0, prc = 0;
        const auto add = [&](u64 at) {
            const int d = I(at + dm.offset), spread = sp.ok ? I(at + sp.offset) : 0, plus = po.ok && I(at + po.offset) > 0;
            if (sr.ok) shr += std::clamp(I(at + sr.offset), 0, 20);
            if (pc.ok) prc += std::clamp(I(at + pc.offset), 0, 20);
            if (d <= 0) return;
            lo += std::max(0, d - spread);
            hi += d + spread + plus;
        };
        bool any = false, no_armor = false, no_shield = false;
        for (const char* list : {"AbilityTargetEffects", "AbilityMultiTargetEffects"}) {
            const Prop lp = P(t, list);
            if (!lp.ok) continue;
            const u64 d = Q(t + lp.offset);
            const s32 n = I(t + lp.offset + 8);
            for (s32 k = 0; Addr(d) && k < n && k < 32; ++k) {
                const u64 e = Q(d + 8 * u64(k));
                const Prop tp = Ptr(e) ? P(e, "DamageTag") : Prop{};
                if (!tp.ok) continue;   // not a weapon damage effect
                if (P(e, "bApplyOnHit").ok && !Flag(e, "bApplyOnHit")) continue;   // a miss's damage (the standard shot's "Miss")
                bool lets = true;
                const Prop cp = P(e, "TargetConditions");
                const u64 cd = cp.ok ? Q(e + cp.offset) : 0;
                const s32 cn = cp.ok ? I(e + cp.offset + 8) : 0;
                for (s32 j = 0; Addr(cd) && j < cn && j < 16; ++j) {
                    const u64 c = Q(cd + 8 * u64(j));
                    if (!Ptr(c) || ClassName(c) != "X2Condition_UnitProperty") continue;
                    if (Flag(c, "ExcludeOrganic") && !robotic) lets = false;
                    if (Flag(c, "ExcludeRobotic") && robotic) lets = false;
                    // the Templar's Volt and Ionic Storm hold two effects, one for psionic targets and one for the rest: both were added,
                    // 6-12 for the game's 2-5, and a KILL that was not one (montotech, 1.3.4)
                    if (Flag(c, "ExcludePsionic") && psionic) lets = false;
                    if (Flag(c, "ExcludeNonPsionic") && !psionic) lets = false;
                }
                any = true;
                if (!lets) continue;
                no_armor |= Flag(e, "bIgnoreArmor");       // psi abilities (Soulfire, Null Lance...: read live 2026-12-25)
                no_shield |= Flag(e, "bBypassShields");    // Soulfire
                if (!Flag(e, "bIgnoreBaseDamage")) add(wt + bd.offset);
                if (const Prop ev = P(e, "EffectDamageValue"); ev.ok) add(e + ev.offset);
                if (shredder && ClassName(e) == "X2Effect_Shredder") {
                    const std::string tech = Lower(NameOf(wt, "WeaponTech"));
                    const char* f = tech == "beam" ? "BeamShred" : tech == "magnetic" ? "MagneticShred" : "ConventionalShred";
                    if (const Prop fp = P(e, f); fp.ok) shr += std::clamp(I(e + fp.offset), 0, 20);
                }
                const s32 tag = I(e + tp.offset);
                if (tag != 0 && Name(tag) != "None") {
                    const Prop ed = P(wt, "ExtraDamage");
                    const u64 xd = ed.ok ? Q(wt + ed.offset) : 0;
                    const s32 xn = ed.ok ? I(wt + ed.offset + 8) : 0;
                    for (s32 j = 0; Addr(xd) && j < xn && j < 32; ++j)
                        if (I(xd + u64(j) * esize + tg.offset) == tag) add(xd + u64(j) * esize);
                }
            }
            if (any) break;   // the target's effects; the multi-target list only for an ability with none (Bombard, Capacitor Discharge)
        }
        if (!any || hi <= 0) return {};
        if (shred) *shred = shr;
        if (pierce) *pierce = no_armor ? 99 : prc;
        if (past_shield) *past_shield = no_shield;
        return lo == hi ? std::to_string(lo) : std::to_string(lo) + "-" + std::to_string(hi);
    }
    // What a hit takes, as the game does it: the shield first, up to its points; the health what is left past the armor (armor: less
    // the hit's pierce). Checked on real hits (War of the Chosen 2026-12-25: 4 on shield 3, armor 2 took the shield and no health).
    struct Lost { int shield, health; };
    static Lost Loss(int damage, int shield, int armor) {
        const int s = std::min(std::max(0, shield), damage);
        return {s, std::max(0, damage - s - std::max(0, armor))};
    }
    // An ENEMIES row's health and armor: size 0 one row while they fit 10 slots; else two rows of up to 10 (1) or 15 (2), as even as
    // they go, the slots the armor's hexagons (13 px each) take coming off the first
    struct PipRows { int size, first, second; };
    static PipRows RowPips(int health, int armor) {
        if (health + armor <= 10) return {0, health, 0};
        PipRows r{};
        for (int size = 1; size <= 2; ++size) {
            const int per = size == 1 ? 10 : 15, pitch = size == 1 ? 20 : 13;
            r = {size, std::min((health + 1) / 2, per - (armor * 13 + pitch - 1) / pitch), 0};
            r.second = std::min(health - r.first, per);
            if (health - r.first <= per) break;
        }
        return r;
    }
    // The gear list's icon for a secondary weapon, by its template's name and weapon category (lower case)
    static const char* SecondaryIcon(const std::string& kind) {
        static constexpr std::pair<const char*, const char*> Kinds[] = {
            {"launcher", "launcher"}, {"gremlin", "gremlin"}, {"sparkbit", "gremlin"}, {"psiamp", "psiamp"},
            {"claymore", "claymore"}, {"wristblade", "ripjack"}, {"axe", "axe"}, {"sword", "sword"}};
        for (const auto& [word, icon] : Kinds)
            if (kind.find(word) != std::string::npos) return icon;
        return "secondary";
    }
    // The health an ability gives back (montotech, 1.3.0): its X2Effect_ApplyMedikitHeal's PerUseHP, or IncreasedPerUseHP once the
    // project it names is researched (read live: a medikit 4, a nano one 6, the GREMLIN 4, 6 with BattlefieldMedicine)
    int AbilityHeal(u64 t) {
        const Prop lp = P(t, "AbilityTargetEffects");
        if (!lp.ok) return 0;
        const u64 d = Q(t + lp.offset);
        const s32 n = I(t + lp.offset + 8);
        for (s32 k = 0; Addr(d) && k < n && k < 32; ++k) {
            const u64 e = Q(d + 8 * u64(k));
            if (!Ptr(e) || ClassName(e) != "X2Effect_ApplyMedikitHeal") continue;
            const int more = Int(e, "IncreasedPerUseHP");
            const std::string project = more > 0 ? NameOf(e, "IncreasedHealProject") : std::string{};
            return std::clamp(!project.empty() && project != "None" && Researched(project) ? more : Int(e, "PerUseHP"), 0, 30);
        }
        return 0;
    }
    bool Researched(const std::string& tech) {   // XComGameState_HeadquartersXCom.TechsResearched, by the tech's template name
        for (const auto& [oid, k] : kept) {
            if (k.second != KHQ) continue;
            const Prop tr = P(k.first, "TechsResearched");
            if (!tr.ok) return false;
            for (const s32 id : Refs(k.first + tr.offset))
                if (const u64 t = Current(id); t && NameOf(t, "m_TemplateName") == tech) return true;
            return false;
        }
        return false;
    }
    // The armor a weapon's loaded ammo lets its shots ignore (montotech, 1.1.4): AP Rounds keep no pierce of their own (their
    // DamageModifiers are empty, read live); the ammo grants an ability (X2EquipmentTemplate.Abilities: APRounds) whose shooter
    // effect, X2Effect_APRounds, adds its Pierce to the shots of the weapon it is loaded in (read live in War of the Chosen:
    // APRounds 5, StilettoRounds 4).
    int AmmoPierce(u64 weapon_item) {
        const Prop la = Ptr(weapon_item) ? P(weapon_item, "LoadedAmmo") : Prop{};
        const u64 ammo = la.ok ? Current(I(weapon_item + la.offset)) : 0;   // StateObjectReference: its ObjectID first
        const u64 at = ammo ? Obj(ammo, "m_ItemTemplate") : 0;
        const Prop abp = Ptr(at) ? P(at, "Abilities") : Prop{};
        if (!abp.ok) return 0;
        int pierce = 0;
        const u64 d = Q(at + abp.offset);
        const s32 n = I(at + abp.offset + 8);
        for (s32 k = 0; Addr(d) && k < n && k < 8; ++k) {
            const u64 t = TemplateNamed(I(d + 8 * u64(k)));
            const Prop se = Ptr(t) ? P(t, "AbilityShooterEffects") : Prop{};
            if (!se.ok) continue;
            const u64 ed = Q(t + se.offset);
            const s32 en = I(t + se.offset + 8);
            for (s32 j = 0; Addr(ed) && j < en && j < 16; ++j) {
                const u64 e = Q(ed + 8 * u64(j));
                if (!Ptr(e) || ClassName(e) != "X2Effect_APRounds") continue;
                if (const Prop pp = P(e, "Pierce"); pp.ok) pierce += std::clamp(I(e + pp.offset), 0, 20);
            }
        }
        return pierce;
    }
    bool HasAbility(u64 unit, const char* name) {   // XComGameState_Unit: one of its abilities' template names (any case)
        const Prop ab = Ptr(unit) ? P(unit, "Abilities") : Prop{};
        if (!ab.ok) return false;
        for (const s32 aid : Refs(unit + ab.offset))
            if (const u64 a = Current(aid); a && Lower(NameOf(a, "m_TemplateName")) == name) return true;
        return false;
    }
    bool Robotic(u64 unit) {   // XComGameState_Unit: its character template's bIsRobotic (bWeakAgainstTechLikeRobot counts as one too)
        const u64 ct = Obj(unit, "m_CharTemplate");
        return Ptr(ct) && (Flag(ct, "bIsRobotic") || Flag(ct, "bWeakAgainstTechLikeRobot"));
    }
    bool Psionic(u64 unit) { return Flag(Obj(unit, "m_CharTemplate"), "bIsPsionic"); }   // XComGameState_Unit.IsPsionic, for an enemy
    // UI panels (UIPanel.ChildPanels, by MCName)
    std::vector<u64> Kids(u64 panel) {
        std::vector<u64> out;
        const Prop cp = P(panel, "ChildPanels");
        if (!cp.ok) return out;
        const u64 d = Q(panel + cp.offset);
        const s32 n = I(panel + cp.offset + 8);
        for (s32 k = 0; Addr(d) && k < n && k < 64; ++k)
            if (const u64 c = Q(d + 8 * u64(k)); Ptr(c)) out.push_back(c);
        return out;
    }
    u64 Kid(u64 panel, const char* mc) {
        for (u64 c : Kids(panel))
            if (NameOf(c, "MCName") == mc) return c;
        return 0;
    }
    u64 Path(u64 panel, std::initializer_list<const char*> mcs) {
        for (const char* m : mcs) if (!(panel = Kid(panel, m))) return 0;
        return panel;
    }
    bool Shown(u64 panel) { return panel && Flag(panel, "bIsVisible"); }
    std::string UiText(u64 t) {   // a UIText / UIScrollingText's text
        if (!t) return {};
        std::string v = Plain(Str(t, "htmltext", 600));
        return v.empty() ? Plain(Str(t, "text", 300)) : v;
    }

    // The struct an ArrayProperty holds: its Inner (a StructProperty) and that property's ScriptStruct, both found as the first
    // pointer after the UProperty fields with the right class (the same scan as the probe's struct_of)
    // The element struct of an array property, by the inner property's own name (it is named after the array): the first
    // StructProperty in the scan below can be another field's (X2TacticalGameRuleset.UnitsCache: CachedBattleDataRef's)
    u64 InnerStructNamed(const Prop& arr, u32& elem) {
        elem = 0;
        if (!arr.ok) return 0;
        const std::string want = ObjName(arr.field);
        for (u64 o = 0x60; o < 0xd0; o += 8) {
            const u64 inner = Q(arr.field + o);
            if (!Ptr(inner) || ClassName(inner) != "StructProperty" || ObjName(inner) != want) continue;
            for (u64 o2 = 0x80; o2 < 0xc8; o2 += 8)
                if (const u64 st = Q(inner + o2); Ptr(st) && ClassName(st) == "ScriptStruct") { elem = u32(I(inner + P_SIZE)); return st; }
        }
        return 0;
    }
    u64 InnerStruct(const Prop& arr, u32& elem) {
        elem = 0;
        if (!arr.ok) return 0;
        for (u64 o = 0x80; o < 0xc8; o += 8) {
            const u64 inner = Q(arr.field + o);
            if (!Ptr(inner) || ClassName(inner) != "StructProperty") continue;
            for (u64 o2 = 0x80; o2 < 0xc8; o2 += 8) {
                const u64 s = Q(inner + o2);
                if (Ptr(s) && ClassName(s) == "ScriptStruct") { elem = u32(I(inner + P_SIZE)); return s; }
            }
        }
        return 0;
    }

    // The ScriptStruct a StructProperty holds (the same scan)
    u64 InnerStructOf(const Prop& sp, u32& size) {
        size = sp.size;
        if (!sp.ok) return 0;
        for (u64 o = 0x80; o < 0xc8; o += 8)
            if (const u64 s = Q(sp.field + o); Ptr(s) && ClassName(s) == "ScriptStruct") return s;
        return 0;
    }

    std::string FString(u64 at, s32 max = 96) {
        const u64 data = Q(at);
        const s32 num = I(at + 8);
        std::string s;
        for (s32 k = 0; Addr(data) && k < num && k < max; ++k) {
            u16 c = 0;
            if (!Get(data + 2 * u64(k), c) || !c) break;
            s += c < 0x80 ? char(c) : c == 0xe9 || c == 0xe8 || c == 0xea ? 'e' : c == 0xe1 || c == 0xe0 || c == 0xe2 ? 'a'
                 : c == 0xf3 || c == 0xf4 || c == 0xf6 ? 'o' : c == 0xed ? 'i' : c == 0xfa || c == 0xfc ? 'u' : c == 0xf1 ? 'n'
                 : c == 0xe7 ? 'c' : c == 0xc9 ? 'E' : '?';   // the page font is ASCII
        }
        return s;
    }
    std::vector<s32> Refs(u64 at) {   // TArray<StateObjectReference>
        std::vector<s32> out;
        const u64 data = Q(at);
        const s32 num = I(at + 8);
        for (s32 k = 0; Addr(data) && k < num && k < 512; ++k) out.push_back(I(data + 4 * u64(k)));
        return out;
    }
    u64 Current(s32 id) { const auto it = current.find(id); return it == current.end() ? 0 : it->second; }

    void Forget() {   // the next refresh walks the whole history again
        history = frames_data = 0;
        frames_seen.clear();
        current.clear();
        unit_copies.clear();
        kept.clear();
        object_mark.clear();
        object_damage.clear();
        world_ok = false;   // a new history may be a new map
    }
    void Fail(const char* why) {
        diag = why;
        Forget();
        now = {};
    }

    // GEngine.GamePlayers[0].Actor: the tactical (or strategy) player controller
    // The way the overhead camera looks, in degrees: X2Camera_FollowCursor.CurrentRotation (a Rotator: pitch, yaw, roll in 65536ths
    // of a turn) on the camera stack, so the map keeps the overhead view's heading while an over-the-shoulder shot camera is up
    // (read live on War of the Chosen 2026-12-15: yaw 8829 = 48.5 degrees, the game's default HumanTurnYaw)
    double CameraYaw(u64 pc, double keep) {
        const u64 stack = Obj(Obj(pc, "PlayerCamera"), "CameraStack");
        const Prop cams = P(stack, "Cameras");
        if (!cams.ok) return keep;
        const u64 d = Q(stack + cams.offset);
        const s32 n = I(stack + cams.offset + 8);
        for (s32 k = 0; Addr(d) && k < n && k < 16; ++k) {
            const u64 c = Q(d + 8 * u64(k));
            if (!Ptr(c) || ClassName(c) != "X2Camera_FollowCursor") continue;
            const Prop r = P(c, "CurrentRotation");
            if (!r.ok) break;
            const s32 yaw = I(r.offset + c + 4);
            return std::fmod(double(yaw & 0xffff) * 360.0 / 65536.0, 360.0);
        }
        return keep;
    }

    // whether a screen whose class starts with `prefix` is on the player's UI screen stack (Pres.ScreenStack.Screens)
    // (focused: and it is the one the player is on)
    bool ScreenOpen(u64 pc, const char* prefix, bool focused = false) {
        const u64 ss = Obj(Obj(pc, "Pres"), "ScreenStack");
        const Prop sp = P(ss, "Screens");
        if (!sp.ok) return false;
        const u64 d = Q(ss + sp.offset);
        const s32 n = I(ss + sp.offset + 8);
        for (s32 k = 0; Ptr(d) && k < n && k < 64; ++k)
            if (const u64 sc = Q(d + 8 * u64(k)); ClassName(sc).rfind(prefix, 0) == 0 && (!focused || Flag(sc, "bIsFocused"))) return true;
        return false;
    }

    u64 Controller(u64 eng) {
        const Prop gp = P(eng, "GamePlayers");
        if (!gp.ok) return 0;
        const u64 lp = Q(Q(eng + gp.offset));
        return Obj(lp, "Actor");
    }

    void Refresh() {
        const u64 eng = Q(base + b->engine);
        if (ClassName(eng) != "XComEngine") return Fail("GEngine is not the XComEngine yet");
        const u64 h = Obj(eng, "GameStateHistory");
        if (ClassName(h) != "XComGameStateHistory") return Fail("no game-state history");
        const Prop hist = P(h, "History");
        const u64 fdata = Q(h + hist.offset);
        const s32 fnum = I(h + hist.offset + 8);
        if (!hist.ok || !Ptr(fdata) || fnum <= 0 || fnum > 1000000) return Fail("the history is empty");
        // A new history, or one that moved, shrank or was rewritten (a save loaded, a mission started, frames archived): start over.
        // A save load empties the history and fills it again, often to more frames than before, so the size alone does not tell;
        // the array's address, its first frame and the last frame folded in are compared too, and every 30th refresh (~4 s) walks
        // the whole history anyway
        // Every refresh compares nine frames spread over what was folded in (the first and the last among them); a full walk
        // only every 450th refresh (~1 min) as a backstop. It used to be every 30th (~4 s), a burst of ~200,000 reads each time
        bool reset = h != history || fdata != frames_data || size_t(fnum) < frames_seen.size() || ++refreshes % 450 == 0;
        // On a first launch the save's history is filled while the menu (XComShell) is up, and frames read half-filled there were
        // never read again: the squad stayed missing on the map until the minute's full walk, ~50 s on AWAITING DEPLOYMENT (read
        // live: the game ready at 22:15:19, the page at 22:16:10: montotech, 1.0.0). A new controller class walks it all again, and so
        // does every 15th refresh (~2 s) on the map while no squad has been found
        {
            const std::string& cc = ClassName(Controller(eng));
            if (cc != last_controller) { last_controller = cc; reset = true; }
            if (no_squad_on_map && refreshes % 15 == 0) reset = true;
        }
        if (!reset && !frames_seen.empty()) {
            const size_t n = frames_seen.size();
            for (size_t k = 0; k <= 8 && !reset; ++k) {
                const size_t i = (n - 1) * k / 8;
                reset = Q(fdata + 8 * i) != frames_seen[i];
            }
        }
        // a save being loaded (or a new history): the bottom screen waits for it to settle (Settle, `loading`)
        if (h != history || fdata != frames_data || size_t(fnum) < frames_seen.size()) {
            loading = true;
            load_reads = load_stable = 0;
            load_sig.clear();
        }
        if (reset) {
            Forget();
            history = h;
            frames_data = fdata;
        }
        // Only what the top screen has shown: a state is committed to the history at once (a soldier panics, a unit is hit), and the
        // game plays it out afterwards; its UI changes once that visualization is done. The visualization manager's
        // LastStateHistoryVisualized is the newest history index played out (read live 2026-12-18, base game: equal to the last
        // frame's HistoryIndex when idle); frames past it are folded in on a later refresh. No manager (the Avenger) or no index:
        // every frame, as before. The bottom screen showed PANICKED before the top screen did (montotech, 2026-12-18)
        s32 vis_cap = 0x7fffffff;
        {
            const u64 vm = Obj(Obj(Obj(Obj(Controller(eng), "WorldInfo"), "Game"), "GameRuleset"), "VisualizationMgr");
            const Prop lv = Ptr(vm) ? P(vm, "LastStateHistoryVisualized") : Prop{};
            if (lv.ok) { const s32 c = I(vm + lv.offset); if (c > 0) vis_cap = c; }
        }
        for (s32 fi = s32(frames_seen.size()); fi < fnum; ++fi) {
            const u64 g = Q(fdata + 8 * u64(fi));
            const Prop hip = Ptr(g) ? P(g, "HistoryIndex") : Prop{};
            const s32 fhi = hip.ok ? I(g + hip.offset) : fi;
            if (vis_cap != 0x7fffffff && hip.ok && fhi > vis_cap) break;
            const Prop gs = Ptr(g) ? P(g, "GameStates") : Prop{};
            // the newest frame may be in the making (added, then filled): it is folded in on a later refresh, not skipped for good
            if (fi == fnum - 1 && (!gs.ok || I(g + gs.offset + 8) <= 0)) break;
            frames_seen.push_back(g);
            if (!gs.ok) continue;
            const u64 sdata = Q(g + gs.offset);
            const s32 snum = I(g + gs.offset + 8);
            for (s32 k = 0; Ptr(sdata) && k < snum && k < 100000; ++k) {
                const u64 so = Q(sdata + 8 * u64(k));
                if (!Ptr(so)) continue;
                const Prop id = P(so, "ObjectID");
                if (!id.ok) continue;
                const s32 oid = I(so + id.offset);
                current[oid] = so;   // walking forward: the later frame wins
                const std::string& c = ClassName(so);
                const Kind kd = c == "XComGameState_Unit" ? KUnit : c == "XComGameState_AIGroup" ? KGroup
                                : c == "XComGameState_BattleData" ? KBattle : c == "XComGameState_UITimer" ? KTimer
                                : c == "XComGameState_ObjectivesList" ? KObjectives : c == "XComGameState_Player" ? KPlayer
                                : c == "XComGameState_IndicatorArrow" ? KArrow
                                : c == "XComGameState_HeadquartersXCom" ? KHQ : c == "XComGameState_HeadquartersAlien" ? KAlien
                                : c == "XComGameState_GameTime" ? KTime : c == "XComGameState_CampaignSettings" ? KCampaign
                                : c == "XComGameState_MissionSite" ? KMission : c == "XComGameState_ResistanceFaction" ? KFaction
                                : c == "XComGameState_AdventChosen" ? KChosen : c == "XComGameState_WorldRegion" ? KRegion
                                : c == "XComGameState_CovertAction" ? KCovert
                                : c == "XComGameState_HeadquartersResistance" ? KResHQ : c == "XComGameState_Objective" ? KGoal
                                : c == "XComGameState_EvacZone" ? KEvac : KOther;
                if (kd != KOther) kept[oid] = {so, kd};
                if (kd == KUnit) {
                    auto& v = unit_copies[oid];
                    v.emplace_back(fhi, so);
                    if (v.size() > 12) v.erase(v.begin());
                }
            }
        }
        Build_(eng);
    }

    static std::string ClassRank(const Unit& u) {
        const std::string r = RankName(u.rank);
        if (u.cls == "VIP") return u.cls;   // no rank: not a soldier of ours (0.4.33)
        return u.cls.empty() || u.cls == r ? r : u.cls + "  -  " + r;
    }
    static const char* RankName(int r) {
        static const char* n[] = {"ROOKIE", "SQUADDIE", "CORPORAL", "SERGEANT", "LIEUTENANT", "CAPTAIN", "MAJOR", "COLONEL", "BRIGADIER"};
        return r >= 0 && r <= 8 ? n[r] : "";
    }

    // ObjectID -> the history index its health bar on the top screen shows: UIUnitFlagManager.m_arrFlags, each flag's StoredObjectID
    // and VisualizedHistoryIndex. The flag takes a unit's new state when its visualization reaches it (the hit lands, the unit
    // dies), whether or not the HUD is shown; the visualization manager's LastStateHistoryVisualized was already past a grenade's
    // frame as its animation began (montotech, 1.0.0)
    std::unordered_map<s32, s32> FlagIndexes(u64 eng) {
        std::unordered_map<s32, s32> out;
        // only while the game plays something out (a visualization block active or waiting): idle, every unit is as it is now, so a
        // flag that missed an update can never leave the page behind (montotech, 1.0.0: a stale page during an evac's free action)
        {
            const u64 vm = Obj(Obj(Obj(Obj(Controller(eng), "WorldInfo"), "Game"), "GameRuleset"), "VisualizationMgr");
            const Prop ab = Ptr(vm) ? P(vm, "ActiveVisualizationBlocks") : Prop{}, pb = Ptr(vm) ? P(vm, "PendingVisualizationBlocks") : Prop{};
            if (!ab.ok || !pb.ok) return out;
            if (I(vm + ab.offset + 8) <= 0 && I(vm + pb.offset + 8) <= 0) return out;
        }
        const u64 fm = Obj(Obj(Controller(eng), "Pres"), "m_kUnitFlagManager");
        const Prop fa = Ptr(fm) ? P(fm, "m_arrFlags") : Prop{};
        if (!fa.ok) return out;
        const u64 d = Q(fm + fa.offset);
        const s32 n = I(fm + fa.offset + 8);
        for (s32 k = 0; Addr(d) && k < n && k < 256; ++k) {
            const u64 f = Q(d + 8 * u64(k));
            if (!Ptr(f)) continue;
            const Prop id = P(f, "StoredObjectID"), vi = P(f, "VisualizedHistoryIndex");
            if (!id.ok || !vi.ok) continue;
            const s32 v = I(f + vi.offset);
            if (v > 0) out[I(f + id.offset)] = v;
        }
        return out;
    }
    // the unit as its flag shows it: the newest copy at or before the flag's index (none kept that old, or no flag: the newest)
    u64 Shown(s32 oid, u64 newest, const std::unordered_map<s32, s32>& flags) const {
        const auto f = flags.find(oid);
        const auto c = unit_copies.find(oid);
        if (f == flags.end() || c == unit_copies.end()) return newest;
        u64 pick = 0;
        for (const auto& [hi, so] : c->second) if (hi <= f->second) pick = so;
        return pick ? pick : newest;
    }

    std::string last_controller;   // the player controller's class at the last refresh (Refresh: a change walks the history again)
    bool no_squad_on_map = false;   // the tactical controller is up but Build_ found no squad (Refresh walks the history again)

    void Build_(u64 eng) {
        State s;
        std::unordered_map<s32, std::string> team;   // player ObjectID -> PlayerClassName
        s32 squad_player = 0;
        std::vector<std::pair<s32, u64>> units, groups, arrows;
        evac_zones.clear();
        u64 battle = 0, timer = 0, objectives = 0;
        // a campaign's history keeps every mission's battle data (the tutorial's Operation Gatecrasher showed on a later mission:
        // montotech, 0.4.17): the newest of each that is still in play wins (ObjectIDs only grow)
        s32 battle_id = -1, timer_id = -1, objectives_id = -1, squad_player_id = -1;
        const auto newest = [&](u64& slot, s32& slot_id, s32 oid, u64 so) {
            if (Flag(so, "bRemoved") && slot) return;
            if (slot && !Flag(slot, "bRemoved") && oid < slot_id) return;
            if (slot && Flag(slot, "bRemoved") == Flag(so, "bRemoved") && oid < slot_id) return;
            slot = so;
            slot_id = oid;
        };
        u64 hq = 0, alien = 0, gtime = 0, campaign = 0;
        res_hq = 0;
        std::vector<u64> missions, factions, chosen, regions, coverts;
        std::vector<std::pair<s32, u64>> goals;   // XComGameState_Objective, in ObjectID order below
        // not while a load settles: the game plays its load out as visualization blocks, units held to their flags kept changing
        // and the page waited on AWAITING DEPLOYMENT for the whole give-up time (montotech, 1.0.0)
        const std::unordered_map<s32, s32> flag_index = loading ? std::unordered_map<s32, s32>{} : FlagIndexes(eng);
        for (const auto& [oid, entry] : kept) {
            const auto [so, kd] = entry;
            if (kd == KHQ) hq = so;
            else if (kd == KAlien) alien = so;
            else if (kd == KTime) gtime = so;
            else if (kd == KCampaign) campaign = so;
            else if (kd == KMission) missions.push_back(so);
            else if (kd == KFaction) factions.push_back(so);
            else if (kd == KChosen) chosen.push_back(so);
            else if (kd == KRegion) regions.push_back(so);
            else if (kd == KCovert) coverts.push_back(so);
            else if (kd == KResHQ) res_hq = so;
            else if (kd == KGoal) goals.emplace_back(oid, so);
            if (kd == KUnit) units.emplace_back(oid, Shown(oid, so, flag_index));
            else if (kd == KGroup) groups.emplace_back(oid, so);
            else if (kd == KBattle) newest(battle, battle_id, oid, so);
            else if (kd == KTimer) newest(timer, timer_id, oid, so);
            else if (kd == KObjectives) newest(objectives, objectives_id, oid, so);
            else if (kd == KArrow) arrows.emplace_back(oid, so);
            else if (kd == KEvac) { if (!Flag(so, "bRemoved")) evac_zones.push_back(so); }
            else if (kd == KPlayer) {
                std::string n = NameOf(so, "PlayerClassName");
                if (n == "XGPlayer" && oid > squad_player_id) {
                    squad_player_id = oid;
                    squad_player = oid;
                    s.squad_concealed = Flag(so, "bSquadIsConcealed");
                    s.turn = Int(so, "PlayerTurnCount");
                }
                team[oid] = std::move(n);
            }
        }
        std::sort(units.begin(), units.end());
        if (battle) {
            s.op_name = Upper(Str(battle, "m_strOpName"));
            s.op_place = Upper(Str(battle, "m_strLocation"));
            if (const Prop hl = P(battle, "HighlightedObjectiveAbilities"); hl.ok) {   // TArray<FName>: 8 bytes an element
                const u64 d = Q(battle + hl.offset);
                const s32 n = I(battle + hl.offset + 8);
                for (s32 k = 0; Ptr(d) && k < n && k < 32; ++k) s.hl_abilities.push_back(Lower(Name(I(d + 8 * u64(k)))));
            }
        }
        if (timer && Flag(timer, "ShouldShow")) {
            s.timer = Int(timer, "TimerValue");
            // the same counter counts soldiers still to extract on a mission with no turn limit: the game's "Soldiers remaining"
            // (read live on War of the Chosen, montotech 1.0.0); "Turns remaining" and anything else stay TURNS LEFT
            if (Lower(Str(timer, "DisplayMsgSubtitle")).find("soldier") != std::string::npos) s.timer_cap = "SOLDIERS LEFT";
            // a security level instead of turns (War of the Chosen's rescues, read live: title "Security Level", subtitle "Enemy at
            // ease", UiState 4): SECURITY LEVEL, in the colour the game gives it (EUIState: 4 good, 5 bad, 6 warning, 10 warning 2);
            // turns keep the page's gold (montotech, 1.0.0)
            if (Lower(Str(timer, "DisplayMsgTitle")).find("security") != std::string::npos) {
                s.timer_cap = "SECURITY LEVEL";
                const int ui = Int(timer, "UiState");
                s.timer_tone = ui == 4 ? 1 : ui == 5 ? 2 : ui == 10 ? 3 : 0;
            }
        }
        if (objectives) Objectives(objectives, s);
        // enemies of a pod that was sighted: what the game has shown the player
        std::unordered_map<s32, bool> sighted;
        for (const auto& [oid, g] : groups) {
            const bool seen = Flag(g, "EverSightedByEnemy");
            const Prop m = P(g, "m_arrMembers");
            if (m.ok) for (s32 u : Refs(g + m.offset)) sighted[u] = sighted[u] || seen;
        }
        std::unordered_map<s32, std::pair<float, float>> where;   // unit ObjectID -> its pawn's world x, y
        std::unordered_map<s32, bool> visible;
        const std::unordered_map<s32, int> cover = Cover(where, &visible);
        std::vector<std::pair<double, double>> origins;   // world x, y of tile 0, 0 by each squad pawn: the most agree
        for (const auto& [oid, so] : units) {
            const Prop cp = P(so, "ControllingPlayer"), tile = P(so, "TileLocation"), stats = P(so, "CharacterStats");
            if (!cp.ok || !tile.ok || !stats.ok) continue;
            const s32 player = I(so + cp.offset);
            Unit u;
            u.id = oid;
            u.tx = I(so + tile.offset);
            u.ty = I(so + tile.offset + 4);
            u.tz = I(so + tile.offset + 8);
            if (u.tx == -1 && u.ty == -1 && I(so + tile.offset + 8) == -1) continue;   // off the map
            const auto t = team.find(player);
            if (t == team.end()) continue;
            const bool ours = player == squad_player;
            const bool enemy = t->second == "XGAIPlayer" || t->second == "XGAIPlayer_TheLost";
            if (!ours && !enemy) continue;
            if (Flag(so, "bRemovedFromPlay")) continue;   // evacuated, or never placed
            // a Specialist's GREMLIN is a unit on the squad's side too: its template is cosmetic (it showed as a nameless fifth
            // ROOKIE at 1/1: montotech, 0.4.18)
            // (while a save loads m_CharTemplate is not set yet: the template by its name then, or the card flashed: montotech, 0.4.20)
            if (const u64 tc = CharTemplate(so); tc && Flag(tc, "bIsCosmetic")) continue;
#if XCOM_TITLE_ID == 0x0100D0B00FB74002
            // the Will bar the game draws under a soldier's health (montotech, 1.1.6): its template's bUsesWillSystem (read live: the
            // soldiers, no enemy), and MentalState (EMentalState: Shaken, Tired, Ready) for its colour
            if (const u64 tc = ours ? CharTemplate(so) : 0; tc && Flag(tc, "bUsesWillSystem") && !Flag(so, "bIgnoreWillSystem"))
                if (const Prop ms = P(so, "MentalState"); ms.ok) u.will_state = 2 - std::clamp<int>(B(so + ms.offset), 0, 2);
#endif
            // CharacterStat: CurrentValue +0, MaxValue +4, Type +0xc (checked live)
            for (u32 k = 0; k < stats.dim && k < 64; ++k) {
                const u64 e = so + stats.offset + u64(k) * stats.size;
                const int cur = int(F(e) + 0.5f);
                switch (B(e + 0xc)) {
                case StatHP: u.hp = cur; u.hp_max = int(F(e + 4) + 0.5f); break;
                case StatOffense: u.aim = cur; break;
                case StatDefense: u.defense = cur; break;
                case StatMobility: u.mobility = cur; break;
                case StatWill: u.will = cur; u.will_max = int(F(e + 4) + 0.5f); break;
                case StatHacking: u.hack = cur; break;
                case StatDodge: u.dodge = cur; break;
                case StatArmor: u.armor = cur; break;
                case StatPsi: u.psi = cur; break;
                case StatCrit: u.crit = cur; break;
                case StatShield: u.shield = cur; break;
                default: break;
                }
            }
            u.dead = u.hp <= 0;
            const u64 ct = Obj(so, "m_CharTemplate");
            if (ours) {
                const std::string first = Str(so, "strFirstName"), last = Str(so, "strLastName"), nick = Str(so, "strNickName");
                u.name = Upper(first + (nick.empty() ? "" : " '" + nick + "'") + (last.empty() ? "" : " " + last));
                if (u.name.empty() && ct) u.name = Upper(Str(ct, "strCharacterName"));
                const u64 cls = Obj(so, "m_SoldierClassTemplate");
                u.cls = Upper(cls ? Str(cls, "DisplayName") : ct ? Str(ct, "strCharacterName") : "");
                u.emblem = ClassEmblem(Lower(cls ? NameOf(cls, "DataName") : NameOf(so, "m_TemplateName")));
                // a VIP to escort or extract (Scientist_VIP, Engineer_VIP, FriendlyVIPCivilian, Soldier_VIP...): VIP and the VIP
                // figure, not ROOKIE and the rookie's star (montotech, 0.4.33; template read live on Operation Spectral Omen)
                if (Lower(NameOf(so, "m_TemplateName")).find("vip") != std::string::npos) {
                    u.cls = "VIP";
                    u.emblem = "file:img/head_vip.png";
                }
                u.rank = std::clamp(Int(so, "m_SoldierRank"), 0, 8);
                if (const Prop ab = P(so, "Abilities"); ab.ok)
                    for (const s32 aid : Refs(so + ab.offset))
                        if (const auto c = current.find(aid); c != current.end() && Lower(NameOf(c->second, "m_TemplateName")) == "evac") { u.has_evac = true; break; }
                const Prop ap = P(so, "ActionPoints"), rp = P(so, "ReserveActionPoints");
                u.actions = ap.ok ? std::clamp(I(so + ap.offset + 8), 0, 3) : 0;
                const bool overwatch = rp.ok && I(so + rp.offset + 8) > 0;
                u.concealed = Flag(so, "m_bConcealed");
                if (const auto cv = cover.find(oid); cv != cover.end()) u.cover = cv->second;
                // one tag, the most urgent first
                if (u.dead) { u.tag = "KIA"; u.tag_color = 2; }
                else if (Flag(so, "bBleedingOut")) { u.tag = "BLEEDING OUT"; u.tag_color = 2; }
                else if (Flag(so, "bUnconscious")) { u.tag = "UNCONSCIOUS"; u.tag_color = 2; }
                else if (Flag(so, "bPanicked")) { u.tag = "PANICKED"; u.tag_color = 1; }
                else if (overwatch) { u.tag = "OVERWATCH"; u.tag_color = 0; }
                else if (u.hp < u.hp_max) { u.tag = "WOUNDED"; u.tag_color = 1; }
                Gear(so, u);
                if (const auto w = where.find(oid); !u.dead && w != where.end())
                    origins.emplace_back(w->second.first - u.tx * TileUnits, w->second.second - u.ty * TileUnits);
                if (int(s.squad.size()) < MaxSquad) s.squad.push_back(std::move(u));
            } else {
                // listed once its pod was sighted, or while the game shows it: the Lost come as one group (THE_LOST_GROUP, 33 of them on
                // a mission read live) that the game never marks EverSightedByEnemy, so no Lost was listed, a Dasher beside the squad
                // neither (montotech, 1.0.1)
                const auto f = sighted.find(oid);
                const auto vis = visible.find(oid);
                const bool seen = (f != sighted.end() && f->second) || (vis != visible.end() && vis->second);
                if (const std::string ltn = Lower(NameOf(so, "m_TemplateName")); ltn.rfind("chosen", 0) == 0 && !s.chosen.on) {
                    u.chosen = true;
                    ChosenProfile(s.chosen, u, ltn, seen, chosen);
                }
                if (u.dead) { ++s.enemies_dead; continue; }
                if (!seen) { ++s.enemies_unseen; continue; }
                u.name = Upper(ct ? Str(ct, "strCharacterName") : "");
                const std::string tn = NameOf(so, "m_TemplateName");
                if (u.name.empty()) u.name = Upper(Pretty(tn));
                u.head = UnitHead(so, Lower(tn));
                u.lost = Lower(tn).rfind("thelost", 0) == 0;
                if (const auto cv = cover.find(oid); cv != cover.end()) u.cover = cv->second;
                s.enemies.push_back(std::move(u));   // all of them: the nearest are kept below
            }
        }
        // more than the rows hold (a horde of Lost): a Chosen first, then the nearest to a living soldier, so the ones that matter now
        // have rows; the title still counts every one in sight (montotech, 1.0.1: Dashers and Brutes went missing behind farther Lost)
        s.enemies_seen = int(s.enemies.size());
        if (int(s.enemies.size()) > MaxEnemies) {
            const auto near = [&](const Unit& e) {
                int best = 1 << 30;
                for (const Unit& q : s.squad)
                    if (!q.dead) best = std::min(best, (e.tx - q.tx) * (e.tx - q.tx) + (e.ty - q.ty) * (e.ty - q.ty));
                return best;
            };
            std::stable_sort(s.enemies.begin(), s.enemies.end(), [&](const Unit& a, const Unit& b) {
                return a.chosen != b.chosen ? a.chosen : near(a) < near(b);
            });
            s.enemies.resize(MaxEnemies);
        }
        // the game's own order: its squad-select slots (XComGameState_HeadquartersXCom.Squad), which L / R cycle through and its
        // squad bar shows; anyone not in it (a VIP, a unit taken over) after them. By ObjectID the taps went back and forth between
        // two soldiers (montotech, 0.4.16: a soldier created before another sat after him in the squad)
        if (hq) {
            const Prop sqp = P(hq, "Squad");
            if (sqp.ok) {
                const std::vector<s32> order = Refs(hq + sqp.offset);
                const auto slot = [&](s32 id) {
                    const auto it = std::find(order.begin(), order.end(), id);
                    return it == order.end() ? int(order.size()) : int(it - order.begin());
                };
                std::stable_sort(s.squad.begin(), s.squad.end(), [&](const Unit& a, const Unit& b) { return slot(a.id) < slot(b.id); });
            }
        }
        // a squad in the history is not enough: a save being loaded (at the game's start too) fills the history before the map is
        // up, and the bottom screen flashed the mission page (montotech, 0.4.6). The tactical controller only exists on the map
        const u64 pc = Controller(eng);
        s.in_mission = !s.squad.empty() && ClassName(pc) == "XComTacticalController";
        no_squad_on_map = s.squad.empty() && ClassName(pc) == "XComTacticalController";
        // and not while the mission is being set up: the drop-in cutscene of a new mission showed the mission page with its stats
        // (montotech, 0.4.13). The game's tactical rules are in one of these states until the first turn (read live 2026-12-16)
        // A save loaded mid-mission stays in LoadTacticalGame well after the game is playable (the bottom screen waited ~30 s on
        // AWAITING DEPLOYMENT: montotech, 0.4.16), so there the tactical HUD on screen is enough
        std::string rs;
        bool hud_up = false;
        if (s.in_mission) {
            rs = RulesetState(pc);
            hud_up = Flag(Obj(Obj(pc, "Pres"), "m_kTacticalHUD"), "bIsVisible");
            if (rs == "CreateTacticalGame" || rs == "PostCreateTacticalGame" || rs == "CreateChallengeGame" ||
                (rs == "LoadTacticalGame" && !hud_up)) {
                s.in_mission = false;
                // the HUD hidden for a moment while a load finishes (a camera move) put AWAITING DEPLOYMENT between two
                // correct pages (montotech, 0.4.37): the same squad as on screen keeps its page
                s.keep_shown = SameSquad(s, shown);
            }
        }
        // the mission's end: MISSION COMPLETE / MISSION FAILED in AWAITING DEPLOYMENT's place from the game's summary screen on the
        // map, through the load, to the end of the After Action Report on the Avenger (montotech, 0.4.33; the report read live:
        // UIAfterAction on the strategy screen stack). Won or lost from the mission's battle data, as the game records it
        const int outcome = !battle ? 0 : Flag(battle, "bLocalPlayerWon") && !Flag(battle, "bMissionAborted") ? 1 : 2;
        const std::string pcc = ClassName(pc);
        const bool aar = pcc == "XComHeadquartersController" && ScreenOpen(pc, "UIAfterAction");
        if (pcc == "XComTacticalController" && ScreenOpen(pc, "UIMissionSummary")) { s.in_mission = false; s.result = outcome; }
        // the game's own end of the mission, on the map before any summary or load: the card from there (montotech, 1.0.0: a
        // retaliation's success showed the Avenger page through the flight home; the Avenger-side check below came too early)
        if (pcc == "XComTacticalController" && rs == "EndTacticalGame" && battle) { s.in_mission = false; s.result = outcome; }
        if (aar) s.result = outcome;
        s.outcome = outcome;
        s.hq_side = pcc == "XComHeadquartersController";
        s.aar = aar;
        s.hq_control = s.hq_side && (ScreenOpen(pc, "UIFacilityGrid", true) || ScreenOpen(pc, "UIStrategyMap", true));
        s.rules = rs;
        s.hud_up = hud_up;
        s.load_movie = Flag(eng, "bStartedLoadMapMovie");
        // the objective markers: the game's indicator arrows (world units) as tiles
        int best = 0;   // a pawn mid-move is off its tile: take the origin the most pawns agree on (within a quarter tile)
        for (const auto& [x, y] : origins) {
            int agree = 0;
            for (const auto& [x2, y2] : origins) agree += std::fabs(x - x2) < 24 && std::fabs(y - y2) < 24;
            if (agree > best) { best = agree; world_x = x; world_y = y; world_ok = true; }
        }
        for (const auto& [oid, a] : arrows) {
            const Prop lp = P(a, "Location");
            if (!lp.ok || Flag(a, "bRemoved") || !world_ok || int(s.marks.size()) >= MaxMarks) continue;
            const float x = F(a + lp.offset), y = F(a + lp.offset + 4);
            if (!std::isfinite(x) || !std::isfinite(y) || (x == 0 && y == 0)) continue;
            s.marks.emplace_back((x - world_x) / TileUnits, (y - world_y) / TileUnits);
        }
        // the game's selection and its ability bar
        s.yaw = CameraYaw(pc, shown.yaw);
        live_pc = pc;
        const Prop cu = P(pc, "ControllingUnit");
        s.active = cu.ok ? I(pc + cu.offset) : 0;
        if (s.in_mission) { Abilities(pc, s); FreeActions(pc, s); }
        // the HQ is in the history before the game is: during the start-up videos and at the main menu the Avenger page flashed
        // (montotech, 0.4.7). The strategy controller only exists on the Avenger, as the tactical one only on the map
        if (!s.in_mission && !aar && hq && ClassName(pc) == "XComHeadquartersController") { std::sort(goals.begin(), goals.end()); Strategy(hq, alien, gtime, campaign, missions, factions, chosen, regions, coverts, goals, s.hq); }
        if (s.in_mission) {
            diag = "ready";
        } else if (!s.squad.empty()) {
            diag = "squad found, waiting: " + ClassName(pc) + ", rules " + (rs.empty() ? std::string("?") : rs) + (hud_up ? ", hud up" : ", hud hidden");
        } else {
            diag = "no squad on the map (" + std::to_string(current.size()) + " objects in " + std::to_string(frames_seen.size()) +
                   " frames, " + std::to_string(units.size()) + " units, squad player " + std::to_string(squad_player) + ")";
        }
        now = std::move(s);
    }

    // Each unit's cover, from its visualizer (XGUnit.m_eCoverState: ECoverState None, Low*, High*). The visualizers are in
    // XComGameStateHistory.VisualizerMap, a TMap<int, Actor>: elements of 24 bytes (key, pad, value, hash links), each checked
    // to be an XGUnit whose ObjectID is its key (read live on War of the Chosen 2026-12-16)
    std::unordered_map<s32, int> Cover(std::unordered_map<s32, std::pair<float, float>>& where, std::unordered_map<s32, bool>* visible = nullptr) {
        std::unordered_map<s32, int> out;
        const Prop vm = P(history, "VisualizerMap");
        if (!vm.ok) return out;
        const u64 d = Q(history + vm.offset);
        const s32 n = I(history + vm.offset + 8);
        for (s32 k = 0; Addr(d) && k < n && k < 4096; ++k) {
            const u64 e = d + 24 * u64(k);
            const s32 key = I(e);
            const u64 v = Q(e + 8);
            if (!Ptr(v) || ClassName(v) != "XGUnit" || Int(v, "ObjectID") != key) continue;
            // on screen now (XGUnit.m_bVisible: on for the Lost beside the squad, off for those out of its sight and for a Chosen that
            // slipped away; read live on War of the Chosen, montotech 1.0.1)
            if (visible) (*visible)[key] = Flag(v, "m_bVisible");
            if (const u64 pawn = Obj(v, "m_kPawn"); Ptr(pawn))
                if (const Prop lp = P(pawn, "Location"); lp.ok) where[key] = {F(pawn + lp.offset), F(pawn + lp.offset + 4)};
            const Prop cs = P(v, "m_eCoverState");
            if (!cs.ok) continue;
            const u8 c = B(v + cs.offset);
            out[key] = c == 0 ? 0 : (c == 1 || c == 2 || c == 7 || c == 8) ? 1 : (c >= 3 && c <= 6) ? 2 : -1;
        }
        return out;
    }

    // ---- the Avenger ----------------------------------------------------------------------------------------------------------
    // TDateTime (X2StrategyGameRulesetDataStructures): m_fTime (seconds into the day), m_iDay, m_iMonth, m_iYear (read live on War of
    // the Chosen 2026-12-16: 0.0, 1, 3, 2035 = 1 March 2035 at the campaign's start). As hours since 1970, for differences
    static s64 DaysFromCivil(s64 y, unsigned m, unsigned d) {
        y -= m <= 2;
        const s64 era = (y >= 0 ? y : y - 399) / 400;
        const unsigned yoe = unsigned(y - era * 400);
        const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return era * 146097 + s64(doe) - 719468;
    }
    static void CivilFromDays(s64 z, s32& y, s32& m, s32& d) {
        z += 719468;
        const s64 era = (z >= 0 ? z : z - 146096) / 146097;
        const unsigned doe = unsigned(z - era * 146097);
        const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
        const unsigned mp = (5 * doy + 2) / 153;
        d = s32(doy - (153 * mp + 2) / 5 + 1);
        m = s32(mp < 10 ? mp + 3 : mp - 9);
        y = s32(s64(yoe) + era * 400 + (m <= 2));
    }
    bool DateAt(u64 at, double& hours, s32* ymd = nullptr) {
        const float t = F(at);
        const s32 d = I(at + 4), m = I(at + 8), y = I(at + 12);
        if (y < 1900 || y > 2200 || m < 1 || m > 12 || d < 1 || d > 31 || !std::isfinite(t)) return false;
        hours = double(DaysFromCivil(y, unsigned(m), unsigned(d))) * 24.0 + double(t) / 3600.0;
        if (ymd) { ymd[0] = y; ymd[1] = m; ymd[2] = d; }
        return true;
    }
    bool Date(u64 obj, const char* name, double& hours, s32* ymd = nullptr) {
        const Prop p = P(obj, name);
        return p.ok && DateAt(obj + p.offset, hours, ymd);
    }
    // A localized string with the game's <XGParam:.../> tags filled in where we can: a region name with the Blacksite's region (the
    // one objective seen with a tag: "Make Contact with <XGParam:StrValue0/!WorldRegionName/>"), any other tag dropped
    std::string GameText(std::string t, const std::vector<u64>& missions) {
        for (size_t a; (a = t.find("<XGParam:")) != std::string::npos;) {
            const size_t e = t.find("/>", a);
            if (e == std::string::npos) { t.erase(a); break; }
            std::string fill;
            if (t.compare(a, e - a, "WorldRegionName") != 0 && t.substr(a, e - a).find("WorldRegionName") != std::string::npos) {
                for (u64 m : missions)
                    if (Lower(NameOf(m, "Source")).find("blacksite") != std::string::npos)
                        if (const Prop rg = P(m, "Region"); rg.ok) fill = FocusName(Current(I(m + rg.offset)));
                if (fill.empty()) fill = "the region";
            }
            t.replace(a, e + 2 - a, fill);
        }
        return t;
    }
    // what a project, a dark event or the like is about: a unit's name, else its template's display name
    std::string FocusName(u64 so) {
        if (!so) return {};
        const std::string c = ClassName(so);
        if (c == "XComGameState_Unit") return Upper(Str(so, "strFirstName") + " " + Str(so, "strLastName"));
        // an excavation's room: its special feature's name, as the game lists it (read live: SpecialRoomFeature_AlienDebris,
        // X2SpecialRoomFeatureTemplate.UnclearedDisplayName "Alien Debris"; the Events row had no name: montotech, 1.0.0)
        if (c == "XComGameState_HeadquartersRoom") {
            const Prop sf = P(so, "SpecialFeature");
            const u64 ft = sf.ok ? TemplateNamed(I(so + sf.offset)) : 0;
            std::string n = ft ? Str(ft, "UnclearedDisplayName") : "";
            if (n.empty() && sf.ok) { n = Pretty(NameOf(so, "SpecialFeature")); if (n.rfind("Special Room Feature ", 0) == 0) n = n.substr(21); }
            return Upper(n);
        }
        u64 t = Obj(so, "m_Template");
        if (!t) t = Obj(so, "m_ItemTemplate");
        // after a load the game links a state to its template only when it first needs it: until then by name (a dark event stood as
        // DARKEVENT_INFILTRATOR: montotech, 1.3.6)
        if (!t) if (const Prop tn = P(so, "m_TemplateName"); tn.ok) t = TemplateNamed(I(so + tn.offset));
        std::string n = t ? Str(t, "DisplayName") : "";
        if (n.empty() && t) n = Str(t, "FriendlyName");
        if (n.empty()) n = Pretty(NameOf(so, "m_TemplateName"));
        return Upper(n);
    }
    static std::string MissionKind(const std::string& s) {   // X2MissionSourceTemplate names, as the Geoscape calls them
        return s == "GuerillaOp" ? "GUERRILLA OP" : s == "Retaliation" ? "RETALIATION" : s == "SupplyRaid" ? "SUPPLY RAID"
               : s == "Council" ? "COUNCIL MISSION" : s == "LandedUFO" ? "LANDED UFO" : s == "AlienNetwork" ? "ALIEN FACILITY"
               : s == "Broadcast" ? "BROADCAST" : s == "BlackSite" ? "BLACKSITE" : s == "Forge" ? "THE FORGE" : s == "PsiGate" ? "PSI GATE"
               : s == "Final" ? "FINAL MISSION" : s == "ChosenStronghold" ? "CHOSEN STRONGHOLD" : s == "ChosenAmbush" ? "AMBUSH"
               : s == "ChosenAvengerAssault" ? "AVENGER DEFENSE" : s == "ResistanceOp" ? "RESISTANCE OP" : s == "RescueSoldier" ? "RESCUE"
               : s == "LostAndAbandoned" ? "LOST AND ABANDONED" : s == "Start" ? "GATECRASHER" : Upper(Pretty(s));
    }
    // the companion's own mission-kind icon (design/assets.py ms_*) for an X2MissionSourceTemplate name without its prefix
    static std::string MissionIcon(const std::string& src) {
        const std::string s = Lower(src);   // the case varies: the Blacksite did not match "BlackSite" live
        const auto has = [&](const char* k) { return s.find(k) != std::string::npos; };
        const char* e = has("chosen") ? "head_chosen" : has("guerill") || has("guerrill") ? "ms_guerrilla" : has("retaliation") ? "ms_retaliation"
                        : has("supply") ? "ms_supply" : has("council") ? "ms_council" : has("ufo") ? "ms_ufo"
                        : has("network") || has("broadcast") || has("blacksite") || has("forge") || has("psigate") || s == "final" ? "ms_facility"
                        : has("resistance") || has("rescue") || has("lost") ? "ms_resistance" : "ms_generic";
        return std::string("file:img/") + e + ".png";
    }
    static std::string ProjectKind(const std::string& cls) {   // XComGameState_HeadquartersProject<what>
        const std::string w = cls.rfind("XComGameState_HeadquartersProject", 0) == 0 ? cls.substr(33) : cls;
        return w == "BuildFacility" ? "CONSTRUCTION" : w == "UpgradeFacility" ? "UPGRADE" : w == "ClearRoom" ? "EXCAVATION"
               : w == "HealSoldier" ? "INFIRMARY" : w == "TrainRookie" ? "TRAINING" : w == "RespecSoldier" ? "RETRAINING"
               : w == "PsiTraining" ? "PSI LAB" : w == "BondSoldiers" ? "BONDING" : w == "RemoveTraits" ? "RECOVERY"
               : w == "BuildItem" ? "BUILDING" : w == "TrainSkill" ? "TRAINING" : w == "RecoverWill" ? "RECOVERY"
               : w == "UpgradeFacility" ? "UPGRADE" : Upper(Pretty(w));
    }

    u64 res_hq = 0;   // XComGameState_HeadquartersResistance, from the last state read (the supply drop)

    static constexpr const char* months[] = {"JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE", "JULY", "AUGUST", "SEPTEMBER",
                                             "OCTOBER", "NOVEMBER", "DECEMBER"};
    double clock_shift = 0;   // hours from GMT to the clock's time zone, from the last state read
    static void ClockText(double local, Strat& out) {
        const s64 day = s64(std::floor(local / 24.0));
        const int mins = int(std::floor((local - double(day) * 24.0) * 60.0 + 1e-6));
        s32 y = 0, m = 1, d = 1;
        CivilFromDays(day, y, m, d);
        out.date = std::string(months[std::clamp(m, 1, 12) - 1]) + " " + std::to_string(d) + ", " + std::to_string(y);
        const int hh = mins / 60 % 24, mm = mins % 60;
        char t[16];
        std::snprintf(t, sizeof t, "%d:%02d %s", hh % 12 == 0 ? 12 : hh % 12, mm, hh < 12 ? "AM" : "PM");
        out.time = t;
    }
    bool GeoscapeDate(double& hours, s32* ymd) {
        const u64 geo = Obj(Obj(Obj(Obj(live_pc, "WorldInfo"), "Game"), "m_kGameCore"), "m_kGeoscape");
        return ClassName(geo) == "XGGeoscape" && Date(geo, "m_kDateTime", hours, ymd);
    }
    // The clock alone, every tick: while the Geoscape scans, the game's own moves 30 times a second, and with the rest of the state it
    // moved 7 to 8 times here (both screens recorded, montotech, 1.3.9)
    void Clock() {
        double h = 0;
        s32 ymd[3]{};
        if (GeoscapeDate(h, ymd)) ClockText(h + clock_shift, shown.hq);
    }

    void Strategy(u64 hq, u64 alien, u64 gtime, u64 campaign, const std::vector<u64>& missions, const std::vector<u64>& factions,
                  const std::vector<u64>& chosen, const std::vector<u64>& regions, const std::vector<u64>& coverts,
                  const std::vector<std::pair<s32, u64>>& goals, Strat& out) {
        double now_h = 0;
        s32 ymd[3]{};
        // the clock: the Geoscape's own date-time runs live (XGGeoscape.m_kDateTime, via WorldInfo.Game.m_kGameCore.m_kGeoscape);
        // the history's GameTime only moves when a state is committed (read live 2026-12-16: the history stood still while the
        // Geoscape's moved ~88 game minutes between two reads), so it is only the fallback
        const bool have_now = GeoscapeDate(now_h, ymd)
                              || (gtime && Date(gtime, "CurrentTime", now_h, ymd));
        if (have_now) {
            // the game's clock is GMT; it shows the time where the Avenger is: an hour per 24th of the map's width from the middle
            // (read live: GMT 05:22 on 4 March, the Avenger at x 0.095, the clock at 7:22 PM on 3 March: 10 hours back)
            const Prop loc = P(hq, "Location");
            const float x = loc.ok ? F(hq + loc.offset) : 0.5f;
            clock_shift = double(std::lround((double(std::clamp(x, 0.0f, 1.0f)) - 0.5) * 24.0));
            ClockText(now_h + clock_shift, out);
        }
        auto left = [&](u64 obj, const char* name) {
            double h = 0;
            if (!have_now || !Date(obj, name, h)) return -1;
            const double d = h - now_h;
            return d < 0 || d > 24.0 * 400 ? -1 : int(std::ceil(d));
        };
        // resources: the HQ's inventory items by template
        const Prop inv = P(hq, "Inventory");
        if (inv.ok)
            for (s32 id : Refs(hq + inv.offset)) {
                const u64 it = Current(id);
                if (!it) continue;
                const std::string t = NameOf(it, "m_TemplateName");
                const int q = Int(it, "Quantity");
                if (t == "Supplies") out.supplies = q;
                else if (t == "Intel") out.intel = q;
                else if (t == "AlienAlloy") out.alloys = q;
                else if (t == "EleriumDust") out.elerium = q;
                else if (t == "EleriumCore") out.cores = q;
            }
        // power: what the facilities make and use (XComGameState_FacilityXCom.PowerOutput, read live: the Power Core +15, the rest -1
        // each = 6 / 15 on the game's bar); with their names and staff for the engineering page
        const Prop fp = P(hq, "Facilities");
        int upkeep = 0;   // a month, off the income below
        if (fp.ok)
            for (s32 id : Refs(hq + fp.offset)) {
                const u64 f = Current(id);
                if (!f) continue;
                upkeep += Int(f, "UpkeepCost");
                Fac fc;
                fc.power = Int(f, "PowerOutput");
                (fc.power >= 0 ? out.power_made : out.power_used) += std::abs(fc.power);
                fc.name = FocusName(f);
                fc.tmpl = NameOf(f, "m_TemplateName");
                const Prop sl = P(f, "StaffSlots");
                if (sl.ok)
                    for (s32 sid : Refs(f + sl.offset)) {
                        const u64 so = Current(sid);
                        if (!so) continue;
                        // the Avenger Report's STAFF column, slot by slot as the game words it (read live: Engineering's SPARK slot
                        // "LOCKED: BUILD SPARK"): the slot template's LockedText, the soldier or engineer in it, or its EmptyText
                        const Prop tn = P(so, "m_TemplateName");
                        const u64 st = tn.ok ? TemplateNamed(I(so + tn.offset)) : 0;
                        const Prop as = P(so, "AssignedStaff");
                        const s32 who = as.ok ? I(so + as.offset) : 0;
                        std::string txt = Flag(so, "bIsLocked") ? (st ? Str(st, "LockedText") : "") : who > 0 ? FocusName(Current(who)) : (st ? Str(st, "EmptyText") : "");
                        if (st && Flag(st, "bHideStaffSlot")) txt.clear();
                        if (!txt.empty()) fc.staff_text += (fc.staff_text.empty() ? "" : ",  ") + Upper(txt);
                        if (Flag(so, "bIsLocked")) continue;
                        ++fc.slots;
                        fc.staff += who > 0;
                    }
                // CONSTRUCTED ON: the starting facilities say CORE FACILITY, the rest the day they were finished
                const u64 ft = Obj(f, "m_Template") ? Obj(f, "m_Template") : TemplateNamed(I(f + P(f, "m_TemplateName").offset));
                double bh = 0;
                s32 bd[3]{};
                if (ft && Flag(ft, "bIsCoreFacility")) fc.built = "CORE FACILITY";
                else if (Date(f, "ConstructionDateTime", bh, bd))
                    fc.built = std::string(months[std::clamp(bd[1], 1, 12) - 1]) + " " + std::to_string(bd[2]) + ", " + std::to_string(bd[0]);
                if (out.facilities.size() < 20) out.facilities.push_back(std::move(fc));
            }
        // research done, the latest first
        if (const Prop tr = P(hq, "TechsResearched"); tr.ok) {
            const std::vector<s32> done = Refs(hq + tr.offset);
            out.techs_count = int(done.size());
            for (auto it = done.rbegin(); it != done.rend() && out.techs_done.size() < 8; ++it)
                if (const u64 t = Current(*it)) out.techs_done.push_back(FocusName(t));
        }
        // the supply drop (the resistance's month end), first on the list as the game's event queue has it on the Geoscape
        if (res_hq) {
            Proj sd;
            sd.kind = "RESISTANCE";
            sd.name = "SUPPLY DROP";
            sd.hours = left(res_hq, "MonthIntervalEndTime");
            if (sd.hours >= 0) out.projects.push_back(std::move(sd));
        }
        // projects: research (the one under way or waiting, not the proving ground or the shadow chamber), the rest as a list
        std::unordered_map<s32, int> unit_hours;   // a soldier's project (infirmary, training): its hours left
        const Prop pr = P(hq, "Projects");
        if (pr.ok)
            for (s32 id : Refs(hq + pr.offset)) {
                const u64 so = Current(id);
                if (!so) continue;
                const std::string c = ClassName(so);
                // will recovery: WotC keeps one running on every soldier, Ready ones too, and the game lists none of them (montotech,
                // 0.4.10: three READY soldiers showed as RECOVERY). Their hours are not the soldier's days out either
                if (c == "XComGameState_HeadquartersProjectRecoverWill") continue;
                Proj j;
                const Prop f = P(so, "ProjectFocus");
                j.focus = f.ok ? I(so + f.offset) : 0;
                const u64 focus = Current(j.focus);
                j.name = FocusName(focus);
                const bool paused = Flag(so, "bForcePaused") || Int(so, "WorkPerHour") <= 0;
                j.hours = paused ? -1 : left(so, "CompletionDateTime");
                if (focus && ClassName(focus) == "XComGameState_Unit") unit_hours[j.focus] = j.hours;
                if (c == "XComGameState_HeadquartersProjectResearch" && !Flag(so, "bProvingGroundProject") && !Flag(so, "bShadowProject")) {
                    // two kinds of paused research (read live, 1.3.8): one put aside for another (bForcePaused), which the game keeps and does
                    // not list, and one that waits while a Shadow Chamber project has the labs (0 work an hour): the game lists it as
                    // "PAUSED: TECH: Elerium", and here it said NO RESEARCH UNDER WAY (montotech)
                    if (Flag(so, "bForcePaused") || (paused && !out.research.kind.empty())) continue;
                    j.kind = "RESEARCH";
                    out.research = std::move(j);
                    continue;
                }
                j.kind = c == "XComGameState_HeadquartersProjectResearch" ? (Flag(so, "bShadowProject") ? "SHADOW CHAMBER" : "PROVING GROUND")
                                                                         : ProjectKind(c);
                if (out.projects.size() < size_t(MaxProjects)) out.projects.push_back(std::move(j));
            }
        // the crew: soldiers for the roster, engineers and scientists counted
        const Prop crew = P(hq, "Crew");
        if (crew.ok)
            for (s32 id : Refs(hq + crew.offset)) {
                const u64 u = Current(id);
                if (!u) continue;
                const std::string t = NameOf(u, "m_TemplateName");
                // the game's ENG and SCI leave Shen and Tygan out (its bar: ENG 0, SCI 0 at the start, montotech 0.4.6)
                if (t == "Engineer") { ++out.engineers; continue; }
                if (t == "Scientist") { ++out.scientists; continue; }
                const u64 cls = Obj(u, "m_SoldierClassTemplate");
                const std::string cname = NameOf(u, "m_SoldierClassTemplateName");
                if (!cls && (cname.empty() || cname == "None")) continue;   // Bradford, Shen, Tygan and the like
                Crew m;
                const std::string nick = Str(u, "strNickName");
                m.name = Upper(Str(u, "strFirstName") + (nick.empty() ? "" : " '" + nick + "'") + " " + Str(u, "strLastName"));
                m.rank = std::clamp(Int(u, "m_SoldierRank"), 0, 8);
                m.cls = Upper(cls ? Str(cls, "DisplayName") : Pretty(cname));
                m.emblem = ClassEmblem(Lower(cls ? NameOf(cls, "DataName") : cname));
                const Prop st = P(u, "HQStatus"), ms = P(u, "MentalState");
                int status = st.ok ? B(u + st.offset) : 0;
                const int mental = ms.ok ? B(u + ms.offset) : 2;
#if XCOM_TITLE_ID == 0x0100D0B00FB74001
                // XCOM 2's ESoldierStatus has no CovertAction (read live 2026-12-16: Active, OnMission, PsiTesting, PsiTraining,
                // Training, Healing, Dead): moved onto War of the Chosen's numbers below (a wounded soldier read as TRAINING)
                if (status >= 2) ++status;
#endif
                switch (status) {   // ESoldierStatus (read live): Active, OnMission, CovertAction, PsiTesting, PsiTraining, Training, Healing, Dead
                case 1: m.status = "ON MISSION"; m.tone = 3; break;
                case 2: m.status = "COVERT OP"; m.tone = 3; break;
                case 3: m.status = "PSI TESTING"; m.tone = 1; break;
                case 4: m.status = "PSI TRAINING"; m.tone = 1; break;
                case 5: m.status = "TRAINING"; m.tone = 1; break;
                case 6: m.status = "WOUNDED"; m.tone = 2; break;
                case 7: continue;
                default:   // EMentalState: Shaken, Tired, Ready
                    if (mental == 0) { m.status = "SHAKEN"; m.tone = 2; }
                    else if (mental == 1) { m.status = "TIRED"; m.tone = 1; }
                    else { m.status = "READY"; m.tone = 0; }
                }
                if (const auto h = unit_hours.find(id); h != unit_hours.end() && h->second > 0 && status != 0) {
                    m.status += " \xC2\xB7 " + std::to_string((h->second + 23) / 24) + "D";   // WOUNDED · 12D (a middle dot: montotech, 0.4.7)
                    m.hours = h->second;
                }
                if (out.roster.size() < size_t(MaxRoster)) out.roster.push_back(std::move(m));
            }
        // the Avenger Report's STATUS column (read live in XCOM 2: the Armory "Available: 9, Wounded: 1, Unavailable: 0", Research
        // "Modular Weapons: 1 Day"): the soldiers by state, else the work under way there, its days rounded up as the game does
        {
            auto game_days = [](int h) { const int d = std::max(1, (h + 23) / 24); return std::to_string(d) + (d == 1 ? " DAY" : " DAYS"); };
            auto work = [&](const char* kind) -> std::string {
                for (const Proj& j : out.projects)
                    if (j.kind == kind) return j.name + (j.hours < 0 ? ": PAUSED" : ": " + game_days(j.hours));
                return {};
            };
            int ready = 0, hurt = 0, away = 0;
            for (const Crew& c : out.roster) (c.tone == 2 ? hurt : c.tone == 3 ? away : ready) += 1;
            for (Fac& f : out.facilities) {
                if (f.tmpl == "Hangar")
                    f.status = "AVAILABLE: " + std::to_string(ready) + ",  WOUNDED: " + std::to_string(hurt) + ",  UNAVAILABLE: " + std::to_string(away);
                else if (f.tmpl == "PowerCore" && !out.research.kind.empty())
                    f.status = out.research.name + (out.research.hours < 0 ? ": PAUSED" : ": " + game_days(out.research.hours));
                else if (f.tmpl == "ProvingGround") f.status = work("PROVING GROUND");
                else if (f.tmpl == "ShadowChamber") f.status = work("SHADOW CHAMBER");
                else if (f.tmpl == "PsiChamber") f.status = work("PSI LAB");
                else if (f.tmpl == "OfficerTrainingSchool") f.status = work("TRAINING");
                else if (f.tmpl == "AdvancedWarfareCenter") f.status = work("RETRAINING");
            }
        }
        // the command room's Objectives (XCOM 2's Command page): each main objective under way that the game reveals, its long text,
        // and its sub objectives under way (read live: "Contact the Resistance in the Blacksite Region", sub objective "Research
        // Resistance Communications"; the next one, not started yet, is not listed, as in the game)
        for (const auto& [gid, g] : goals) {
            if (out.goals.size() >= 3) break;
            const Prop os = P(g, "ObjState"), tn = P(g, "m_TemplateName");
            if (!os.ok || !tn.ok || B(g + os.offset) != 1 || !Flag(g, "bIsRevealed")) continue;
            const u64 t = TemplateNamed(I(g + tn.offset));
            if (!t || !Flag(t, "bMainObjective") || Flag(t, "bNeverShowObjective")) continue;
            Goal o;
            o.title = Upper(GameText(Str(t, "Title", 160), missions));
            if (o.title.empty()) continue;
            o.desc = GameText(Str(t, "LocLongDescription", 600), missions);
            if (const Prop so = P(g, "SubObjectives"); so.ok)
                for (s32 sid : Refs(g + so.offset)) {
                    const u64 sg = Current(sid);
                    const Prop ss = P(sg, "ObjState"), stn = P(sg, "m_TemplateName");
                    if (!sg || !ss.ok || !stn.ok || B(sg + ss.offset) != 1 || o.subs.size() >= 3) continue;
                    const u64 st = TemplateNamed(I(sg + stn.offset));
                    const std::string ti = st ? Upper(GameText(Str(st, "Title", 160), missions)) : "";
                    if (!ti.empty() && !Flag(st, "bNeverShowObjective")) o.subs.emplace_back(ti, GameText(Str(st, "LocLongDescription", 600), missions));
                }
            out.goals.push_back(std::move(o));
        }
        // the Avatar project: the aliens' own doom and what their available sites hold, out of the difficulty's maximum
        if (alien) {
            out.doom = Int(alien, "Doom");
            out.doom_seen = Flag(alien, "bHasSeenDoomMeter");
            // (a site that is done keeps its Available and its doom with bRemoved set: a destroyed facility's 2 still counted, 9 / 12
            // for the game's 7: montotech, 1.3.3)
            for (u64 m : missions) if (Flag(m, "Available") && !Flag(m, "bRemoved")) out.doom += Int(m, "Doom");
            const Prop mx = P(alien, "AlienHeadquarters_DoomMaxValue");
            const int diff = campaign ? Int(campaign, "DifficultySetting") : 1;
            if (mx.ok) {
                const u64 d = Q(alien + mx.offset);
                const s32 n = I(alien + mx.offset + 8);
                if (Addr(d) && n > 0 && n < 16) out.doom_max = std::clamp(I(d + 4 * u64(std::clamp(diff, 0, n - 1))), 1, 24);
            }
            const Prop de = P(alien, "ActiveDarkEvents");
            if (de.ok)
                for (s32 id : Refs(alien + de.offset)) {
                    const u64 e = Current(id);
                    if (!e || out.dark.size() >= size_t(MaxDark)) continue;
                    Proj j;
                    j.kind = "DARK EVENT";
                    j.name = FocusName(e);
                    j.hours = left(e, "EndDateTime");
                    out.dark.push_back(std::move(j));
                }
        }
        // income: the supply drop of every region in contact (EResistanceLevelType: Locked, Unlocked, Contact, Outpost; read live:
        // the starting region at Outpost with 175 = the game's +$175)
        for (u64 r : regions) {
            const Prop lv = P(r, "ResistanceLevel");
            if (!lv.ok || B(r + lv.offset) < 2) continue;
            ++out.contacts;
            out.income += Int(r, "BaseSupplyDrop") + Int(r, "POISupplyBonusDelta") + Int(r, "RetaliationSupplyDelta") + Int(r, "ChosenSupplyDropDelta");
        }
        // less what the facilities cost a month, as the game's top bar has it (read live on War of the Chosen, 1.3.3: 328 from the
        // regions, -37 the Chosen's, -100 upkeep = the game's +$191)
        out.income -= upkeep;
        // the Geoscape: missions on offer, with the region and the time they stay
        for (u64 m : missions) {
            if (!Flag(m, "Available") || Flag(m, "bRemoved") || out.missions.size() >= 6 || NameOf(m, "Source") == "MissionSource_Start") continue;   // Gatecrasher stays "available" once done
            Site st;
            std::string src = NameOf(m, "Source");
            if (src.rfind("MissionSource_", 0) == 0) src = src.substr(14);
            st.kind = MissionKind(src);
            st.icon = MissionIcon(src);
            const Prop gm = P(m, "GeneratedMission");
            u32 sz = 0;
            if (const u64 gs = gm.ok ? InnerStructOf(gm, sz) : 0)
                if (const Prop op = SP(gs, "BattleOpName"); op.ok) st.name = Upper(FString(m + gm.offset + op.offset));
            const Prop rg = P(m, "Region");
            if (const u64 r = rg.ok ? Current(I(m + rg.offset)) : 0) st.region = FocusName(r);
            st.hours = Flag(m, "Expiring") ? left(m, "ExpirationDateTime") : -1;
            out.missions.push_back(std::move(st));
        }
        // a covert action as the game names it (montotech, 1.0.0: the Command page showed COVERTACTION_FINDFACTION): its template's
        // ActionObjective with the game's blanks filled, the Chosen the offering faction hunts (<XGParam:StrValue0/!ChosenClass/>,
        // "Hunt the Chosen ...: Part I") and the soldier a rescue is for (<XGParam:StrValue1/!RewardDesc/>); a blank it cannot fill
        // goes with the ": " before it
        const auto covert_name = [&](u64 c) {
            const u64 t = Obj(c, "m_Template");
            std::string n = t ? Str(t, "ActionObjective", 160) : "";
            if (n.empty()) return Upper(Pretty(NameOf(c, "m_TemplateName")));
            const Prop fp = P(c, "Faction");
            const s32 fac = fp.ok ? I(c + fp.offset) : 0;
            const auto fill = [&](const char* key, const std::string& v) {
                const size_t a = n.find("<XGParam:");
                for (size_t at = a; at != std::string::npos; at = n.find("<XGParam:", at + 1)) {
                    const size_t e = n.find("/>", at);
                    if (e == std::string::npos) break;
                    if (n.compare(at, e - at, key) != 0 && n.substr(at, e - at).find(key) == std::string::npos) continue;
                    size_t from = at, to = e + 2;
                    if (v.empty() && from >= 2 && n.compare(from - 2, 2, ": ") == 0) from -= 2;
                    else if (v.empty() && from >= 1 && n[from - 1] == ' ') from -= 1;   // "Hunt the Chosen : Part I" otherwise
                    n.replace(from, to - from, v);
                    return;
                }
            };
            std::string kind;
            for (u64 ch : chosen) {
                const Prop rf = P(ch, "RivalFaction");
                if (rf.ok && fac > 0 && I(ch + rf.offset) == fac) {
                    kind = NameOf(ch, "m_TemplateName");
                    if (kind.rfind("Chosen_", 0) == 0) kind = kind.substr(7);
                    break;
                }
            }
            fill("!ChosenClass", kind);
            std::string who;
            if (const Prop rr = P(c, "RewardRefs"); rr.ok)
                for (s32 id : Refs(c + rr.offset)) {
                    const u64 r = Current(id);
                    const Prop ro = r ? P(r, "RewardObjectReference") : Prop{};
                    const u64 u = ro.ok ? Current(I(r + ro.offset)) : 0;
                    if (u && ClassName(u) == "XComGameState_Unit") {
                        const std::string f = Str(u, "strFirstName"), l = Str(u, "strLastName");
                        who = f + (f.empty() || l.empty() ? "" : " ") + l;
                        break;
                    }
                }
            fill("!RewardDesc", who);
            while (n.find("<XGParam:") != std::string::npos) {   // any other blank
                const size_t at = n.find("<XGParam:"), e = n.find("/>", at);
                if (e == std::string::npos) break;
                n.erase(at >= 2 && n.compare(at - 2, 2, ": ") == 0 ? at - 2 : at, e + 2 - (at >= 2 && n.compare(at - 2, 2, ": ") == 0 ? at - 2 : at));
            }
            return Upper(Plain(n));
        };
        // the faction that offers it (Faction_Reapers: REAPERS), in the list's first column (ON OFFER said nothing: the list is the
        // offers, the one under way has its own card)
        const auto covert_faction = [&](u64 c) {
            const Prop fp = P(c, "Faction");
            const u64 f = fp.ok ? Current(I(c + fp.offset)) : 0;
            std::string t = f ? NameOf(f, "m_TemplateName") : "";
            if (t.rfind("Faction_", 0) == 0) t = t.substr(8);
            return Upper(t);
        };
        // covert actions: under way first, then what the Ring offers
        for (int pass = 1; pass < 2; ++pass)   // offers only: the one under way has its own card (0.4.13)
            for (u64 c : coverts) {
                const bool started = Flag(c, "bStarted") && !Flag(c, "bCompleted");
                if (pass == 0 ? !started : (started || !Flag(c, "bAvailable") || Flag(c, "bCompleted")) || out.covert.size() >= 6) continue;
                Proj j;
                j.kind = started ? "UNDER WAY" : covert_faction(c);
                j.name = covert_name(c);
                j.hours = started ? left(c, "EndDateTime") : -1;
                out.covert.push_back(std::move(j));
            }
        // Command page (montotech, 0.4.13): each faction's resistance orders, the covert action under way in full, the Chosen's traits
        const auto names_in = [&](u64 o, const char* arr, const char* field) {   // a TArray<FName> of template names -> their text
            std::string out_;
            const Prop a = P(o, arr);
            if (!a.ok) return out_;
            const u64 d = Q(o + a.offset);
            const s32 n = I(o + a.offset + 8);
            for (s32 k = 0; Ptr(d) && k < n && k < 12; ++k) {
                const u64 t = TemplateNamed(I(d + 8 * u64(k)));
                std::string nm = Upper(t ? Str(t, field) : Name(I(d + 8 * u64(k))));
                if (!nm.empty()) out_ += (out_.empty() ? "" : ",  ") + nm;
            }
            return out_;
        };
        for (u64 f : factions)
            if (Flag(f, "bMetXCom")) {
                const Prop inf = P(f, "Influence");
                out.factions.emplace_back(Upper(Str(f, "FactionName")), inf.ok ? B(f + inf.offset) : 0);
                std::string orders;
                if (const Prop cs = P(f, "CardSlots"); cs.ok)
                    for (s32 id : Refs(f + cs.offset)) {
                        const u64 card = id > 0 ? Current(id) : 0;
                        const u64 t = card ? Obj(card, "m_Template") : 0;
                        const std::string nm = t ? Upper(Str(t, "DisplayName")) : "EMPTY SLOT";
                        orders += (orders.empty() ? "" : ",  ") + (nm.empty() ? std::string("EMPTY SLOT") : nm);
                    }
                out.faction_orders.push_back(orders.empty() ? "NO ORDER SLOTS" : orders);
            }
        for (u64 c : chosen)
            if (Flag(c, "bMetXCom")) {
                std::string t = NameOf(c, "m_TemplateName");   // Chosen_Assassin
                if (t.rfind("Chosen_", 0) == 0) t = t.substr(7);
                out.chosen.emplace_back("THE " + Upper(t), Int(c, "CurrentKnowledgeLevel"));
                out.chosen_strong.push_back(names_in(c, "Strengths", "LocFriendlyName"));
                out.chosen_weak.push_back(names_in(c, "Weaknesses", "LocFriendlyName"));
                // the regions it holds, and the hunt for its stronghold: the rival faction's three covert actions (GoldenPathActions)
                const Prop tr = P(c, "TerritoryRegions");
                const int held = tr.ok ? I(c + tr.offset + 8) : 0;
                std::string info = std::to_string(held) + (held == 1 ? " REGION" : " REGIONS");
                const Prop rf = P(c, "RivalFaction");
                const u64 fac = rf.ok ? Current(I(c + rf.offset)) : 0;
                const Prop gp = fac ? P(fac, "GoldenPathActions") : Prop{};
                if (Flag(c, "bDefeated")) info += "  -  DEFEATED";
                else if (const Prop sm = P(c, "StrongholdMission"); sm.ok && I(c + sm.offset) > 0) info += "  -  STRONGHOLD FOUND";
                else if (gp.ok) {
                    int done = 0, all = 0;
                    for (s32 id : Refs(fac + gp.offset)) { ++all; if (const u64 a = Current(id); a && Flag(a, "bCompleted")) ++done; }
                    if (all) info += "  -  HUNT " + std::to_string(done) + " OF " + std::to_string(all);
                }
                out.chosen_info.push_back(info);
            }
        for (u64 c : coverts) {
            if (!Flag(c, "bStarted") || Flag(c, "bCompleted")) continue;
            out.cv_on = true;
            out.cv_name = covert_name(c);
            out.cv_hours = left(c, "EndDateTime");
            if (const Prop ss = P(c, "StaffSlots"); ss.ok)
                for (s32 id : Refs(ss.ok ? c + ss.offset : 0)) {
                    const u64 slot = Current(id);
                    const Prop as = slot ? P(slot, "AssignedStaff") : Prop{};
                    const u64 u = as.ok ? Current(I(slot + as.offset)) : 0;
                    if (!u || ClassName(u) != "XComGameState_Unit") continue;
                    const std::string nm = Upper(Str(u, "strFirstName") + " " + Str(u, "strLastName"));
                    out.cv_staff += (out.cv_staff.empty() ? "" : ",  ") + nm;
                }
            if (const Prop rr = P(c, "RewardRefs"); rr.ok)
                for (s32 id : Refs(c + rr.offset)) {
                    const u64 r = Current(id);
                    if (!r) continue;
                    std::string nm = Upper(Str(r, "RewardString"));
                    if (nm.empty()) {
                        const u64 t = Obj(r, "m_Template");
                        nm = Upper(t ? Str(t, "DisplayName") : "");
                        const int q = Int(r, "Quantity");
                        if (!nm.empty() && q > 1) nm += " " + std::to_string(q);
                    }
                    if (!nm.empty()) out.cv_reward += (out.cv_reward.empty() ? "" : ",  ") + nm;
                }
            // CovertActionRisk: RiskTemplateName, ChanceToOccur (+ ChanceToOccurModifier); bOccurs (already rolled) is never read
            const Prop rk = P(c, "Risks");
            u32 elem = 0;
            const u64 st = InnerStruct(rk, elem);
            if (st && elem >= 0x14 && elem <= 0x80) {
                const Prop rn = SP(st, "RiskTemplateName"), ch = SP(st, "ChanceToOccur"), md = SP(st, "ChanceToOccurModifier");
                const u64 d = Q(c + rk.offset);
                const s32 n = I(c + rk.offset + 8);
                for (s32 k = 0; Ptr(d) && rn.ok && k < n && k < 8; ++k) {
                    const u64 e = d + u64(k) * elem;
                    const u64 t = TemplateNamed(I(e + rn.offset));
                    std::string nm = Upper(t ? Str(t, "RiskName") : Name(I(e + rn.offset)));
                    const int pct = std::clamp((ch.ok ? I(e + ch.offset) : 0) + (md.ok ? I(e + md.offset) : 0), 0, 100);
                    out.cv_risks += (out.cv_risks.empty() ? "" : ",  ") + nm + " " + std::to_string(pct) + "%";
                }
            }
            break;
        }
        out.ok = true;
    }

    void Objectives(u64 list, State& s) {
        const Prop arr = P(list, "ObjectiveDisplayInfos");
        u32 elem = 0;
        const u64 st = InnerStruct(arr, elem);
        if (!st || elem < 0x20 || elem > 0x400) return;
        const Prop label = SP(st, "DisplayLabel"), done = SP(st, "ShowCompleted"), failed = SP(st, "ShowFailed"),
                   hide = SP(st, "HideInTactical"), header = SP(st, "ShowHeader"), c_have = SP(st, "CounterHaveAmount"),
                   c_min = SP(st, "CounterHaveMin"), c_avail = SP(st, "CounterAvailableAmount"), c_lost = SP(st, "CounterLostAmount"),
                   c_img = SP(st, "CounterHaveImage"), dark = SP(st, "bIsDarkEvent");
        const u64 data = Q(list + arr.offset);
        const s32 num = I(list + arr.offset + 8);
        for (s32 k = 0; Addr(data) && k < num && k < 32; ++k) {
            const u64 e = data + u64(k) * elem;
            if (FlagAt(e, dark)) continue;   // the game lists these under ACTIVE DARK EVENTS; the page has its own section (montotech, 1.3.6)
            if (FlagAt(e, hide)) {   // the strategy game's objectives: what the Avenger's list shows (read live 2026-12-16)
                Objective o;
                o.text = Upper(label.ok ? FString(e + label.offset) : "");
                o.header = FlagAt(e, header);
                o.state = FlagAt(e, failed) ? 2 : FlagAt(e, done) ? 1 : 0;
                if (!o.text.empty() && s.hq_objectives.size() < MaxHqObjectives) s.hq_objectives.push_back(std::move(o));
                continue;
            }
            if (int(s.objectives.size()) >= MaxObjectives) continue;
            Objective o;
            if (c_have.ok && I(e + c_have.offset) >= 0) {   // the counters (montotech, 1.0.0: shown as "COUNTERLABEL")
                o.counter = true;
                o.have = I(e + c_have.offset);
                o.min = c_min.ok ? I(e + c_min.offset) : -1;
                o.avail = c_avail.ok ? std::max(0, I(e + c_avail.offset)) : 0;
                o.lost = c_lost.ok ? std::max(0, I(e + c_lost.offset)) : 0;
                o.civ = c_img.ok && Lower(FString(e + c_img.offset)).find("civilian") != std::string::npos;
                s.objectives.push_back(std::move(o));
                continue;
            }
            o.text = Upper(label.ok ? FString(e + label.offset) : "");
            if (o.text.empty()) continue;
            o.state = FlagAt(e, failed) ? 2 : FlagAt(e, done) ? 1 : 0;
            s.objectives.push_back(std::move(o));
        }
    }

    // What each squad member can still do with no action points left (Evac in the zone, which costs none): the tactical rules'
    // own cache, X2TacticalGameRuleset.UnitsCache (GameRulesCache_Unit: UnitObjectRef, AvailableActions), the one the game's
    // L / R cycling goes by. An action counts when it is usable (AvailableCode AA_Success) and the player triggers it
    // (bInputTriggered): passives and panic report AA_Success too, without the flag. Read live 2026-12-17, XCOM 2: a VIP and two
    // soldiers in the zone at 0 AP had EVAC, the two outside it nothing
    void FreeActions(u64 pc, State& s) {
        const u64 rules = Obj(Obj(Obj(pc, "WorldInfo"), "Game"), "GameRuleset");
        if (!rules) return;
        const Prop cache = P(rules, "UnitsCache");
        u32 elem = 0;
        const u64 st = InnerStructNamed(cache, elem);
        if (!st || elem < 16 || elem > 0x100) return;
        const Prop uref = SP(st, "UnitObjectRef"), acts = SP(st, "AvailableActions");
        u32 aelem = 0;
        const u64 ast = InnerStructNamed(acts, aelem);
        if (!uref.ok || !ast || aelem < 16 || aelem > 0x200) return;
        const Prop code = SP(ast, "AvailableCode"), input = SP(ast, "bInputTriggered");
        if (!code.ok || !input.ok) return;
        const u64 data = Q(rules + cache.offset);
        const s32 num = I(rules + cache.offset + 8);
        for (s32 k = 0; Addr(data) && k < num && k < 64; ++k) {
            const u64 e = data + u64(k) * elem;
            const s32 id = I(e + uref.offset);
            Unit* u = nullptr;
            for (Unit& m : s.squad) if (m.id == id) { u = &m; break; }
            if (!u) continue;
            const u64 ad = Q(e + acts.offset);
            const s32 an = I(e + acts.offset + 8);
            int n = 0;
            for (s32 j = 0; Addr(ad) && j < an && j < 64; ++j) {
                const u64 a = ad + u64(j) * aelem;
                if (FlagAt(a, input) && Name(I(a + code.offset)) == "AA_Success") ++n;
            }
            u->extra = n;
        }
        // The cache is filled unit by unit as the game needs it: after a load or the start of a turn only the selected unit's is up to
        // date, and the others showed no Evac until a change of unit refreshed theirs (montotech, 0.4.34). So Evac is also worked out here,
        // as the game's own condition does: an Evac ability of its own and its tile in the 3 x 3 zone around a zone's CenterLocation
        for (const u64 z : evac_zones) {
            const Prop cl = P(z, "CenterLocation");
            if (!cl.ok) continue;
            const s32 zx = I(z + cl.offset), zy = I(z + cl.offset + 4), zz = I(z + cl.offset + 8);
            for (Unit& m : s.squad)
                if (m.has_evac && Standing(m) && std::abs(m.tx - zx) <= 1 && std::abs(m.ty - zy) <= 1 && std::abs(m.tz - zz) <= 3)
                    m.extra = std::max(m.extra, 1);
        }
    }

    // Whether entry k of m_arrAbilities is on the page. active: the game's m_nActiveAbilities (0 or less when not read); usable:
    // its AvailableCode is AA_Success; behavior: its eAbilityIconBehaviorHUD; evac_call: it is PlaceEvacZone (Call Skyranger)
    static bool OnBar(int k, int active, bool usable, int behavior, bool evac_call) {
        // past the bar's first m_nActiveAbilities: only Call Skyranger, which the game shows apart, and only while the zone can be
        // called (read live: AA_AbilityUnavailable once the zone is down, and the top screen had no button while the page still
        // offered it: montotech, 1.0.0)
        if (active > 0 && k >= active) return evac_call && usable;
        // the bar's first m_nActiveAbilities are exactly what the game draws, greyed ones included (read live: Overwatch, behavior 3,
        // and a flashbang's Throw Grenade, behavior 5, out of action points during an evac: montotech, 1.0.0). Without the count:
        // eAbilityIconBehavior_HideIfOtherAvailable / NeverShow etc. are left out when not available
        if (active <= 0 && !usable && (behavior == 2 || behavior == 3 || behavior == 5)) return false;
        return true;
    }
    // What the ability bar shows: UITacticalHUD_AbilityContainer.m_arrAbilities (AvailableAction), in the bar's own order
    void Abilities(u64 pc, State& s) {
        const u64 pres = Obj(pc, "Pres");
        const u64 hud = Obj(pres, "m_kTacticalHUD");
        const u64 bar = Obj(hud, "m_kAbilityHUD");
        if (!bar) return;
        const Prop arr = P(bar, "m_arrAbilities");
        u32 elem = 0;
        const u64 st = InnerStruct(arr, elem);
        if (!st || elem < 8 || elem > 0x200) return;
        const Prop ref = SP(st, "AbilityObjectRef"), code = SP(st, "AvailableCode"), beh = SP(st, "eAbilityIconBehaviorHUD");
        if (!ref.ok) return;
        const u64 data = Q(bar + arr.offset);
        s32 num = I(bar + arr.offset + 8);
        // the bar is the first m_nActiveAbilities (read live, XCOM 2: m_nActiveAbilities; 0.4.31 looked for "ActiveAbilities",
        // found nothing and counted only the abilities it shows, so with a soldier out of actions it took a 5-slot bar for 3
        // and a tap on Evac wrapped round to the wrong end: montotech, 2026-12-18). The rest are kept for hotkeys, but Call
        // Skyranger (PlaceEvacZone) sits there too and is shown apart.
        s32 active = -1;
        for (const char* nm : {"m_nActiveAbilities", "ActiveAbilities", "m_iActiveAbilities"})
            if (const Prop shownp = P(bar, nm); shownp.ok) { active = I(bar + shownp.offset); break; }
        s.bar_len = active > 0 ? int(active) : int(num);
        u32 telem = 0;
        const Prop avt = SP(st, "AvailableTargets");
        const u64 tst = avt.ok ? InnerStruct(avt, telem) : 0;
        const Prop pt = tst ? SP(tst, "PrimaryTarget") : Prop{};
        s.reach_known = pt.ok && telem >= 4 && telem <= 0x100;
        for (s32 k = 0; s.reach_known && Addr(data) && k < num && k < 32; ++k) {
            const u64 at = data + u64(k) * elem + avt.offset;
            const u64 td = Q(at);
            const s32 tc = I(at + 8);
            for (s32 j = 0; Addr(td) && j < tc && j < 40; ++j) s.reach.push_back(I(td + u64(j) * telem + pt.offset));
        }
        for (s32 k = 0; Addr(data) && k < num && k < 32 && int(s.abilities.size()) < MaxAbilities; ++k) {
            const u64 e = data + u64(k) * elem;
            const u64 a = Current(I(e + ref.offset));
            if (!a) continue;
            const std::string avail = code.ok ? Name(I(e + code.offset)) : "";
            const int behavior = beh.ok ? B(e + beh.offset) : 0;
            const bool ok = avail == "AA_Success";
            if (!OnBar(k, active, ok, behavior, Lower(NameOf(a, "m_TemplateName")) == "placeevaczone")) continue;
            const u64 t = Obj(a, "m_Template");
            Ability ab;
            ab.name = Upper(t ? Str(t, "LocFriendlyName") : "");
            if (ab.name.empty()) continue;
            ab.cooldown = Int(a, "iCooldown");
            ab.charges = Int(a, "iCharges");
            // grenades, medikits and the like: the bar's "x1" is the item's ammo, as the game's own GetCharges() reads it
            // (X2AbilityTemplate.bUseAmmoAsChargesForHUD: the SourceAmmo item if any, else the SourceWeapon, over iAmmoAsChargesDivisor)
            if (t && Flag(t, "bUseAmmoAsChargesForHUD")) {
                const Prop am = P(a, "SourceAmmo"), sw = P(a, "SourceWeapon");
                const s32 ammo_id = am.ok ? I(a + am.offset) : 0;
                const u64 item = Current(ammo_id > 0 ? ammo_id : sw.ok ? I(a + sw.offset) : 0);
                if (item) {
                    const int div = Int(t, "iAmmoAsChargesDivisor");
                    ab.charges = div > 0 ? Int(item, "Ammo") / div : Int(item, "Ammo");
                }
            }
            ab.ready = ok && ab.cooldown <= 0;
            ab.bar = k;
            // Call Skyranger sits in m_arrAbilities after the bar's own but the game shows it apart (SkyrangerButton, top right) and
            // uses it with the right stick: never stepped to with the D-pad (montotech, 0.4.27: its tap did nothing)
            ab.rs = Lower(NameOf(a, "m_TemplateName")) == "placeevaczone";
            // what it takes from the weapon: the template's X2AbilityCost_Ammo (Overwatch's is free: it is paid by the reaction shot)
            if (const Prop costs = t ? P(t, "AbilityCosts") : Prop{}; costs.ok) {
                const u64 cd = Q(t + costs.offset);
                const s32 cn = I(t + costs.offset + 8);
                for (s32 c = 0; Ptr(cd) && c < cn && c < 8; ++c) {
                    const u64 co = Q(cd + 8 * u64(c));
                    if (ClassName(co) != "X2AbilityCost_Ammo" || Flag(co, "bFreeCost")) continue;
                    ab.ammo_cost = Flag(co, "bConsumeAllAmmo") ? 999 : Int(co, "iAmmo");
                    const Prop sw = P(a, "SourceWeapon");
                    ab.ammo_item = sw.ok ? I(a + sw.offset) : 0;
                }
            }
            const std::string tname = Lower(NameOf(a, "m_TemplateName"));
            ab.icon = AbilityIcon(tname, t ? Lower(Str(t, "IconImage")) : "");
            ab.tint = t ? Tint(t, s) : 1;
            // a grenade's own picture by what it holds (montotech, 0.4.41): Throw Grenade's grenade is its SourceWeapon, Launch Grenade's
            // its SourceAmmo (the launcher is the weapon); launched ones get the round in flight
            if (tname == "throwgrenade" || tname == "launchgrenade") {
                const bool launched = tname == "launchgrenade";
                const Prop am = P(a, "SourceAmmo"), sw = P(a, "SourceWeapon");
                const s32 ammo_id = am.ok ? I(a + am.offset) : 0, weap_id = sw.ok ? I(a + sw.offset) : 0;
                const u64 item = Current(launched && ammo_id > 0 ? ammo_id : weap_id);
                const u64 it = item ? Obj(item, "m_ItemTemplate") : 0;
                ab.icon = std::string("file:img/ab_g") + (launched ? "l_" : "r_") + GrenadeKind(it ? Lower(NameOf(it, "DataName")) : "") + ".png";
            }
            ab.help = t ? Plain(WeaponNamed(Str(t, "LocHelpText", 300), a)) : "";
            ab.heal = t ? AbilityHeal(t) : 0;
            // the game's own shortcut prompts on the bar: X on Overwatch, Y on Reload (montotech, 1.0.0)
            ab.hotkey = tname.find("overwatch") != std::string::npos ? "X" : tname == "reload" ? "Y" : "";
            if (t && B(t + P(t, "Hostility").offset) == 0 && P(t, "Hostility").ok) {   // eHostility_Offensive: the source weapon's damage
                const Prop sw = P(a, "SourceWeapon");
                const u64 item = sw.ok ? Current(I(a + sw.offset)) : 0;
                if (item) {
                    ab.tmpl = t;
                    ab.weapon = Obj(item, "m_ItemTemplate");
                    ab.ammo_pierce = AmmoPierce(item);
                    const std::string d = AbilityDamage(t, ab.weapon, false);   // with no target: what an organic one takes
                    ab.damage = d.empty() ? DamageText(ab.weapon) : d;
                }
            }
            s.abilities.push_back(std::move(ab));
        }
    }

    // The help text's <Ability:WeaponName/> and <Ability:SecondaryWeaponName/> filled with the ability's own weapon, as the game does
    // (Justice: "... deliver a Ripjack strike": the tag only dropped left "a strike", 1.3.3)
    std::string WeaponNamed(std::string h, u64 ability) {
        for (size_t at = h.find("<Ability:"); at != std::string::npos; at = h.find("<Ability:", at + 1)) {
            const size_t end = h.find('>', at);
            if (end == std::string::npos) break;
            if (Lower(h.substr(at, end - at)).find("weaponname") == std::string::npos) continue;
            const Prop sw = P(ability, "SourceWeapon");
            const u64 item = sw.ok ? Current(I(ability + sw.offset)) : 0;
            const u64 it = item ? Obj(item, "m_ItemTemplate") : 0;
            const std::string n = it ? Str(it, "FriendlyName") : "";
            h.replace(at, end - at + 1, n.empty() ? "weapon" : n);
        }
        return h;
    }

    // The kind of grenade by its item template's DataName (X2GrenadeTemplate: FragGrenade, AlienGrenade, FlashbangGrenade, Frostbomb,
    // SmokeGrenade(Mk2), Firebomb(MK2), AcidGrenade(Mk2), GasGrenade(Mk2), EMPGrenade(Mk2), ProximityMine; the enemies' own are frag)
    static const char* GrenadeKind(const std::string& n) {
        const auto has = [&](const char* k) { return n.find(k) != std::string::npos; };
        return has("aliengrenade") ? "plasma" : has("flashbang") ? "flash" : has("frost") ? "frost" : has("smoke") ? "smoke"
               : has("firebomb") || has("incendiary") ? "fire" : has("acid") ? "acid" : has("gas") ? "gas" : has("emp") ? "emp"
               : has("proximitymine") ? "mine" : "frag";
    }

    // The icon colour the game's bar gives an ability (UITacticalHUD_Ability.UpdateData, read from its script): green when the mission
    // highlights it as an objective (XComGameState_BattleData.IsAbilityObjectiveHighlighted: EVAC in an extraction), else the
    // template's own AbilityIconColor (hacks and objective interactions), else by AbilitySourceName: perk cream, debuff red, psionic
    // lavender, commander green, standard / item the normal cyan (montotech, 0.4.41: match the top screen). The page holds the colours
    static int Tint(const std::string& hex) {
        const std::string h = Lower(hex);
        return h == "fef4cb" ? 2 : h == "53b45e" || h == "5cd16c" ? 3 : h == "b6b3e3" ? 4 : h == "bf1e2e" ? 5 : 1;
    }
    int Tint(u64 t, const State& s) {
        const std::string dn = Lower(NameOf(t, "DataName"));
        for (const auto& h : s.hl_abilities) if (!dn.empty() && h == dn) return 3;
        if (const std::string c = Str(t, "AbilityIconColor"); !c.empty()) return Tint(c);
        const std::string src = NameOf(t, "AbilitySourceName");
        return src == "eAbilitySource_Perk" ? 2 : src == "eAbilitySource_Commander" ? 3 : src == "eAbilitySource_Psionic" ? 4
               : src == "eAbilitySource_Debuff" ? 5 : 1;
    }

    // The companion's own class emblem for a soldier class template's DataName
    static std::string ClassEmblem(const std::string& c) {
        const auto has = [&](const char* k) { return c.find(k) != std::string::npos; };
        const char* e = c.empty() || has("rookie") ? "rookie" : has("ranger") ? "ranger" : has("specialist") ? "specialist"
                        : has("grenadier") ? "grenadier" : has("sharpshooter") ? "sharpshooter" : has("psi") ? "psi"
                        : has("reaper") ? "reaper" : has("skirmisher") ? "skirmisher" : has("templar") ? "templar"
                        : has("spark") ? "spark" : "other";
        return std::string("file:img/cls_") + e + ".png";
    }

    // The companion's own icon for an enemy, by the kind the game's target row groups it into (its character templates' target icon:
    // ADVENT for every ADVENT unit incl. MECs, priests, purifiers and the Avatar; alien for aliens incl. sectopods, gatekeepers, codices
    // and spectres; Chosen, Lost, turret, civilian, VIP), generic for anything else. Drawn for the package (design/assets.py H)
    // A Chosen's profile from its unit (u: health, armor, shield as the page shows them) and its XComGameState_AdventChosen, matched
    // by kind: the unit's template is ChosenAssassin / ChosenAssassinM2..M4 (its level), the Chosen's own Chosen_Assassin. Only the
    // traits the game has revealed (RevealedChosenTraits) by name and text; the rest count as unknown, as the game shows them
    void ChosenProfile(ChosenCard& c, const Unit& u, const std::string& ltn, bool seen, const std::vector<u64>& chosen) {
        c = ChosenCard{};
        c.on = true;
        c.id = u.id;
        c.hp = std::max(u.hp, 0);
        c.hp_max = u.hp_max;
        c.armor = u.armor;
        c.shield = u.shield;
        std::string kind = ltn.substr(6);   // assassin, assassinm2
        int level = 1;
        if (const size_t m = kind.rfind('m'); m != std::string::npos && m + 1 < kind.size() && kind[m + 1] >= '1' && kind[m + 1] <= '9') {
            level = kind[m + 1] - '0';
            kind = kind.substr(0, m);
        }
        c.status = u.dead ? "DEFEATED" : seen ? "IN SIGHT" : "OUT OF SIGHT";
        u64 ch = 0;
        for (u64 o : chosen) if (Lower(NameOf(o, "m_TemplateName")) == "chosen_" + kind) { ch = o; break; }
        const std::string first = ch ? Str(ch, "FirstName") : "", last = ch ? Str(ch, "LastName") : "", nick = ch ? Str(ch, "Nickname") : "";
        c.name = Upper(first + (nick.empty() ? "" : " '" + nick + "'") + (last.empty() ? "" : " " + last));
        if (c.name.empty()) c.name = u.name.empty() ? "THE " + Upper(kind) : u.name;
        c.sub = "THE " + Upper(kind) + "  -  LEVEL " + std::to_string(level);
        if (!ch) return;
        c.know = "LEVEL " + std::to_string(Int(ch, "CurrentKnowledgeLevel"));
        std::unordered_set<s32> revealed;
        if (const Prop r = P(ch, "RevealedChosenTraits"); r.ok) {
            const u64 d = Q(ch + r.offset);
            for (s32 k = 0, n = I(ch + r.offset + 8); Ptr(d) && k < n && k < 32; ++k) revealed.insert(I(d + 8 * u64(k)));
        }
        const auto traits = [&](const char* arr, std::vector<Trait>& out, int& known, int& unknown) {
            const Prop a = P(ch, arr);
            if (!a.ok) return;
            const u64 d = Q(ch + a.offset);
            for (s32 k = 0, n = I(ch + a.offset + 8); Ptr(d) && k < n && k < 12; ++k) {
                const s32 ni = I(d + 8 * u64(k));
                if (!revealed.count(ni)) { ++unknown; continue; }
                const u64 t = TemplateNamed(ni);
                Trait tr;
                tr.name = Upper(t ? Str(t, "LocFriendlyName") : "");
                if (tr.name.empty()) tr.name = Upper(Pretty(Name(ni)));
                tr.text = t ? Plain(Str(t, "LocLongDescription", 240)) : "";
                if (tr.text.empty() && t) tr.text = Plain(Str(t, "LocHelpText", 240));
                out.push_back(std::move(tr));
                ++known;
            }
        };
        traits("Weaknesses", c.weak, c.weak_known, c.weak_unknown);
        traits("Strengths", c.strong, c.strong_known, c.strong_unknown);
        const auto unknown_row = [](int n, const char* what) {
            return Trait{std::to_string(n) + " UNKNOWN " + what + (n == 1 ? "" : "S"), "Not revealed yet."};
        };
        if (c.weak_unknown) c.weak.push_back(unknown_row(c.weak_unknown, "WEAKNESS"));
        if (c.strong_unknown) c.strong.push_back(unknown_row(c.strong_unknown, "STRENGTH"));
        // the regions it holds (the Command page's line)
        const Prop tr = P(ch, "TerritoryRegions");
        const int held = tr.ok ? I(ch + tr.offset + 8) : 0;
        c.note = "Holds " + std::to_string(held) + (held == 1 ? " region" : " regions") + " of the world.";
    }
    // The Chosen page (cp_*, cw{i}_*, cs{i}_*): the profile ChosenProfile read; kept through the mission once the Chosen has left
    // the map (LEFT THE FIELD), until the mission ends
    ChosenCard last_chosen;
    void PublishChosen(const State& s) {
        auto i64 = [this](const std::string& n, s64 v) { host->publish_i64(host->userdata, n.c_str(), v); };
        auto text = [this](const std::string& n, const std::string& v) { host->publish_text(host->userdata, n.c_str(), v.c_str()); };
        if (!s.in_mission) last_chosen = ChosenCard{};
        else if (s.chosen.on) last_chosen = s.chosen;
        else if (last_chosen.on) last_chosen.status = "LEFT THE FIELD";
        const ChosenCard& c = last_chosen;
        i64("cp_show", c.on);
        text("cp_name", c.name);
        text("cp_sub", c.sub);
        const int mx = std::min(c.hp_max, 30), hp = std::min(c.hp, mx), per = mx <= 20 ? 10 : 15, amx = std::min(mx, per);
        text("cp_hp_text", std::to_string(c.hp) + " / " + std::to_string(c.hp_max));
        i64("cp_hp_a", std::min(hp, amx));
        i64("cp_hp_a_max", amx);
        i64("cp_hp_b", std::max(0, hp - amx));
        i64("cp_hp_b_max", mx - amx);
        text("cp_armor", std::to_string(c.armor));
        text("cp_shield", std::to_string(c.shield));
        text("cp_know", c.know.empty() ? "NOT KNOWN" : c.know);
        text("cp_status", c.status);
        text("cp_note", c.note);
        const auto title = [](int known, int unknown) {
            return std::to_string(known) + " REVEALED" + (unknown ? "  -  " + std::to_string(unknown) + " UNKNOWN" : "");
        };
        text("cp_wk_title", title(c.weak_known, c.weak_unknown));
        text("cp_st_title", title(c.strong_known, c.strong_unknown));
        i64("cp_wk_count", s64(std::min<size_t>(c.weak.size(), 4)));
        i64("cp_rows", s64(std::min<size_t>(c.weak.size(), 4) + std::min<size_t>(c.strong.size(), 6) + 1));
        for (int k = 0; k < 4; ++k) {
            const std::string p = "cw" + std::to_string(k) + "_";
            const bool on = k < int(c.weak.size());
            i64(p + "show", on);
            text(p + "name", on ? c.weak[size_t(k)].name : "");
            text(p + "text", on ? c.weak[size_t(k)].text : "");
        }
        for (int k = 0; k < 6; ++k) {
            const std::string p = "cs" + std::to_string(k) + "_";
            const bool on = k < int(c.strong.size());
            i64(p + "show", on);
            text(p + "name", on ? c.strong[size_t(k)].name : "");
            text(p + "text", on ? c.strong[size_t(k)].text : "");
        }
    }

    // The game's own target icon of a unit's kind (X2CharacterTemplate.strTargetIconImage, "img:///UILibrary_Common.target_alien"), as ours: by
    // its name alone a Spectral Zombie was ADVENT, and the "Lost Towers" turret and the soldiers of "Lost and Abandoned" were the Lost (montotech,
    // 1.3.15). The name is still used for a kind the game gives no icon
    std::unordered_map<u64, std::string> kind_head;   // by the template: it does not change while the game runs
    std::string UnitHead(u64 so, const std::string& name) {
        const u64 t = CharTemplate(so);
        return t ? HeadOfTemplate(t, name) : EnemyHead(name);
    }
    std::string HeadOfTemplate(u64 t, const std::string& name) {
        const auto it = kind_head.find(t);
        if (it != kind_head.end()) return it->second;
        std::string head = MarkHead(Lower(Str(t, "strTargetIconImage")));
        if (head.empty()) head = EnemyHead(name);
        return kind_head[t] = head;
    }

    static std::string EnemyHead(const std::string& t) {
        const auto has = [&](const char* k) { return t.find(k) != std::string::npos; };
        // (viper before vip: "viper" holds "vip", and every Viper had the VIP's person and star: montotech, 1.3.10)
        const char* h = has("chosen")                                                    ? "chosen"
                        : has("viper")                                                   ? "alien"
                        : has("thelost") || has("lost")                                  ? "lost"
                        : has("turret")                                                  ? "turret"
                        : has("vip") || has("stasissuit")                               ? "vip"
                        : has("civilian") || has("scientist") || has("engineer")          ? "civilian"
                        : has("adv") || has("psiwitch") || has("spectral") || has("feralmec") ? "advent"   // feralmec: a derelict MEC
                        : has("sectopod") || has("sectoid") || has("berserker") || has("muton") || has("archon")
                          || has("andromedon") || has("gatekeeper") || has("chryssalid") || has("cocoon") || has("faceless")
                          || has("cyberus") || has("codex") || has("spectre") || has("psizombie")  ? "alien"
                                                                                           : "generic";
        return std::string("file:img/head_") + h + ".png";
    }

    static std::string AbilityIcon(const std::string& tmpl, const std::string& icon) {
        // the soldiers' other active abilities by template name, each drawn for the package (montotech, 0.4.14: design/assets.py G3); the
        // enemy-only ones (Holy Warrior, Spectral Army, Spectral Zombie) keep the generic burst
        static const std::unordered_map<std::string, const char*> named = {
            {"aidprotocol", "aidprotocol"},
            {"amplify", "amplify"},
            {"battlelord", "battlelord"},
            {"battlescanner", "battlescanner"},
            {"bombard", "bombard"},
            {"bulletshred", "rupture"},
            {"capacitordischarge", "capacitor"},
            {"capacitordischarge_shen", "capacitor"},
            {"combatpresence", "combatpresence"},
            {"combatprotocol", "combatprotocol"},
            {"combatprotocol_shen", "combatprotocol"},
            {"combatstims", "stims"},
            {"deadeye", "deadeye"},
            {"demolition", "demolition"},
            {"explosivedevicedetonate", "detonate"},
            {"faceoff", "faceoff"},
            {"flamethrower", "flamethrower"},
            {"flamethrowermk2", "flamethrower"},
            {"fuse", "fuse"},
            {"grapple", "grapple"},
            {"grapplepowered", "grapple"},
            {"hailofbullets", "hailofbullets"},
            {"haywireprotocol", "haywire"},
            {"highcovergenerator", "shieldwall"},
            {"inspire", "inspire"},
            {"inthezone", "serial"},
            {"ionicstorm", "ionicstorm"},
            {"justice", "justice"},
            {"killzone", "killzone"},
            {"lethaldose", "tranq"},
            {"lightninghands", "pistol"},
            {"longwatch", "longwatch"},
            {"manualoverride", "reload"},
            {"mimicbeaconthrow", "mimic"},
            {"mindscorch", "psi"},
            {"nova", "nova"},
            {"nulllance", "nulllance"},
            {"overdrive", "overdrive"},
            {"partingsilk", "partingsilk"},
            {"pillar", "pillar"},
            {"plasmablaster", "plasma"},
            {"reaper", "reaper"},
            {"refractionfieldability", "refraction"},
            {"remotestart", "remotestart"},
            {"rend", "rend"},
            {"repair", "repair"},
            {"restorativemist", "restoration"},
            {"revivalprotocol", "revival"},
            {"runandgun", "runandgun"},
            {"sacrifice", "sacrifice"},
            {"scanningprotocol", "scanning"},
            {"shreddergun", "shredder"},
            {"shredstormcannon", "shredder"},
            {"skirmishergrapple", "grapple"},
            {"skirmishervengeance", "wrath"},
            {"skulljackability", "skulljack"},
            {"skullmineability", "skullmine"},
            {"soulreaper", "banish"},
            {"sparkflamethrower", "flamethrower"},
            {"sparkflamethrowermk2", "flamethrower"},
            {"sparkplasmablaster", "plasma"},
            {"sparkshreddergun", "shredder"},
            {"sparkshredstormcannon", "shredder"},
            {"stasis", "stasis"},
            {"strike", "subdue"},
            {"stunstrike", "subdue"},
            {"suppression", "suppression"},
            {"templarexchange", "exchange"},
            {"templarinvert", "invert"},
            {"throwaxe", "axe"},
            {"voidconduit", "voidconduit"},
            {"voidrift", "voidrift"},
            {"volt", "volt"},
            {"wallphasing", "wraith"},
            {"whiplash", "whiplash"},
            // the ones that had the generic burst or shared the crosshair (montotech, 1.3.10: design/assets.py G4)
            {"bondmatedualstrike", "dualstrike"},
            {"bondmateteamwork", "teamwork"},
            {"bondmateteamwork_improved", "teamwork2"},
            {"parryactivate", "parry"},
            {"ghost", "ghost"},
            {"skirmisherinterruptinput", "interrupt"},
            {"icarusjump", "icarus"},
            {"freezinglash", "frost"},
            {"frostbite", "frost"},
            {"chainshot", "chainshot"},
            {"rapidfire", "rapidfire"},
            {"fanfire", "fanfire"},
            {"saturationfire", "saturation"},
            {"rocketlauncher", "rocket"},
            {"sparkrocketlauncher", "rocket"},
            {"micromissiles", "rocket"},
            {"blasterlauncher", "blasterbomb"},
            {"sparkblasterlauncher", "blasterbomb"},
            {"soulfire", "soulfire"},
            {"domination", "mindcontrol"},
            {"psimindcontrol", "mindcontrol"},
            {"psioperativemindcontrol", "mindcontrol"},
            {"priestpsimindcontrol", "mindcontrol"},
            // an alien's or a robot's own, in the bar while a soldier controls it
            {"engageselfdestruct", "selfdestruct"},
            {"triggerselfdestruct", "selfdestruct"},
            {"engagepsiselfdestruct", "psidestruct"},
            {"triggerpsiselfdestruct", "psidestruct"},
            {"bind", "bind"},
            {"endbind", "bind"},
            {"kingbind", "bind"},
            {"kingendbind", "bind"},
            {"viperneonatebindability", "bind"},
            {"poisonspit", "poison"},
            {"acidblob", "poison"},
            {"marktarget", "mark"},
            {"stunlance", "stunlance"},
            {"spectralstunlance", "stunlance"},
            // and those one of the others' drawings fits
            {"arcwave", "rend"},
            {"stealth", "conceal"},
            {"sitrepstealth", "conceal"},
            {"blitz", "runandgun"},
            {"throwshrapnel", "claymore"},
            {"psidimensionalriftstage1", "voidrift"},
            {"advpurifierflamethrower", "flamethrower"},
            {"prieststasis", "stasis"},
            {"liftoffavenger", "skyranger"},
            {"huntergrapple", "grapple"},
            {"hunterkillzone", "killzone"},
            {"energyshield", "refraction"},
            {"energyshieldmk3", "refraction"},
            {"getoverhere", "whiplash"},
            {"kinggetoverhere", "whiplash"},
            {"bayonet", "slash"},
            {"bigdamnpunch", "subdue"},
            {"devastatingpunch", "subdue"},
            {"queendevastatingpunch", "subdue"},
            {"ragestrike", "subdue"},
            {"teleport", "voidrift"},
            {"mindspin", "psi"},
            {"sectopodlightningfield", "ionicstorm"},
            {"wrathcannon", "plasma"},
            {"wrathcannonstage1", "plasma"},
            {"blazingpinionsstage1", "bombard"},
            {"archonkingblazingpinionsstage1", "bombard"},
            {"icarusdropgrab", "icarus"},
            {"icarusdropslam", "icarus"},
        };
        if (const auto n = named.find(tmpl); n != named.end()) return std::string("file:img/ab_") + n->second + ".png";
        const auto has = [&](const char* k) { return tmpl.find(k) != std::string::npos || icon.find(k) != std::string::npos; };
        const char* g = has("overwatch")                       ? "overwatch"
                        : has("reload")                        ? "reload"
                        : has("hunker") || has("takecover")    ? "hunker"
                        : has("claymore") || has("homingmine") ? "claymore"   // the Reaper's mines (montotech, 0.4.14)
                        : has("grenade") || has("launch")      ? "grenade"
                        : has("evac") && !has("placeevac")     ? "evac"
                        : has("placeevac") || has("skyranger") ? "skyranger"
                        : has("hack")                          ? "hack"
                        : has("loot") || has("search")         ? "loot"
                        : has("medikit") || has("heal")        ? "medikit"
                        : has("revive") || has("stabilize")    ? "revive"
                        : has("sword") || has("slash")         ? "slash"
                        : has("pistol")                        ? "pistol"
                        : has("carry") || has("putdown")       ? "carry"
                        : has("knockout") || has("coupdegrace") ? "subdue"
                        : has("conceal") || has("shadow") || has("phantom") ? "conceal"
                        : has("psi") || has("insanity") || has("soulfire") ? "psi"
                        : has("interact") || has("plant")      ? "interact"
                        : has("standard") || has("shot") || has("fire") ? "shot"
                                                               : "generic";
        return std::string("file:img/ab_") + g + ".png";
    }

    void Gear(u64 so, Unit& u) {
        const Prop inv = P(so, "InventoryItems");
        if (!inv.ok) return;
        int grenades = 0, kits = 0;
        for (s32 iid : Refs(so + inv.offset)) {
            const u64 item = Current(iid);
            if (!item) continue;
            const Prop slot = P(item, "InventorySlot"), ammo = P(item, "Ammo");
            if (!slot.ok || !ammo.ok) continue;
            const u8 sl = B(item + slot.offset);
            const s32 a = I(item + ammo.offset);
            const u64 t = Obj(item, "m_ItemTemplate");
            const std::string& tc = ClassName(t);
            const std::string nm = Upper(Str(t, "FriendlyName"));
            static const char* slots[] = {"", "ARMOR", "PRIMARY", "SECONDARY", "HEAVY", "UTILITY", "MISSION", "BACKPACK", "LOOT",
                                          "GRENADE", "PCS", "AMMO", "WEAPON", "WEAPON", "WEAPON", "WEAPON", "WEAPON"};
            if (sl >= 1 && sl <= 16 && sl != 7 && sl != 8 && !nm.empty() && u.gear.size() < 10) {
                std::string note;
                const bool weapon = tc.find("WeaponTemplate") != std::string::npos && tc != "X2GrenadeTemplate";
                const std::string dmg = weapon || tc == "X2GrenadeTemplate" ? DamageText(t) : "";
                if (weapon && Int(t, "iClipSize") > 0) note = std::to_string(std::max(0, a)) + "/" + std::to_string(Int(t, "iClipSize"));
                else if (!weapon && a > 0) note = "x" + std::to_string(a);
                if (!dmg.empty()) note = "DMG " + dmg + (note.empty() ? "" : "   " + note);
                // each kind of secondary has its own icon (montotech, 1.1.9: a sword showed the pistol), by the template's name (Sword_CV,
                // Gremlin_CV, GrenadeLauncher_CV: read live) or the game's weapon category; the pistol for pistols and the rest
                const char* second = sl == 3 ? SecondaryIcon(Lower(ObjName(t)) + " " + Lower(NameOf(t, "WeaponCat"))) : "secondary";
                const char* ic = tc == "X2GrenadeTemplate" ? "grenade" : sl == 1 ? "armor" : sl == 2 || sl >= 12 ? "primary"
                                 : sl == 3 ? second : sl == 4 ? "heavy" : sl == 9 ? "grenade" : sl == 10 ? "pcs" : sl == 11 ? "ammo"
                                 : sl == 6 ? "mission" : "utility";
                u.gear.push_back({slots[sl], nm, note, std::string("file:img/gear_") + ic + ".png"});
            }
            if (sl == 2) {   // eInvSlot_PrimaryWeapon
                u.ammo = a;
                u.weapon_id = iid;
                u.clip = Int(t, "iClipSize");
                u.weapon = nm;
                u.weapon_damage = DamageText(t);
            } else if (tc == "X2GrenadeTemplate") {
                grenades += std::max(0, a);
            } else if (Lower(ObjName(t)).find("medikit") != std::string::npos) {
                kits += std::max(0, a);
            }
        }
        if (grenades) u.item = "GRENADE x" + std::to_string(grenades);
        else if (kits) u.item = "MEDIKIT x" + std::to_string(kits);
    }

    // ---- immersive mode ----------------------------------------------------------------------------------------------------

    std::string DoName(u64 o) {
        const u64 e = Q(o + DO_NAME);
        const u64 node = Ptr(e) ? Q(e + 0x10) : 0;
        if (!Ptr(node)) return {};
        const u64 text = Q(node);
        const s32 len = I(node + 0x18);
        if (!Addr(text) || len <= 0 || len > 64) return {};
        char buf[65]{};
        if (!Read(text, buf, size_t(len))) return {};
        return std::string(buf, size_t(len));
    }
    u64 Kid(u64 o, const char* name, bool screen) {   // a named child; a screen name matches <name>_<digits>
        const u64 d = Q(o + DO_KIDS);
        const s32 n = I(o + DO_NKIDS);
        if (!Ptr(d) || n <= 0 || n > 512) return 0;
        const size_t len = std::strlen(name);
        for (s32 k = 0; k < n; ++k) {
            const u64 c = Q(d + 8 * u64(k));
            if (!Ptr(c)) continue;
            const std::string nm = DoName(c);
            if (!screen) { if (nm == name) return c; continue; }
            if (nm.size() > len + 1 && nm.compare(0, len, name) == 0 && nm[len] == '_' &&
                std::all_of(nm.begin() + long(len) + 1, nm.end(), [](char ch) { return ch >= '0' && ch <= '9'; }))
                return c;
        }
        return 0;
    }
    u64 Child(u64 o, const char* name) {   // exact, else <name>_<digits> (UIEventQueue_0: the number is the game's count)
        const u64 c = Kid(o, name, false);
        return c ? c : Kid(o, name, true);
    }
    bool Visible(u64 o) { return B(o + DO_FLAGS) & 1; }
    // Hidden by its visible bit alone, an element the game shows again (Show() on a new unit, the evac toggle) was drawn for a frame
    // before the next tick hid it: the weapon panel, the objectives, a button hint flashed on the top screen (montotech, 0.4.34). Its alpha
    // is held at 0 as well, which Show() leaves alone, so a re-shown element has nothing to draw until the tick hides it again
    float Alpha(u64 o) { const float a = F(o + DO_ALPHA); return std::isfinite(a) ? a : 1.0f; }
    void SetAlpha(u64 o, float a) { if (F(o + DO_ALPHA) != a) Write(o + DO_ALPHA, &a, sizeof a); }
    void Conceal(u64 o) { if (Visible(o)) SetVisible(o, false); SetAlpha(o, 0.0f); }
    bool SetVisible(u64 o, bool on) {
        u8 f = 0;
        if (!Get(o + DO_FLAGS, f)) return false;
        const u8 want = on ? u8(f | 1) : u8(f & ~1);
        return want == f || Write(o + DO_FLAGS, &want, 1);
    }

    // The UI panels of the tactical HUD by the last part of their Flash path: an element they drive gets its visibility back
    // from the panel's bIsVisible when released
    std::unordered_map<std::string, u64> Panels(u64 pres) {
        std::unordered_map<std::string, u64> out;
        const auto add = [&](u64 panel, bool first = false) {
            if (!Ptr(panel)) return;
            const std::string path = NameOf(panel, "MCPath");
            const size_t dot = path.rfind('.');
            if (dot == std::string::npos) return;
            if (first) out.insert_or_assign(path.substr(dot + 1), panel);
            else out.emplace(path.substr(dot + 1), panel);
        };
        const u64 hud = Obj(pres, "m_kTacticalHUD");
        if (hud) {
            for (const auto& [n, p] : Props(Q(hud + O_CLASS)))
                if (p.ok && n.rfind("m_k", 0) == 0 && ClassName(p.field) == "ObjectProperty") add(Q(hud + p.offset));
        }
        add(Obj(pres, "m_kUnitFlagManager"));
        if (const u64 sm = Obj(pres, "StrategyMap2D")) add(Obj(sm, "DarkEventsContainer"));
        // the Avenger's HUD (XComHQPresentationLayer.m_kAvengerHUD): ResourceContainer, EventQueue, Objectives, ToDoWidget, ...
        if (const u64 av = Obj(pres, "m_kAvengerHUD")) {
            for (const auto& [n, p] : Props(Q(av + O_CLASS)))
                if (p.ok && ClassName(p.field) == "ObjectProperty") add(Q(av + p.offset));
            // the events' list and EXPAND inside UIEventQueue (their own switch since 1.0.0): taken while the game had not shown
            // them yet, they came back hidden (montotech, 1.0.0)
            const u64 q = Obj(av, "EventQueue");
            // ahead of any other "UIList": the Avenger HUD has another, hidden, whose state brought the events back hidden (montotech, 1.0.0)
            add(Obj(q, "List"), true);
            add(Obj(q, "ExpandButton"), true);
        }
        return out;
    }

    bool hide[NumGroups]{};   // each group's state from the switches and the preset (Settings)
    struct HudSet { int hidden = 0; s64 switches = 0, preset = 0, mask = 0; };
    HudSet sets[2];
    // Minimal (the "recommended" preset): hide what the bottom screen already shows. In a mission keep what only makes sense on
    // the map (the health bars over the units and the enemy heads used to pick a target) and the turn timer (it matters every
    // turn of a timed mission); on the Avenger hide the resource bar, the clock with its events and the button hints (montotech,
    // 0.4.9) the events (split from the clock), the Avatar Project's meter (montotech, 1.0.0: hidden in Minimal and Immersive), keep the rest. The game's ability bar stays too (montotech, 0.4.30: the controller's cursor on it)
    // The talking head (comms, av_comms) shows in Minimal too (montotech, 1.0.2): only its own switch or Immersive hides it
    static constexpr s64 Minimal[2] = {SetAll(0) & ~(s64(1) << 0) & ~(s64(1) << 4) & ~(s64(1) << 5) & ~(s64(1) << 6) & ~(s64(1) << 10), 0b11100011};
    u64 gfx_root = 0, gfx_pres = 0;   // _level0 of the 2D movie and the presentation layer, found on state reads

    void Settings() {
        const auto flag = [this](const std::string& n) { return host->get_i64 ? host->get_i64(host->userdata, ("@flag:" + n).c_str(), 0) : 0; };
        for (int k = 0; k < 2; ++k) {
            HudSet& st = sets[k];
            st.preset = flag(SetFlag[k]);
            const s64 preset = st.preset, all = SetAll(k);
            // bits 0-15: the switches when a preset was tapped; bits 20+: the preset's own hide mask. An older value (bit 16,
            // "hide all", from 0.2.x) still means hide all
            const s64 target = (preset >> 16 & 1) && !(preset >> 20) ? all : (preset >> 20) & all;
            st.switches = st.mask = 0;
            st.hidden = 0;
            for (int g = SetFirst[k]; g < SetFirst[k + 1]; ++g) {
                const int bit = g - SetFirst[k];
                const bool sw = flag(std::string("sw_") + Groups[g].flag) != 0;
                st.switches |= s64(sw) << bit;
                hide[g] = bool((target >> bit) & 1) ^ sw ^ bool((preset >> bit) & 1);
                st.hidden += hide[g];
                st.mask |= s64(hide[g]) << bit;
            }
        }
    }

    void FindRoot() {
        gfx_root = gfx_pres = 0;
        const u64 eng = Q(base + b->engine);
        const u64 pc = ClassName(eng) == "XComEngine" ? Controller(eng) : 0;
        const u64 pres = Obj(pc, "Pres");
        const u64 movie = Obj(pres, "m_2DMovie");
        const Prop pm = P(movie, "pMovie");
        const u64 native = pm.ok ? Q(movie + pm.offset) : 0;
        const u64 root = Ptr(native) ? Q(Q(native + GFX_ROOT_A) + GFX_ROOT_B) : 0;
        if (Ptr(root) && DoName(root) == "_level0") { gfx_root = root; gfx_pres = pres; }
    }

    bool IsKid(u64 o, u64 c) {   // c is in o's child list now
        const u64 d = Q(o + DO_KIDS);
        const s32 n = I(o + DO_NKIDS);
        if (!Ptr(d) || n <= 0 || n > 128) return false;
        for (s32 k = 0; k < n; ++k) if (Q(d + 8 * u64(k)) == c) return true;
        return false;
    }

    void HideKids(u64 o, Held& h) {
        const u64 d = Q(o + DO_KIDS);
        const s32 n = I(o + DO_NKIDS);
        if (!Ptr(d) || n <= 0 || n > 128) return;
        for (s32 k = 0; k < n; ++k) {
            const u64 c = Q(d + 8 * u64(k));
            if (!Ptr(c)) continue;
            if (std::none_of(h.kids.begin(), h.kids.end(), [c](const Held::Kid& e) { return e.o == c; }))
                h.kids.push_back({c, Visible(c), Alpha(c) > 0.0f ? Alpha(c) : 1.0f});
            Conceal(c);
        }
    }

    // The enemy heads row moves up while aiming, to sit above the shot details. With the shot details hidden (and the heads
    // shown) that leaves the row floating far above the ability bar, so it is held at the height it had when not aiming: the
    // row's y while not aiming is kept, and while aiming the row is written back to it. Experimental (0.4.3): whether the game
    // moves this object or a parent is not yet confirmed live, so the first aim of each kind logs what it saw.
    struct Pin { float rest = 0; bool rest_ok = false, logged_aim = false; };
    std::unordered_map<u64, Pin> pins;
    void PinHeads(u64 mgr, const bool* want) {
        int shot_g = -1, heads_g = -1;
        for (int g = 0; g < NumGroups; ++g) {
            if (std::strcmp(Groups[g].flag, "shot") == 0) shot_g = g;
            if (std::strcmp(Groups[g].flag, "enemies") == 0) heads_g = g;
        }
        if (shot_g < 0 || heads_g < 0 || !mgr || !shown.in_mission || !want[shot_g] || want[heads_g]) { pins.clear(); return; }
        const bool aiming = Ptr(live_pc) && LiveBar().aiming;
        for (const HudPath& p : Groups[heads_g].paths) {
            if (!p.screen) break;   // the unused tail of paths[] (0.4.3 crashed here: strlen(nullptr))
            const u64 scr = Kid(mgr, p.screen, true);
            u64 o = scr ? Kid(scr, p.a, false) : 0;
            if (o && p.b) o = Kid(o, p.b, false);
            if (!o) continue;
            Pin& pin = pins[o];
            const float ty = F(o + DO_TY);
            if (!(ty > -40000.0f && ty < 40000.0f)) continue;   // not a matrix we understand: leave it
            if (!aiming) {
                pin.rest = ty;
                pin.rest_ok = true;
                pin.logged_aim = false;
                continue;
            }
            if (!pin.rest_ok) continue;
            if (!pin.logged_aim && host->log) {
                char line[200];
                std::snprintf(line, sizeof line, "xcom hud: aiming, %s ty %.0f (rest %.0f), parent ty %.0f", DoName(o).c_str(), ty, pin.rest,
                              F(Q(o + DO_PARENT) + DO_TY));
                host->log(host->userdata, 2, line);
                pin.logged_aim = true;
            }
            if (std::fabs(ty - pin.rest) > 0.5f) Write(o + DO_TY, &pin.rest, sizeof pin.rest);
        }
    }

    // Every tick: find each element (the game makes some anew, e.g. the shot HUD on a new target), hide the ones wanted
    // hidden, give back the rest. The root is looked up again on every pass.
    void Immersive(bool full) {
        Settings();
        if (!can_write) return;
        bool want[NumGroups]{};
        const bool on_avenger = !shown.in_mission && shown.hq.ok;   // the Avenger page's own test ("avenger")
        for (int g = 0; g < NumGroups; ++g) want[g] = aux && (g < TacGroups ? shown.in_mission : on_avenger) && hide[g];
        // the root from the engine every pass (a few reads): a kept root can be the freed movie of the last mission
        (void)full;
        FindRoot();
        for (auto& [o, h] : held) h.seen = false;
        std::unordered_set<u64> live;   // every element reached from the root on this pass
        int found = 0, hidden = 0;
        if (Ptr(gfx_root)) {
            const u64 mgr = Kid(gfx_root, "theInterfaceMgr", false);
            std::unordered_map<std::string, u64> panels;
            bool panels_read = false;
            for (int g = 0; g < NumGroups; ++g) {
                for (const HudPath& p : Groups[g].paths) {
                    if (!p.screen) break;
                    const u64 scr = mgr ? Kid(mgr, p.screen, true) : 0;
                    u64 o = scr ? Kid(scr, p.a, false) : 0;
                    std::string bn = p.b ? p.b : "";
                    if (o && p.b && p.b[0] == '@') {
                        // its MCName with the FName's number (UIPanel + 115 = UIPanel_114); the bare name read UIPanel (montotech, 1.0.0)
                        const u64 pn = Obj(Obj(gfx_pres, "StrategyMap2D"), p.b + 1);
                        const Prop mp = P(pn, "MCName");
                        bn = mp.ok ? Name(I(pn + mp.offset)) : std::string{};
                        if (const s32 num = mp.ok ? I(pn + mp.offset + 4) : 0; !bn.empty() && num > 0) bn += "_" + std::to_string(num - 1);
                        o = bn.empty() ? 0 : Kid(o, bn.c_str(), false);
                    } else if (o && p.b) o = Child(o, p.b);
                    if (o && p.c) o = Child(o, p.c);
                    if (!o) continue;
                    ++found;
                    live.insert(o);
                    if (!want[g]) continue;
                    auto it = held.find(o);
                    if (it == held.end() && host->log) {
                        char line[160];
                        std::snprintf(line, sizeof line, "xcom hud: take %s at %llx (visible %d)", DoName(o).c_str(),
                                      (unsigned long long)o, int(Visible(o)));
                        host->log(host->userdata, 2, line);
                    }
                    if (it == held.end()) {
                        if (!panels_read) { panels = Panels(gfx_pres); panels_read = true; }
                        const auto pn = panels.find(p.c ? std::string(p.c) : p.b ? bn : std::string(p.a));
                        Held nh;
                        nh.parent = Q(o + DO_PARENT);
                        nh.name = DoName(o);
                        nh.panel = pn == panels.end() ? 0 : pn->second;
                        nh.was_visible = Visible(o);
                        nh.alpha = Alpha(o) > 0.0f ? Alpha(o) : 1.0f;
                        nh.shot = std::strcmp(Groups[g].flag, "shot") == 0;
                        // the Avatar meter: the Geoscape's HUD shows it again every second, so it flickered while only hidden
                        // (montotech, 1.0.0); parked far above the screen it stays out of sight between those
                        if (std::strcmp(Groups[g].flag, "av_avatar") == 0 && F(o + DO_TY) > -40000.0f && F(o + DO_TY) < 40000.0f) {
                            nh.parked = true;
                            nh.ty = F(o + DO_TY);
                        }
                        it = held.emplace(o, std::move(nh)).first;
                    }
                    it->second.seen = true;
                    if (Visible(o)) {
                        if (it->second.seen_once) it->second.was_visible = true;   // the game's wish, for an element with no panel
                        SetVisible(o, false);
                        if (it->second.seen_once && !it->second.told_again && host->log) {
                            it->second.told_again = true;
                            char line[160];
                            std::snprintf(line, sizeof line, "xcom hud: %s at %llx shown again by the game", it->second.name.c_str(),
                                          (unsigned long long)o);
                            host->log(host->userdata, 2, line);
                        }
                    }
                    // the alpha the game sets while it is held is its wish for later (a tween, the concealment banner's 0.8): kept for the release
                    if (const float a = Alpha(o); a > 0.0f) it->second.alpha = a;
                    SetAlpha(o, 0.0f);
                    if (it->second.parked && F(o + DO_TY) != ParkY) { const float y = ParkY; Write(o + DO_TY, &y, sizeof y); }
                    it->second.seen_once = true;
                    // The game shows the shot HUD again on every new target, and that frame is drawn before this tick can
                    // hide it. Its children are hidden as well, so a re-shown shot HUD has nothing in it to draw.
                    // The talking head likewise comes back for each line of speech (montotech, 1.0.2)
                    if (std::strcmp(Groups[g].flag, "shot") == 0 || std::strcmp(Groups[g].flag, "comms") == 0 ||
                        std::strcmp(Groups[g].flag, "av_comms") == 0)
                        HideKids(o, it->second);
                    ++hidden;
                }
            }
            hud_diag = std::to_string(hidden) + " of " + std::to_string(found) + " HUD elements hidden";
            PinHeads(mgr, want);
        } else {
            hud_diag = "the HUD is not up";
        }
        // Give back what is no longer wanted hidden, but only an element reached from the root on this pass. A held address
        // that is not in the live tree may have been freed: the game tears its HUD down when a mission ends, and the memory is
        // soon another object's. Written to there (its visible bit, an alpha of 1 where it read 0), the game crashed right
        // after the squad's evac (montotech, 1.0.1: an empty array's count at that address became 1.0f). Nothing is written through
        // a stale address: a held element not found is kept a while in case it comes back, then forgotten.
        static constexpr int MissingPasses = 600;
        for (auto it = held.begin(); it != held.end();) {
            const u64 o = it->first;
            Held& h = it->second;
            if (h.seen) { h.missing = 0; ++it; continue; }
            if (!live.count(o)) {
                if (++h.missing > MissingPasses) it = held.erase(it);
                else ++it;
                continue;
            }
            if (Q(o + DO_PARENT) == h.parent && DoName(o) == h.name) {
                for (const Held::Kid& k : h.kids)
                    if (IsKid(o, k.o)) { SetVisible(k.o, k.vis); if (Alpha(k.o) == 0.0f) SetAlpha(k.o, k.alpha); }
                // The shot HUD's panel keeps bIsVisible between shots (its Flash hides it), so the panel cannot say: it comes back
                // only while the game is aiming. Released by bIsVisible, it stayed on screen with the last shot's numbers
                const bool back = h.shot ? Ptr(live_pc) && LiveBar().aiming
                                : h.panel && ClassName(h.panel).size() ? Flag(h.panel, "bIsVisible") : h.was_visible;
                SetVisible(o, back);
                if (Alpha(o) == 0.0f) SetAlpha(o, h.alpha);
                if (h.parked && F(o + DO_TY) == ParkY) Write(o + DO_TY, &h.ty, sizeof h.ty);
            }
            it = held.erase(it);
        }
    }

    // ---- steering the game from the bottom screen ------------------------------------------------------------------------
    // A tap runs the module action "soldier", "ability" or "cancel" (what = 1 + squad index, 101 + ability tile, 200 cancel).
    // While steer_active is 1 the package's enforce rules (enforce_gate steer_active) press, every 100 ms, the one button whose
    // want_<button> is 1. One press at a time, then the module waits to see the game react before choosing the next:
    //   soldier  L / R to it, B first to leave the ability menu or aiming
    //   ability  aiming another ability: B; menu down: ZR; then the D-pad to it and A, which starts aiming (the shot details show
    //            on the bottom screen); a tap on the ability being aimed presses A once to use it
    //   cancel   B until neither aiming nor the menu is up
    // The bar's state: UITacticalHUD.m_isMenuRaised, AbilityContainer.TargetingMethod (set while aiming) and m_iCurrentIndex.
    static constexpr int PressTicks = 6;    // one rule period (100 ms at 60 Hz): exactly one press lands in it
    static constexpr int WaitTicks = 30;    // how long a press may take to show in the game
    u64 live_pc = 0;                         // the player controller, from the last state read
    int steer_request = 0;                   // from OnAction, taken on the next tick
    // the ability row's scroll (0.4.29): the first tile shown, where the row is drawn (eased toward it), swipes pending
    int abil_first = 0, abil_prev_sel = -1, abil_swipe = 0;
    // the target row's, the same way (montotech, 1.3.13: a crowd of the Lost had eight heads shown, and the one aimed at was none of them)
    int tg_first = 0, tg_swipe = 0, tg_bar = -1;
    s32 tg_prev = 0, tg_unit = 0;
    double tg_pos = 0;
    std::chrono::steady_clock::time_point tg_last{};
    double abil_pos = 0;
    s32 abil_unit = 0;
    std::chrono::steady_clock::time_point abil_last{};
    static constexpr int ArmTicks = 360;     // END TURN: a second tap within 6 s ends the turn
    int et_armed = 0;
    struct Steer {
        bool active = false, confirm = false, pressed_a = false;
        const char* last = nullptr;          // the press before this decision
        int last_index = -2, dpad_fail = 0, blocked = -1;
        int settle = 0;                      // ticks waited out after a D-pad press while the game swaps targeting (see Steering)
        int retry_wait = 0, dropped = 0;     // a D-pad press the game let drop while it swapped targeting: wait, then press again
        int kind = 0, target = 0;            // 1 soldier (squad index), 2 ability (tile), 3 cancel
        int ticks = 0, phase = 0, phase_ticks = 0, misses = 0, presses = 0;   // phase 0 decide, 1 press, 2 wait
        const char* button = nullptr;
        s32 seen_active = 0;
        int seen_bar = 0, seen_target = -1;
        s32 prev_active1 = 0, prev_active2 = 0;   // the selected unit at the last two presses (a bounce between two)
        bool one_way = false;
        int busy_wait = 0;                   // ticks a soldier tap has waited for the game's animations to finish
        int burst = 1;                       // presses of this decision, back to back (a soldier tap: every step to it at once)
    } st;
    // abilities whose aim took the D-pad (a grenade's cursor), by name: learnt once, then never stepped across
    std::unordered_set<std::string> dpad_blockers;
    std::string steer_text;
    int steer_text_ticks = 0;

    s32 LiveActive() {
        const Prop cu = P(live_pc, "ControllingUnit");
        return cu.ok ? I(live_pc + cu.offset) : 0;
    }
    struct Bar {
        bool raised = false, aiming = false;
        bool dpad_moves = true;   // while aiming: the D-pad moves along the bar (the over-the-shoulder shot) rather than a cursor
        int index = -1;
        std::string method;       // the targeting method's class
        int Key() const { return raised | aiming << 1 | (index + 1) << 2; }
    };
    Bar LiveBar() {
        Bar r;
        const u64 hud = Obj(Obj(live_pc, "Pres"), "m_kTacticalHUD");
        const u64 bar = Obj(hud, "m_kAbilityHUD");
        r.raised = Flag(hud, "m_isMenuRaised");
        const u64 tm = Obj(bar, "TargetingMethod");
        r.aiming = Ptr(tm);
        if (r.aiming) {
            r.method = ClassName(tm);
            // a grenade's area, a cone, a line, a move or teleport target: the D-pad drives the cursor or the camera, not the bar
            r.dpad_moves = r.method.find("OverTheShoulder") != std::string::npos || r.method.find("TopDown") != std::string::npos;
        }
        r.index = bar ? Int(bar, "m_iCurrentIndex") : -1;
        return r;
    }
    // the game's target row while aiming: UITacticalHUD_Enemies.m_arrTargets and the one aimed at
    // `cycle` is the order L / R step through: the targeting method's Action.AvailableTargets, at LastTarget. It is not the row's
    // order (XCOM 2 sorts the row), so a tap steered by the row went back and forth (montotech, 0.4.15)
    struct LiveTargets { std::vector<s32> ids, cycle; int current = -1, cycle_cur = -1; };
    void TargetCycle(LiveTargets& r) {
        const u64 tm = Obj(Obj(Obj(Obj(live_pc, "Pres"), "m_kTacticalHUD"), "m_kAbilityHUD"), "TargetingMethod");
        const Prop act = P(tm, "Action"), last = P(tm, "LastTarget");
        u32 asz = 0;
        const u64 ast = InnerStructOf(act, asz);
        if (!ast || !last.ok) return;
        const Prop av = SP(ast, "AvailableTargets");
        u32 elem = 0;
        const u64 tst = InnerStruct(av, elem);
        if (!tst || elem < 4 || elem > 0x100) return;
        const Prop pt = SP(tst, "PrimaryTarget");
        if (!pt.ok) return;
        const u64 at = tm + act.offset + av.offset;
        const u64 d = Q(at);
        const s32 cnt = I(at + 8);
        for (s32 k = 0; Addr(d) && k < cnt && k < 32; ++k) r.cycle.push_back(I(d + u64(k) * elem + pt.offset));
        const s32 lt = I(tm + last.offset);
        if (lt >= 0 && lt < s32(r.cycle.size())) r.cycle_cur = lt;
    }
    LiveTargets Targets() {
        LiveTargets r;
        TargetCycle(r);
        const u64 hud = Obj(Obj(live_pc, "Pres"), "m_kTacticalHUD");
        const u64 et = Obj(hud, "m_kEnemyTargets");
        if (!et) return r;
        const Prop at = P(et, "m_arrTargets");
        const u64 d = at.ok ? Q(et + at.offset) : 0;
        const s32 cnt = at.ok ? I(et + at.offset + 8) : 0;
        for (s32 k = 0; Ptr(d) && k < cnt && k < 30; ++k) r.ids.push_back(I(d + 4 * u64(k)));   // MaxTargets
        if (r.cycle_cur >= 0)   // the aimed one by its id, in the row
            for (size_t k = 0; k < r.ids.size(); ++k)
                if (r.ids[k] == r.cycle[size_t(r.cycle_cur)]) r.current = int(k);
        if (r.current >= 0) return r;
        const s32 ci = Int(et, "CurrentTargetIndex");
        const s32 want = Int(hud, "CurrentTargetID");
        if (ci >= 0 && ci < s32(r.ids.size())) r.current = ci;
        else
            for (size_t k = 0; k < r.ids.size(); ++k)
                if (r.ids[k] == want) r.current = int(k);
        return r;
    }
    static bool Selectable(const Unit& u) {
        return Standing(u) && (u.actions > 0 || u.extra > 0);
    }
    // Up and conscious. The game's L / R also stop on a unit with no action points left when it still has a free ability it can use (Evac in the zone, which
    // costs none), so a tap is not refused for 0 actions: the unit joins the cycling order, and a lap of presses without reaching it reports it
    static bool Standing(const Unit& u) {
        return !u.dead && u.tag != "UNCONSCIOUS" && u.tag != "BLEEDING OUT";
    }
    void Say(const std::string& t) { steer_text = t; steer_text_ticks = 240; }
    void Finish(const std::string& why) {
        st.active = false;
        Say(why);
        if (host->log) host->log(host->userdata, 2, ("xcom steer: " + why).c_str());
    }

    // The game is playing out an action (X2TacticalGameRuleset.VisualizationMgr: War of the Chosen keeps the tree being played in
    // VisualizationTree and the one being built in BuildVisTree, none when idle; seen live 2026-12-18). A soldier tap waits for it:
    // L / R while a soldier was still being extracted sent the camera sliding off to the map's corner (montotech, 2026-12-18, base game).
    // Base XCOM 2 has no tree: its blocks arrays (below)
    bool VisBusy() {
        const u64 vm = Obj(Obj(Obj(Obj(live_pc, "WorldInfo"), "Game"), "GameRuleset"), "VisualizationMgr");
        if (!Ptr(vm)) return false;
        for (const char* n : {"VisualizationTree", "BuildVisTree"}) if (Ptr(Obj(vm, n))) return true;
        // base XCOM 2: blocks being played, waiting, or interrupted (all empty when idle; seen live 2026-12-18)
        for (const char* n : {"ActiveVisualizationBlocks", "PendingVisualizationBlocks", "InterruptedVisualizationBlocks"}) {
            const Prop p = P(vm, n);
            if (p.ok && I(vm + p.offset + 8) > 0) return true;
        }
        return false;
    }
    void Steering() {
        if (steer_text_ticks > 0 && --steer_text_ticks == 0) steer_text.clear();
        if (steer_request) {   // a new tap
            const int v = steer_request;
            steer_request = 0;
            st = {};
            st.active = shown.in_mission && Ptr(live_pc);
            st.kind = v >= 400 ? 5 : v >= 300 ? 4 : v >= 200 ? 3 : v >= 101 ? 2 : 1;
            st.target = v >= 400 ? v - 400 : v >= 200 ? 0 : v >= 101 ? v - 101 : v - 1;
            et_armed = 0;
            if (st.active && st.kind == 2 && st.target < int(shown.abilities.size())) {
                const Bar bar = LiveBar();
                const Ability& ab = shown.abilities[size_t(st.target)];
                st.confirm = ab.rs ? bar.aiming && (bar.method.find("Evac") != std::string::npos || bar.index == ab.bar)
                                   : bar.aiming && bar.index == ab.bar;
            }
        }
        if (!st.active) return;
        if (!shown.in_mission) return Finish("LEFT THE MISSION");
        ++st.ticks;
        const Bar bar = LiveBar();
        const s32 active = LiveActive();
        const LiveTargets tg = Targets();
        const bool changed = active != st.seen_active || bar.Key() != st.seen_bar || tg.current != st.seen_target;
        if (st.phase == 1) {   // pressing: the rule fires once in this window
            if (++st.phase_ticks < PressTicks * st.burst) return;   // (the rule presses once every PressTicks while want_ stays 1)
            st.phase = 2;
            st.phase_ticks = 0;
        }
        if (st.phase == 2) {   // waiting for the game
            if (!changed && ++st.phase_ticks < WaitTicks) return;
            st.misses = changed ? 0 : st.misses + 1;
            st.phase = 0;
        }
        if (st.misses >= 3 || st.presses >= 16) return Finish("THE GAME DID NOT RESPOND");
        // decide the next press
        const char* button = nullptr;
        int burst = 1;
        if (st.kind == 5) {   // a head in the target row: L / R along the game's targets to it (the game's own prompts there)
            if (!bar.aiming) return Finish("AIM AN ABILITY FIRST");
            const int n = int(tg.ids.size());
            if (st.target >= n) return Finish("NO SUCH TARGET");
            if (!tg.cycle.empty() && std::find(tg.cycle.begin(), tg.cycle.end(), tg.ids[size_t(st.target)]) == tg.cycle.end())
                return Finish("NOT A TARGET FOR THIS ABILITY");
            if (tg.current == st.target) return Finish("TARGET SELECTED");
            const s32 want = tg.ids[size_t(st.target)];
            const int cn = int(tg.cycle.size());
            const int t = int(std::find(tg.cycle.begin(), tg.cycle.end(), want) - tg.cycle.begin());
            int fwd;
            if (tg.cycle_cur >= 0 && t < cn) {   // the game's own stepping order
                if (t == tg.cycle_cur) return Finish("TARGET SELECTED");
                fwd = ((t - tg.cycle_cur) % cn + cn) % cn;
                button = fwd <= cn / 2 ? "R" : "L";
            } else {
                fwd = tg.current >= 0 ? ((st.target - tg.current) % n + n) % n : 1;
                button = fwd <= n / 2 ? "R" : "L";
            }
        } else if (st.kind == 4) {   // END TURN, tapped twice: the game's own button, once
            if (st.presses > 0) return Finish("TURN ENDED");
            if (bar.aiming || bar.raised) return Finish("CANCEL FIRST");
            button = "Minus";
        } else if (st.kind == 3) {
            if (!bar.aiming && !bar.raised) return Finish("CANCELLED");
            button = "B";
        } else if (st.kind == 1) {
            if (st.target >= int(shown.squad.size())) return Finish("NO SUCH SOLDIER");
            // no waiting for the action on screen (0.4.39-0.4.41 waited up to 8 s while VisBusy): the game's own L / R switch soldiers
            // during an extraction, and the wait made taps do nothing there (montotech, 0.4.42). The base game's camera slide of 2026-12-18 is
            // watched for in the press log instead ("busy" on each press)
            const Unit& u = shown.squad[size_t(st.target)];
            if (!Standing(u)) return Finish(u.name + " IS DOWN");
            if (bar.aiming || bar.raised) {
                button = "B";
            } else if (active == u.id) {
                return Finish(u.name + " SELECTED");
            } else {
                std::vector<s32> order;
                for (const Unit& m : shown.squad)
                    if (Selectable(m) || m.id == u.id) order.push_back(m.id);
                const int n = int(order.size());
                // no actions left and a lap of presses never reached it: the game does not offer it (no free ability it can use)
                if (u.actions <= 0 && st.presses >= int(shown.squad.size()) + 1) return Finish(u.name + " HAS NO ACTIONS LEFT");
                const int a = int(std::find(order.begin(), order.end(), active) - order.begin());
                const int t = int(std::find(order.begin(), order.end(), u.id) - order.begin());
                const int fwd = a < n ? ((t - a) % n + n) % n : 1;
                // back where it was two presses ago: the order guessed wrong, so keep going one way round (every unit comes up)
                if (st.presses >= 2 && active == st.prev_active2) st.one_way = true;
                button = st.one_way ? "R" : fwd <= n / 2 ? "R" : "L";
                // One step a decision, each checked. 0.4.39 sent every step at once (burst): the presses could not be counted
                // exactly (the rule fires on the runtime's tick, the window counts this module's ticks) and the game skips a unit
                // with nothing to do, so taps overshot and passed the VIP (montotech, 2026-12-18). The burst stays 1 here
            }
            st.prev_active2 = st.prev_active1;
            st.prev_active1 = active;
        } else {
            if (st.target >= int(shown.abilities.size())) return Finish("NO SUCH ABILITY");
            const Ability& ab = shown.abilities[size_t(st.target)];
            if (!ab.ready) return Finish(ab.name + (ab.cooldown > 0 ? " IS COOLING DOWN" : " IS NOT AVAILABLE NOW"));
            if (ab.rs) {   // Call Skyranger: out of any other aim with B, then the right stick; a second tap places the zone with A
                const bool evac = bar.aiming && (bar.method.find("Evac") != std::string::npos || bar.index == ab.bar);
                if (st.pressed_a) return Finish(changed ? "USED " + ab.name : "THE GAME DID NOT TAKE IT");
                if (evac && st.confirm) { button = "A"; st.pressed_a = true; }
                else if (evac) return Finish(ab.name + " AIMED");
                else if (st.presses > 0 && st.last && std::strcmp(st.last, "R3") == 0) return Finish(ab.name);
                else if (bar.aiming || bar.raised) button = "B";
                else button = "R3";
            } else if (st.confirm) {   // the tap was on the ability being aimed: use it
                if (st.pressed_a) return Finish(changed ? "USED " + ab.name : "THE GAME DID NOT TAKE IT");
                button = "A";
                st.pressed_a = true;
            } else if (bar.aiming && bar.index == ab.bar) {
                return Finish(ab.name + " AIMED");
            } else if (st.pressed_a) {
                return Finish(ab.name);   // A on the bar used it at once (no aiming for this one)
            } else {
                // On War of the Chosen ZR raises the bar and aims its first ability at once (menu 1, aiming 1, index 0), and the
                // D-pad then moves along the bar, aiming each in turn. The bar is never left with B to switch abilities: B drops
                // menu and aim together and the next ZR aims the first ability again (0.3.0 went B, ZR, B, ZR... for 1.5 s).
                // An ability whose aim takes the D-pad itself (a grenade's cursor) cannot be passed by the D-pad: the first press
                // that moves nothing marks it "blocked". From then on the bar is left with B only while on that ability, and an
                // ability beyond it is reached the other way round, DLeft from the first (the bar wraps), so it is never crossed.
                // A second press that moves nothing ends the tap. (0.4.3 pressed B on every index but the first after one stuck
                // press: B, ZR, DRight, B, ... sixteen times, the bottom screen flashing each time: montotech, 2026-12-16.)
                // the bar's length (it wraps: DLeft on the first goes to the last, seen live 0.4.4) and what blocks the D-pad
                int n = shown.bar_len;   // the game's own bar length (abilities it holds but the page hides count too)
                for (const Ability& x : shown.abilities) if (!x.rs) n = std::max(n, x.bar + 1);
                auto name_at = [&](int i) -> const std::string* {
                    for (const Ability& x : shown.abilities) if (x.bar == i && !x.rs) return &x.name;
                    return nullptr;
                };
                auto blocks = [&](int i) { const std::string* nm = name_at(i); return i == st.blocked || (nm && dpad_blockers.count(*nm)); };
                // Only an aim whose D-pad drives a cursor blocks. Over the shoulder or top down the D-pad moves along the bar, and a
                // press that moved nothing was dropped while the game swapped targeting (Overwatch just aimed): 0.4.25 marked
                // Overwatch blocked for the session from one such press, and every later Aid Protocol tap went the long way
                // round, DLeft over Hunker Down and the rest, the camera swinging to each (montotech, 2026-12-17). Wait 300 ms, press again.
                if (st.retry_wait > 0) { --st.retry_wait; return; }
                if (st.last && (std::strcmp(st.last, "DRight") == 0 || std::strcmp(st.last, "DLeft") == 0) && bar.index == st.last_index) {
                    if (bar.aiming && bar.dpad_moves && st.dropped < 3) {
                        ++st.dropped;
                        st.retry_wait = 18;
                        st.last = nullptr;
                        return;
                    }
                    ++st.dpad_fail;
                    st.blocked = bar.index;
                    if (!bar.dpad_moves) if (const std::string* nm = name_at(bar.index)) dpad_blockers.insert(*nm);
                }
                // the way along the bar from i to the target that crosses no blocking ability, the shorter first: +1 right, -1 left
                auto way = [&](int i) {
                    if (n <= 0 || i < 0 || i >= n) return 0;
                    const int right = ((ab.bar - i) % n + n) % n, left = ((i - ab.bar) % n + n) % n;
                    auto clear = [&](int dir) {
                        for (int k = (i + dir + n) % n; k != ab.bar; k = (k + dir + n) % n) if (blocks(k)) return false;
                        return true;
                    };
                    const int first = right <= left ? 1 : -1;
                    return clear(first) ? first : clear(-first) ? -first : 0;
                };
                const bool up = bar.raised || bar.aiming;
                // Moving along the bar, the game drops the old targeting before it makes the next (one read of menu 0, aiming 0
                // between Fire Weapon and a grenade). Read as "the bar went down" it pressed ZR, back to the first ability and its
                // over-the-shoulder camera, then on again: the zoom in and out on a grenade tap (0.4.5 log). Wait it out instead.
                if (!up && st.last && (std::strcmp(st.last, "DRight") == 0 || std::strcmp(st.last, "DLeft") == 0) && st.settle < 30) {
                    ++st.settle;
                    return;
                }
                st.settle = 0;
                if (st.dpad_fail >= 2) {
                    return Finish("COULD NOT SWITCH TO " + ab.name);
                } else if (up && bar.index < 0) {
                    button = "B";
                } else if (up && bar.index != ab.bar && bar.aiming && !bar.dpad_moves) {
                    button = "B";   // leave the cursor targeting first: a D-pad press would move the grenade's cursor
                } else if (up && bar.index != ab.bar) {
                    const int w = blocks(bar.index) ? 0 : way(bar.index);
                    if (w > 0) button = "DRight";
                    else if (w < 0) button = "DLeft";
                    else if (bar.index != 0) button = "B";   // on a blocking ability, or walled in: B, and ZR comes back at the first
                    else return Finish("COULD NOT SWITCH TO " + ab.name);
                } else if (up) {
                    button = "A";   // the bar is on it but not aiming: A aims (or uses one that needs no aim)
                    st.pressed_a = true;
                } else {
                    // ZR always aims the bar's first ability: writing m_iCurrentIndex first was tried in 0.4.5 and the game ignored it
                    button = "ZR";
                }
            }
        }
        st.button = button;
        st.last = button;
        st.last_index = bar.index;
        st.phase = 1;
        st.phase_ticks = 0;
        st.burst = burst;
        st.presses += burst;
        st.seen_active = active;
        st.seen_bar = bar.Key();
        st.seen_target = tg.current;
        if (host->log) {
            char line[200];
            std::snprintf(line, sizeof line, "xcom steer: press %s x%d (active %d, menu %d, aiming %d, index %d, %s, busy %d, tap %d/%d)", button, burst,
                          active, bar.raised, bar.aiming, bar.index, bar.method.c_str(), int(VisBusy()), st.kind, st.target);
            host->log(host->userdata, 2, line);
        }
    }

    // ---- the shot details: what the game's shot HUD (UITacticalHUD_ShotHUD and its two wings) says ---------------------------
    struct ShotRow { std::string label, value; };
    struct Shot {
        int mode = 0;   // 0 nothing, 1 the ability menu is up (the picked ability), 2 aiming
        int bar = -1;
        std::string name, help, hit, damage, crit;
        bool hit_show = false, crit_show = false, ends_turn = false, reveals = false;
        std::vector<ShotRow> hit_rows, crit_rows;
        std::vector<s32> targets;   // the heads the game's target row shows (UITacticalHUD_Enemies.m_arrTargets), in its order
        std::vector<s32> cycle;     // the ones this ability can take (its AvailableTargets): the others the game greys out
        int current = -1;           // the one aimed at
        std::vector<int> colors;    // each head's colour on the top screen (HeadColors)
        int shred = 0;              // the armor the shot takes off the aimed unit (AbilityDamage)
        int pierce = 0;             // the armor it ignores (AbilityDamage)
        bool past_shield = false;   // it goes past a shield (AbilityDamage)
        int heal = 0;               // the health it gives a squadmate (AbilityHeal)
    } shot;
    // Flanked or not, per target: the game's shot breakdown lists a flanking bonus only for the target aimed at, so what it said
    // is kept for each target while the shooter and the target stay on their tiles
    struct FlankSeen { s32 shooter = 0; int sx = 0, sy = 0, tx = 0, ty = 0; bool flanked = false; };
    std::unordered_map<s32, FlankSeen> flank_seen;
    static constexpr int MaxTargets = 30, TargetSlots = 8;   // the heads the row can hold, and how many show at once (make_package.py)
    static constexpr int ResSlotHalf = 67;   // half a slot of the Avenger page's resource strip (make_package.py RES_SLOT)
    // A change of mode (nothing / menu / aiming) is shown only once two reads in a row agree: on the way between abilities the
    // game drops and re-creates its targeting method, and each passing state flashed the bottom screen (montotech, 0.4.2)
    int shot_next_mode = -1, shot_next_reads = 0;
    bool shot_again = false;   // the target has just changed: read the shot HUD once more on the next tick (ShotInfo)
    std::unordered_map<std::string, std::string> object_damage;   // the damage the game showed for an object: "shooter object ability" -> "6"
    int object_wait = 0;       // reads of an object aimed at with no damage shown by the game yet
    // the last shot shown: the panel keeps it while it slides out (montotech, 0.4.16)
    Shot shot_last;
    std::chrono::steady_clock::time_point shot_since{};   // when the shot panel opened (it slides in for 240 ms)
    bool shot_covered = false;

    std::vector<ShotRow> Rows(u64 list) {
        std::vector<ShotRow> out;
        for (int k = 0; list && k < 10 && out.size() < 6; ++k) {
            const u64 l = Kid(list, ("label" + std::to_string(k)).c_str()), v = Kid(list, ("Value" + std::to_string(k)).c_str());
            if (!l && !v) break;
            if (!Shown(l)) continue;
            out.push_back({Upper(UiText(l)), UiText(v)});
        }
        return out;
    }

    // The damage the game's shot HUD shows in its middle, "6" or "2-5"; "" when it shows none
    std::string CenterDamage(u64 sh) {
        const u64 box = Obj(sh, "DamageContainer");
        if (!Shown(sh) || !Shown(box)) return {};
        const std::string label = Str(sh, "m_sDamageRangeLabel");
        bool labelled = false;
        for (u64 k : Kids(box)) {
            const std::string t = UiText(k);
            if (!labelled) { labelled = !label.empty() && t == label; continue; }
            if (!t.empty() && t.size() <= 7 && t.find_first_not_of("0123456789-") == std::string::npos) return t;
        }
        return {};
    }

    // The colour the game gives each head of its target row, read off the row itself (montotech, 1.3.14: ours worked out who is flanked on its own
    // and differed, and showed one of the Lost as flanked). Each icon<k> stands for m_arrTargets[k]; its iconHead's iconBG carries the colour
    // as what its colour transform adds (read live in War of the Chosen: 253 206 43 flanked, 191 30 46 an enemy, 172 211 115 the Lost, 154
    // 203 203 the HUD's own cyan). 0 red, 1 yellow, 3 cyan, 4 green, as the page's t<k>_flank; -1 not read
    u64 heads_row = 0;
    std::vector<u64> heads_bg;
    std::vector<int> HeadColors(size_t count) {
        std::vector<int> out(count, -1);
        if (!Ptr(gfx_root)) return out;
        u64 row = 0;
        if (const u64 mgr = Kid(gfx_root, "theInterfaceMgr", false))
            for (int g = 0; g < NumGroups && !row; ++g) {
                if (std::strcmp(Groups[g].flag, "enemies") != 0) continue;
                for (const HudPath& p : Groups[g].paths) {
                    if (!p.screen) break;
                    if (!p.b || std::strstr(p.b, "Preview")) continue;   // the row while no ability is up
                    const u64 scr = Kid(mgr, p.screen, true), hud = scr ? Kid(scr, p.a, false) : 0;
                    if ((row = hud ? Kid(hud, p.b, false) : 0)) break;
                }
            }
        if (!row) { heads_row = 0; heads_bg.clear(); return out; }
        if (row != heads_row) { heads_row = row; heads_bg.clear(); }
        heads_bg.resize(std::max(heads_bg.size(), count));
        for (size_t k = 0; k < count; ++k) {
            u64& bg = heads_bg[k];
            if (!Ptr(bg) || DoName(bg) != "iconBG") {
                const u64 icon = Kid(row, ("icon" + std::to_string(k)).c_str(), false), head = icon ? Kid(icon, "iconHead", false) : 0;
                bg = head ? Kid(head, "iconBG", false) : 0;
            }
            if (!bg) continue;
            const float c[3] = {F(bg + DO_ALPHA - 0x14), F(bg + DO_ALPHA - 0xc), F(bg + DO_ALPHA - 0x4)};   // what is added to red, green and blue
            static constexpr struct { int tone; float rgb[3]; } known[] = {{1, {253, 206, 43}}, {0, {191, 30, 46}}, {4, {172, 211, 115}}, {3, {154, 203, 203}}};
            for (const auto& t : known)
                if (std::fabs(c[0] - t.rgb[0]) < 12 && std::fabs(c[1] - t.rgb[1]) < 12 && std::fabs(c[2] - t.rgb[2]) < 12) out[k] = t.tone;
        }
        return out;
    }

    static s32 Aimed(const Shot& s) { return s.mode == 2 && s.current >= 0 && s.current < int(s.targets.size()) ? s.targets[size_t(s.current)] : 0; }

    void ShotInfo() {
        Shot n;
        if (shown.in_mission && Ptr(live_pc)) {
            const Bar bar = LiveBar();
            n.mode = bar.aiming ? 2 : bar.raised ? 1 : 0;
            n.bar = bar.index;
            const Ability* ab = nullptr;
            for (const Ability& a : shown.abilities)
                if (a.bar == bar.index) ab = &a;
            if (n.mode && ab) {
                n.name = ab->name;
                n.help = ab->help;
                n.damage = ab->damage;
                n.heal = ab->heal;
            }
            if (n.mode == 2) {
                const u64 hud = Obj(Obj(live_pc, "Pres"), "m_kTacticalHUD");
                const u64 sh = Obj(hud, "m_kShotHUD");
                if (sh) {
                    if (const std::string nm = Upper(Plain(Str(sh, "bShotName"))); !nm.empty()) n.name = nm;
                    if (const std::string h = Plain(Str(sh, "bHelpText", 300)); !h.empty()) n.help = h;
                    n.ends_turn = Flag(sh, "bWillEndTurn");
                    n.reveals = Flag(sh, "bWillBreakConcealment");
                    // the game hides its whole shot HUD for an ability on a squadmate (Aid Protocol): the wings kept the last shot's
                    // HIT and CRIT (montotech, 0.4.22)
                    // (the wings are their own panel, UITacticalHUD.m_kShotInfoWings: hidden there, while the shot HUD stays up)
                    const u64 wings = Obj(hud, "m_kShotInfoWings");
                    const bool sh_on = Shown(sh) && (!wings || Shown(wings));
                    const u64 left = sh_on ? Kid(sh, "leftWing") : 0, right = sh_on ? Kid(sh, "rightWing") : 0;
                    const u64 lc = Kid(left, "wingContainer"), rc = Kid(right, "wingContainer");
                    if (Shown(left) && lc) {
                        n.hit = UiText(Kid(lc, "HitPercent"));
                        n.hit_show = !n.hit.empty();
                        n.hit_rows = Rows(Path(lc, {"HitBodyArea", "StatListLeft"}));
                    }
                    {
                        LiveTargets tg = Targets();
                        n.targets = std::move(tg.ids);
                        n.cycle = std::move(tg.cycle);
                        n.current = tg.current;
                        n.colors = HeadColors(n.targets.size());
                    }
                    // the aimed unit's own damage (a robot takes Combat Protocol's bonus), unless the game prints it below
                    if (ab && ab->tmpl && n.current >= 0 && n.current < int(n.targets.size()))
                        if (const u64 unit = Current(n.targets[size_t(n.current)]))
                            if (const std::string d = AbilityDamage(ab->tmpl, ab->weapon, Robotic(unit), &n.shred,
                                                                    HasAbility(Current(shown.active), "shredder"), &n.pierce,
                                                                    &n.past_shield, Psionic(unit));
                                !d.empty()) n.damage = d;
                    // with no hit chance the game prints the damage itself, in the middle of its shot HUD (DamageContainer: its label and the
                    // number): an explosive barrel's is the blast's, not the rifle's (6 for 5-6: montotech, 1.3.5)
                    const std::string center = sh_on ? std::string{} : CenterDamage(sh);
                    const s32 aimed = Aimed(n);
                    const u64 so = aimed ? Current(aimed) : 0;
                    if (!sh_on && so && ClassName(so) != "XComGameState_Unit") {
                        // The aim moves to an object: the game hides that number for a tenth of a second before it shows the object's, and the
                        // rifle's 5-6 stood there meanwhile (montotech, 1.3.7). Show what this object last had, or nothing, as the game does; the
                        // ability's own only if the game still shows none after half a second
                        std::string& had = object_damage[std::to_string(shown.active) + " " + std::to_string(aimed) + " " + (ab ? ab->name : "")];
                        if (!center.empty()) { n.damage = had = center; object_wait = 0; }
                        else if (!had.empty()) n.damage = had;
                        else if (object_wait < 8) { ++object_wait; n.damage.clear(); }
                    } else {
                        object_wait = 0;
                        if (!center.empty()) n.damage = center;
                    }
                    if (ab) n.pierce += ab->ammo_pierce;
                    if (Shown(right) && rc) {
                        if (const std::string d = UiText(Kid(rc, "DamagePercent")); !d.empty()) n.damage = d;
                        if (Shown(Kid(rc, "CritLabel"))) {
                            n.crit = UiText(Kid(rc, "CritPercent"));
                            n.crit_show = !n.crit.empty();
                            n.crit_rows = Rows(Path(rc, {"CritBodyArea", "StatListLeft"}));
                        }
                    }
                }
            }
        }
        // The game changes the target a few ms before the rest of its shot HUD: a new target is read again on the next tick, before it is shown
        if (!shot_again && Aimed(n) && Aimed(shot) && Aimed(n) != Aimed(shot)) { shot_again = true; return; }
        shot_again = false;
        if (n.mode != shot.mode) {
            shot_next_reads = n.mode == shot_next_mode ? shot_next_reads + 1 : 1;
            shot_next_mode = n.mode;
            if (shot_next_reads < 2) return;
        }
        shot_next_mode = -1;
        shot_next_reads = 0;
        shot = std::move(n);
        if (shot.mode) shot_last = shot;
        if (shot.mode == 2 && shot.current >= 0) {
            const Unit* me = nullptr;
            for (const Unit& u : shown.squad) if (u.id == shown.active) me = &u;
            const s32 tid = shot.targets[size_t(shot.current)];
            const Unit* foe = nullptr;
            for (const Unit& u : shown.enemies) if (u.id == tid) foe = &u;
            if (me && foe && (shot.hit_show || shot.crit_show)) {
                bool fl = false;
                for (const ShotRow& r : shot.crit_rows) fl |= r.label.find("FLANK") != std::string::npos;
                for (const ShotRow& r : shot.hit_rows) fl |= r.label.find("FLANK") != std::string::npos;
                flank_seen[tid] = {me->id, me->tx, me->ty, foe->tx, foe->ty, fl};
            }
        }
    }
    // 1 flanked, 0 not, -1 not seen from where the shooter stands now
    // Flanked or not before it is aimed at: an enemy standing in the open (no cover pose: XGUnit.m_eCoverState none) is flanked from
    // anywhere, if it is the kind that takes cover. One in cover stays red until the game's shot breakdown says (FlankSeen): its
    // cover's sides are not read. (0.4.21 read the visibility manager's VisibilityFrames: a snapshot from the save, not live)
    int OpenFlanked(s32 tid) {
        const Unit* foe = nullptr;
        for (const Unit& u : shown.enemies) if (u.id == tid) foe = &u;
        if (!foe) return -1;
        const u64 tmpl = CharTemplate(Current(tid));
        if (!tmpl || !Flag(tmpl, "bCanTakeCover")) return 0;   // a MEC, a Sectopod: no cover to be flanked out of
        return foe->cover == 0 ? 1 : -1;
    }
    std::unordered_map<s32, std::string> object_mark;   // an object's ObjectID -> its TargetingIcon's name (TargetHead), until the history is read again
    // An object's picture in the level (XComDestructibleActor), from the history's VisualizerMap (see Cover)
    u64 Visualizer(s32 id) {
        const Prop vm = P(history, "VisualizerMap");
        if (!vm.ok) return 0;
        const u64 d = Q(history + vm.offset);
        const s32 n = I(history + vm.offset + 8);
        for (s32 k = 0; Addr(d) && k < n && k < 4096; ++k)
            if (I(d + 24 * u64(k)) == id) { const u64 v = Q(d + 24 * u64(k) + 8); return Ptr(v) ? v : 0; }
        return 0;
    }
    static std::string MarkHead(const std::string& mark) {   // "target_door" (or a path that ends so) -> our picture of it; "" for one we have none for
        const size_t at = mark.rfind("target_");
        if (at == std::string::npos) return {};
        const std::string k = mark.substr(at + 7);
        static constexpr struct { const char* mark; const char* head; } heads[] = {
            {"barrel", "barrel"}, {"door", "door"}, {"mission", "mission"}, {"alien_device", "device"}, {"acv", "acv"}, {"acv_panel", "acv"}, {"acv_turret", "acv"},
            {"acv_wheel", "acv"}, {"artillery", "artillery"}, {"ascension", "ascension"}, {"sarcophagus", "sarcophagus"}, {"claymore", "claymore"},
            {"supplies", "object"}, {"hack", "hack"}, {"advent", "advent"}, {"alien", "alien"}, {"chosen", "chosen"}, {"civilian", "civilian"}, {"lost", "lost"},
            {"turret", "turret"}, {"vip", "vip"}, {"xcom", "ally"}};
        for (const auto& h : heads) if (k == h.mark) return std::string("file:img/head_") + h.head + ".png";
        return {};
    }
    // what a target that is not a sighted enemy looks like in the head row: a hack target, an object, a unit by its kind. An object
    // carries the game's own mark for its row, the texture TargetingIcon (read live: target_barrel on barrels, cars, trucks and tanks,
    // target_door, target_mission): what blows up gets the barrel (montotech, 1.3.6: it had the hack target's computer), and each other mark its own
    // picture (1.3.15). A locked object
    // aimed at by anything but a weapon is a hack
    std::string TargetHead(s32 tid, bool weapon) {
        const u64 so = Current(tid);
        const std::string& c = ClassName(so);
        const bool interactive = c == "XComGameState_InteractiveObject";
        if (interactive || c == "XComGameState_Destructible") {
            if (interactive && !weapon && Int(so, "LockStrength") > 0) return "file:img/head_hack.png";
            auto it = object_mark.find(tid);
            if (it == object_mark.end()) {
                const u64 v = Visualizer(tid);
                it = v ? object_mark.emplace(tid, Lower(ObjName(Obj(v, "TargetingIcon")))).first : it;
            }
            const std::string mark = it == object_mark.end() ? "" : it->second;
            if (const std::string h = MarkHead(mark); !h.empty()) return h;
            return interactive && mark.find("mission") == std::string::npos ? "file:img/head_hack.png" : "file:img/head_object.png";
        }
        if (c == "XComGameState_Unit") return UnitHead(so, Lower(NameOf(so, "m_TemplateName")));
        return "file:img/head_generic.png";
    }
    int Flanked(s32 tid) {
        const auto f = flank_seen.find(tid);
        if (f == flank_seen.end()) return OpenFlanked(tid);
        const Unit* me = nullptr;
        for (const Unit& u : shown.squad) if (u.id == shown.active) me = &u;
        const Unit* foe = nullptr;
        for (const Unit& u : shown.enemies) if (u.id == tid) foe = &u;
        const FlankSeen& v = f->second;
        if (!me || !foe || v.shooter != me->id || v.sx != me->tx || v.sy != me->ty || v.tx != foe->tx || v.ty != foe->ty) return OpenFlanked(tid);
        return v.flanked;
    }

    // ---- publishing --------------------------------------------------------------------------------------------------------

    const Unit* Detail() const {
        const s32 want = picked ? picked : shown.active;
        for (const Unit& u : shown.squad)
            if (u.id == want) return &u;
        return shown.squad.empty() ? nullptr : &shown.squad.front();
    }

    void Publish() {
        auto i64 = [this](const std::string& n, s64 v) { host->publish_i64(host->userdata, n.c_str(), v); };
        auto text = [this](const std::string& n, const std::string& v) { host->publish_text(host->userdata, n.c_str(), v.c_str()); };
        const State& s = shown;
        i64("in_mission", s.in_mission);
        i64("squad_concealed", s.squad_concealed);
        text("op_name", s.op_name.empty() ? "TACTICAL MISSION" : s.op_name);
        text("op_place", s.op_place);
        i64("turn", s.turn);
        text("turn_text", std::to_string(std::max(1, s.turn)));
        text("turn_line", "TURN " + std::to_string(std::max(1, s.turn)));
        i64("timer_show", s.timer >= 0);
        text("timer_text", s.timer >= 0 ? std::to_string(s.timer) : "");
        text("timer_cap", s.timer_cap);
        i64("timer_tone", s.timer >= 0 ? s.timer_tone : -1);
        i64("obj_count", s64(s.objectives.size()));
        // two lines for an objective that wraps, the rows under it moved down a line (o<k>_dy); if that would overflow the box,
        // every objective keeps to one line (montotech, 2026-12-16: the rows are close together now)
        int obj_lines[MaxObjectives]{}, total_lines = 0;
        for (int k = 0; k < MaxObjectives && k < int(s.objectives.size()); ++k)
            total_lines += obj_lines[k] = s.objectives[size_t(k)].counter ? 1 : std::min(2, TextLines(s.objectives[size_t(k)].text, ObjScale, ObjWrap));
        const bool obj_wrap = total_lines <= ObjLinesRoom;
        for (int k = 0, dy = 0; k < MaxObjectives; ++k) {
            i64("o" + std::to_string(k) + "_wrap", obj_wrap);
            i64("o" + std::to_string(k) + "_dy", obj_wrap ? dy : 0);
            dy += std::max(0, obj_lines[k] - 1);
        }
        for (int k = 0; k < MaxObjectives; ++k) {
            const std::string p = "o" + std::to_string(k) + "_";
            const bool on = k < int(s.objectives.size());
            i64(p + "show", on);
            if (!on) { i64(p + "state", -1); continue; }
            const Objective& ob = s.objectives[size_t(k)];
            if (ob.counter) {   // state 3: the page draws icons and numbers in the row instead of a checkbox and words
                i64(p + "state", 3);
                i64(p + "civ", ob.civ);
                text(p + "c1", ob.min > 0 ? std::to_string(ob.have) + " / " + std::to_string(ob.min) : std::to_string(ob.have));
                text(p + "c2", std::to_string(ob.avail));
                text(p + "c3", std::to_string(ob.lost));
                text(p + "c1cap", ob.civ ? "RESCUED" : "DONE");
                text(p + "c2cap", ob.civ ? "WAITING" : "LEFT");
                text(p + "c3cap", ob.civ ? "KILLED" : "LOST");
            }
            if (ob.counter) { text(p + "text", ""); text(p + "state_text", ""); continue; }
            text(p + "text", s.objectives[size_t(k)].text);
            i64(p + "state", s.objectives[size_t(k)].state);
            text(p + "state_text", s.objectives[size_t(k)].state == 1 ? "COMPLETE" : s.objectives[size_t(k)].state == 2 ? "FAILED" : "IN PROGRESS");
        }
        {   // under the operation's name: the first objective with words (the counter row has none)
            std::string first;
            for (const Objective& ob : s.objectives) if (!ob.counter) { first = ob.text; break; }
            text("o0_line", first);
        }

        const Unit* d = Detail();
        i64("squad_count", s64(s.squad.size()));
        int alive = 0;
        for (const Unit& u : s.squad) alive += !u.dead;
        text("squad_title_count", std::to_string(alive) + " / " + std::to_string(s.squad.size()));
        for (int k = 0; k < MaxSquad; ++k) {
            const std::string p = "s" + std::to_string(k) + "_";
            const bool on = k < int(s.squad.size());
            i64(p + "show", on);
            i64(p + "map", on && !s.squad[size_t(on ? k : 0)].dead);
            if (!on) {   // the card's own gates shut too: a label gated on them would otherwise draw on the empty slot
                i64(p + "tag_show", 1);
                i64(p + "tag_color", -1);
                i64(p + "hp_state", -1);
                i64(p + "will_state", -1);
                i64(p + "sel", 0);
                i64(p + "dead", 0);
                i64(p + "done", 0);
                i64(p + "free", 0);
                i64(p + "cover", -1);
                continue;
            }
            const Unit& u = s.squad[size_t(k)];
            text(p + "name", u.name);
            text(p + "cls", ClassRank(u));
            text(p + "letter", u.cls.empty() ? "?" : u.cls.substr(0, 1));
            text(p + "emblem", u.emblem);
            text(p + "rank_img", u.cls == "VIP" ? "" : "file:img/rank_" + std::to_string(std::min(u.rank, 7)) + ".png");
            i64(p + "hp", std::max(0, u.hp));
            i64(p + "hp_max", u.hp_max);
            i64(p + "hp_state", u.dead ? 2 : u.hp * 3 <= u.hp_max ? 1 : 0);
            i64(p + "will", std::clamp(u.will, 0, std::max(0, u.will_max)));
            i64(p + "will_max", u.will_max);
            i64(p + "will_state", u.dead || u.will_max <= 0 ? -1 : u.will_state);   // the bar's gate: -1 none
            text(p + "hp_text", std::to_string(std::max(0, u.hp)) + "/" + std::to_string(u.hp_max));
            i64(p + "ap", u.dead ? 0 : u.actions);
            i64(p + "ap_max", 2);
            i64(p + "ammo", std::max(0, u.ammo));
            i64(p + "clip", u.clip);
            text(p + "item", u.item);
            text(p + "tag", u.tag);
            i64(p + "tag_show", !u.tag.empty());
            i64(p + "tag_color", u.tag_color);
            i64(p + "dead", u.dead);
            i64(p + "done", !u.dead && u.actions == 0 && u.extra == 0);   // nothing left this turn: the card dims
            i64(p + "free", !u.dead && u.actions == 0 ? std::min(u.extra, 2) : 0);   // out of action points with free actions left (Evac): hollow pips, a lighter dim
            i64(p + "sel", d && d->id == u.id);
            i64(p + "cover", u.dead ? -1 : u.cover);
        }
        if (d) {
            text("d_name", d->name);
            text("d_cls", ClassRank(*d));
            text("d_aim", std::to_string(d->aim));
            text("d_mob", std::to_string(d->mobility));
            text("d_will", std::to_string(d->will));
            text("d_def", std::to_string(d->defense));
            text("d_hp", std::to_string(std::max(0, d->hp)) + "/" + std::to_string(d->hp_max));
            text("d_will_full", std::to_string(d->will) + (d->will_max > 0 ? "/" + std::to_string(d->will_max) : ""));
            text("d_hack", std::to_string(d->hack));
            text("d_dodge", std::to_string(d->dodge));
            text("d_armor", std::to_string(d->armor));
            // STATS & GEAR's own health, shield, armor and Will, drawn (montotech, 1.1.8): past 11 health the pips are the small ones, 20
            // at most (the number beside them is the whole of it)
            text("d_shield", std::to_string(std::max(0, d->shield)));
            const int hcap = std::clamp(d->hp_max, 0, 20);
            i64("d_big", d->hp_max > 11);
            i64("d_hp_cap", hcap);
            i64("d_hp_n", std::clamp(d->hp, 0, hcap));
            i64("d_hp_state", d->hp * 3 <= d->hp_max ? 1 : 0);
            i64("d_sh_n", std::clamp(d->shield, 0, d->hp_max > 11 ? 20 : 15));
            i64("d_ar_n", std::clamp(d->armor, 0, 5));
            i64("d_will_n", std::clamp(d->will, 0, std::max(0, d->will_max)));
            i64("d_will_max", d->will_max);
            i64("d_will_state", d->dead || d->will_max <= 0 ? -1 : d->will_state);
            text("d_psi", std::to_string(d->psi));
            text("d_crit", std::to_string(d->crit));
            text("d_rank", d->cls == "VIP" ? "VIP" : RankName(d->rank));
            text("d_emblem", d->emblem);
            text("d_class", d->cls.empty() ? RankName(d->rank) : d->cls);
            text("d_rank_img", d->cls == "VIP" ? "" : "file:img/rank_" + std::to_string(std::min(d->rank, 7)) + ".png");
            text("d_weapon_dmg", d->weapon_damage.empty() ? "" : "DAMAGE " + d->weapon_damage);
            i64("d_cover", d->dead ? -1 : d->cover);
            text("d_cover_text", d->cover == 2 ? "FULL COVER" : d->cover == 1 ? "HALF COVER" : d->cover == 0 ? "NO COVER" : "");
            text("d_status", d->tag.empty() ? (d->concealed ? "CONCEALED" : "READY") : d->tag);
            i64("d_status_color", d->tag.empty() ? 0 : d->tag_color);
            for (int k = 0; k < 8; ++k) {
                const std::string p = "g" + std::to_string(k) + "_";
                const bool on = k < int(d->gear.size());
                i64(p + "show", on);
                text(p + "slot", on ? d->gear[size_t(k)].slot : "");
                text(p + "name", on ? d->gear[size_t(k)].name : "");
                text(p + "note", on ? d->gear[size_t(k)].note : "");
                text(p + "icon", on ? d->gear[size_t(k)].icon : "");
            }
            text("d_weapon", d->weapon.empty() ? "PRIMARY WEAPON" : d->weapon);
            i64("d_ammo", std::max(0, d->ammo));
            i64("d_clip", d->clip);
            text("d_state", d->dead ? "KILLED IN ACTION"
                            : std::string(d->actions == 1 ? "1 ACTION" : std::to_string(d->actions) + " ACTIONS") +
                                  (d->concealed ? "  -  CONCEALED" : ""));
            const std::string hint = steer_text.empty() ? std::string(d->id == s.active ? "SELECTED IN GAME" : "") : steer_text;
            text("d_hint", hint);
            // the room left of STATS & GEAR (386 px on the Thor's layout): a longer line goes to the smaller size
            i64("d_hint_small", TextPx(hint, 4) > 380);
        }
        i64("d_show", d != nullptr);
        i64("abil_count", s64(s.abilities.size()));
        // 8 tiles show; a longer row moves sideways (0.4.28): a swipe pages it 4 tiles, and the ability the game has picked (the
        // controller's cursor) is always brought into view, the row gliding there (montotech, 0.4.29). The module moves the row itself:
        // the runtime's drag cannot follow a pick along x, and a module cannot read where a finger dragged it.
        {
            constexpr int BarSlots = 8;
            const int na = int(std::min<size_t>(s.abilities.size(), MaxAbilities));
            int sel = -1;
            for (int k = 0; k < na; ++k) {
                const bool on = shot.mode && s.abilities[size_t(k)].bar == shot.bar;
                i64("a" + std::to_string(k) + "_sel", on);
                if (on) sel = k;
            }
            for (int k = na; k < MaxAbilities; ++k) i64("a" + std::to_string(k) + "_sel", 0);
            const s32 unit = s.in_mission ? LiveActive() : 0;
            const int maxf = std::max(0, na - BarSlots);
            if (unit != abil_unit) { abil_unit = unit; abil_first = 0; abil_prev_sel = -1; }
            abil_first = std::clamp(abil_first + abil_swipe * 4, 0, maxf);
            abil_swipe = 0;
            if (sel >= 0 && sel != abil_prev_sel) {   // the pick moved: keep it in view (a swipe away from it stays until it moves)
                if (sel < abil_first) abil_first = sel;
                else if (sel >= abil_first + BarSlots) abil_first = sel - BarSlots + 1;
            }
            abil_prev_sel = sel;
            abil_first = std::clamp(abil_first, 0, maxf);
            const auto tnow = std::chrono::steady_clock::now();
            const double dt = abil_last == std::chrono::steady_clock::time_point{} ? 0.0
                              : std::min(0.1, std::chrono::duration<double>(tnow - abil_last).count());
            abil_last = tnow;
            abil_pos += (abil_first - abil_pos) * (1.0 - std::exp(-dt * 14.0));   // eases in about 250 ms
            if (std::fabs(abil_first - abil_pos) < 0.004) abil_pos = abil_first;
            const double half_pad = std::max(0, BarSlots - na) / 2.0;
            i64("abil_x_d", std::llround((half_pad - abil_pos) * 132));   // make_package.py SLOTS
            i64("abil_x_t", std::llround((half_pad - abil_pos) * 128));
            i64("abil_lmore", abil_first > 0);
            i64("abil_rmore", abil_first < maxf);
        }
        // the shot details, while the ability menu is up (1) or aiming (2)
        i64("shot_mode", shot.mode);
        // which page parts show: the right column is the soldier (1) or the shot details (2); END TURN gives way to CANCEL
        // the soldier and the enemies stay under the shot panel while it slides in over them (montotech, 0.4.20), then give way
        const auto tnow = std::chrono::steady_clock::now();
        if (!shot.mode) shot_since = {};
        else if (shot_since == std::chrono::steady_clock::time_point{}) shot_since = tnow;
        const bool covered = shot.mode && tnow - shot_since >= std::chrono::milliseconds(300);
        i64("right_view", !s.in_mission ? 0 : covered ? 2 : d ? 1 : 0);
        shot_covered = covered;
        i64("shot_open", s.in_mission && shot.mode ? 1 : 0);   // the shot panel's slide-in group (make_package.py shot_panel)
        const Shot& vs = shot.mode ? shot : shot_last;   // what the panel shows, also while it slides out
        i64("shot_layout", vs.mode == 2 && (vs.hit_show || vs.crit_show) ? 2 : vs.mode ? 1 : 0);
        i64("shot_center_dmg", !vs.damage.empty() && vs.heal <= 0 && !(vs.mode == 2 && (vs.hit_show || vs.crit_show)));
        i64("et_show", s.in_mission && !shot.mode);
        i64("cancel_show", s.in_mission && shot.mode);
        text("shot_name", vs.name);
        i64("shot_name_small", g_font.Fits(vs.name, 6, ShotNameWidth, 1) ? 0 : g_font.Fits(vs.name, 5, ShotNameWidth, 1) ? 1 : 2);
        // the rounds the shot will take, as the game's ammo bar shows them while aiming (montotech, 0.4.12): the clip, the rounds left
        // after it in cyan, the ones it takes in gold
        {
            const Ability* ab = nullptr;
            for (const Ability& a : s.abilities) if (a.bar == vs.bar) ab = &a;
            const Unit* me = nullptr;
            for (const Unit& u : s.squad) if (u.id == s.active) me = &u;
            const bool on = vs.mode == 2 && ab && ab->ready && me && ab->ammo_cost > 0 && ab->ammo_item && ab->ammo_item == me->weapon_id
                            && me->clip > 0 && me->ammo >= 0;
            i64("shot_ammo_show", on);
            i64("shot_ammo", on ? std::min(me->ammo, me->clip) : 0);
            i64("shot_ammo_after", on ? std::max(0, std::min(me->ammo, me->clip) - ab->ammo_cost) : 0);
            i64("shot_clip", on ? me->clip : 0);
        }
        text("shot_help", vs.help);
        // over the hit and crit wings it has two lines at the usual size, else three a size down (montotech, 1.3.3: Justice, Whiplash)
        i64("shot_help_small", !g_font.Fits(vs.help, 4, ShotHelpWidth, 2));
        i64("shot_hit_show", vs.mode == 2 && vs.hit_show);
        text("shot_hit", vs.hit);
        i64("shot_dmg_show", !vs.damage.empty());
        text("shot_damage", vs.damage);
        i64("shot_crit_show", vs.mode == 2 && vs.crit_show);
        text("shot_crit", vs.crit);
        // an ability that cannot be used (Fire Weapon with no one to shoot: AA_NoTargets) says nothing about its cost: picked first,
        // the game shows no aim for it, but picked after another ability its targeting stays up (montotech, 1.0.0: ENDS TURN and the
        // rounds showed only that second way)
        const Ability* vab = nullptr;
        for (const Ability& a : s.abilities) if (a.bar == vs.bar) vab = &a;
        const bool vdead = vab && !vab->ready;
        text("shot_warn", vs.mode != 2 || vdead ? "" : vs.ends_turn && vs.reveals ? "ENDS TURN  -  REVEALS SQUAD" : vs.ends_turn ? "ENDS TURN"
                                                : vs.reveals ? "REVEALS SQUAD" : "");
        text("shot_hint", vs.mode == 2 ? "TAP THE ABILITY AGAIN TO USE IT" : vs.mode == 1 ? "TAP AN ABILITY TO AIM IT" : "");
        const auto rows = [&](const char* pfx, const std::vector<ShotRow>& r, int max) {
            for (int k = 0; k < max; ++k) {
                const std::string p = pfx + std::to_string(k) + "_";
                const bool on = vs.mode == 2 && k < int(r.size());
                i64(p + "show", on);
                text(p + "label", on ? r[size_t(k)].label : "");
                text(p + "value", on ? r[size_t(k)].value : "");
                i64(p + "tone", !on ? -1 : !r[size_t(k)].value.empty() && r[size_t(k)].value[0] == '-' ? 1 : 0);
            }
        };
        // the target row: heads in the game's order, centred (tg_dx moves the row by half a slot per missing head), the aimed one
        // in brackets; a head is gold once the game said that target is flanked from where the shooter stands
        {
            // a shot at a target, or anything else stepped through with L / R (a squadmate for Aid Protocol); not a grenade's area
            const int nt = vs.mode == 2 && (vs.hit_show || !vs.cycle.empty()) ? std::min<int>(int(vs.targets.size()), MaxTargets) : 0;
            i64("tg_count", nt);
            // more than eight slide: a swipe moves the row four heads, and the one aimed at always glides into view (as the ability row).
            // Only the heads in the window are shown, so nothing has to clip the row
            const int tmax = std::max(0, nt - TargetSlots);
            const s32 cur = nt && vs.current >= 0 && vs.current < nt ? vs.targets[size_t(vs.current)] : 0;
            const bool fresh = !nt || tg_unit != s.active || tg_bar != vs.bar;
            if (fresh) { tg_first = 0; tg_prev = 0; }
            tg_unit = nt ? s.active : 0;
            tg_bar = nt ? vs.bar : -1;
            tg_first = std::clamp(tg_first + tg_swipe * 4, 0, tmax);
            tg_swipe = 0;
            if (cur && cur != tg_prev) {   // the aim moved (a swipe away from it stays until it does)
                if (vs.current < tg_first) tg_first = vs.current;
                else if (vs.current >= tg_first + TargetSlots) tg_first = vs.current - TargetSlots + 1;
            }
            tg_prev = cur;
            tg_first = std::clamp(tg_first, 0, tmax);
            const auto now_t = std::chrono::steady_clock::now();
            const double tdt = tg_last == std::chrono::steady_clock::time_point{} ? 0.0 : std::min(0.1, std::chrono::duration<double>(now_t - tg_last).count());
            tg_last = now_t;
            tg_pos += (tg_first - tg_pos) * (1.0 - std::exp(-tdt * 14.0));   // eases in about 250 ms
            if (fresh || std::fabs(tg_first - tg_pos) < 0.004) tg_pos = tg_first;
            i64("tg_dx", nt <= TargetSlots ? (TargetSlots - nt) * 36 : -std::llround(tg_pos * 72));   // the page's 72 px slot
            i64("tg_lmore", tg_first > 0);
            i64("tg_rmore", tg_first < tmax);
            i64("tg_rail", tmax ? std::llround(tg_pos / tmax * 1000) : 0);   // the rail's thumb, in thousandths of its way
            for (int k = 0; k < MaxTargets; ++k) {
                const std::string p = "t" + std::to_string(k) + "_";
                const bool on = k < nt && k - tg_pos > -0.45 && k - tg_pos < TargetSlots - 0.55;
                i64(p + "show", on);
                i64(p + "sel", on && k == vs.current);
                if (!on) { i64(p + "flank", -1); continue; }
                const s32 tid = vs.targets[size_t(k)];
                std::string head;
                for (const Unit& u : s.enemies) if (u.id == tid) head = u.head;
                if (head.empty()) {
                    bool weapon = false;
                    for (const Ability& a : s.abilities) if (a.bar == vs.bar) weapon = a.tmpl != 0;   // offensive, with a weapon
                    head = TargetHead(tid, weapon && (vs.cycle.empty() || std::find(vs.cycle.begin(), vs.cycle.end(), tid) != vs.cycle.end()));
                }
                text(p + "head", head);
                // greyed like the game's row: in its row but not one this ability can take (a hack terminal for a shot)
                const bool takes = vs.cycle.empty() || std::find(vs.cycle.begin(), vs.cycle.end(), tid) != vs.cycle.end();
                // a squadmate (Aid Protocol, a medikit...): the shield with an X in cyan, as the game's own row shows them, and white
                // brackets when aimed (montotech, 0.4.25: was their class emblem)
                bool ally = false;
                for (const Unit& u : s.squad) if (u.id == tid) { ally = true; text(p + "head", "file:img/head_ally.png"); }
                // the colour the top screen shows; where it could not be read, our own: the Lost green (the game never shows them flanked), else
                // whether this one is flanked
                const int seen = size_t(k) < vs.colors.size() ? vs.colors[size_t(k)] : -1;
                i64(p + "flank", !takes ? 2 : ally ? 3 : seen >= 0 ? seen : head == "file:img/head_lost.png" ? 4 : Flanked(tid) == 1 ? 1 : 0);
                if (ally && k == vs.current) i64(p + "sel", 2);
            }
        }
        // the aimed enemy: its name and health, the health it would lose to the shot's damage marked (grey what the least damage
        // takes, gold what the most could take on top) (montotech, 0.4.19). As the game's own unit flag counts it (montotech, 1.1.4: KILL showed
        // on a shielded Shieldbearer the top screen had losing 1 at most) (UIUnitFlagManager.SetAbilityDamagePreview, its max damage):
        // the shield takes the damage first, up to its points (the flag's m_ShieldPointsPreview, read live: 3 of 3 for 4-6); the
        // health what is left, less armor - pierce (the armor as it is: a shred lands after the hit). The same for the least damage.
        {
            // Any ability with a target, not only a shot (montotech, 1.3.0): Combat Protocol's enemy, the squadmate a GREMLIN heals. With
            // no hit chance the target is one the ability steps through (its cycle: a grenade has none), and the soldier's own unit
            // (Overwatch and the like list it) only when the ability heals
            const Unit* foe = nullptr;
            bool ally = false;
            if (vs.mode == 2 && (vs.hit_show || !vs.cycle.empty()) && vs.current >= 0 && vs.current < int(vs.targets.size())) {
                const s32 tid = vs.targets[size_t(vs.current)];
                for (const Unit& u : s.enemies) if (u.id == tid) foe = &u;
                for (const Unit& u : s.squad)
                    if (!foe && u.id == tid && (tid != s.active || vs.heal > 0)) { foe = &u; ally = true; }
            }
            int dlo = 0, dhi = 0;
            {
                std::vector<int> nums;
                int cur = -1;
                for (char c : vs.damage + " ") {
                    if (c >= '0' && c <= '9') cur = (cur < 0 ? 0 : cur * 10) + (c - '0');
                    else if (cur >= 0) { nums.push_back(cur); cur = -1; }
                }
                if (!nums.empty()) { dlo = nums[0]; dhi = nums.size() > 1 ? nums[1] : nums[0]; }
                if (ally) dlo = dhi = 0;
            }
            const bool on = foe && foe->hp_max > 0;
            const int hp = on ? std::max(0, foe->hp) : 0, mx = on ? std::min(foe->hp_max, 30) : 0;
            i64("tgt_show", on);
            i64("tgt_big", on && foe->hp_max > 12);
            text("tgt_name", on ? foe->name : "");
            // its shield over the health and its armor after it, as its ENEMIES row; the armor the shot would shred in grey at the
            // armor's end, as the health it would take (montotech, 1.1.0; the shield's count is its bar's segments: SHIELD n ran into a long name)
            const int arm = on ? std::clamp(foe->armor, 0, 6) : 0, shr = std::clamp(vs.shred, 0, arm);
            text("tgt_hp_text", !on ? "" : (foe->armor > 0 ? "ARMOR " + std::to_string(foe->armor) + "   " : std::string()) + "HP " +
                                                std::to_string(hp) + "/" + std::to_string(foe->hp_max));
            i64("tgt_ar", arm);
            i64("tgt_ar_left", arm - shr);
            // armor the ability ignores (its pierce): a dark line through the gold hexagons, as the game's (montotech, 1.3.0; read live:
            // Combat Protocol's GREMLIN damage has Pierce 1000)
            i64("tgt_ar_pierced", on && !ally && dhi > 0 ? std::min(arm - shr, vs.pierce) : 0);
            const int mit = on ? std::max(0, foe->armor - vs.pierce) : 0, shown_sh = on ? std::max(0, foe->shield) : 0;
            const int shd = vs.past_shield ? 0 : shown_sh;   // the shield in the way
            const auto [slo, hlo] = Loss(dlo, shd, mit);   // the shield and the health the least damage takes
            const auto [shi, hhi] = Loss(dhi, shd, mit);   // and the most
            const int shcap = mx > 12 ? 20 : 12, shn = std::min(shown_sh, shcap);
            // the shield the same way as the health: grey under all of it, gold what the least damage leaves, orange what the most does
            i64("tgt_sh", shn);
            i64("tgt_sh_lo", std::min(shown_sh - slo, shcap));
            i64("tgt_sh_hi", std::min(shown_sh - shi, shcap));
            i64("tgt_hp", std::min(hp, mx));
            i64("tgt_hp_max", mx);
            i64("tgt_hp_lo", std::min(std::max(0, hp - hlo), mx));   // left after the least damage
            i64("tgt_hp_hi", std::min(std::max(0, hp - hhi), mx));   // left after the most
            const std::string kill = !on || hhi <= 0 ? "" : hlo >= hp ? "KILL" : hhi >= hp ? "POSSIBLE KILL" : "";
            const std::string sh = on && shr > 0 ? "SHRED " + std::to_string(shr) : "";
            text("tgt_note", sh + (!sh.empty() && !kill.empty() ? "  -  " : "") + kill);
            i64("tgt_note_lethal", on && hlo > 0 && hlo >= hp);
            // a squadmate: its health in green, what the ability gives back in cyan after it; and for any target without a hit chance
            // three facts under the help text: what it is, its cover, its defense (an enemy), or how it is doing (a squadmate)
            const int gain = on && ally ? std::clamp(vs.heal, 0, std::max(0, foe->hp_max - hp)) : 0;
            i64("tgt_foe", on && !ally);
            i64("tgt_ally", on && ally);
            i64("tgt_hp_heal", std::min(hp + gain, mx));
            text("tgt_gain", !on || !ally || vs.heal <= 0 ? "" : gain > 0 ? "+" + std::to_string(gain) + " HP" : "FULL HEALTH");
            i64("shot_heal_show", on && ally && vs.heal > 0);
            text("shot_heal", std::to_string(vs.heal));
            const bool plain = on && !vs.hit_show;
            i64("tgt_plain", plain);
            i64("tgt_wings", on && !plain);
            if (plain) {
                const char* cover = foe->cover == 2 ? "FULL" : foe->cover == 1 ? "HALF" : foe->cover == 0 ? "NONE" : "-";
                text("tgt_f0_cap", ally ? "STATUS" : "TYPE");
                text("tgt_f0", ally ? (foe->tag.empty() ? "READY" : foe->tag) : Robotic(Current(foe->id)) ? "ROBOTIC" : "ORGANIC");
                text("tgt_f1", cover);
                text("tgt_f2", std::to_string(foe->defense));
            }
        }
        rows("h", vs.hit_rows, 6);
        rows("c", vs.crit_rows, 3);
        const bool pressing = st.active && st.phase == 1;
        i64("et_armed", et_armed > 0 && s.in_mission && !shot.mode);
        for (const char* b : {"R", "L", "ZR", "DRight", "DLeft", "A", "B", "Minus", "R3"})
            i64(std::string("want_") + b, pressing && st.button && std::strcmp(st.button, b) == 0);
        i64("steer_active", st.active);
        for (int k = 0; k < MaxAbilities; ++k) {
            const std::string p = "a" + std::to_string(k) + "_";
            const bool on = s.in_mission && k < int(s.abilities.size());   // nothing of the bar while a mission loads (0.4.13)
            i64(p + "show", on);
            if (!on) {
                i64(p + "ready", -1);
                i64(p + "cd_show", 0);
                i64(p + "key_show", 0);
                continue;
            }
            const Ability& a = s.abilities[size_t(k)];
            text(p + "name", a.name);
            const bool fits = g_font.Fits(a.name, 4, AbilityNameWidth, 2);
            i64(p + "small", !fits);   // the name at the smaller size: no word breaks
            i64(p + "big", fits);      // its own bind: 0 until published, so no name shows before the first values (montotech, 1.3.2)
            text(p + "icon", a.icon);
            i64(p + "ready", a.ready);
            i64(p + "tint", a.ready ? a.tint : 0);   // greyed out when it cannot be used, else the game's colour for it
            i64(p + "cd", a.cooldown);
            i64(p + "cd_show", a.cooldown > 0);
            text(p + "cd_text", std::to_string(a.cooldown));
            text(p + "key", a.hotkey);
            i64(p + "key_show", a.hotkey.empty() ? 0 : a.hotkey == "Y" ? 2 : 1);   // 1: X, 2: Y (the page draws each letter as an image)
            // the charges left (x1); an ability that cannot be used now is greyed out on the page (a{i}_ready 0), no word (montotech, 0.4.11)
            text(p + "note", a.cooldown > 0 ? "" : a.charges > 0 ? "x" + std::to_string(a.charges) : "");
        }
        i64("enemy_count", s64(s.enemies.size()));
        // the tactical page's enemies list is up (its scroll region takes drags only then; montotech, 1.0.5: every enemy, scrolled)
        i64("enemy_list", s.in_mission && !s.enemies.empty() && !shot_covered);
        i64("enemies_dead", s.enemies_dead);
        i64("enemies_unseen", s.enemies_unseen);
        text("enemy_title_count", std::to_string(std::max(s.enemies_seen, int(s.enemies.size()))) + " IN SIGHT");
        text("enemy_summary", s.enemies.empty() ? (s.enemies_unseen ? "NO CONTACT  -  ENEMIES REMAIN" : "NO CONTACT")
                              : std::string(s.enemies_unseen ? "+ MORE NOT YET SIGHTED" : "") +
                                    (s.enemies_dead ? std::string(s.enemies_unseen ? "  -  " : "") + std::to_string(s.enemies_dead) + " KILLED" : ""));
        for (int k = 0; k < MaxEnemies; ++k) {
            const std::string p = "e" + std::to_string(k) + "_";
            // only in a mission: while a save loads the enemies are read before the page is up, and the rows' names and squares, whose
            // one need_bind is taken (e{k}_tag, e{k}_out), drew behind AWAITING DEPLOYMENT (montotech, 1.2.0)
            const bool on = s.in_mission && k < int(s.enemies.size());
            i64(p + "show", on && !shot_covered);   // the tactical page: the shot panel takes the enemies' place while aiming
            i64(p + "lost", on && s.enemies[size_t(k)].lost);                    // the objective page's contacts: a green square
            i64(p + "lostsq", on && !shot_covered && s.enemies[size_t(k)].lost);   // the tactical page's: off with the row
            i64(p + "seen", on);                 // the objective page's contact list: always
            if (!on) { i64(p + "out", 0); i64(p + "tag", 0); continue; }
            const Unit& u = s.enemies[size_t(k)];
            text(p + "name", u.name);
            // out of reach: none of the selected soldier's abilities can take it (only once the bar was read, with abilities on it)
            const bool out = s.reach_known && !s.abilities.empty() && std::find(s.reach.begin(), s.reach.end(), u.id) == s.reach.end();
            i64(p + "out", out);
            i64(p + "tag", out && !shot_covered ? (u.chosen ? 2 : 1) : 0);   // its NO TARGET word: where, if shown
            // the row's pips (make_package.py enemies()), as the game's own bar (montotech, 1.0.7-1.0.8, read live 2026-12-25): health,
            // its armor after it in gold hexagons (ArmorMitigation: a derelict MEC's 2, no ShieldHP), and its shield (ShieldHP, an
            // Energy Shield) as a thin orange bar over the health. Health and armor in one row while they fit 10 slots; else health in
            // two half-height rows (10 slots a row, or 15 past that) with the armor as tall hexagons packed right after the first row
            // (13 px each: the slots they take come off that row; the health split evenly). Health is capped at 30, armor at 6, shield at a row's slots.
            const int emx = std::min(u.hp_max, 30), ehp = std::min(std::max(u.hp, 0), emx);
            const int arm = std::clamp(u.armor, 0, 6);
            const auto [size, amx, bmx] = RowPips(emx, arm);
            i64(p + "hp", ehp);
            i64(p + "hp_max", emx);
            i64(p + "hp_size", size);
            i64(p + "hp_a", std::min(ehp, amx));
            i64(p + "hp_a_max", amx);
            i64(p + "hp_b", std::clamp(ehp - amx, 0, bmx));
            i64(p + "hp_b_max", bmx);
            i64(p + "ar", arm);
            i64(p + "ar_x", amx);
            i64(p + "sh", std::clamp(u.shield, 0, size == 2 ? 15 : 10));
            text(p + "head", u.head);
            i64(p + "chosen", u.chosen);
        }
        PublishChosen(s);
        PublishMap();
        text("hud_diag", hud_diag);
        // the HUD page: each switch's state, and what the two preset buttons store
        for (int g = 0; g < NumGroups; ++g) i64(std::string("hide_") + Groups[g].flag, hide[g]);
        for (int k = 0; k < 2; ++k) {   // the mission's HUD page (hud_*, preset_*) and the Avenger's (hqhud_*, hqpreset_*)
            const HudSet& st = sets[k];
            const int n = SetFirst[k + 1] - SetFirst[k];
            const std::string pre = SetPub[k], pp = SetPresetPub[k];
            const s64 all = SetAll(k);
            i64(pre + "hidden", st.hidden);
            i64(pre + "all_hidden", st.hidden == n);
            text(pre + "hidden_text", st.hidden == n ? "ALL HIDDEN" : st.hidden == 0 ? "ALL SHOWN"
                                                     : std::to_string(st.hidden) + " OF " + std::to_string(n) + " HIDDEN");
            const int now = st.mask == all ? 1 : st.mask == Minimal[k] ? 2 : st.mask == 0 ? 3 : 0;
            i64(pre + "preset_now", now);   // 1 immersive, 2 minimal, 3 vanilla, 0 a mix of the player's own
            text(pre + "short", now == 1 ? "IMMERSIVE" : now == 2 ? "MINIMAL" : std::to_string(st.hidden) + " HIDDEN");
            i64(pp + "immersive", st.switches | (all << 20));
            i64(pp + "recommended", st.switches | (Minimal[k] << 20));
            i64(pp + "vanilla", st.switches);
        }
        PublishAvenger();
        text("xcom.diag", diag);
    }

    // The Avenger page (strategy): on the tactical page, shown while "avenger" is 1 (outside a mission, the HQ read)
    void PublishAvenger() {
        auto i64 = [this](const std::string& n, s64 v) { host->publish_i64(host->userdata, n.c_str(), v); };
        auto text = [this](const std::string& n, const std::string& v) { host->publish_text(host->userdata, n.c_str(), v.c_str()); };
        const Strat& q = shown.hq;
        const bool on = !shown.in_mission && q.ok && last_result == 0;   // not while the mission's result card is up
        i64("avenger", on);
        const int mres = shown.in_mission ? 0 : last_result;
        i64("mission_result", mres);
        // the card outside a mission and off the Avenger: 0 AWAITING DEPLOYMENT, 1 MISSION COMPLETE, 2 MISSION FAILED (-1 none)
        i64("standby", shown.in_mission || on ? -1 : mres);
        text("result_op", mres ? (last_op.empty() ? std::string("TACTICAL MISSION") : last_op) : std::string());
        if (!on) return;
        auto days = [](int h) -> std::string {
            if (h < 0) return "PAUSED";
            if (h < 24) return std::to_string(std::max(1, h)) + (h == 1 ? " HOUR" : " HOURS");
            const int d = (h + 23) / 24;
            return std::to_string(d) + (d == 1 ? " DAY" : " DAYS");
        };
        text("hq_date", q.date);
        text("hq_time", q.time);
        // the Avenger's objectives, as its list on the top screen: a heading line, the steps under it with a checkbox (montotech, 0.4.12)
        {
            const auto& ob = shown.hq_objectives;
            i64("hq_ob_count", s64(ob.size()));
            i64("hq_ob_pad", s64(MaxHqObjectives - std::min(ob.size(), MaxHqObjectives)));   // rows missing: centred in the panel
            for (size_t k = 0; k < MaxHqObjectives; ++k) {
                const std::string p = "hq_ob" + std::to_string(k) + "_";
                const bool here = k < ob.size();
                i64(p + "show", here);
                i64(p + "kind", !here ? -1 : ob[k].header ? 0 : 1);   // 0 heading, 1 a step with a checkbox
                i64(p + "state", here ? ob[k].state : -1);
                i64(p + "step", here && !ob[k].header ? ob[k].state : -1);   // a step's state alone (the pages' gates take one bind)
                text(p + "text", here ? ob[k].text : "");
            }
        }
        // the clock's characters apart, for the package's fixed slots ("3:28 PM" -> "", "3", "2", "8", "PM"; montotech, 0.4.12)
        {
            const size_t colon = q.time.find(':'), sp = q.time.find(' ');
            const bool ok = colon != std::string::npos && colon >= 1 && colon <= 2 && sp == colon + 3;
            const std::string h = ok ? q.time.substr(0, colon) : "";
            i64("hq_t_on", ok);
            text("hq_t_h1", h.size() == 2 ? h.substr(0, 1) : "");
            text("hq_t_h2", ok ? h.substr(h.size() - 1) : "");
            text("hq_t_m1", ok ? q.time.substr(colon + 1, 1) : "");
            text("hq_t_m2", ok ? q.time.substr(colon + 2, 1) : "");
            text("hq_t_ap", ok ? q.time.substr(sp + 1) : "");
        }
        text("hq_clock", q.time + "  -  " + q.date);
        text("hq_sci_line", std::to_string(q.scientists) + (q.scientists == 1 ? " SCIENTIST" : " SCIENTISTS"));
        text("hq_eng_line", std::to_string(q.engineers) + (q.engineers == 1 ? " ENGINEER" : " ENGINEERS"));
        // the game's resource bar, in its order (UIAvengerHUD: POWER, ENG, SCI, ALLOYS, ELERIUM, [CORES], INTEL, SUPPLIES, INCOME),
        // tone 0 plain, 1 green, 2 red as the game colours them
        struct Res { const char* cap; std::string val; int tone; };
        std::vector<Res> bar = {{"POWER", std::to_string(q.power_used) + "/" + std::to_string(q.power_made), q.power_used <= q.power_made ? 1 : 2},
                                {"ENG", std::to_string(q.engineers), 0}, {"SCI", std::to_string(q.scientists), 0},
                                {"ALLOYS", std::to_string(q.alloys), q.alloys ? 0 : 2}, {"ELERIUM", std::to_string(q.elerium), q.elerium ? 0 : 2}};
        if (q.cores) bar.push_back({"CORES", std::to_string(q.cores), 0});
        bar.push_back({"INTEL", std::to_string(q.intel), 0});
        bar.push_back({"SUPPLIES", "$" + std::to_string(q.supplies), q.supplies ? 1 : 2});
        bar.push_back({"INCOME", "+$" + std::to_string(q.income), 1});   // without the game's parentheses (montotech)
        for (int k = 0; k < 9; ++k) {
            const std::string p = "res" + std::to_string(k) + "_";
            const bool here = k < int(bar.size());
            i64(p + "tone", here ? bar[size_t(k)].tone : -1);
            // the page has one full-width strip per count (8, or 9 with CORES): only the one that fits shows
            for (const int n : {8, 9})
                i64("rs" + std::to_string(n) + "_" + std::to_string(k) + "_tone", here && int(bar.size()) == n ? bar[size_t(k)].tone : -1);
            text(p + "cap", here ? bar[size_t(k)].cap : "");
            text(p + "val", here ? bar[size_t(k)].val : "");
        }
        i64("res_dx", (9 - s64(bar.size())) * ResSlotHalf);   // the strip centred
        text("hq_res_line", q.research.kind.empty() ? "NO RESEARCH UNDER WAY" : "TECH: " + q.research.name);
        text("hq_supplies", std::to_string(q.supplies));
        text("hq_intel", std::to_string(q.intel));
        text("hq_alloys", std::to_string(q.alloys));
        text("hq_elerium", std::to_string(q.elerium));
        text("hq_engineers", std::to_string(q.engineers));
        text("hq_scientists", std::to_string(q.scientists));
        const bool res = !q.research.kind.empty();
        i64("hq_res_show", res);
        text("hq_res_name", res ? q.research.name : "NO RESEARCH UNDER WAY");
        const bool res_paused = res && q.research.hours < 0;
        text("hq_res_time", res && !res_paused ? days(q.research.hours) : "");
        text("hq_res_paused", res_paused ? "PAUSED" : "");
        for (int k = 0; k < MaxProjects; ++k) {
            const std::string p = "hp" + std::to_string(k) + "_";
            const bool here = k < int(q.projects.size());
            i64(p + "show", here);
            if (!here) continue;
            const Proj& j = q.projects[size_t(k)];
            text(p + "kind", j.kind);
            text(p + "name", j.name);
            text(p + "time", days(j.hours));
        }
        i64("hq_proj_count", s64(q.projects.size()));
        text("hq_proj_more", q.projects.size() > 4 ? "+" + std::to_string(q.projects.size() - 4) + " MORE" : "");   // the page has room for 4
        i64("hq_doom", q.doom);
        i64("hq_doom_seen", q.doom_seen);
        i64("hq_doom_max", q.doom_max);
        text("hq_doom_text", std::to_string(q.doom) + " / " + std::to_string(q.doom_max));
        // the armory's order (montotech, 1.0.5): @flag:roster_sort = 2 x chip + 1 when turned (a second tap on the lit chip). Every chip
        // starts down (its triangle pointing down), a second tap turns it up:
        //   default  down: the game's crew order; up: that backwards
        //   rank     down: highest first; up: lowest first
        //   class    down: A-Z, read down the list (montotech, 1.0.6); up: Z-A (the highest rank first within a class either way)
        //   status   down: the longest away first (no end given, then the most days left, ready last); up: ready first
        const s64 flagv = host->get_i64 ? std::clamp<s64>(host->get_i64(host->userdata, "@flag:roster_sort", 0), 0, 7) : 0;
        const s64 sort = flagv / 2;
        const bool down = flagv % 2 == 0;
        for (int k = 0; k < 4; ++k) {
            i64("r_sort_" + std::to_string(k), sort == k ? (down ? 1 : 2) : 0);
            i64("r_sort_arrow_" + std::to_string(k), sort == k ? (down ? 2 : 1) : 0);
        }
        std::vector<const Crew*> order;
        for (const Crew& m : q.roster) order.push_back(&m);
        const auto back = [](const Crew* m) { return m->tone == 0 ? 0 : m->hours > 0 ? m->hours : 1 << 30; };
        if (sort == 0 && !down) std::reverse(order.begin(), order.end());
        if (sort == 1)
            std::stable_sort(order.begin(), order.end(), [&](const Crew* a, const Crew* b) { return down ? a->rank > b->rank : a->rank < b->rank; });
        if (sort == 2)
            std::stable_sort(order.begin(), order.end(), [&](const Crew* a, const Crew* b) {
                return a->cls != b->cls ? (down ? a->cls < b->cls : a->cls > b->cls) : a->rank > b->rank;
            });
        if (sort == 3)
            std::stable_sort(order.begin(), order.end(), [&](const Crew* a, const Crew* b) { return down ? back(a) > back(b) : back(a) < back(b); });
        for (int k = 0; k < MaxRoster; ++k) {
            const std::string p = "r" + std::to_string(k) + "_";
            const bool here = k < int(order.size());
            i64(p + "show", here);
            if (!here) { i64(p + "tone", -1); continue; }
            const Crew& m = *order[size_t(k)];
            text(p + "name", m.name);
            text(p + "cls", m.cls);
            text(p + "status", m.status);
            i64(p + "tone", m.tone);
            static const char* tone[] = {"{c:#FF5CD16C}", "{c:#FFF3C24F}", "{c:#FFE0393F}", "{c:#FF7A9CA3}"};   // ready, busy, hurt, away
            text(p + "line", m.cls + "  " + tone[std::clamp(m.tone, 0, 3)] + m.status + "{/c}");
            text(p + "rankname", RankName(m.rank));
            text(p + "rank", "file:img/rank_" + std::to_string(std::min(m.rank, 7)) + ".png");
            text(p + "emblem", m.emblem);
        }
        i64("r_count", s64(q.roster.size()));   // the roster lists' scroll height
        int ready = 0;
        for (const Crew& m : q.roster) ready += m.tone == 0;
        text("hq_roster_count", std::to_string(ready) + " READY  -  " + std::to_string(q.roster.size()) + " SOLDIERS");
        for (int k = 0; k < MaxDark; ++k) {
            const std::string p = "hd" + std::to_string(k) + "_";
            const bool here = k < int(q.dark.size());
            i64(p + "show", here);
            if (!here) continue;
            text(p + "name", q.dark[size_t(k)].name);
            text(p + "time", q.dark[size_t(k)].hours < 0 ? "" : days(q.dark[size_t(k)].hours));
        }
        i64("hq_dark_count", s64(q.dark.size()));
        static const char* influence[] = {"MINIMAL", "RESPECTED", "INFLUENTIAL"};
        std::string fl;
        for (const auto& [n, i] : q.factions) fl += (fl.empty() ? "" : "     ") + n + " - " + influence[std::clamp(i, 0, 2)];
        if (fl.empty()) fl = "NO FACTIONS MET YET";
        text("hq_factions", fl);
        i64("hq_factions_w", TextPx(fl, 4) + 24);   // the bottom bar's two lines scroll sideways by finger (make_package.py clock_bar; montotech, 1.3.8)
        std::string cl;
        for (const auto& [n, k] : q.chosen) cl += (cl.empty() ? "" : "     ") + n + " - KNOWLEDGE " + std::to_string(k);
        if (cl.empty()) cl = "NONE ENCOUNTERED YET";
        text("hq_chosen", cl);
        i64("hq_chosen_w", TextPx(cl, 4) + 24);

        // the research page: the labs' projects, the research done
        {
            int n = 0;
            for (const Proj& j : q.projects) {
                if (j.kind != "PROVING GROUND" && j.kind != "SHADOW CHAMBER") continue;
                if (n >= 4) break;
                const std::string p = "rl" + std::to_string(n++) + "_";
                text(p + "kind", j.kind);
                text(p + "name", j.name);
                text(p + "time", days(j.hours));
            }
            i64("rl_count", n);
            for (int k = 0; k < 4; ++k) i64("rl" + std::to_string(k) + "_show", k < n);
            for (int k = 0; k < 8; ++k) {
                const bool here = k < int(q.techs_done.size());
                i64("rd" + std::to_string(k) + "_show", here);
                text("rd" + std::to_string(k) + "_name", here ? q.techs_done[size_t(k)] : "");
            }
            text("rd_count", std::to_string(q.techs_count) + " COMPLETED");
            i64("rd_any", q.techs_count > 0);
        }
        // the engineering page: facilities with their staff and power, what is being built
        {
            for (int k = 0; k < 16; ++k) {
                const std::string p = "fa" + std::to_string(k) + "_";
                const bool here = k < int(q.facilities.size());
                i64(p + "show", here);
                if (!here) continue;
                const Fac& f = q.facilities[size_t(k)];
                text(p + "name", f.name);
                text(p + "staff", f.slots ? "STAFF " + std::to_string(f.staff) + "/" + std::to_string(f.slots) : "");
                text(p + "power", f.power > 0 ? "+" + std::to_string(f.power) + " POWER" : f.power < 0 ? std::to_string(f.power) + " POWER" : "");
                i64(p + "makes", f.power > 0);
            }
            int n = 0;
            for (const Proj& j : q.projects) {
                if (j.kind != "CONSTRUCTION" && j.kind != "UPGRADE" && j.kind != "EXCAVATION") continue;
                if (n >= 4) break;
                const std::string p = "eb" + std::to_string(n++) + "_";
                text(p + "kind", j.kind);
                text(p + "name", j.name);
                text(p + "time", days(j.hours));
            }
            i64("eb_count", n);
            for (int k = 0; k < 4; ++k) i64("eb" + std::to_string(k) + "_show", k < n);
            text("hq_power", std::to_string(q.power_used) + " / " + std::to_string(q.power_made) + " POWER");
            i64("hq_power_low", q.power_used > q.power_made);
        }
        // XCOM 2's Command page: the command room's Objectives and Avenger Report (montotech, 2026-12-16)
        {
            for (int k = 0; k < 3; ++k) {
                const std::string p = "cg" + std::to_string(k) + "_";
                const bool here = k < int(q.goals.size());
                i64(p + "show", here);
                const Goal* g = here ? &q.goals[size_t(k)] : nullptr;
                text(p + "title", g ? g->title : "");
                text(p + "desc", g ? g->desc : "");
                for (int j = 0; j < 3; ++j) {
                    const bool sub = g && j < int(g->subs.size());
                    const std::string sp = p + "s" + std::to_string(j) + "_";
                    i64(sp + "show", sub);
                    text(sp + "title", sub ? g->subs[size_t(j)].first : "");
                    text(sp + "desc", sub ? g->subs[size_t(j)].second : "");
                }
            }
            i64("cg_count", s64(q.goals.size()));
            std::vector<const Fac*> by_name;   // the report opens sorted by NAME, A to Z
            for (const Fac& f : q.facilities) by_name.push_back(&f);
            std::stable_sort(by_name.begin(), by_name.end(), [](const Fac* a, const Fac* b) { return a->name < b->name; });
            for (int k = 0; k < 20; ++k) {
                const std::string p = "rp" + std::to_string(k) + "_";
                const bool here = k < int(by_name.size());
                i64(p + "show", here);
                if (!here) continue;
                const Fac& f = *by_name[size_t(k)];
                text(p + "name", f.name);
                text(p + "staff", f.staff_text);
                const std::string pw = f.power > 0 ? "+" + std::to_string(f.power) : std::to_string(f.power);
                text(p + "pow_make", f.power > 0 ? pw : "");   // two binds, green and grey, so the row needs no second gate
                text(p + "pow_use", f.power > 0 ? "" : pw);
                text(p + "built", f.built);
                text(p + "status", f.status);
                // the row's second line: who staffs it (gold) and what it is doing (pale), as the report's STAFF and STATUS columns
                std::string det = f.staff_text.empty() ? "" : "{c:#FFF3C24F}" + f.staff_text + "{/c}";
                if (!f.status.empty()) det += (det.empty() ? "" : "   ") + std::string("{c:#FF9ACBCB}") + f.status + "{/c}";
                text(p + "detail", det);
            }
            i64("rp_count", s64(q.facilities.size()));
        }
        // the Geoscape page: missions on offer, contact
        {
            for (int k = 0; k < 6; ++k) {
                const std::string p = "ms" + std::to_string(k) + "_";
                const bool here = k < int(q.missions.size());
                i64(p + "show", here);
                if (!here) continue;
                const Site& m = q.missions[size_t(k)];
                text(p + "kind", m.kind);
                text(p + "name", m.name.empty() ? m.kind : m.name);
                text(p + "region", m.region);
                text(p + "icon", m.icon);
                text(p + "time", m.hours < 0 ? "" : days(m.hours));
            }
            i64("ms_count", s64(q.missions.size()));
            text("hq_contacts", std::to_string(q.contacts) + (q.contacts == 1 ? " REGION" : " REGIONS") + " IN CONTACT");
            text("hq_income", "+$" + std::to_string(q.income) + " A MONTH");
        }
        // the command page: factions, the Chosen, covert actions
        {
            for (int k = 0; k < 3; ++k) {
                const bool f = k < int(q.factions.size()), c = k < int(q.chosen.size());
                const std::string pf = "cf" + std::to_string(k) + "_", pc = "ch" + std::to_string(k) + "_";
                i64(pf + "show", f);
                text(pf + "name", f ? q.factions[size_t(k)].first : "");
                text(pf + "infl", f ? influence[std::clamp(q.factions[size_t(k)].second, 0, 2)] : "");
                i64(pc + "show", c);
                text(pc + "name", c ? q.chosen[size_t(k)].first : "");
                text(pc + "know", c ? "KNOWLEDGE " + std::to_string(q.chosen[size_t(k)].second) : "");
                text(pf + "orders", f && size_t(k) < q.faction_orders.size() ? q.faction_orders[size_t(k)] : "");
                text(pc + "strong", c && size_t(k) < q.chosen_strong.size() ? q.chosen_strong[size_t(k)] : "");
                text(pc + "weak", c && size_t(k) < q.chosen_weak.size() ? q.chosen_weak[size_t(k)] : "");
                text(pc + "info", c && size_t(k) < q.chosen_info.size() ? q.chosen_info[size_t(k)] : "");
            }
            i64("cf_count", s64(q.factions.size()));
            i64("ch_count", s64(q.chosen.size()));
            for (int k = 0; k < 6; ++k) {
                const std::string p = "co" + std::to_string(k) + "_";
                const bool here = k < int(q.covert.size());
                i64(p + "show", here);
                if (!here) continue;
                text(p + "kind", q.covert[size_t(k)].kind);
                text(p + "name", q.covert[size_t(k)].name);
                text(p + "time", q.covert[size_t(k)].hours < 0 ? "" : days(q.covert[size_t(k)].hours));
            }
            i64("co_count", s64(q.covert.size()));
            i64("cv_show", q.cv_on);
            i64("co_any", s64(q.covert.size()) + q.cv_on);
            text("cv_name", q.cv_name);
            text("cv_time", q.cv_on ? days(q.cv_hours) : "");
            text("cv_staff", q.cv_staff.empty() ? "NONE ASSIGNED" : q.cv_staff);
            text("cv_reward", q.cv_reward.empty() ? "-" : q.cv_reward);
            text("cv_risks", q.cv_risks.empty() ? "NONE" : q.cv_risks);
        }
    }

    // The objective page's map: the squad, the sighted enemies and the objective markers, turned to the overhead camera's heading
    // (up on the board is the way the camera looks; UE: yaw 0 looks along +x, +y is to the right) and fitted to the board
    void PublishMap() {
        auto i64 = [this](const std::string& n, s64 v) { host->publish_i64(host->userdata, n.c_str(), v); };
        const State& s = shown;
        const double a = s.yaw * 3.14159265358979 / 180.0, ca = std::cos(a), sa = std::sin(a);
        const auto turn = [&](double x, double y) { return std::pair<double, double>{-x * sa + y * ca, -(x * ca + y * sa)}; };
        double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
        const auto fit = [&](double x, double y) {
            const auto [u, v] = turn(x, y);
            x0 = std::min(x0, u); x1 = std::max(x1, u); y0 = std::min(y0, v); y1 = std::max(y1, v);
        };
        for (const Unit& u : s.squad) if (!u.dead) fit(u.tx, u.ty);
        for (const Unit& u : s.enemies) fit(u.tx, u.ty);
        for (const auto& [x, y] : s.marks) fit(x, y);
        if (x1 < x0) { x0 = y0 = 0; x1 = y1 = 1; }
        const double span = std::max({16.0, x1 - x0, y1 - y0});
        const double sc = (MapSpan - 2.0 * MapPad) / span, cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
        const auto put = [&](const std::string& p, bool on, double x, double y) {
            i64(p + "show", on);
            if (!on) return;
            const auto [u, v] = turn(x, y);
            i64(p + "x", s64(std::lround(MapSpan / 2.0 + (u - cx) * sc)));
            i64(p + "y", s64(std::lround(MapSpan / 2.0 + (v - cy) * sc)));
        };
        const s32 sel = Detail() ? Detail()->id : 0;
        for (int k = 0; k < MaxSquad; ++k) {
            const bool on = k < int(s.squad.size()) && !s.squad[size_t(k)].dead;
            put("m_s" + std::to_string(k) + "_", on, on ? s.squad[size_t(k)].tx : 0, on ? s.squad[size_t(k)].ty : 0);
            i64("m_s" + std::to_string(k) + "_sel", on && s.squad[size_t(k)].id == sel);
        }
        for (int k = 0; k < MaxEnemies; ++k) {
            const bool on = k < int(s.enemies.size());
            put("m_e" + std::to_string(k) + "_", on, on ? s.enemies[size_t(k)].tx : 0, on ? s.enemies[size_t(k)].ty : 0);
            if (on) host->publish_text(host->userdata, ("m_e" + std::to_string(k) + "_head").c_str(), s.enemies[size_t(k)].head.c_str());
            i64("m_e" + std::to_string(k) + "_lost", on && s.enemies[size_t(k)].lost);   // the Lost: a green square on the map
        }
        for (int k = 0; k < MaxMarks; ++k) {
            const bool on = k < int(s.marks.size());
            put("m_o" + std::to_string(k) + "_", on, on ? s.marks[size_t(k)].first : 0, on ? s.marks[size_t(k)].second : 0);
        }
        i64("map_marks", s64(s.marks.size()));
        // tiles across the board, for the caption
        host->publish_text(host->userdata, "map_scale", ("BOARD " + std::to_string(int(std::lround(span + 2.0 * MapPad / sc))) +
                                                         " TILES ACROSS").c_str());
    }

    // AdvTrooperM1 -> ADVENT Trooper; unknown templates keep their own name
    static std::string Pretty(const std::string& t) {
        struct { const char* prefix; const char* name; } map[] = {
            {"AdvTrooper", "ADVENT Trooper"}, {"AdvCaptain", "ADVENT Officer"}, {"AdvStunLancer", "Stun Lancer"},
            {"AdvShieldBearer", "Shieldbearer"}, {"AdvMEC", "ADVENT MEC"}, {"AdvTurret", "ADVENT Turret"},
            {"AdvPsiWitch", "Avatar"}, {"AdvPriest", "ADVENT Priest"}, {"AdvPurifier", "Purifier"}, {"Spectre", "Spectre"},
            {"Sectoid", "Sectoid"}, {"Viper", "Viper"}, {"Muton", "Muton"}, {"Berserker", "Berserker"}, {"Archon", "Archon"},
            {"Andromedon", "Andromedon"}, {"Sectopod", "Sectopod"}, {"Gatekeeper", "Gatekeeper"}, {"Chryssalid", "Chryssalid"},
            {"Faceless", "Faceless"}, {"Codex", "Codex"}, {"TheLost", "The Lost"}, {"Cyberus", "Codex"},
        };
        for (const auto& m : map)
            if (t.rfind(m.prefix, 0) == 0) return m.name;
        return t;
    }
};

EdenDsmodBool SupportsBuild(const char* build_id) {
    if (!build_id) return 0;
    for (const auto& b : Builds) {
        bool same = true;
        for (size_t k = 0; k < 16; ++k) {
            const char c = build_id[k];
            if (!c || (c >= 'a' && c <= 'f' ? c - 32 : c) != b.build[k]) { same = false; break; }
        }
        if (same) return 1;
    }
    return 0;
}

void* Create(const EdenDsmodHostApi* host, const char*) {
    if (!dsmod_sdk::HostAbiMatches(host) || host->title_id != XCOM_TITLE_ID || !host->read_memory || !host->is_mapped ||
        !host->publish_i64 || !host->publish_text)
        return nullptr;
    char hex[17]{};
    for (int k = 0; k < 8; ++k) std::snprintf(hex + 2 * k, 3, "%02X", host->build_id[k]);
    const Build* b = nullptr;
    for (const auto& c : Builds)
        if (std::memcmp(c.build, hex, 16) == 0) b = &c;
    if (!b) return nullptr;
    auto* r = new Reader;
    r->b = b;
    r->diag = "starting";
    r->can_write = (host->capabilities & EDEN_DSMOD_CAP_WRITE_MEMORY) && host->write_memory && host->get_i64;
    return r;
}
void Destroy(void* p) { delete static_cast<Reader*>(p); }

void Step(void* p, const EdenDsmodHostApi* host, bool tick) {
    auto* r = static_cast<Reader*>(p);
    r->host = host;
    r->base = host->main_base;
    r->NewTick();
    r->aux = !host->get_i64 || host->get_i64(host->userdata, "__aux_present", 1) != 0;
    if (tick && !r->aux) {
        // The second screen is gone (the module still ticks, for its actions): give back every HUD part held hidden, stop a steer
        // in progress so no button is pressed for a page nobody sees, and skip the state reads until the screen is back
        r->steer_request = 0;
        r->et_armed = 0;
        if (r->st.active) r->Finish("the second screen is gone");
        if (!r->held.empty() || !r->pins.empty()) r->Immersive(false);
        r->Publish();
        return;
    }
    if (tick) {
        const bool full = r->calls++ % RefreshEvery == 0;
        if (full) {
            r->Refresh();
            r->Settle();
        }
        r->Immersive(full);
        if (r->shown.in_mission && r->Ptr(r->live_pc)) r->shown.yaw = r->CameraYaw(r->live_pc, r->shown.yaw);   // every tick: a smooth map
        if (r->shown.hq.ok && !r->shown.in_mission && !full && r->Ptr(r->live_pc)) r->Clock();
        r->Steering();
        if (r->et_armed > 0 && (--r->et_armed, r->shot.mode)) r->et_armed = 0;
        // while a tap is being carried out the shot details stay as they were: the presses walk the game's bar through other
        // abilities (ZR aims the first, the D-pad steps along), and showing each one flashed the bottom screen
        if ((r->calls % 4 == 1 || r->shot_again) && !r->st.active) r->ShotInfo();
    }
    r->Publish();
}
void Sample(void* p, const EdenDsmodHostApi* host) { Step(p, host, false); }
void Tick(void* p, const EdenDsmodHostApi* host) { Step(p, host, true); }

// Bottom-screen taps: "soldier" <squad index> / "ability" <tile> selects that soldier or ability in the game (see Steering)
EdenDsmodBool OnAction(void* p, const char* action, int64_t arg) {
    auto* r = static_cast<Reader*>(p);
    if (!r->shown.in_mission) return 0;
    if (std::strcmp(action, "soldier") == 0 && arg >= 0 && arg < s64(r->shown.squad.size())) r->steer_request = int(arg) + 1;
    else if (std::strcmp(action, "ability") == 0 && arg >= 0 && arg < s64(r->shown.abilities.size())) r->steer_request = int(arg) + 101;
    else if (std::strcmp(action, "cancel") == 0) r->steer_request = 200;
    else if (std::strcmp(action, "abil_next") == 0) ++r->abil_swipe;   // a swipe left on the ability row: the next four
    else if (std::strcmp(action, "abil_prev") == 0) --r->abil_swipe;
    else if (std::strcmp(action, "tg_next") == 0) ++r->tg_swipe;   // the same on the target row
    else if (std::strcmp(action, "tg_prev") == 0) --r->tg_swipe;
    else if (std::strcmp(action, "target") == 0 && arg >= 0 && arg < Reader::MaxTargets) r->steer_request = int(arg) + 400;
    else if (std::strcmp(action, "end_turn") == 0) {   // the first tap arms END TURN, a second within 3 s presses it
        if (r->et_armed > 0) r->steer_request = 300;
        else r->et_armed = Reader::ArmTicks;
    }
    else return 0;
    return 1;
}
void Configure(void*, const EdenDsmodHostExtensions*) {}

// The package's font: an atlas rasterised from an OFL font (design/font) and this metrics blob:
//   "XCF1", u32 line height (cap height in atlas pixels), u32 first codepoint, u32 count, count x EdenDsmodFontGlyph
EdenDsmodBool DecodeFont(void*, const uint8_t* bytes, size_t size, void* receiver, EdenDsmodFontSink sink) {
    if (!bytes || size < 16 || std::memcmp(bytes, "XCF1", 4) != 0) return 0;
    u32 hdr[3];
    std::memcpy(hdr, bytes + 4, sizeof hdr);
    if (hdr[2] == 0 || hdr[2] > 4096 || size != 16 + size_t(hdr[2]) * sizeof(EdenDsmodFontGlyph)) return 0;
    std::vector<EdenDsmodFontGlyph> glyphs(hdr[2]);
    std::memcpy(glyphs.data(), bytes + 16, glyphs.size() * sizeof(EdenDsmodFontGlyph));
    g_font.line_height = hdr[0];
    g_font.first = hdr[1];
    g_font.advance.clear();
    for (const auto& g : glyphs) g_font.advance.push_back(g.advance);
    sink(receiver, hdr[0], hdr[1], glyphs.data(), u32(glyphs.size()));
    return 1;
}

const EdenDsmodModuleApi Api = {
    EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0, EDEN_DSMOD_MODULE_ABI_HASH, XCOM_TITLE_ID,
    "XCOM 2 tactical reader", EDEN_DSMOD_CAP_WRITE_MEMORY | EDEN_DSMOD_CAP_EXTENSIONS, &SupportsBuild, &Create, &Destroy, &Sample,
    &Tick,
};
const EdenDsmodModuleExtensions Ext = {
    EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, &Configure, &OnAction, nullptr,
};
const EdenDsmodFontExtensions FontExt = {
    EDEN_DSMOD_FONT_EXT_VERSION, sizeof(EdenDsmodFontExtensions), EDEN_DSMOD_FONT_EXT_HASH, &DecodeFont,
};
} // namespace

DSMOD_SDK_EXPORT_MODULE(Api)
DSMOD_SDK_EXPORT_EXTENSIONS(Ext)
DSMOD_SDK_EXPORT_FONT_EXTENSIONS(FontExt)
