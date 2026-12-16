// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_field_page.h"

#include <algorithm>
#include <iterator>
#include <array>
#include <cmath>

#include "mlb_field_art.h"

namespace MlbFieldPage {
namespace {

// the manifest's map area: the picture spans 0..MapUnits across and -MapUnits..0 up (the widget's y grows upwards)
constexpr float MapUnits = 2048;
// zoom steps over the whole island, the island's box padded by a little
constexpr std::array<float, 4> Zooms{1, 1.6f, 2.5f, 4};
constexpr float Pad = 0.02f;
// the manifest's marker slots; positions published in quarter map units, so a still brother's tiny drift redraws
// nothing
constexpr std::size_t IconSlots = 48;
constexpr float DirStep = 11.25f, DirSlack = 0.33f;
constexpr std::uint64_t MoveTicks = 4;

double Quantised(float v) {
    return std::round(v * 4) / 4;
}

// a tab's width at a step of its growth towards its picked width `wide`
int StepWidth(float wide, int step) {
    namespace A = MlbFieldArt;
    return static_cast<int>(A::TabW) + static_cast<int>(std::lround((wide - A::TabW) * (static_cast<float>(step) / A::TabSteps)));
}
// the tabs laid from the left like the sketch, the selected one wider (MlbFieldArt's sizes, wider still for a long
// name), the selected tab's top row on the page, the row's end (the bar's right end). A newly picked tab waits
// TabNameTicks for the old one's name to fade (the manifest's TAB_NAME_MS), then grows a share TabGrow of the way each
// tick while the old one shrinks back, and shows its name once grown TabNameAt of the way. A wide tab's taps reach its
// right end through a TabTapEnd px area (the manifest's TAB_TAP_END).
constexpr float TabLeft = 44, TabGap = 10, TabTop = 815, TabGrow = 0.3f, TabNameAt = 0.9f;
constexpr int TabRowEnd = 1227, TabTapEnd = 150;
// the manifest's slots that have the runtime make a wide tab's growth pictures ahead (TAB_PREFETCH)
constexpr int TabPrefetch = 40;
constexpr std::uint64_t TabNameTicks = 7;
// the bar's height (the manifest's BAR and TALL_BAR), taller under the Challenges section and a little less under the
// Missions one, up to the page's top under the Settings one; it grows or shrinks over BarTicks, the tabs riding on its top
constexpr int BarH = 164, TallBarH = 331, MissionBarH = 271, SettingsBarH = 960;
constexpr float BarTicks = 12;

void Int(const EdenDsmodHostApi& host, const std::string& name, std::int64_t v) {
    host.publish_i64(host.userdata, name.c_str(), v);
}
void Float(const EdenDsmodHostApi& host, const std::string& name, double v) {
    host.publish_f64(host.userdata, name.c_str(), v);
}
void Text(const EdenDsmodHostApi& host, const std::string& name, const std::string& v) {
    host.publish_text(host.userdata, name.c_str(), v.c_str());
}

} // namespace

bool Page::Tab(int tab) {
    if (tab == PipeTab) {
        // the game decides where the pipe can be used, as for its own ZR
        tabs_touched |= 1u << tab;
        pipe_asked = true;
        return true;
    }
    if (tab < MapSection || tab >= SectionCount || tab == PipeTab)
        return false;
    tabs_touched |= 1u << tab;
    if (tab == MapSection) {
        if (section.exchange(MapSection) == MapSection)
            Touch(MapTab);
    } else if (tab == OceanSection) {
        // the Ocean Map tab, opening it or again: the chart goes back to the ship
        section = OceanSection;
        ocean.Open();
    } else if (tab == ChallengeSection) {
        // the Challenges tab, opening it or again: the first challenge
        section = ChallengeSection;
        challenges.Open();
    } else if (tab == ItemSection) {
        // the Items tab, opening it or again: the first category, nothing picked
        section = ItemSection;
        items.Open();
    } else if (tab == GearSection) {
        // the Gear tab, opening it or again: the boots, nothing picked
        section = GearSection;
        gear.Open();
    } else if (tab == SettingsSection) {
        section = SettingsSection;
    } else if (tab == PlugSection) {
        // the Battle Plugs tab, opening it or again: nothing picked, the list at its top
        section = PlugSection;
        plugs.Open();
    } else {
        // the Missions tab, opening it or again: All, its first quest, the list at its top
        section = MissionSection;
        missions.Open();
    }
    return true;
}

bool Page::Touch(Button button) {
    if (button == ZoomIn || button == ZoomOut) {
        int z = zoom.load();
        const int next = z + (button == ZoomIn ? 1 : -1);
        if (next < 0 || next >= static_cast<int>(Zooms.size()) || !zoom.compare_exchange_strong(z, next))
            return false;
    }
    touched |= 1u << button;
    return true;
}

void Page::Sample(const EdenDsmodHostApi& host, const MlbGame::State& game, const std::string& lang, MlbAssets::Store& store) {
    const MlbGame::FieldMap& f = game.field;
    // the Map section and its tabs open with the pause menu and are not part of battles: else the page shows only its
    // backdrop
    const bool menu = game.menu_unlocked && !game.battle;
    // the Ocean Map section needs its tab (the chart opened by the story, on the ship or an island linked to it); a
    // battle brings back the Map section
    if ((section == OceanSection && !(menu && f.chart)) || (section == PlugSection && !(menu && f.plugs)) || (section == MissionSection && !(menu && f.missions)) ||
        ((section == ChallengeSection || section == ItemSection || section == GearSection || section == SettingsSection) && !menu))
        section = MapSection;
    const int picked = section.load();
    ++tick;
    // a tap on the Gold Pipe tab presses ZR once, while its tab is there and the game takes input
    press = pipe_asked.exchange(false) && menu && f.pipe && !game.event && !game.dialog && !game.pause_menu ? "zr" : "";
    // the bar takes the picked section's height (at once while hidden); a section shows once the bar has it, the
    // Challenges board at once
    const int want_h = picked == ChallengeSection ? TallBarH : picked == MissionSection ? MissionBarH : picked == SettingsSection ? SettingsBarH : BarH;
    if (!menu || !bar_placed)
        bar_h = bar_from = static_cast<float>(want_h), bar_to = want_h;
    else if (want_h != bar_to)
        bar_from = bar_h, bar_to = want_h, bar_since = tick;
    bar_placed = menu;
    if (bar_h != static_cast<float>(bar_to)) {
        const float q = std::min(1.0f, static_cast<float>(tick - bar_since) / BarTicks);
        bar_h = q >= 1 ? static_cast<float>(bar_to) : bar_from + (bar_to - bar_from) * q * q * (3 - 2 * q);
    }
    const bool settled = bar_h == static_cast<float>(bar_to);
    const int bar = static_cast<int>(std::lround(bar_h)), raise = bar - BarH;
    const bool ocean_on = menu && picked == OceanSection && settled;
    const bool on = menu && !f.map.empty() && picked == MapSection && settled;
    const bool challenges_on = menu && picked == ChallengeSection;
    // every touch brings back a view the player dragged or pinched, and presses its button in
    const unsigned t = touched.exchange(0);
    reset = t != 0;
    for (int b = 0; b < ButtonCount; ++b) {
        if (t >> b & 1)
            pushed[b] = tick;
        double scale = 1;
        if (const auto q = static_cast<double>(tick - pushed[b]); tick >= pushed[b] && q < 8)
            scale = q < 3 ? 1 - 0.08 * q / 3 : 0.92 + 0.08 * (q - 3) / 5;
        Int(host, "field.scale." + std::to_string(b), std::lround(scale * 1000));
    }
    const int level = zoom.load();
    const bool most = level >= static_cast<int>(Zooms.size()) - 1, least = level <= 0;
    Int(host, "bar.rest", menu && bar == BarH);
    Int(host, "bar.tall", menu && bar > BarH);
    Int(host, "bar.h", bar);
    Int(host, "tab.raise", -raise);
    Int(host, "field.on", on);
    Int(host, "field.on.zoom_in", on && !most);
    Int(host, "field.off.zoom_in", on && most);
    Int(host, "field.on.zoom_out", on && !least);
    Int(host, "field.off.zoom_out", on && least);
    Int(host, "map.on", on);
    Text(host, "map.image", on ? "module:mlb:map/" + f.map : std::string{});
    pins.Sample(host, game, on ? store.MapNumber(f.data) : 0, on);

    // the view: the island's box, or around the brothers when zoomed in, kept inside the island's box
    std::array<float, 4> box = store.MapBox(f.map).value_or(std::array<float, 4>{0, 0, 1, 1});
    box = {box[0] - Pad, box[1] - Pad, box[2] + Pad, box[3] + Pad};
    float x0 = box[0], y0 = box[1], x1 = box[2], y1 = box[3];
    const MlbGame::Brother& lead = f.mario.on ? f.mario : f.luigi;
    if (level > 0 && lead.on) {
        const float k = Zooms[static_cast<std::size_t>(level)];
        const float hw = (box[2] - box[0]) / (2 * k), hh = (box[3] - box[1]) / (2 * k);
        const float cx = std::clamp(lead.u, box[0] + hw, box[2] - hw), cy = std::clamp(lead.v, box[1] + hh, box[3] - hh);
        x0 = cx - hw, x1 = cx + hw, y0 = cy - hh, y1 = cy + hh;
    }
    Float(host, "map.vx0", x0 * MapUnits);
    Float(host, "map.vy0", -y1 * MapUnits);
    Float(host, "map.vx1", x1 * MapUnits);
    Float(host, "map.vy1", -y0 * MapUnits);
    // a still map redraws (and starts gliding to the new view) only when a value it draws from changes: a zoom step or a
    // touch changes this one, an unseen marker's position (the brothers' moves redraw it while they walk)
    if (level != shown_zoom || reset)
        ++view_seq, shown_zoom = level;
    Int(host, "map.view.seq", view_seq);

    for (std::size_t i = 0; i < IconSlots; ++i) {
        const std::string n = std::to_string(i);
        const bool shown = on && i < f.icons.size();
        Int(host, "map.icon.k" + n, shown);
        if (!shown)
            continue;
        Float(host, "map.icon.x" + n, Quantised(f.icons[i].u * MapUnits));
        Float(host, "map.icon.y" + n, Quantised(-f.icons[i].v * MapUnits));
        // the save block's letter follows the language
        Text(host, "map.icon.src" + n,
             "module:mlb:mapicon/" + std::to_string(f.icons[i].type) + (f.icons[i].type == MlbAssets::SaveBlockIcon ? "/" + lang : ""));
    }
    // Luigi first, so Mario is drawn over him. While they walk the markers move every fourth tick: each move redraws
    // the map, and a quarter second's steps read smoothly enough on a map
    const MlbGame::Brother* bros[2]{&f.luigi, &f.mario};
    for (int i = 0; i < 2; ++i) {
        const std::string n = std::to_string(i);
        const MlbGame::Brother& b = *bros[i];
        Int(host, "map.bro.k" + n, on && b.on);
        if (!on || !b.on)
            continue;
        if (tick % MoveTicks == 0 || shown_dir[i] < 0)
            shown_at[i][0] = Quantised(b.u * MapUnits), shown_at[i][1] = Quantised(-b.v * MapUnits);
        Float(host, "map.bro.x" + n, shown_at[i][0]);
        Float(host, "map.bro.y" + n, shown_at[i][1]);
        // a new arrow only once the facing is a third of a step past the shown one's sector
        int& dir = shown_dir[i];
        const float off = std::remainder(b.yaw - dir * DirStep, 360.0f);
        if (dir < 0 || std::fabs(off) > DirStep * (0.5f + DirSlack))
            dir = static_cast<int>(std::lround(b.yaw / DirStep)) % 32;
        Text(host, "map.bro.src" + n, std::string{"module:mlb:bro/"} + (i ? "m/" : "l/") + std::to_string(dir));
    }

    // the header: sea, island icon and name, objective
    Text(host, "hdr.sea", on && f.sea ? "module:mlb:hdr/sea/" + lang + "/" + std::to_string(f.sea) : std::string{});
    Text(host, "hdr.icon", on && f.island_icon >= 0 ? "module:mlb:hdr/icon/" + std::to_string(f.island_icon) : std::string{});
    Text(host, "hdr.island", on ? "module:mlb:hdr/island/" + lang + "/" + f.data : std::string{});
    Text(host, "hdr.goal", on && !f.objective.empty() ? "module:mlb:hdr/goal/" + lang + "/" + f.objective : std::string{});
    Text(host, "hint", "module:mlb:hint/" + lang);

    // the tabs the story has opened, laid from the left; the open section's one selected, a touched one's icon pressed
    // in; each tab is drawn at one of the body's widths, its neighbours always alongside
    namespace A = MlbFieldArt;
    const bool open[TabCount]{menu, menu && f.chart, menu, menu, menu, menu && f.plugs, menu && f.missions, menu && f.pipe, menu};
    const int selected = picked;
    // the room the row leaves the picked tab: the name pictures lay their tab as wide as the name needs within it
    const auto shown = static_cast<int>(std::count(std::begin(open), std::end(open), true));
    const int room = TabRowEnd - static_cast<int>(TabLeft) - (shown - 1) * static_cast<int>(A::TabW + TabGap);
    if (selected != shown_tab)
        from_tab = shown_tab, shown_tab = selected, shown_tab_since = tick;
    const std::uint64_t age = tick - shown_tab_since;
    const unsigned tapped = tabs_touched.exchange(0);
    float x = TabLeft;
    std::string names[TabCount];
    for (int k = 0; k < TabCount; ++k) {
        const std::string n = std::to_string(k);
        if (tapped >> k & 1)
            tab_pushed[k] = tick;
        const bool sel = k == selected;
        const std::string& name = names[k] = "tab/name/" + n + "/" + lang + "/" + std::to_string(room);
        // the width it has when picked (its name's, once that picture is made), kept while it shrinks back
        if (sel && open[k])
            tab_wide[k] = static_cast<float>(store.TabWidth(name).value_or(A::TabSelW));
        const float wide = tab_wide[k] > 0 ? tab_wide[k] : static_cast<float>(A::TabSelW);
        const float target = sel ? wide : static_cast<float>(A::TabW);
        float& w = tab_w[k];
        if (!tabs_placed || !open[k] || w <= 0)
            w = target;
        else if (age >= TabNameTicks)
            w = std::fabs(target - w) < 0.5f ? target : w + (target - w) * TabGrow;
        const int step = std::clamp(static_cast<int>(std::lround((w - A::TabW) / (wide - A::TabW) * A::TabSteps)), 0, A::TabSteps);
        const float p = static_cast<float>(step) / A::TabSteps;
        const int drawn = StepWidth(wide, step);
        // the dark (selected) body fades in as the tab starts to grow, and out of the old one as it starts to shrink
        const bool dark = !tabs_placed ? sel : sel ? age >= TabNameTicks : k == from_tab && age < TabNameTicks;
        Int(host, "tab.on." + n, open[k]);
        Int(host, "tab.x." + n, std::lround(x));
        // the body rises to the selected tab's height as it grows
        Int(host, "tab.by." + n, -std::lround(static_cast<float>(A::TabSelH - A::TabH) * p) - raise);
        Text(host, "tab.body." + n, "module:mlb:tab/body/0/" + std::to_string(drawn));
        Text(host, "tab.dark.src." + n, "module:mlb:tab/body/1/" + std::to_string(drawn));
        Int(host, "tab.dark." + n, open[k] && dark);
        const double scale = (A::TabIconIdle + (A::TabIconBox - A::TabIconIdle) * p) / A::TabIconBox * A::PushScale(tick, tab_pushed[k]);
        Int(host, "tab.ix." + n, std::lround(x + A::TabIconX(p) - A::TabIconBox / 2.0f));
        Int(host, "tab.iy." + n, std::lround(TabTop + A::TabIconY(p) - A::TabIconBox / 2.0f) - raise);
        Int(host, "tab.is." + n, std::lround(scale * 1000));
        Int(host, "tab.name." + n, open[k] && sel && p >= TabNameAt);
        Int(host, "tab.nx." + n, std::lround(x));
        Text(host, "tab.name.src." + n, "module:mlb:" + name);
        // taps land on the tab's own area, narrow or wide (up to its right end)
        Int(host, "tab.tw." + n, open[k] && sel);
        Int(host, "tab.tn." + n, open[k] && !sel);
        Int(host, "tab.ex." + n, std::lround(x) + drawn - TabTapEnd);
        if (open[k])
            x += static_cast<float>(drawn) + TabGap;
    }
    // a section's tab wider than TabSelW grows through widths of its own: their pictures are made ahead once its name
    // tells its width (the TabSelW ones are preloaded), so its first growth has them
    int pre = 0;
    for (int k = 0; k < SectionCount; ++k) {
        const auto wide = open[k] && k != PipeTab ? store.TabWidth(names[k]) : std::nullopt;
        if (!wide || *wide <= A::TabSelW)
            continue;
        for (int step = 1; step <= A::TabSteps && pre + 2 <= TabPrefetch; ++step)
            for (const char* body : {"module:mlb:tab/body/0/", "module:mlb:tab/body/1/"})
                Text(host, "tab.pre." + std::to_string(pre++), body + std::to_string(StepWidth(static_cast<float>(*wide), step)));
    }
    tabs_placed = menu;
    ocean_shown = ocean_on;
    ocean.Sample(host, game, ocean_on, lang);
    challenges.Sample(host, game.challenges, challenges_on, challenges_on && settled, lang);
    items.Sample(host, game.items, menu && picked == ItemSection && settled, lang, store);
    gear.Sample(host, game.items, game.gear, menu && picked == GearSection && settled, lang, store);
    plugs.Sample(host, game.items, game.plugs, menu && picked == PlugSection && settled, lang, store);
    missions.Sample(host, game.missions, menu && picked == MissionSection && settled, lang, store);
    settings.Sample(host, game.settings, menu && picked == SettingsSection && settled, lang);
}

} // namespace MlbFieldPage
