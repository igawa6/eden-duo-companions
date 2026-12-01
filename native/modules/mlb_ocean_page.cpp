// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_ocean_page.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <unordered_map>

#include "mlb_ship_art.h"

namespace MlbOceanPage {
namespace {

// the map widget's rect on the page (canvas px): the frame's inside
constexpr float ViewW = 1148, ViewH = 740;
// the ship is about to leave the view when it comes this close to its edge (a fraction of the view): the view then
// centres on it
constexpr float Margin = 0.1f;
// the reef atlas's cells (128 px, 8 across) and the island atlas's (280 px, 4 across)
constexpr std::uint32_t ReefCell = 128, ReefCells = 8, IslandCell = 280, IslandCells = 4;
constexpr std::string_view SaveKey = "chart/save/";
// a picture handed to the runtime is shown this many ticks later, once the runtime has filed it; one that never came
// is asked for again after RetryTicks
constexpr std::uint64_t SwapTicks = 12, RetryTicks = 600;
// the ship's marker moves every few ticks (each move redraws the map); its picture's middle stands a tenth of its size
// above its place, as the game's billboard
constexpr std::uint64_t ShipTicks = 4;
// the ship sails while it moved within SailTicks; its wake rolls on every WakeTicks (FastWakeTicks when fast)
constexpr std::uint64_t SailTicks = 30, WakeTicks = 12, FastWakeTicks = 4;
// a speed burst: stretched forwards, then back (ticks), lurching ahead up to BurstPush world units (a ship of 200)
constexpr std::uint64_t BurstStretch = 8, BurstRebound = 16, BurstTicks = 26;
constexpr float BurstPush = 12;
// a warp's flight (ticks from the warp): gathering itself, the take-off, the flight (the view following), the fall, the
// landing's squash and rebound; its lift (world units for a ship of 200): at take-off and the arc's height over it
constexpr std::uint64_t FlightSquash = 7, FlightLaunch = 15, FlightLand = 75, FlightFall = 84, FlightRebound = 90, FlightSettle = 96,
                        FlightEnd = 100;
constexpr float FlightLift = 70, FlightArc = 50;
// taps: a current is picked within TapReach px of its band; a toast ("can't go there", "select a current first",
// "trip confirmed") shows for ToastTicks
// the game's chart's sound effects: a current picked (its access panel popping up), a trip or warp decided, a trip
// called off, the speed changed
constexpr const char* PickSound = "Play_UI_ISLAND_ICONPOP2";
constexpr const char* DecideSound = "Play_UI_ISLAND_OCEANTRANSIT";
constexpr const char* CancelSound = "Play_SE_CANCEL";
constexpr const char* SpeedSound = "Play_FIELD_ACTION_SUCCESS_02";
constexpr float TapReach = 30;
constexpr std::uint64_t ToastTicks = 150;
// a trip ordered stays lit until the game has taken it, at most SentTicks
constexpr std::uint64_t SentTicks = 120;
// the route's light follows the ship: lit again once it has sailed GlowStep world units, at most every GlowTicks
constexpr float GlowStep = 150;
constexpr std::uint64_t GlowTicks = 60;
constexpr std::string_view GlowKey = "chart/glow/";

void Int(const EdenDsmodHostApi& host, const std::string& name, std::int64_t v) {
    host.publish_i64(host.userdata, name.c_str(), v);
}
void Float(const EdenDsmodHostApi& host, const std::string& name, double v) {
    host.publish_f64(host.userdata, name.c_str(), v);
}
void Text(const EdenDsmodHostApi& host, const std::string& name, const std::string& v) {
    host.publish_text(host.userdata, name.c_str(), v.c_str());
}

std::string Key(std::uint64_t version) {
    return "module:mlb:" + std::string{SaveKey} + std::to_string(version);
}

std::string GlowName(std::uint64_t version, int tile) {
    return "module:mlb:" + std::string{GlowKey} + std::to_string(version) + "/" + std::to_string(tile);
}

// chart/glow/<version>/<tile>
bool ParseGlow(std::string_view key, std::uint64_t& version, int& tile) {
    if (!key.starts_with(GlowKey))
        return false;
    const char* end = key.data() + key.size();
    const auto v = std::from_chars(key.data() + GlowKey.size(), end, version);
    if (v.ec != std::errc{} || v.ptr == end || *v.ptr != '/')
        return false;
    const auto t = std::from_chars(v.ptr + 1, end, tile);
    return t.ec == std::errc{} && t.ptr == end && tile >= 0 && tile < GlowTiles;
}

// the ship's pictures in turn (the manifest's ship_pictures): afloat, its poses, the water still, sailing and fast, a
// warp's shadow and splash
constexpr const char* Poses[]{"stretch", "rebound", "squash", "launch", "air"};
constexpr int PerHeading = 1 + std::size(Poses) + 1 + 2 * MlbShipArt::WakeFrames;
constexpr int ShipPictures = 4 * PerHeading + 1 + MlbShipArt::SplashFrames;

std::string ShipPicture(std::uint64_t n) {
    const int i = static_cast<int>(n % ShipPictures);
    if (i >= 4 * PerHeading)
        return i == 4 * PerHeading ? "chart/shadow" : "chart/splash/" + std::to_string(i - 4 * PerHeading - 1);
    const std::string h = std::to_string(i / PerHeading);
    const int k = i % PerHeading;
    if (k == 0)
        return "chart/ship/" + h;
    if (k <= static_cast<int>(std::size(Poses)))
        return "chart/ship/" + h + "/" + Poses[k - 1];
    if (k == static_cast<int>(std::size(Poses)) + 1)
        return "chart/water/" + h + "/still/0";
    const int w = k - static_cast<int>(std::size(Poses)) - 2;
    return "chart/water/" + h + (w < MlbShipArt::WakeFrames ? "/normal/" : "/fast/") + std::to_string(w % MlbShipArt::WakeFrames);
}

// the flags the chart picture reads: those that open its connections and show or hide its sea name boards
std::vector<std::string> PictureFlags(const MlbChart::Data& data) {
    std::vector<std::string> out;
    const auto add = [&](const std::string& f) {
        if (!f.empty() && f != "None" && std::find(out.begin(), out.end(), f) == out.end())
            out.push_back(f);
    };
    for (const auto& c : data.connects)
        std::for_each(c.required.begin(), c.required.end(), add);
    for (const auto& icon : data.icons)
        if (icon.kind == "NauticalChart3DIconSeaAreaBoard_C")
            add(icon.valid), add(icon.invalid);
    return out;
}

float Ease(float s) {
    s = std::clamp(s, 0.0f, 1.0f);
    return s * s * (3 - 2 * s);
}

} // namespace

MlbChart::Box GlowTile(int tile) {
    const float w = (MlbChart::WorldY1 - MlbChart::WorldY0) / GlowCols, h = (MlbChart::WorldX1 - MlbChart::WorldX0) / GlowRows;
    const float y0 = MlbChart::WorldY0 + static_cast<float>(tile % GlowCols) * w, x0 = MlbChart::WorldX0 + static_cast<float>(tile / GlowCols) * h;
    return {x0, x0 + h, y0, y0 + w};
}

MlbChart::State ChartState(const MlbGame::OceanChart& chart, const MlbChart::Data& data) {
    MlbChart::State state;
    state.flag = [&chart](std::string_view f) { return chart.Flag(f); };
    state.line = [&chart](std::string_view label) {
        const auto it = chart.lines.find(MlbGame::OceanLabel(label));
        if (it == chart.lines.end() || !it->second.discovered)
            return MlbChart::Line{MlbChart::Look::Hidden};
        return MlbChart::Line{it->second.rideable ? MlbChart::Look::Open : MlbChart::Look::Unavailable, it->second.complete, it->second.reached};
    };
    // a connection pair shows once either way is found; it is usable between sailable currents once its required flags
    // are set (the game draws it grey before)
    state.link = [&chart, &data](std::string_view label) {
        const auto c = std::find_if(data.connects.begin(), data.connects.end(), [&](const auto& x) { return x.label == label; });
        if (c == data.connects.end())
            return MlbChart::Link::Hidden;
        const auto found = [&](const std::string& l) {
            const auto it = chart.links.find(MlbGame::OceanLabel(l));
            return it != chart.links.end() && it->second;
        };
        if (!found(c->label) && !found(c->pair))
            return MlbChart::Link::Hidden;
        const auto rideable = [&](const std::string& l) {
            const auto it = chart.lines.find(MlbGame::OceanLabel(l));
            return it != chart.lines.end() && it->second.discovered && it->second.rideable;
        };
        const bool flags = std::all_of(c->required.begin(), c->required.end(), [&](const std::string& f) { return f.empty() || f == "None" || chart.Flag(f); });
        return rideable(c->from) && rideable(c->to) && flags ? MlbChart::Link::Open : MlbChart::Link::Unavailable;
    };
    // a hidden object is there but not found
    state.status = [&chart](std::string_view label) {
        const auto it = chart.objects.find(MlbGame::OceanLabel(label));
        return it == chart.objects.end() ? -1 : it->second.hidden ? 0 : it->second.status;
    };
    state.place = [&chart](std::string_view label) -> std::optional<MlbChart::Vec2> {
        const auto it = chart.objects.find(MlbGame::OceanLabel(label));
        return it == chart.objects.end() ? std::nullopt : std::optional{MlbChart::Vec2{it->second.x, it->second.y}};
    };
    state.island = [&chart](std::string_view label) {
        const auto it = chart.objects.find(MlbGame::OceanLabel(label));
        return it == chart.objects.end() ? std::pair<int, float>{-1, 0} : std::pair{it->second.icon, it->second.size};
    };
    state.mask = chart.mask;
    return state;
}

bool Page::Zoom(int step) {
    int l = level.load();
    const int next = l + step;
    if (next < 1 || next > MlbChart::Levels || !level.compare_exchange_strong(l, next))
        return false;
    touched |= step > 0 ? 1u : 2u;
    return true;
}

void Page::Sample(const EdenDsmodHostApi& host, const MlbGame::State& game, bool shown, const std::string& lang) {
    const MlbGame::Ocean& o = game.ocean;
    ++tick;
    std::shared_ptr<const MlbChart::Data> data_now;
    {
        std::scoped_lock lock{mutex};
        latest = o.chart, latest_version = o.version, latest_lang = lang;
        data_now = tables;
    }
    if (data_now && picture_flags.empty())
        picture_flags = PictureFlags(*data_now);
    const bool on = shown && o.on;
    Int(host, "ocean.on", shown);
    // the zoom buttons press in when touched and grey out at the zoom's ends
    const unsigned t = touched.exchange(0);
    reset = shown && (reopened.exchange(false) || t != 0);
    for (int b = 0; b < 2; ++b) {
        if (t >> b & 1)
            pushed[b] = tick;
        double scale = 1;
        if (const auto q = static_cast<double>(tick - pushed[b]); tick >= pushed[b] && q < 8)
            scale = q < 3 ? 1 - 0.08 * q / 3 : 0.92 + 0.08 * (q - 3) / 5;
        Int(host, "chart.scale." + std::to_string(b), std::lround(scale * 1000));
    }
    const int lv = level.load();
    Int(host, "chart.on.zoom_in", shown && lv < MlbChart::Levels);
    Int(host, "chart.off.zoom_in", shown && lv >= MlbChart::Levels);
    Int(host, "chart.on.zoom_out", shown && lv > 1);
    Int(host, "chart.off.zoom_out", shown && lv <= 1);
    Text(host, "chart.hint", "module:mlb:hint/ocean/" + lang);

    // the ship (in map units: world y across, world x up), its picture facing the way it sails. Each move of its marker
    // redraws the map: it moves once the ship has gone a pixel on screen (at the normal speed a few times a second), and
    // its wake rolls on by itself while it sails, slower at the normal speed
    const double view_ppw = host.get_f64(host.userdata, "@map_view_ppw:ocean", 0);
    const double ship_px = view_ppw > 0 ? view_ppw : ViewW / MlbChart::LevelWidth(lv, ViewW, ViewH);
    if (on && tick % ShipTicks == 0) {
        if (o.x != seen_x || o.y != seen_y)
            ship_moved_tick = tick;
        seen_x = o.x, seen_y = o.y;
    }
    if (on && (ship_heading < 0 || o.heading != ship_heading ||
               (tick % ShipTicks == 0 && std::max(std::fabs(o.x - ship_x), std::fabs(o.y - ship_y)) * ship_px >= 1)))
        ship_x = o.x, ship_y = o.y, ship_heading = o.heading;
    if (tick < ship_moved_tick + SailTicks && tick % (o.fast ? FastWakeTicks : WakeTicks) == 0)
        wake_frame = (wake_frame + 1) % MlbShipArt::WakeFrames;
    if (burst_tick && tick >= *burst_tick + BurstTicks)
        burst_tick.reset();
    if (flight_tick && tick >= *flight_tick + FlightEnd)
        flight_tick.reset();

    // the view: the whole chart in the overview; closer, still while the ship is well inside it, else centred on it; a
    // warp's flight takes it along to the landing
    const float width = MlbChart::LevelWidth(lv, ViewW, ViewH), height = width * ViewH / ViewW;
    bool moved = lv != shown_level;
    if (lv <= 1) {
        view_x = 0, view_y = 0;
    } else if (on && Flying()) {
        const float w = static_cast<float>(tick - *flight_tick);
        const float k = Ease((w - FlightLaunch) / (FlightLand - FlightLaunch));
        const float x = flight_view[0] + (flight_to[0] - flight_view[0]) * k, y = flight_view[1] + (flight_to[1] - flight_view[1]) * k;
        moved = moved || x != view_x || y != view_y;
        view_x = x, view_y = y;
    } else if (on && (reopen.exchange(false) || lv != shown_level || std::fabs(o.y - view_y) > width * (0.5f - Margin) ||
                      std::fabs(o.x - view_x) > height * (0.5f - Margin))) {
        moved = moved || view_x != o.x || view_y != o.y;
        view_x = o.x, view_y = o.y;
    }
    if (moved)
        ++view_seq, shown_level = lv;
    Float(host, "chart.vx0", view_y - width / 2);
    Float(host, "chart.vx1", view_y + width / 2);
    Float(host, "chart.vy0", view_x - height / 2);
    Float(host, "chart.vy1", view_x + height / 2);
    Int(host, "chart.view.seq", view_seq);

    // the chart picture: a new state is asked for under a new key (an unseen widget has the runtime fetch it), and shown
    // once the runtime has it
    // (one at a time: the next once the last is in, or a while after it went missing)
    if (shown && o.chart && o.version != judged) {
        // a state is judged once: islands drifting only move their markers (made here, cheaply)
        judged = o.version;
        same_picture = pictured && data_now && lang == pictured_lang && SamePicture(*pictured, *o.chart);
        if (same_picture)
            SetMarks(MakeMarks(*o.chart, *data_now, lang, nullptr), o.version);
    }
    if (shown && o.chart && !same_picture && o.version != asked && (delivered.load() == asked || tick >= asked_tick + RetryTicks))
        asked = o.version, asked_tick = tick, pictured = o.chart, pictured_lang = lang;
    Text(host, "chart.next", shown && asked ? Key(asked) : std::string{});
    Text(host, "chart.keep", shown ? "module:mlb:" + ShipPicture(tick) : std::string{});
    if (const std::uint64_t d = delivered.load(); d != landed)
        landed = d, landed_tick = tick;
    if (landed && landed != shown_picture && tick >= landed_tick + SwapTicks)
        shown_picture = landed;
    Text(host, "chart.image", shown_picture ? Key(shown_picture) : "module:mlb:clear");

    // taps and the route on the chart
    const auto ppw = host.get_f64(host.userdata, "@map_view_ppw:ocean", 0);
    const double px_per_unit = ppw > 0 ? ppw : ViewW / width;
    if (tapped.exchange(false) && on && data_now && o.chart) {
        const MlbChart::State state = ChartState(*o.chart, *data_now);
        // the tap's world point: map x is world y, map y world x
        const MlbChart::Vec2 at{static_cast<float>(host.get_f64(host.userdata, "@map_tap_y", 0)),
                                static_cast<float>(host.get_f64(host.userdata, "@map_tap_x", 0))};
        const std::string hit = MlbGame::OceanLabel(MlbChart::LineAt(*data_now, state, at, static_cast<float>(TapReach / px_per_unit)));
        const MlbChart::Look look = hit.empty() ? MlbChart::Look::Hidden : state.line(hit).look;
        if (hit.empty()) {
            picked.clear();
        } else if (look == MlbChart::Look::Unavailable) {
            // the game's own word for a current it cannot reach yet
            picked.clear(), toast = "unavailable", toast_until = tick + ToastTicks;
        } else if (hit == o.riding) {
            // the ship's own current: a trip under way is called off (the game's rule), else nothing to do
            picked.clear(), sent.clear();
            if (!o.target.empty() && o.target != o.riding)
                order = std::string{}, sounds.push_back(CancelSound);
        } else if (hit != picked) {
            picked = hit, picked_at = at, toast_until = 0;
            sounds.push_back(PickSound);
        } else {
            order = hit, sent = hit, sent_tick = tick, picked.clear();
            toast = "trip", toast_until = tick + ToastTicks;
            sounds.push_back(DecideSound);
        }
    }
    if (!sent.empty() && (o.target == sent || tick >= sent_tick + SentTicks))
        sent.clear();
    // the route lit up: to the picked current, else the trip under way (the game's own plan once it has one)
    const std::string going = !picked.empty() ? picked : !sent.empty() ? sent : o.target != o.riding ? o.target : std::string{};
    std::string lit = (picked.empty() ? "trip/" : "pick/") + going + "/" + o.moving;
    if (picked.empty() && sent.empty())
        for (const std::string& c : o.plan)
            lit += "/" + c;
    const bool sailed = std::hypot(o.x - glow_ship[0], o.y - glow_ship[1]) >= GlowStep && tick >= glow_tick + GlowTicks && !glow_next.version;
    if (on && data_now && o.chart && (lit != glow_for || (!going.empty() && sailed))) {
        glow_for = lit, glow_tick = tick, glow_ship = {o.x, o.y};
        Way way;
        const auto line = std::find_if(data_now->lines.begin(), data_now->lines.end(),
                                       [&](const auto& l) { return MlbGame::OceanLabel(l.label) == o.riding; });
        const auto to = std::find_if(data_now->lines.begin(), data_now->lines.end(),
                                     [&](const auto& l) { return MlbGame::OceanLabel(l.label) == going; });
        if (to != data_now->lines.end() && (line != data_now->lines.end() || !o.moving.empty())) {
            const MlbChart::State state = ChartState(*o.chart, *data_now);
            const bool own_plan = picked.empty() && sent.empty() && !o.plan.empty();
            way.picked = to->label, way.trip = picked.empty();
            // crossing a connection: from the ship to its end, then on from there
            const auto crossing = std::find_if(data_now->connects.begin(), data_now->connects.end(),
                                               [&](const auto& c) { return !o.moving.empty() && MlbGame::OceanLabel(c.label) == o.moving; });
            const auto landing = crossing == data_now->connects.end() ? data_now->lines.end()
                                 : std::find_if(data_now->lines.begin(), data_now->lines.end(), [&](const auto& l) { return l.label == crossing->to; });
            if (landing != data_now->lines.end()) {
                way.route = {{o.x, o.y}, MlbChart::AtDistance(*landing, crossing->to_distance)};
                if (landing != to) {
                    std::vector<std::string> rest;
                    bool after = false;
                    for (const std::string& c : o.plan) {
                        if (after)
                            rest.push_back(c);
                        after = after || c == o.moving;
                    }
                    const auto more = MlbChart::Route(*data_now, state, landing->label, crossing->to_distance, to->label,
                                                      own_plan && !rest.empty() ? &rest : nullptr);
                    if (more.empty())
                        way.route.clear();
                    way.route.insert(way.route.end(), more.begin(), more.end());
                }
            } else if (line != data_now->lines.end()) {
                way.route = MlbChart::Route(*data_now, state, line->label, MlbChart::DistanceAlong(*line, {o.x, o.y}), to->label,
                                            own_plan ? &o.plan : nullptr);
            }
        }
        // the tiles the light falls on
        GlowSet next{++glow_version, {}};
        if (const auto box = way.picked.empty() ? std::nullopt : MlbChart::GlowBox(*data_now, way.route, way.picked))
            for (int t = 0; t < GlowTiles; ++t) {
                const MlbChart::Box b = GlowTile(t);
                if (b.x0 < box->x1 && box->x0 < b.x1 && b.y0 < box->y1 && box->y0 < b.y1)
                    next.tiles.push_back(t);
            }
        {
            std::scoped_lock lock{mutex};
            ways[next.version] = std::move(way);
        }
        glow_next = std::move(next), glow_ready = 0;
    }
    // the coming tiles swap in a few ticks after the runtime has the last of them
    if (glow_next.version) {
        bool all = true;
        {
            std::scoped_lock lock{mutex};
            for (const int t : glow_next.tiles)
                all = all && glow_delivered.contains({glow_next.version, t});
        }
        if (all && !glow_ready)
            glow_ready = tick;
        if (all && (glow_next.tiles.empty() || tick >= glow_ready + SwapTicks)) {
            glow_shown = std::move(glow_next), glow_next = {};
            std::scoped_lock lock{mutex};
            std::erase_if(ways, [&](const auto& w) { return w.first < glow_shown.version; });
            std::erase_if(glow_delivered, [&](const auto& d) { return d.first < glow_shown.version; });
        }
    }
    const auto has = [](const GlowSet& g, int t) { return std::find(g.tiles.begin(), g.tiles.end(), t) != g.tiles.end(); };
    for (int t = 0; t < GlowTiles; ++t) {
        const std::string n = "chart.glow" + std::to_string(t);
        const std::string now = has(glow_shown, t) ? GlowName(glow_shown.version, t) : std::string{};
        Text(host, n, now);
        // one pixel under the frame has the runtime fetch the coming tiles (and keeps those on screen at hand)
        Text(host, n + ".next", has(glow_next, t) ? GlowName(glow_next.version, t) : now);
    }
    // the speed button (fast_on while normal, fast_off while fast) and the warp button, once the story gives them; the
    // warp needs a current picked first
    fast_shown = on && o.fast_unlocked, warp_shown = on && o.warp_unlocked;
    if (fast_tapped.exchange(false) && fast_shown)
        fast_order = !o.fast, pushed_more[0] = tick, sounds.push_back(SpeedSound);
    if (fast_order == true && !burst_tick)
        burst_tick = tick;
    if (warp_tapped.exchange(false) && warp_shown) {
        pushed_more[1] = tick;
        // the warp lands where the picked current was tapped (its nearest point)
        const auto line = data_now ? std::find_if(data_now->lines.begin(), data_now->lines.end(),
                                                  [&](const auto& l) { return MlbGame::OceanLabel(l.label) == picked; })
                                   : std::vector<MlbTables::DriftLine>::const_iterator{};
        if (picked.empty() || !data_now || line == data_now->lines.end()) {
            toast = "pick", toast_until = tick + ToastTicks;
        } else {
            warp_order = {picked, MlbChart::AtDistance(*line, MlbChart::DistanceAlong(*line, picked_at))};
            flight_tick = tick, flight_from = {ship_x, ship_y}, flight_to = warp_order->second, flight_view = {view_x, view_y};
            picked.clear(), sent.clear();
            sounds.push_back(DecideSound);
        }
    }
    Int(host, "chart.fast.on", fast_shown);
    Text(host, "chart.fast.src", std::string{"module:mlb:btn/"} + (o.fast ? "fast_off" : "fast_on"));
    Int(host, "chart.warp.on", warp_shown);
    for (int b = 0; b < 2; ++b) {
        double scale = 1;
        if (const auto q = static_cast<double>(tick - pushed_more[b]); tick >= pushed_more[b] && q < 8)
            scale = q < 3 ? 1 - 0.08 * q / 3 : 0.92 + 0.08 * (q - 3) / 5;
        Int(host, std::string{"chart.scale."} + (b ? "warp" : "fast"), std::lround(scale * 1000));
    }
    // the toast over the chart's foot, else a picked current's "tap it again"
    const bool toasting = shown && tick < toast_until, again = shown && !picked.empty();
    if (toasting || again)
        pill = toasting ? toast : "again";
    Int(host, "chart.toast.on", toasting || again);
    Text(host, "chart.toast", pill.empty() ? std::string{} : "module:mlb:chart/toast/" + pill + "/" + lang);

    // the markers: those of the picture on screen and the ship, close up or in the overview
    std::scoped_lock lock{mutex};
    const bool wide = lv <= 1;
    for (int g = 0; g < GroupCount; ++g) {
        const bool level_shows = g == Reefs || (g == World || g == WideIslands || g == WideWater || g == WideShip || g == WidePins) == wide;
        const bool ship = g == Ship || g == WideShip, water = g == Water || g == WideWater;
        if ((ship || water) && on) {
            // the ship stands on its waterline (the marker's anchor); its lift grows with its size in this zoom
            const ShipLook l = Look(o);
            const float lift = ship ? l.lift * GroupSizes[g] / GroupSizes[Ship] : 0;
            marks[g] = {{"module:mlb:" + (ship ? l.ship : l.water), l.y, l.x + lift}};
        } else if (ship || water) {
            marks[g].clear();
        }
        for (int i = 0; i < GroupSlots[g]; ++i) {
            const std::string n = GroupNames[g] + std::to_string(i);
            const bool there = shown && level_shows && i < static_cast<int>(marks[g].size());
            Int(host, "chart." + n + ".k", there);
            if (!there)
                continue;
            const Slot& s = marks[g][static_cast<std::size_t>(i)];
            Float(host, "chart." + n + ".x", s.x);
            Float(host, "chart." + n + ".y", s.y);
            Text(host, "chart." + n + ".src", s.src);
        }
    }
}

std::optional<MlbArt::Image> Page::Picture(std::string_view key, MlbAssets::Store& store) {
    std::uint64_t version{};
    int tile{};
    failure.clear();
    if (ParseGlow(key, version, tile)) {
        Way way;
        {
            std::scoped_lock lock{mutex};
            const auto it = ways.find(version);
            if (it == ways.end())
                return failure = "gone", std::nullopt;
            way = it->second;
        }
        if (!data)
            return failure = "no tables", std::nullopt;
        return MlbChart::Highlight(*data, way.route, way.picked, way.trip, GlowTile(tile),
                                   2048 / (MlbChart::WorldY1 - MlbChart::WorldY0));
    }
    if (!key.starts_with(SaveKey) || std::from_chars(key.data() + SaveKey.size(), key.data() + key.size(), version).ec != std::errc{})
        return failure = "bad key", std::nullopt;
    std::shared_ptr<const MlbGame::OceanChart> chart;
    std::string lang;
    std::uint64_t chart_version{};
    {
        std::scoped_lock lock{mutex};
        chart = latest, lang = latest_lang, chart_version = latest_version;
    }
    if (!chart)
        return failure = "no state", std::nullopt;
    if (!data) {
        data = store.ChartData();
        std::scoped_lock lock{mutex};
        tables = std::make_shared<const MlbChart::Data>(*data);
    }
    if (!lit)
        lit = store.Make("chart/lit");
    if (!dark)
        dark = store.Make("chart/dark");
    if (!lit || !dark || data->lines.empty())
        return failure = std::string{"missing"} + (lit ? "" : " lit") + (dark ? "" : " dark") + (data->lines.empty() ? " tables" : ""), std::nullopt;
    const MlbChart::State state = ChartState(*chart, *data);
    MlbArt::Image paper = *lit;
    MlbChart::Currents(paper, *data, state);
    MlbArt::Image out = MlbChart::Explore(paper, *dark, state.mask);
    // the name boards lie on the sea
    std::vector<MlbChart::Mark> boards;
    Marks next = MakeMarks(*chart, *data, lang, &boards);
    for (const MlbChart::Mark& m : boards)
        if (const auto pic = store.UiTexture(m.art))
            MlbChart::Lay(out, m, MlbChart::Tinted(*pic, m.tint));
    SetMarks(std::move(next), chart_version);
    return out;
}

Page::Marks Page::MakeMarks(const MlbGame::OceanChart& chart, const MlbChart::Data& data, const std::string& lang,
                           std::vector<MlbChart::Mark>* boards) const {
    const MlbChart::State state = ChartState(chart, data);
    Marks next;
    for (const int lv : {1, MlbChart::OpeningLevel})
        for (const MlbChart::Mark& m : MlbChart::Marks(data, state, lv, lang)) {
            const auto cell = [&](std::uint32_t size, std::uint32_t across) { return m.cell[0] / size + m.cell[1] / size * across; };
            if (m.kind == MlbChart::Kind::Board && m.tint == MlbChart::Tint::WorldName) {
                // the world's name shows only in the overview: a marker of its own
                next[World].push_back({"module:mlb:chart/world/" + lang, m.at[1], m.at[0]});
                continue;
            }
            if (m.kind == MlbChart::Kind::Board) {
                if (lv == 1 && boards)
                    boards->push_back(m);
                continue;
            }
            Group g{};
            std::string src;
            if (m.kind == MlbChart::Kind::Reef) {
                if (lv != 1)
                    continue;
                g = Reefs, src = "chart/reef/" + std::to_string(cell(ReefCell, ReefCells)) + "/" + std::to_string(std::lround(m.width));
            } else if (m.art.ends_with("UiTX_Icon_Island_Large")) {
                g = m.kind == MlbChart::Kind::Island ? (lv == 1 ? WideIslands : Islands) : (lv == 1 ? WidePins : Pins);
                src = "chart/island/" + std::to_string(cell(IslandCell, IslandCells));
            } else {
                g = lv == 1 ? WidePins : Pins, src = "chart/pin";
            }
            if (static_cast<int>(next[g].size()) < GroupSlots[g])
                next[g].push_back({"module:mlb:" + src, m.at[1], m.at[0]});
        }
    return next;
}

void Page::SetMarks(Marks&& next, std::uint64_t version) {
    std::scoped_lock lock{mutex};
    if (version < marks_version)
        return;
    marks_version = version;
    for (int g = 0; g < GroupCount; ++g)
        if (g != Ship && g != WideShip && g != Water && g != WideWater)
            marks[g] = std::move(next[g]);
}

bool Page::SamePicture(const MlbGame::OceanChart& a, const MlbGame::OceanChart& b) const {
    return a.mask == b.mask && a.lines == b.lines && a.links == b.links &&
           std::all_of(picture_flags.begin(), picture_flags.end(), [&](const std::string& f) { return a.Flag(f) == b.Flag(f); });
}

void Page::Delivered(std::string_view key) {
    std::uint64_t version{};
    if (int tile{}; ParseGlow(key, version, tile)) {
        std::scoped_lock lock{mutex};
        glow_delivered.emplace(version, tile);
    } else if (key.starts_with(SaveKey) && std::from_chars(key.data() + SaveKey.size(), key.data() + key.size(), version).ec == std::errc{})
        delivered = version;
}

bool Page::Flying() const {
    return flight_tick && tick >= *flight_tick + FlightLaunch && tick < *flight_tick + FlightFall;
}

Page::ShipLook Page::Look(const MlbGame::Ocean& o) const {
    const int h = ship_heading & 3;
    const bool sailing = tick < ship_moved_tick + SailTicks;
    ShipLook l{ship_x, ship_y, 0, h, "chart/ship/" + std::to_string(h),
               "chart/water/" + std::to_string(h) + "/" + (!sailing ? "still" : o.fast ? "fast" : "normal") + "/" +
                   std::to_string(sailing ? wake_frame : 0)};
    const auto pose = [&](const char* name) { l.ship = "chart/ship/" + std::to_string(l.heading) + "/" + name; };
    if (flight_tick) {
        // the warp: the game has the ship at its landing already; the picture flies it there
        const auto w = static_cast<float>(tick - *flight_tick);
        const int across = flight_to[1] < flight_from[1] ? 3 : 1;
        if (w < FlightSquash) {
            l.x = flight_from[0], l.y = flight_from[1];
            pose("squash");
            return l;
        }
        if (w < FlightFall) {
            const float s = Ease((w - FlightLaunch) / (FlightLand - FlightLaunch));
            l.x = flight_from[0] + (flight_to[0] - flight_from[0]) * s, l.y = flight_from[1] + (flight_to[1] - flight_from[1]) * s;
            l.heading = w < FlightLaunch ? h : across;
            l.lift = w < FlightLaunch ? FlightLift * (w - FlightSquash) / (FlightLaunch - FlightSquash)
                     : w < FlightLand ? FlightLift + FlightArc * std::sin(3.14159265f * s)
                                      : FlightLift * (1 - (w - FlightLand) / (FlightFall - FlightLand));
            pose(w < FlightLaunch ? "launch" : "air");
            l.water = "chart/shadow";
            return l;
        }
        // landed: squashed, then back to shape, the water splashing round
        if (w < FlightRebound)
            pose("squash");
        else if (w < FlightSettle)
            pose("rebound");
        if (const auto f = static_cast<int>((w - FlightFall) / ShipTicks); f < MlbShipArt::SplashFrames)
            l.water = "chart/splash/" + std::to_string(f);
        else
            l.water = "chart/water/" + std::to_string(h) + "/still/0";
        return l;
    }
    if (burst_tick) {
        // the faster sailing switched on: stretched forwards, lurching ahead, then back to shape
        const auto b = static_cast<float>(tick - *burst_tick);
        if (b < BurstStretch)
            pose("stretch");
        else if (b < BurstRebound)
            pose("rebound");
        const float push = BurstPush * std::sin(3.14159265f * std::min(b / (BurstTicks - 2), 1.0f));
        l.y += h == 1 ? push : h == 3 ? -push : 0, l.x += h == 0 ? push : h == 2 ? -push : 0;
    }
    return l;
}

} // namespace MlbOceanPage
