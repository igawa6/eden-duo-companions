// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: the 8 event sheets (t10 spec e-1..e-8, scene.sheet 2-9). BuildEvents
// publishes every ev.* bind and caches the sheet the live state picks; EventSheet gates it on the
// scene (phone, pockets, loading, title, online) and on the tab-tap dismissal epoch. Read-only:
// only values the snapshot already reads (detection-code.md "readable now"); no new offsets.

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string_view>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_lang.h"

namespace acnh {
using namespace pub;

namespace {
// K.K. plays 6 PM to midnight (owner: show 6 PM, not KkDay's 20:00 internal start)
constexpr int kk_start_h = 18;
// the museum sheet stays up this long after a donation rise
constexpr uint64_t MuseumHoldMs = 5 * 60 * 1000;

struct Ymd {
    int y, m, d;
};
Ymd CivilFromDays(int64_t z) { // days since 1970-01-01 -> date (H. Hinnant)
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t y = static_cast<int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    return {static_cast<int>(y + (m <= 2)), static_cast<int>(m), static_cast<int>(d)};
}
int WeekdayOf(int64_t day) { // 0 = Sunday (1970-01-01 was a Thursday)
    return static_cast<int>(((day % 7) + 11) % 7);
}
// the n-th (1-based) weekday `wd` of y/m as a day number
int64_t NthWeekday(int y, int m, int wd, int n) {
    const int64_t first = DaysFromCivil(y, m, 1);
    const int off = (wd - WeekdayOf(first) + 7) % 7;
    return first + off + 7 * (n - 1);
}
// 1 Fishing Tourney, 2 Bug-Off, 0 none (calendar rules; the game's tourney rows are not read)
int TourneyOn(int64_t day, int hemi) {
    const Ymd c = CivilFromDays(day);
    if ((c.m == 1 || c.m == 4 || c.m == 7 || c.m == 10) && NthWeekday(c.y, c.m, 6, 2) == day)
        return 1;
    if (hemi == 0 && c.m >= 6 && c.m <= 9 && NthWeekday(c.y, c.m, 6, 4) == day)
        return 2;
    if (hemi == 1 && (c.m >= 11 || c.m <= 2) && NthWeekday(c.y, c.m, 6, 3) == day)
        return 2;
    return 0;
}
// season events with a fixed calendar rule: 0 none, 1 Toy Day, 2 Countdown, 3 Halloween,
// 4 Turkey Day, 5 May Day
int SeasonOn(int64_t day) {
    const Ymd c = CivilFromDays(day);
    if (c.m == 12 && c.d == 24)
        return 1;
    if (c.m == 12 && c.d == 31)
        return 2;
    if (c.m == 10 && c.d == 31)
        return 3;
    if (c.m == 11 && NthWeekday(c.y, 11, 4, 4) == day)
        return 4;
    if (c.m == 5 && c.d == 1)
        return 5;
    return 0;
}
const char* const WdEn[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
const char* const WdDe[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
const char* const WdLongEn[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                "Thursday", "Friday", "Saturday"};
const char* const WdLongDe[] = {"Sonntag",    "Montag",  "Dienstag", "Mittwoch",
                                "Donnerstag", "Freitag", "Samstag"};
const char* const MonDe[] = {"Jan.", "Feb.", "März", "Apr.", "Mai",  "Juni",
                             "Juli", "Aug.", "Sep.", "Okt.", "Nov.", "Dez."};
} // namespace

int Publisher::EventSheet(const live::LiveSnapshot& s) const {
    (void)s;
    return ev_gate.Shown() ? ev_show : 0; // BuildEvents steps ev_gate every sample
}

void Publisher::BuildEvents(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    const bool de = lang == static_cast<int>(Lang::EUde);
    const auto L = [de](const char* en, const char* dt) { return std::string{de ? dt : en}; };
    const uint64_t now_ms = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
    const int64_t gd = s.clock_ok ? DaysFromCivil(s.y, s.mo, s.d) - (s.h <= 4 ? 1 : 0) : 0;
    const int gw = s.clock_ok ? WeekdayOf(gd) : -1;

    // ---- detection (read-only; each state from values the snapshot already holds) ---------------
    // e-8 villager: a resident's birthday on the game day (MoveType is not read: no move-out)
    const Bcsv* race = cat ? cat->Table("NmlNpcRaceParam") : nullptr;
    struct Res {
        std::string label;
        int bm = 0, bd = 0;
    };
    std::vector<Res> res;
    int bday = -1;
    const Ymd gdate = CivilFromDays(gd);
    for (const auto& r : s.residents) {
        if (!r.present || !race || r.species >= race->Rows())
            continue;
        char label[24];
        std::snprintf(label, sizeof label, "%s%02d",
                      race->Str(r.species, Bcsv::Key("Label", "string8")).c_str(), r.variant);
        const auto* v = cat->FindVillager(label);
        Res e{label, v ? v->birth_month : 0, v ? v->birth_day : 0};
        if (s.clock_ok && bday < 0 && e.bm == gdate.m && e.bd == gdate.d)
            bday = static_cast<int>(res.size());
        res.push_back(std::move(e));
    }
    // e-2 tourney: the calendar day, 5 AM-8 PM (score not read: date only); after 6 PM the round
    // has ended and the host stays in the plaza till 8 PM (state 2)
    const int tourney = s.clock_ok && s.hemi >= 0 && s.h >= 5 && s.h < 20 ? TourneyOn(gd, s.hemi) : 0;
    const int tour_state = tourney ? (s.h >= 18 ? 2 : 1) : 0;
    // e-3 Celeste: the special-visitor list has "ows" and it is 8 PM-4 AM
    const bool ows = xs.visitors_ok &&
                     std::find(xs.visitors.begin(), xs.visitors.end(), "ows") != xs.visitors.end();
    const bool celeste = ows && s.clock_ok && (s.h >= 20 || s.h < 4);
    // e-4 K.K.: 1 countdown (pick only), 2 today, 3 live (6 PM-midnight), 4 moved to Sunday
    const int kk = xs.online ? 0 : KkDay(s, xs);
    int kk_state = 0;
    if (s.clock_ok && kk > 0 && s.h >= 5)
        kk_state = gw == 0 ? 4 : s.h >= kk_start_h ? 3 : 2;
    else if (s.clock_ok && kk == 0 && gw >= 1 && gw <= 5)
        kk_state = 1;
    // e-5 season: a fixed-date event on the game day or within 14 days (date only: no host,
    // no counts; the CalendarEventParam flag cross-check is not made)
    int season = 0, season_in = -1;
    if (s.clock_ok)
        for (int k = 0; k <= 14 && !season; ++k)
            if ((season = SeasonOn(gd + k)) != 0)
                season_in = k;
    // e-6 museum: the donation count rose (the cafe flag Land 463 is not read)
    if (!s.donated.empty()) {
        const int64_t n = static_cast<int64_t>(s.donated.size());
        if (ev_don_n >= 0 && n > ev_don_n) {
            ev_don_ms = now_ms ? now_ms : 1;
            ev_don_add = static_cast<int>(n - ev_don_n);
        }
        ev_don_n = n;
    }
    const bool museum = ev_don_ms && now_ms - ev_don_ms < MuseumHoldMs;
    // e-1 visitors: today's visitor as read (TodayVisitor) or a special visitor
    std::string vis;
    if (s.visitor_ok && s.visitor_today > 0 && !s.visitor_label.empty())
        vis = s.visitor_label;
    else if (xs.visitors_ok)
        for (const auto& v : xs.visitors)
            if (v != "ows" && !(kk > 0 && v == "spn")) {
                vis = v;
                break;
            }
    // e-7 arrival: only the airport card, from the stage name already read (IdrAirPort*, H). The
    // generic "away" card needs the home stage (read 1): off. No mystery-island list ever.
    const bool airport = !xs.online && live::SceneStructure(s.stage_name) == 22;

    // priority e-8 > e-7 > e-2 > e-3 > e-4 > e-5 > e-6 > e-1: every live sheet, in order
    std::vector<int> live;
    if (bday >= 0)
        live.push_back(9);
    if (airport)
        live.push_back(8);
    if (tourney)
        live.push_back(3);
    if (celeste)
        live.push_back(4);
    if (kk_state >= 2)
        live.push_back(5);
    if (season)
        live.push_back(6);
    if (museum)
        live.push_back(7);
    if (!vis.empty())
        live.push_back(2);
    ev_live_list = live;
    // owner rule (Nov 30, 10:30 PM): a sheet rises ONLY on its Today chip tap (ev_open, shown for
    // EvShowMs) or while the player talks to that event's NPC (TalkPartner, not read yet: none).
    // No auto-rise. ev_gate debounces it like the conversation (acnh_sheet_gate.h).
    const bool scene_free = !(s.phone_open || s.bag_open || s.loading ||
                              s.stage_name == "Title" || xs.online);
    auto in_live = [&live](int sh) { return std::find(live.begin(), live.end(), sh) != live.end(); };
    int want = 0;
    ev_talk = 0;
    if (scene_free) {
        const std::string who = TalkPartner(s);
        if (!who.empty()) {
            const auto npc_of = [&](int sh) -> bool {
                switch (sh) {
                case 2: return who == vis;
                case 3: return who == "bey" || who == "chy";
                case 4: return who == "ows";
                case 5: return who.rfind("tkk", 0) == 0;
                case 7: return who == "owl";
                case 8: return who == "dod";
                case 9: return bday >= 0 && who == res[static_cast<size_t>(bday)].label;
                default: return false;
                }
            };
            for (const int sh : live)
                if (npc_of(sh)) {
                    want = ev_talk = sh;
                    break;
                }
        }
        if (!want && ev_tap && in_live(ev_tap) && now_ms - ev_tap_ms < EvShowMs)
            want = ev_tap;
    }
    if (ev_tap && (now_ms - ev_tap_ms >= EvShowMs || !in_live(ev_tap)))
        ev_tap = 0;
    if (want)
        ev_show = want; // held while the gate closes, so the fade-out keeps its content
    ev_gate.Step(want != 0, now_ms);
    if (!ev_gate.open)
        ev_show = 0;
    // content: the risen sheet, else the first live one (its Today line reopens it)
    const int sheet = ev_show ? ev_show : live.empty() ? 0 : live.front();
    const int state = sheet == 5 ? kk_state : sheet == 3 ? tourney * 4 + tour_state : sheet == 6 ? season : 0;
    const uint64_t skey = Mix(Mix(0xe7e7, static_cast<uint64_t>(sheet)),
                              (static_cast<uint64_t>(gd) << 8) | static_cast<uint64_t>(state));
    ev_key = skey;
    ev_live = sheet;

    uint64_t key = Mix(skey, static_cast<uint64_t>(lang + 1));
    key = Mix(key, (static_cast<uint64_t>(s.h) << 32) | static_cast<uint64_t>(ev_don_add));
    key = Mix(key, static_cast<uint64_t>(ev_gate.epoch));
    for (const int v : live)
        key = Mix(key, static_cast<uint64_t>(v));
    key = MixStr(key, vis);
    key = Mix(key, (static_cast<uint64_t>(tourney) << 8) | static_cast<uint64_t>(season)); // Today line labels
    for (const auto& r : res)
        key = MixStr(key, r.label);
    key = Mix(key, static_cast<uint64_t>(ev_don_n + 2));
    key = Mix(key, (static_cast<uint64_t>(s.flags_ok) << 20) | s.event_flags[430]);
    if (sheet == 7 || sheet == 8) { // museum "to donate" and airport tickets / miles / free slots
        key = Mix(key, static_cast<uint64_t>(s.miles + 2));
        key = Mix(key, (static_cast<uint64_t>(s.personal_ok) << 8) | static_cast<uint64_t>(s.pocket_slots));
        for (const auto& it : s.pockets)
            key = Mix(key, (static_cast<uint64_t>(it.id) << 32) | it.free);
    }
    if (o_events.key == key)
        return;
    o_events.Clear();
    o_events.key = key;
    Out& o = o_events;
    o.I("ev.epoch", ev_gate.epoch);
    o.I("ev.live", sheet);
    o.I("ev.live.n", static_cast<int64_t>(live.size())); // Today line: ev.live.<i> = sheet id
    if (!live.empty())
        ev_live_n_held = static_cast<int>(live.size());
    o.I("ev.live.n_held", ev_live_n_held); // the chips' hide_bind (ev.live.n is their anim gate)
    for (size_t i = 0; i < live.size(); ++i)
        o.I("ev.live." + std::to_string(i), live[i]);
    if (!cat)
        return;
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    const auto npc = [&](const std::string& lab) {
        return Msg("String/Npc/STR_SNpcName", lab, lab);
    };
    const auto face = [](const std::string& lab, int px) {
        return std::string{Key} + "icon/npc/" + lab + "?s=" + std::to_string(px);
    };
    const auto mon = [&](int m) {
        return de ? std::string{MonDe[m - 1]} : std::string{MonthShort[m - 1]} + ".";
    };
    const auto date_txt = [&](int64_t day) { // "Thursday, Nov. 26" / "Donnerstag, 26. Nov."
        const Ymd c = CivilFromDays(day);
        const int w = WeekdayOf(day);
        return de ? std::string{WdLongDe[w]} + ", " + std::to_string(c.d) + ". " + mon(c.m)
                  : std::string{WdLongEn[w]} + ", " + mon(c.m) + " " + std::to_string(c.d);
    };
    const auto hour_txt = [de](int h) { // "6 PM" / "18 Uhr"
        if (de)
            return std::to_string(h) + " Uhr";
        return std::to_string(h % 12 == 0 ? 12 : h % 12) + (h < 12 || h == 24 ? " AM" : " PM");
    };
    // Today line: a short label and a 48 px icon (par3 64 px chip) per live sheet (ev.live.<i>.label / .icon)
    static const char* const season_en[] = {"", "Toy Day", "Countdown", "Halloween", "Turkey Day",
                                            "May Day"};
    static const char* const season_de[] = {"", "Heiligabend", "Silvester", "Halloween",
                                            "Erntedankfest", "Maifeiertag"};
    for (size_t i = 0; i < live.size(); ++i) {
        std::string lab, ic;
        switch (live[i]) {
        case 2: lab = npc(vis); ic = face(vis, 48); break;
        case 3:
            lab = tourney == 1 ? L("Fishing Tourney", "Angelturnier") : L("Bug-Off", "Insektenturnier");
            ic = std::string{Key} + "icon/item/" + (tourney == 1 ? "2377" : "2376") + "?s=48";
            break;
        case 4: lab = npc("ows"); ic = face("ows", 48); break;
        case 5: lab = npc("tkkA"); ic = face("tkkA", 48); break;
        case 6:
            lab = de ? season_de[season] : season_en[season];
            ic = std::string{Key} + "ui/diy/star?d=48&on=1";
            break;
        case 7: lab = L("Museum", "Museum"); ic = std::string{Key} + "ui/icon/owl?s=48"; break;
        case 8: lab = L("Airport", "Flughafen"); ic = face("dod", 48); break;
        case 9:
            lab = cat->VillagerName(l, res[bday].label);
            ic = face(res[bday].label, 48);
            break;
        default: break;
        }
        const std::string p = "ev.live." + std::to_string(i) + ".";
        o.T(p + "label", lab);
        o.T(p + "icon", ic);
    }
    // common slots: kicker, 3 lines, hero, name (+ plate width), facts f0/f1, pills b0/b1.
    // An empty fact closes up the row (ev.f.n); no empty / "unknown" tile is ever drawn.
    std::string kicker, l0, l1, l2, hero, name;
    struct Fact {
        std::string icon, label, value, sub;
    } f[2];
    std::string b0;
    const std::string b1 = L("Open Today", "Heute öffnen");
    const auto wk = [&](const auto& icon_of) { // week strip of the game week (Sun..Sat)
        for (int i = 0; i < 7; ++i) {
            const int64_t day = gd - gw + i;
            const std::string p = "ev.wk." + std::to_string(i) + ".";
            o.T(p + "date", std::to_string(CivilFromDays(day).d));
            o.T(p + "l", de ? WdDe[i] : WdEn[i]);
            o.I(p + "on", i == gw);
            const std::string ic = icon_of(i);
            o.T(p + "icon", ic);
            o.I(p + "has", !ic.empty());
        }
    };
    switch (sheet) {
    case 2: { // e-1 visitors
        name = npc(vis);
        hero = face(vis, 300);
        kicker = L("VISITOR TODAY", "BESUCH HEUTE");
        l0 = de ? name + " ist heute da" : name + " is here today";
        l1 = L("Look on the beach and in the plaza", "Schau am Strand und auf dem Platz");
        l2 = L("Gone by 5 AM tomorrow", "Morgen um 5 Uhr weg");
        f[0] = {std::string{Key} + "ui/icon/island?s=76", L("Here until", "Da bis"),
                hour_txt(5), L("tomorrow", "morgen")};
        if (gw != 0)
            f[1] = {std::string{Key} + "ui/icon/daisy?s=76", L("Next visitor", "Nächster Besuch"),
                    npc("boc"), L("Sunday, 5 AM to noon", "Sonntag, 5 bis 12 Uhr")};
        b0 = L("Show the beach", "Strand zeigen");
        wk([&](int i) -> std::string {
            if (i == gw)
                return face(vis, 54);
            return i == 0 ? face("boc", 54) : "";
        });
        break;
    }
    case 3: { // e-2 tourney (date only: the score is not read)
        hero = std::string{Key} + "icon/item/" + (tourney == 1 ? "2377" : "2376") + "?s=300";
        kicker = tourney == 1 ? L("FISHING TOURNEY", "ANGELTURNIER")
                              : L("BUG-OFF", "INSEKTENTURNIER");
        // host C.J. (bey) / Flick (chy); never the Fishing Tourney start hour; points rule
        // 1 a fish, +2 at 3 or more; trophies at 100 / 200 / 300 points (detection-web.md)
        const char* host_lab = tourney == 1 ? "bey" : "chy";
        name = npc(host_lab);
        const bool ended = tour_state == 2;
        if (ended) {
            l0 = tourney == 1 ? L("Fishing Tourney has ended", "Angelturnier ist vorbei")
                              : L("Bug-Off has ended", "Insektenturnier ist vorbei");
            l1 = de ? name + " ist bis 20 Uhr auf dem Platz" : name + " is in the plaza till 8 PM";
            l2 = L("Trade your points for prizes", "Tausch deine Punkte gegen Preise");
        } else {
            l0 = tourney == 1 ? L("Fishing Tourney today", "Heute ist Angelturnier")
                              : L("Bug-Off today", "Heute ist Insektenturnier");
            l1 = tourney == 1 ? (de ? "Fang Fische, zeig sie " + name : "Catch fish, show " + name)
                              : (de ? "Fang Insekten, zeig sie " + name : "Catch bugs, show " + name);
            l2 = de ? "Ende 18 Uhr, " + name + " bis 20 Uhr" : "Ends 6 PM, " + name + " till 8 PM";
        }
        f[0] = {std::string{Key} + "ui/icon/island?s=76", L("When", "Wann"),
                ended ? (de ? name + " bis 20 Uhr" : name + " till 8 PM")
                : tourney == 1 ? L("Ends 6 PM", "Ende 18 Uhr")
                               : L("9 AM - 6 PM", "9 - 18 Uhr"),
                date_txt(gd)};
        if (tourney == 1 && !ended)
            f[1] = {std::string{Key} + "icon/item/2377?s=76", L("Scoring", "Punkte"),
                    L("1 a fish, +2 for 3+", "1 je Fisch, +2 ab 3"),
                    L("in one 3-minute round", "in einer 3-Minuten-Runde")};
        else
            f[1] = {std::string{Key} + "ui/diy/star?d=76&on=1", L("Trophies", "Pokale"),
                    "100 · 200 · 300", L("points in total", "Punkte insgesamt")};
        b0 = de ? name + " auf der Karte" : name + " on the Map";
        o.T("ev.tour.icon", std::string{Key} + "icon/item/" +
                                (tourney == 1 ? "2377" : "2376") + "?s=96");
        break;
    }
    case 4: { // e-3 Celeste
        name = npc("ows");
        hero = face("ows", 300);
        kicker = L("TONIGHT", "HEUTE NACHT");
        l0 = de ? name + " ist heute Nacht da" : name + " is here tonight";
        l1 = L("Wish on shooting stars", "Wünsch dir was bei Sternschnuppen");
        l2 = L("Until 4 AM", "Bis 4 Uhr");
        f[0] = {std::string{Key} + "ui/icon/island?s=76", L("Night sky", "Nachthimmel"),
                L("8 PM - 4 AM", "20 - 4 Uhr"), ""};
        b0 = L("Island map", "Inselkarte");
        // wishes today (player flag 430, read with the phone page only): hidden unless 0-20
        const int wish = s.flags_ok && s.event_flags[430] <= 20 ? s.event_flags[430] : -1;
        o.I("ev.wish.ok", wish >= 0);
        o.T("ev.wish.n", wish >= 0 ? std::to_string(wish) : "");
        o.T("ev.wish.l", L("wishes", "Wünsche"));
        for (int i = 0; i < 20; ++i)
            o.I("ev.star." + std::to_string(i), wish > i);
        break;
    }
    case 5: { // e-4 K.K. Slider
        name = npc("tkkA");
        hero = face("tkkA", 300);
        kicker = kk_state == 3   ? L("LIVE NOW", "JETZT LIVE")
                 : kk_state == 4 ? L("MOVED TO SUNDAY", "AUF SONNTAG VERLEGT")
                                 : L("TONIGHT", "HEUTE ABEND");
        l0 = kk_state == 3 ? (de ? name + " spielt jetzt" : name + " is playing now")
                           : (de ? name + " spielt heute" : name + " plays tonight");
        l1 = de ? "Ab " + hour_txt(kk_start_h) + " bis Mitternacht"
                : "From " + hour_txt(kk_start_h) + " to midnight";
        l2 = L("in the plaza", "auf dem Platz");
        const int left = kk_start_h - s.h;
        f[0] = {std::string{Key} + "ui/icon/milepict?s=76", L("Countdown", "Countdown"),
                kk_state == 3 ? L("Now", "Jetzt")
                              : std::to_string(std::max(left, 1)) + (de ? " Std." : " h"),
                L("until the show", "bis zur Show")};
        f[1] = {std::string{Key} + "ui/icon/island?s=76", L("Requests", "Wünsche"),
                de ? "18 - 24 Uhr" : "6 PM to midnight", L("in the plaza", "auf dem Platz")};
        b0 = L("Show the plaza", "Platz zeigen");
        o.I("ev.kk.state", kk_state);
        o.I("ev.kk.live", kk_state == 3);
        wk([&](int i) -> std::string { return i == gw ? face("tkkA", 54) : ""; });
        break;
    }
    case 6: { // e-5 season (date only)
        static const char* const en[] = {"", "Toy Day", "Countdown", "Halloween", "Turkey Day",
                                         "May Day"};
        static const char* const dt[] = {"", "Heiligabend", "Silvester", "Halloween",
                                         "Erntedankfest", "Maifeiertag"};
        const int64_t day = gd + season_in;
        const Ymd c = CivilFromDays(day);
        kicker = season_in == 0 ? L("TODAY", "HEUTE") : L("COMING UP", "DEMNÄCHST");
        l0 = de ? dt[season] : en[season];
        l1 = season_in == 0 ? L("Today on your island", "Heute auf deiner Insel")
             : season_in == 1 ? L("Tomorrow", "Morgen")
                              : (de ? "In " + std::to_string(season_in) + " Tagen"
                                    : "In " + std::to_string(season_in) + " days");
        l2 = date_txt(day);
        f[0] = {std::string{Key} + "ui/check?d=76", L("Date", "Datum"),
                de ? std::to_string(c.d) + ". " + mon(c.m) : mon(c.m) + " " + std::to_string(c.d),
                de ? WdLongDe[WeekdayOf(day)] : WdLongEn[WeekdayOf(day)]};
        // countdown from the calendar table only (no tokens, no host: the flag cross-check is
        // not made)
        if (season_in > 0)
            f[1] = {std::string{Key} + "ui/icon/milepict?s=76", L("Countdown", "Countdown"),
                season_in == 1 ? L("1 day", "1 Tag")
                               : std::to_string(season_in) + (de ? " Tage" : " days"),
                de ? "bis " + std::string{dt[season]} : "until " + std::string{en[season]}};
        b0 = L("Island map", "Inselkarte");
        o.T("ev.cal.mon", de ? MonDe[c.m - 1] : std::string{MonthShort[c.m - 1]});
        o.T("ev.cal.day", std::to_string(c.d));
        o.T("ev.cal.wd", de ? WdDe[WeekdayOf(day)] : WdEn[WeekdayOf(day)]);
        break;
    }
    case 7: { // e-6 museum (critter wings only: fossils and art are not counted by the reader)
        hero = std::string{Key} + "ui/icon/owl?s=300";
        kicker = L("MUSEUM", "MUSEUM");
        int total = 0;
        static const char* const wen[] = {"Bugs", "Fish", "Sea creatures"};
        static const char* const wdt[] = {"Insekten", "Fische", "Meerestiere"};
        for (int k = 0; k < 3; ++k) {
            const auto& list = cat->Critters(k);
            int got = 0;
            for (const auto& c : list)
                got += std::find(s.donated.begin(), s.donated.end(), c.item) != s.donated.end();
            total += got;
            const std::string p = "ev.wing." + std::to_string(k) + ".";
            o.T(p + "name", de ? wdt[k] : wen[k]);
            o.T(p + "n", std::to_string(got) + "/" + std::to_string(list.size()));
            o.T(p + "icon", list.empty() ? "" : std::string{Key} + "icon/crit/" +
                                                    std::to_string(k) + "/" +
                                                    std::to_string(list.front().uid) + "?s=44");
            const int fill = list.empty() ? 0 : 140 * got / static_cast<int>(list.size());
            o.T(p + "bar", fill < 18 ? "" : std::string{Key} + "ui/card?w=" + std::to_string(fill) +
                                                "&h=18&r=9&c=37ab7f");
        }
        // every donation the museum list holds; fossils and art have no catalog list here, so
        // their row is a count only (no total, no bar)
        const int all_don = static_cast<int>(s.donated.size());
        o.T("ev.mus.head", "{c:#FF3A2B18}" + Num(all_don) + "{/c}" + (de ? " gespendet" : " donated"));
        o.T("ev.wing.3.name", L("Fossils and art", "Fossilien und Kunst"));
        o.T("ev.wing.3.n", std::to_string(std::max(all_don - total, 0)));
        if (ev_don_add > 0) // B8: no "+0 this visit" on a reopen
            f[0] = {std::string{Key} + "ui/check?d=76", L("Just donated", "Gerade gespendet"),
                    "+" + std::to_string(ev_don_add), L("this visit", "bei diesem Besuch")};
        // to donate: critters in the pockets the museum lacks (H); hidden when none or unread
        if (s.personal_ok) {
            std::vector<uint16_t> give;
            for (int i = 0; i < std::min(s.pocket_slots, 40); ++i) {
                const uint16_t id = s.pockets[i].id;
                if (s.pockets[i].Empty() ||
                    std::find(give.begin(), give.end(), id) != give.end() ||
                    std::find(s.donated.begin(), s.donated.end(), id) != s.donated.end())
                    continue;
                bool crit = false;
                for (int k = 0; k < 3 && !crit; ++k)
                    for (const auto& c : cat->Critters(k))
                        if (c.item == id) {
                            crit = true;
                            break;
                        }
                if (crit)
                    give.push_back(id);
            }
            if (!give.empty())
                f[1] = {std::string{Key} + "icon/item/" + std::to_string(give.front()) + "?s=76",
                        L("To donate", "Zu spenden"), cat->ItemName(l, give.front()),
                        give.size() == 1 ? L("in your pockets", "in deinen Taschen")
                        : de ? "und " + std::to_string(give.size() - 1) + " mehr in den Taschen"
                             : "and " + std::to_string(give.size() - 1) + " more in your pockets"};
        }
        b0 = L("Show the museum", "Museum zeigen");
        break;
    }
    case 8: { // e-7 arrival: the airport card only (IdrAirPort*)
        name = npc("dod");
        hero = face("dod", 300);
        kicker = L("AIRPORT", "FLUGHAFEN");
        l0 = L("At the airport", "Am Flughafen");
        // Nook Miles Tickets in the pockets: the item found by its game name (cached once)
        static int nmt = -2;
        if (nmt == -2) {
            nmt = -1;
            for (const auto& it : cat->Items())
                if (cat->ItemName(Lang::USen, it.id) == "Nook Miles Ticket") {
                    nmt = it.id;
                    break;
                }
        }
        if (nmt >= 0 && s.personal_ok) {
            int n = 0;
            for (int i = 0; i < std::min(s.pocket_slots, 40); ++i)
                if (s.pockets[i].id == nmt)
                    n += StackCount(*cat, s.pockets[i]);
            l1 = n == 0 ? L("No tickets in your pockets", "Keine Tickets in den Taschen")
                        : std::to_string(n) + " " +
                              cat->ItemName(l, static_cast<uint16_t>(nmt), n != 1);
        }
        l2 = de ? "Frag " + name + " nach einem Flug" : "Ask " + name + " to fly";
        if (s.miles >= 0)
            f[0] = {std::string{Key} + "ui/icon/mile?s=76", L("Nook Miles", "Nook-Meilen"),
                    Num(s.miles), L("a ticket is 2,000", "ein Ticket kostet 2.000")};
        if (s.personal_ok && s.pocket_slots > 0) {
            int free_n = 0;
            for (int i = 0; i < std::min(s.pocket_slots, 40); ++i)
                free_n += s.pockets[i].Empty();
            const Fact pf{std::string{Key} + "ui/icon/pocket?s=76", L("Pockets", "Taschen"),
                          std::to_string(free_n) +
                              (de ? " Plätze frei" : free_n == 1 ? " slot free" : " slots free"),
                          (de ? "von " : "of ") + std::to_string(s.pocket_slots)};
            (f[0].value.empty() ? f[0] : f[1]) = pf;
        }
        b0 = L("Island map", "Inselkarte");
        break;
    }
    case 9: { // e-8 villager birthday (friendship hidden, gift never shown)
        const Res& b = res[bday];
        name = cat->VillagerName(l, b.label);
        hero = face(b.label, 300);
        kicker = L("BIRTHDAY", "GEBURTSTAG");
        l0 = de ? name + " hat Geburtstag" : "It's " + name + "'s birthday";
        l1 = L("Find them on the island", "Such sie auf der Insel");
        f[0] = {std::string{Key} + "ui/check?d=76", L("Birthday", "Geburtstag"),
                de ? std::to_string(b.bd) + ". " + mon(b.bm) : mon(b.bm) + " " + std::to_string(b.bd),
                L("today", "heute")};
        // next birthday after today among the residents read (H)
        const Res* nx = nullptr;
        int64_t nx_in = 0;
        for (const auto& r : res) {
            if (&r == &b || r.bm < 1 || r.bm > 12 || r.bd < 1)
                continue;
            int64_t d = DaysFromCivil(gdate.y, r.bm, r.bd);
            if (d <= gd)
                d = DaysFromCivil(gdate.y + 1, r.bm, r.bd);
            if (!nx || d - gd < nx_in) {
                nx = &r;
                nx_in = d - gd;
            }
        }
        if (nx) {
            const std::string when = de ? std::to_string(nx->bd) + ". " + mon(nx->bm)
                                        : mon(nx->bm) + " " + std::to_string(nx->bd);
            const std::string in = std::to_string(nx_in);
            f[1] = {face(nx->label, 76), L("Next birthday", "Nächster Geburtstag"),
                    cat->VillagerName(l, nx->label),
                    when + (de ? ", in " + in + (nx_in == 1 ? " Tag" : " Tagen")
                               : ", in " + in + (nx_in == 1 ? " day" : " days"))};
        }
        b0 = L("Island map", "Inselkarte");
        // residents row: the birthday resident first, at most 6 (a tile per resident read)
        std::vector<const Res*> row{&b};
        for (const auto& r : res)
            if (&r != &b && row.size() < 6)
                row.push_back(&r);
        o.I("ev.res.n", static_cast<int64_t>(row.size()));
        for (size_t j = 0; j < 6; ++j) {
            const std::string p = "ev.res." + std::to_string(j) + ".";
            const Res* r = j < row.size() ? row[j] : nullptr;
            o.T(p + "icon", r ? face(r->label, 62) : "");
            o.I(p + "has", r != nullptr);
            o.I(p + "alert", r == &b);
            const bool known = r && r->bm >= 1 && r->bm <= 12;
            o.T(p + "d", known ? (de ? std::to_string(r->bd) + "." : mon(r->bm)) : "");
            o.T(p + "m", known ? (de ? mon(r->bm) : std::to_string(r->bd)) : "");
        }
        break;
    }
    default:
        break;
    }
    o.T("ev.kicker", kicker);
    o.T("ev.l0", l0);
    o.T("ev.l1", l1);
    o.T("ev.l2", l2);
    o.T("ev.hero", hero);
    o.T("ev.name", name);
    // nameplate: s10 text + 24 px each side (>= 12 px pad in EN and DE), in conv's width buckets
    // (CV_NAMEW / NameBuckets); ev.name.wb -1 = no plate
    static constexpr int NameW[] = {240, 300, 360, 420, 480, 540, 600, 660};
    const int name_w = name.empty() ? 0 : widths.Measure(name) + 48;
    int wb = -1;
    if (name_w > 0) {
        wb = 7;
        for (int k = 0; k < 8; ++k)
            if (name_w <= NameW[k]) {
                wb = k;
                break;
            }
    }
    o.I("ev.name.w", name_w);
    o.I("ev.name.wb", wb);
    // no filler (owner, 10:51 PM): only facts about the subject that no line already says stay
    // (e-2 scoring / trophies, e-4 countdown, e-6 donations); the rest repeat a line or are stats
    switch (sheet) {
    case 3: f[0] = f[1]; f[1] = {}; break;
    case 5: f[1] = {}; break;
    case 7: break;
    default: f[0] = f[1] = {}; break;
    }
    if (f[0].value.empty()) {
        f[0] = f[1];
        f[1] = {};
    }
    const int nf = f[1].value.empty() ? (f[0].value.empty() ? 0 : 1) : 2;
    o.I("ev.f.n", nf);
    o.I("ev.flay", nf ? sheet * 10 + nf : 0); // fact-card layout: its y follows the sheet's lines
    for (int j = 0; j < 2; ++j) {
        const std::string p = "ev.f" + std::to_string(j) + ".";
        o.T(p + "icon", f[j].icon);
        o.T(p + "label", f[j].label);
        o.T(p + "value", f[j].value);
        o.T(p + "sub", f[j].sub);
        o.I(p + "sub.on", !f[j].sub.empty());
    }
    (void)b0;
    (void)b1;
    o.T("ev.b0.label", ""); // no pills: they repeated the tabs right below the sheet
    o.T("ev.b1.label", "");
}

} // namespace acnh
