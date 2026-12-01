// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// ACNH companion publishing: the Today page (acnh_publish.h): passport, Nook Miles+, turnips,
// weather, special visitors.

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "acnh_bcsv.h"
#include "acnh_catalog.h"
#include "acnh_lang.h"
#include "acnh_lang_grammar.h"
#include "acnh_map.h"
#include "acnh_msbt.h"
#include "acnh_romfs.h"

namespace acnh {
using namespace pub;

// ---- today page ------------------------------------------------------------------------------
// checklist slice 4: the chk.ms time an auto item turned done (0 -> 1 while published); an item
// first seen done, or not done, gets NoPopMs so the page's age is huge and nothing pops
constexpr int64_t NoPopMs = -1000000000;
int64_t Publisher::ChkAutoMs(const std::string& key, bool on) {
    auto [it, fresh] = chk_auto.try_emplace(key, ChkAuto{on, NoPopMs});
    if (!fresh && on && !it->second.on)
        it->second.ms = static_cast<int64_t>(live::NowMs() % 100000000ULL);
    else if (!on)
        it->second.ms = NoPopMs;
    it->second.on = on;
    return it->second.ms;
}

void Publisher::BuildToday(const live::LiveSnapshot& s) {
    Catalog* cat = services.catalog;
    uint64_t key = Mix(0x70d, static_cast<uint64_t>(lang + 1));
    key = MixBytes(key, s.nmp_flags.data(), sizeof(s.nmp_flags));
    key = MixBytes(key, s.nmp_order.data(), s.nmp_order.size() * 2);
    key = MixBytes(key, s.nmp_reward.data(), s.nmp_reward.size());
    key = MixBytes(key, s.kabu.data(), sizeof(s.kabu));
    key = Mix(key, (uint64_t(s.kabu_sun) << 32) | static_cast<uint32_t>(s.weather_today + 1));
    key = Mix(key, (uint64_t(s.y) << 32) | (uint64_t(s.mo) << 24) | (uint64_t(s.d) << 16) |
                       uint64_t(s.h));
    key = Mix(key, (uint64_t(s.birth_m) << 24) | (uint64_t(s.birth_d) << 16) | s.fruit);
    for (const auto& c : s.caught) // month card: uncaught critters first
        key = MixBytes(key, c.data(), c.size() * sizeof(c[0]));
    key = MixBytes(key, s.player_name.data(), s.player_name.size() * sizeof(char16_t));
    key = Mix(key, (uint64_t(s.reg_y) << 16) | (uint64_t(s.reg_m) << 8) | s.reg_d);
    for (const auto& r : s.residents)
        key = Mix(key, (uint64_t(r.present) << 24) | (uint64_t(r.species) << 8) | r.variant);
    key = Mix(key, static_cast<uint64_t>(s.miles + 2));
    key = Mix(key, (uint64_t(s.visitor_ok) << 40) | (uint64_t(s.visitor_today + 1) << 8) |
                       uint64_t(s.visitor_wday + 1));
    key = MixStr(key, s.visitor_label);
    key = MixBytes(key, xs.bonus_v.data(), xs.bonus_v.size());
    key = Mix(key, (uint64_t(xs.nmp_ok) << 40) | static_cast<uint32_t>(xs.five_quest + 1));
    for (const auto& v : xs.visitors)
        key = MixStr(key, v);
    key = Mix(key, static_cast<uint64_t>(xs.kk_ok));
    key = MixBytes(key, xs.kk_land.data(), xs.kk_land.size() * 2);
    key = MixBytes(key, xs.kk_temp.data(), xs.kk_temp.size() * 2);
    for (const auto& p : xs.kk_players)
        key = Mix(key, (uint64_t(p.count + 1) << 40) | (uint64_t(p.y) << 16) |
                           (uint64_t(p.m) << 8) | uint64_t(p.d));
    key = Mix(key, (uint64_t(xs.visitors_ok) << 8) | static_cast<uint64_t>(s.h));
    key = Mix(key, static_cast<uint64_t>(s.hemi + 2));
    if (o_today.key == key)
        return;
    o_today.Clear();
    o_today.key = key;
    if (!cat || !s.personal_ok)
        return;
    const Lang l = static_cast<Lang>(std::max(lang, 0));
    char lab[16];
    // weather now (WeatherNow = the game's GetWeatherType). The game shows no weather icon on its
    // HUD or phone; its weather symbols are the TV forecast programme's (sun, cloud, umbrella,
    // snowman: acnh_ui_pages.cpp WeatherTv), keyed by the type (round 7). Without a type the
    // pattern's HHP time-editor icon stays the fallback.
    {
        const int wt = WeatherNow(s);
        if (wt >= 0)
            o_today.T("wx.icon", std::string{Key} + "ui/today/wx/" + std::to_string(wt) + "?s=110");
        else if (s.weather_today >= 0)
            o_today.T("wx.icon", std::string{Key} + "ui/today/weather/" +
                                     std::to_string(s.weather_today) + "?s=110");
    }
    if (s.birth_m >= 1 && s.birth_m <= 12 && s.birth_d >= 1) {
        const std::string md =
            "?m=" + std::to_string(s.birth_m) + "&d=" + std::to_string(s.birth_d);
        o_today.T("pass.card", std::string{Key} + "ui/today/passport" + md + "&w=594&h=244"); // T9d grid card
        o_today.T("pass.sign", std::string{Key} + "ui/today/sign" + md + "&s=38");
        std::snprintf(lab, sizeof lab, "%03d", s.birth_m);
        const std::string born = DateMsg("LayoutMsg/MenuProfile", "0201", 0, s.birth_m, s.birth_d);
        o_today.T("pass.born.txt", born);
        o_today.I("pass.born.txt.w", widths.Measure(born));
    }
    if (s.fruit != 0xFFFE)
        o_today.T("pass.fruit",
                  std::string{Key} + "ui/today/fruit/" + std::to_string(s.fruit) + "?s=30");
    if (s.reg_m >= 1 && s.reg_m <= 12) {
        o_today.T("pass.reg.txt",
                  DateMsg("LayoutMsg/MenuProfile", "0401", s.reg_y, s.reg_m, s.reg_d));
    }
    if (s.miles >= 0) { // T9d: .w = the icon sits 8 px left of the number (x_bind)
        o_today.T("miles.txt", Num(s.miles));
        o_today.I("miles.txt.w", widths.Measure(Num(s.miles)));
    }
    // Nook Miles+ (EventFlagsLifeSupportDailyParam row of each entry)
    const Bcsv* nmp = cat->Table("EventFlagsLifeSupportDailyParam");
    int n = 0, nmp_done = 0;
    if (nmp) {
        for (const uint16_t id : s.nmp_order) {
            if (n >= 5)
                break;
            for (size_t r = 0; r < nmp->Rows(); ++r) {
                if (nmp->U(r, Bcsv::Key("UniqueID", "u16")) != id)
                    continue;
                const uint32_t goal = nmp->U(r, Bcsv::Key("MaxValue", "u16"));
                const uint32_t ms = nmp->U(r, Bcsv::Key("MsID", "u16"));
                const uint32_t reward = nmp->U(r, Bcsv::Key("Reward", "u16"));
                const uint32_t prog = std::min<uint32_t>(s.nmp_flags[id], goal);
                // claimed (RewardDaily: miles paid) or complete (FlagsDaily == MaxValue,
                // 0x269b1b0); x5 = IsFivePoint 0x269f560: BonusDaily && (BonusVDaily || player flag
                // DailyQuestFivePointQuest == uid), else x2 = BonusDaily (IsBonus 0x269f320); the
                // miles paid are Reward x5 / x2 / x1 (0x26a06cc) -- LIVE: the app's red x5 burst on
                // slot 0 with flag 743 == its uid, orange x2 on the others
                const bool done = s.nmp_reward[id] || prog >= goal;
                const bool five =
                    s.nmp_bonus[id] && xs.nmp_ok && (xs.bonus_v[id] || xs.five_quest == id);
                const bool bonus = s.nmp_bonus[id] && !five;
                const std::string p = "nmp." + std::to_string(n) + ".";
                std::snprintf(lab, sizeof lab, "%03u", ms);
                // "Catch an Olive Flounder": the title's {125} tag inserts ItemNameUniqueID's name
                // through the game's article / case / capitalisation tags (acnh_lang_grammar.h)
                const uint32_t item = nmp->U(r, Bcsv::Key("ItemNameUniqueID", "u16"));
                std::string title;
                if (item != 0xFFFE && item != 0xFFFF)
                    title =
                        ComposeItemMessage(*cat, l, "System/NookMilage/NookMilagePlus_Title", lab,
                                           static_cast<uint16_t>(item), 1, s.case_table.get());
                if (title.empty())
                    title = Msg("System/NookMilage/NookMilagePlus_Title", lab);
                o_today.T(p + "title", title);
                const std::string prog_txt = Num(prog) + "/" + Num(goal);
                o_today.T(p + "prog.txt", prog_txt);
                // checklist judge fix 3: the count pill sizes from its text (text_scale 4 = 0.4 x
                // the scale-10 width) with 16 px each side, never under the T9d 110 nor past the
                // 220 card's 10 px rims ("5,000/5,000" = about 102 -> 134)
                const int pill_w = std::clamp(
                    static_cast<int>(std::lround(widths.Measure(prog_txt) * 0.4)) + 32, 110, 200);
                o_today.I(p + "miles", reward);
                o_today.I(p + "x5", five);
                o_today.I(p + "done", done); // checklist auto tick (piece 2)
                // slice 4: the auto-tick pop and the "+150" that rises over the badge
                o_today.I(p + "dms", ChkAutoMs("nmp" + std::to_string(id), done));
                o_today.T(p + "plus", "+" + Num(reward * (five ? 5 : bonus ? 2 : 1)));
                nmp_done += done ? 1 : 0;
                o_today.T(p + "card", std::string{Key} + "ui/today/quest/" + std::to_string(id) +
                                          "?w=220" + (done ? "&done=1" : "") +
                                          (bonus ? "&bonus=1" : "") + (five ? "&five=1" : "") +
                                          "&pw=" + std::to_string(pill_w));
                ++n;
                break;
            }
        }
    }
    o_today.I("nmp.n", n);
    // the x5 burst itself (LPointBtn_BonusType frame 1: PointBonusBase01^s x1.4 #ff2411, the text
    // #ffe647 baked in): acnh_ui_pages.cpp FiveBadge, drawn by the page over the card's corner
    o_today.T("nmp.x5.img", std::string{Key} + "ui/today/five?w=220");
    // turnips: Sunday buy price + this week's half-days up to now (ShopKabuka[2..13] = Mon AM ..
    // Sat PM; index 0 = Sunday AM: LEAD); later half-days unknown (-1), no spoilers
    o_today.I("kabu.sun", s.kabu_sun);
    const int now = s.clock_ok && s.wday >= 1 ? (s.wday - 1) * 2 + (s.h >= 12 ? 1 : 0) : -1;
    o_today.I("kabu.now", now);
    double vmax = 1.25 * s.kabu_sun;
    for (int i = 0; i < 12; ++i)
        if (i <= now)
            vmax = std::max(vmax, 1.1 * s.kabu[i + 2]);
    if (vmax <= 0)
        vmax = 1;
    constexpr double Chh = 100; // chart height (manifest bars: 100 tall at y 762, baseline 861)
    o_today.I("kabu.vmax", std::lround(vmax));
    o_today.I("kabu.line.bh", std::lround(s.kabu_sun / vmax * Chh));
    for (int i = 0; i < 12; ++i) {
        const int64_t v = i <= now ? static_cast<int64_t>(s.kabu[i + 2]) : -1;
        o_today.I("kabu." + std::to_string(i), v);
        o_today.I("kabu." + std::to_string(i) + ".bh", v >= 0 ? std::lround(v / vmax * Chh) : 0);
    }
    // ---- daily checklist (piece 2): auto ticks from what is read above; read-only ----------------
    // chk.day = the game day (hours 0-4 belong to the day before: the 5:00 AM rollover) -- the
    // package stores a manual tick as this number in a companion flag, so a tick from an earlier
    // game day reads as unticked without any write at 5:00 AM. chk.gw = the game day's weekday.
    {
        const int64_t gd = s.clock_ok ? DaysFromCivil(s.y, s.mo, s.d) - (s.h <= 4 ? 1 : 0) : 0;
        const int gw = s.clock_ok ? static_cast<int>(((gd % 7) + 11) % 7) : -1; // 1970-01-01 Thu
        chk_day = gd;
        if (gd != chk_auto_day) { // a new game day: yesterday's flips never pop again
            chk_auto.clear();
            chk_auto_day = gd;
        }
        o_today.I("chk.day", gd);
        o_today.I("chk.gw", gw);
        o_today.I("chk.nmp.n", n);
        o_today.I("chk.nmp.done", nmp_done);
        // turnips: Sunday = Daisy Mae's buy price is out; Mon-Sat = the AM / PM sell price is out
        // (ShopKabuka slot of the game day; PM from noon, or 0-4 AM of the next calendar day)
        const bool sun = gw == 0;
        const int am = gw >= 1 ? (gw - 1) * 2 : 0;
        const bool pm_time = s.h >= 12 || s.h <= 4;
        const int tam = sun ? (s.kabu_sun > 0) : (gw >= 1 && s.kabu[am + 2] > 0);
        const int tpm = !sun && gw >= 1 && pm_time && s.kabu[am + 3] > 0;
        o_today.I("chk.sun", sun);
        o_today.I("chk.turn.n", gw < 0 ? 0 : sun ? 1 : 2);
        o_today.I("chk.turn.0", tam);
        o_today.I("chk.turn.1", tpm);
        o_today.I("chk.turn.done", tam + tpm);
        o_today.I("chk.turn.0.dms", ChkAutoMs("turn0", tam != 0));
        o_today.I("chk.turn.1.dms", ChkAutoMs("turn1", tpm != 0));
        o_today.I("chk.turn.am", gw >= 1 ? am : -1); // today's chart slots (judge fix 2)
        o_today.I("chk.turn.pmq", gw >= 1 && !(pm_time && s.kabu[am + 3] > 0) ? am + 1 : -1);
    }
    // birthdays this month (NmlNpcParam BirthMonth / BirthMDay of the residents)
    const Bcsv* race = cat->Table("NmlNpcRaceParam");
    std::vector<std::pair<int, std::string>> bd;
    for (const auto& r : s.residents) {
        if (!r.present || !race || r.species >= race->Rows())
            continue;
        char label[24];
        std::snprintf(label, sizeof label, "%s%02d",
                      race->Str(r.species, Bcsv::Key("Label", "string8")).c_str(), r.variant);
        const auto* v = cat->FindVillager(label);
        if (v && v->birth_month == s.mo)
            bd.emplace_back(v->birth_day, label);
    }
    // the player's own birthday joins the residents' (today.month, owner 2026-11-26); "" marks it
    const bool own_bd = s.birth_m == s.mo && s.birth_d >= 1;
    if (own_bd)
        bd.emplace_back(s.birth_d, "");
    std::sort(bd.begin(), bd.end());
    if (bd.size() > 3)
        bd.resize(3);
    // critters arriving this month (not in last month) and leaving after it (not in next month),
    // island hemisphere; uncaught first, at most 5 each: mon.{in,out}.n / .{j}.icon / .{j}.got
    int crit_in = 0, crit_out = 0;
    if (s.clock_ok && s.hemi >= 0 && s.mo >= 1 && s.mo <= 12) {
        const int prev = s.mo == 1 ? 12 : s.mo - 1, next = s.mo == 12 ? 1 : s.mo + 1;
        struct Hit {
            bool got;
            int kind;
            uint16_t uid;
        };
        std::vector<Hit> in, out;
        for (int k = 0; k < 3; ++k) {
            const auto& got = s.caught[k];
            for (const auto& c : cat->Critters(k)) {
                if (!CritterHours(*cat, k, c.item, s.mo, s.hemi))
                    continue;
                const bool g = std::find(got.begin(), got.end(), c.item) != got.end();
                if (!CritterHours(*cat, k, c.item, prev, s.hemi))
                    in.push_back({g, k, c.uid});
                if (!CritterHours(*cat, k, c.item, next, s.hemi))
                    out.push_back({g, k, c.uid});
            }
        }
        const auto emit = [&](std::vector<Hit>& v, const char* tag) {
            std::stable_sort(v.begin(), v.end(),
                             [](const Hit& a, const Hit& b) { return !a.got && b.got; });
            const size_t n = std::min<size_t>(v.size(), 5);
            for (size_t j = 0; j < n; ++j) {
                const std::string p = std::string{"mon."} + tag + "." + std::to_string(j) + ".";
                o_today.T(p + "icon", std::string{Key} + "icon/crit/" + std::to_string(v[j].kind) +
                                          "/" + std::to_string(v[j].uid) + "?s=64");
                o_today.I(p + "got", v[j].got);
            }
            o_today.I(std::string{"mon."} + tag + ".n", static_cast<int64_t>(n));
            return static_cast<int>(n);
        };
        crit_in = emit(in, "in");
        crit_out = emit(out, "out");
    }
    o_today.I("mon.empty", bd.empty() && crit_in == 0 && crit_out == 0);
    o_today.I("bday.n", static_cast<int64_t>(bd.size()));
    if (s.clock_ok)
        o_today.T("bday.icon", std::string{Key} + "ui/today/sign?m=" + std::to_string(s.mo) +
                                   "&d=" + std::to_string(s.d) + "&s=34&c=c54a23");
    for (size_t j = 0; j < bd.size(); ++j) {
        const std::string p = "bday." + std::to_string(j) + ".";
        if (bd[j].second.empty()) { // the player: their birthday sign and island name
            o_today.T(p + "icon", std::string{Key} + "ui/today/sign?m=" + std::to_string(s.mo) +
                                      "&d=" + std::to_string(bd[j].first) + "&s=40");
            o_today.T(p + "name", Utf16ToUtf8(s.player_name));
        } else {
            o_today.T(p + "icon", std::string{Key} + "icon/npc/" + bd[j].second + "?s=40");
            o_today.T(p + "name", cat->VillagerName(l, bd[j].second));
        }
        std::snprintf(lab, sizeof lab, "%04d", 200 + s.mo);
        o_today.T(p + "date",
                  Msg("LayoutMsg/MenuBookDetail", lab, std::string{MonthShort[s.mo - 1]} + ".") +
                      " " + std::to_string(bd[j].first));
        o_today.I(p + "today", bd[j].first == s.d);
    }
    // today's visitor as the game decides it (live ReadVisitor = TodayVisitor 0x27d6b0c): label
    // from the game's table, name String/Npc/STR_SNpcName, face Layout_NpcIcon_<label> then the
    // special visitors the game lists after it (VisitorSpNpcList 0x24aa590: Celeste, K.K. (not
    // decoded), Daisy Mae, Harvey; acnh_live_extra.h): visitor.{j}.*, visitor.n
    std::vector<std::string> vis;
    if (s.visitor_ok && s.visitor_today > 0 && !s.visitor_label.empty())
        vis.push_back(s.visitor_label);
    // K.K. (KkDay, the list's third entry after Celeste) suppresses Celeste and Harvey (both call
    // 0x27d4550 first and return 0 on a K.K. day); unknown (-1) keeps them as read
    const int kk = KkDay(s, xs);
    if (xs.visitors_ok)
        for (const auto& v : xs.visitors) {
            if (kk > 0 && (v == "ows" || v == "spn"))
                continue;
            if (kk > 0 && v == "boc")
                vis.push_back("tkkA");
            vis.push_back(v);
        }
    if (kk > 0 && std::find(vis.begin(), vis.end(), "tkkA") == vis.end())
        vis.push_back("tkkA");
    if (vis.size() > 4)
        vis.resize(4);
    o_today.I("visitor.ok", vis.empty() ? 0 : 1);
    o_today.I("visitor.n", static_cast<int64_t>(vis.size()));
    for (size_t j = 0; j < 4; ++j) {
        const std::string p = "visitor." + std::to_string(j) + ".";
        const std::string lab = j < vis.size() ? vis[j] : "";
        const std::string nm = lab.empty() ? "" : Msg("String/Npc/STR_SNpcName", lab, lab);
        o_today.T(p + "name", nm);
        // width at text_scale 10: the corner card centres icon + name as one group (x_bind)
        o_today.I(p + "name.w", nm.empty() ? 0 : widths.Measure(nm));
        o_today.T(p + "icon", lab.empty() ? "" : std::string{Key} + "icon/npc/" + lab + "?s=56");
    }
    // checklist: Daisy Mae on the island today (the visitor list above; Sunday only)
    o_today.I("chk.boc", std::find(vis.begin(), vis.end(), "boc") != vis.end());
    // checklist "talk to residents": the first 6 present residents' faces and names
    int nres = 0;
    for (const auto& r : s.residents) {
        if (nres >= 6)
            break;
        if (!r.present || !race || r.species >= race->Rows())
            continue;
        char label[24];
        std::snprintf(label, sizeof label, "%s%02d",
                      race->Str(r.species, Bcsv::Key("Label", "string8")).c_str(), r.variant);
        const std::string p = "chk.res." + std::to_string(nres) + ".";
        for (const int sz : {68, 46, 52})
            o_today.T(p + (sz == 68 ? "icon" : "icon" + std::to_string(sz)),
                      std::string{Key} + "icon/npc/" + label + "?s=" + std::to_string(sz));
        o_today.T(p + "name", cat->VillagerName(l, label));
        ++nres;
    }
    o_today.I("chk.res.n", nres);
    o_today.T("visitor.note", "");
}

} // namespace acnh
