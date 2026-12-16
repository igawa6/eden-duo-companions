// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_map_pins.h"

#include <algorithm>
#include <charconv>
#include <cmath>

namespace MlbMapPins {
namespace {

// the manifest's map area spans 0..MapUnits across and -MapUnits..0 up
constexpr float MapUnits = 2048;
// how near a tap must be to a pin's head (page px; the head sits HeadLift px above the needle's tip, the picked pin's
// arrow ArrowLift px), the pin button's middle, a planted pin's marker size and tip
constexpr float HitPx = 40, HeadLift = 34, ArrowLift = 72, ButtonX = 1142, ButtonY = 978, PinPx = 64, TipY = 0.9f;
// the count's digits: their pictures' width and their pitch
constexpr float DigitW = 40, DigitPitch = 28;
// a taken-back pin's flight to the button (samples)
constexpr int FlyTicks = 18;
// the game's autosave slot (VM_GAME_DATA_00, where a new game plays too) and the title menu's items
constexpr int AutoSlot = 0, Continue = 0, Beginning = 1;
// a pin in 26 bits, two to a flag's 52 (the runtime's derived values are doubles): map 8, u 9, v 9 (a map is 2048
// units across: four units to a step)
constexpr int CoordBits = 9, PinBits = 26;
// the bits the manifest hands over one action each: a flag being read (and its end marker), a dropped pin's "+"
constexpr int ReadBits = 2 * PinBits, ReadEnd = 64, AtBits = 22, AtYBits = 11;
constexpr float CoordMax = (1 << CoordBits) - 1;

void Int(const EdenDsmodHostApi& host, const std::string& name, std::int64_t v) {
    host.publish_i64(host.userdata, name.c_str(), v);
}
void Float(const EdenDsmodHostApi& host, const std::string& name, double v) {
    host.publish_f64(host.userdata, name.c_str(), v);
}
void Text(const EdenDsmodHostApi& host, const std::string& name, const std::string& v) {
    host.publish_text(host.userdata, name.c_str(), v.c_str());
}
double Quantised(float v) {
    return std::round(v * 4) / 4;
}

// the map as last drawn (the runtime's @map_view_*:field): page px = rect middle + (world - centre) * ppw, y up
struct View {
    double cx, cy, ppw, x, y, w, h;
};
bool ReadView(const EdenDsmodHostApi& host, View& v) {
    const auto get = [&](const char* name) { return host.get_f64(host.userdata, name, 0); };
    v = {get("@map_view_cx:field"), get("@map_view_cy:field"), get("@map_view_ppw:field"), get("@map_view_x:field"),
         get("@map_view_y:field"),  get("@map_view_w:field"),  get("@map_view_h:field")};
    return v.ppw > 0 && v.w > 0 && v.h > 0;
}

} // namespace

std::uint64_t Pins::Encode(const Pin& p) {
    if (p.map <= 0 || p.map > 255)
        return 0;
    const auto q = [](float f) { return static_cast<std::uint64_t>(std::lround(std::clamp(f, 0.0f, 1.0f) * CoordMax)); };
    return static_cast<std::uint64_t>(p.map) << (2 * CoordBits) | q(p.u) << CoordBits | q(p.v);
}

Pins::Pin Pins::Decode(std::uint64_t bits) {
    const auto coord = [](std::uint64_t q) { return static_cast<float>(q & ((1u << CoordBits) - 1)) / CoordMax; };
    return {static_cast<int>(bits >> (2 * CoordBits) & 0xFF), coord(bits >> CoordBits), coord(bits)};
}

bool Pins::Action(std::string_view action, std::int64_t argument) {
    if (action != "pin_drop" && action != "pin_at" && action != "pin_rd" && action != "pin_tap" && action != "pin_dir" && action != "pin_nz")
        return false;
    std::scoped_lock lock{queue_mutex};
    queue.emplace_back(std::string{action}, argument);
    return true;
}

int Pins::Next(int k) const {
    if (slot < 0 || slot >= Slots)
        return -1;
    for (k = std::max(k, 0); k < Words; ++k)
        if (listed[static_cast<std::size_t>(slot)] >> k & 1)
            return k;
    return -1;
}

int Pins::Left() const {
    const auto used = std::count_if(pins.begin(), pins.end(), [](const Pin& p) { return p.map > 0; });
    return Capacity - static_cast<int>(used) - (fly_tick >= 0 ? 1 : 0);
}

bool Pins::ToPage(const EdenDsmodHostApi& host, float u, float v, float& x, float& y) const {
    View view{};
    if (!ReadView(host, view))
        return false;
    x = static_cast<float>(view.x + view.w / 2 + (u * MapUnits - view.cx) * view.ppw);
    y = static_cast<float>(view.y + view.h / 2 - (-v * MapUnits - view.cy) * view.ppw);
    return true;
}

void Pins::Plant(const EdenDsmodHostApi& host, int map, std::int64_t at) {
    View view{};
    if (!loaded || map <= 0 || Left() <= 0 || at < 0 || !ReadView(host, view))
        return;
    // the "+" in page px, inside the map
    const double x = static_cast<double>(at / 4096), y = static_cast<double>(at % 4096);
    if (x < view.x || x >= view.x + view.w || y < view.y || y >= view.y + view.h)
        return;
    const double wx = view.cx + (x - (view.x + view.w / 2)) / view.ppw, wy = view.cy - (y - (view.y + view.h / 2)) / view.ppw;
    const float u = static_cast<float>(wx / MapUnits), v = static_cast<float>(-wy / MapUnits);
    if (u < 0 || u > 1 || v < 0 || v > 1)
        return;
    const auto free = std::find_if(pins.begin(), pins.end(), [](const Pin& p) { return p.map == 0; });
    if (free != pins.end())
        *free = {map, u, v}, picked = -1;
}

void Pins::Tap(const EdenDsmodHostApi& host, int map) {
    View view{};
    if (!loaded || map <= 0 || !ReadView(host, view)) {
        picked = -1;
        return;
    }
    // the pin whose head (or, picked, its arrow) is nearest the tap, within reach
    const double tx = host.get_f64(host.userdata, "@map_tap_x", 0), ty = host.get_f64(host.userdata, "@map_tap_y", 0);
    int hit = -1;
    double best = HitPx / view.ppw;
    for (int i = 0; i < Capacity; ++i) {
        const Pin& p = pins[static_cast<std::size_t>(i)];
        if (p.map != map)
            continue;
        const double x = p.u * MapUnits - tx, y = -p.v * MapUnits - ty;
        double d = std::hypot(x, y + HeadLift / view.ppw);
        if (i == picked)
            d = std::min(d, std::hypot(x, y + ArrowLift / view.ppw));
        if (d < best)
            best = d, hit = i;
    }
    if (hit < 0 || hit != picked) {
        picked = hit;
        return;
    }
    // the second tap: the pin flies back to the button
    Pin& p = pins[static_cast<std::size_t>(hit)];
    if (ToPage(host, p.u, p.v, fly_from[0], fly_from[1]))
        fly_tick = 0;
    p = {};
    picked = -1;
}

void Pins::Sample(const EdenDsmodHostApi& host, const MlbGame::State& game, int map, bool on) {
    ++tick;
    std::vector<std::pair<std::string, std::int64_t>> actions;
    {
        std::scoped_lock lock{queue_mutex};
        actions.swap(queue);
    }
    // this tick's handovers: a dropped pin's "+" (pin_at bits, pin_drop marking them complete), the bits of the flag
    // asked for (pin_rd, ReadEnd marking the end), the list of the flags holding pins
    bool dropped = false, read_done = false, tapped = false;
    std::uint64_t at_bits = 0, read_bits = 0;
    for (const auto& [action, argument] : actions) {
        if (action == "pin_drop")
            dropped = true;
        else if (action == "pin_tap")
            tapped = true;
        else if (action == "pin_at" && argument >= 0 && argument < AtBits)
            at_bits |= std::uint64_t{1} << argument;
        else if (action == "pin_rd" && argument == ReadEnd)
            read_done = true;
        else if (action == "pin_rd" && argument >= 0 && argument < ReadBits)
            read_bits |= std::uint64_t{1} << argument;
        else if (action == "pin_dir" && argument == 0)
            listing = {};
        else if (action == "pin_nz" && argument >= 0 && argument < Slots * Words)
            listing[static_cast<std::size_t>(argument / Words)] |= std::uint64_t{1} << (argument % Words);
        else if (action == "pin_dir" && argument == 1)
            listed = listing, list_seen = true;
    }
    // an autosave slot listed without pins holds none
    if (!auto_known && list_seen && !listed[AutoSlot])
        auto_words = {}, auto_known = true;

    // the title: Beginning starts a new game in the autosave slot with no pins (the slot the game still reports is
    // ignored until it changes: the first save into a file, or the title again); its load menu loads a save
    const bool field = !game.field.map.empty();
    if (game.title_level) {
        ignore_slot = -1;
        if (game.title && game.cursor >= 0 && game.cursor < static_cast<int>(game.menu.size()))
            title_pick = game.menu[static_cast<std::size_t>(game.cursor)];
        if (game.load_menu)
            title_pick = Continue;
    } else if (in_title && title_pick == Beginning) {
        pins = {}, saved = {}, read_k = 0, loaded = true, slot = AutoSlot, ignore_slot = game.save_slot;
        picked = fly_tick = -1, save_left = 0, save_to = 0, copy_pending = false;
    }
    in_title = game.title_level;

    // the save being played: a load (through the title or a loading screen) brings its own pins; a new slot without
    // one means the game saved into another file, which the pins follow
    if (game.title || game.title_level || game.loading)
        load_seen = true;
    if (game.title || game.title_level)
        title_seen = true;
    if (ignore_slot >= 0 && game.save_slot != ignore_slot)
        ignore_slot = -1;
    const int s = ignore_slot >= 0 ? slot : game.save_slot;
    const bool moved = s >= 0 && s < Slots && s != slot;
    if (moved) {
        if (slot < 0 || load_seen || !loaded) {
            loaded = false, read = {}, read_k = 0;
        } else {
            saved.fill(~std::uint64_t{});
        }
        slot = s, picked = -1;
    }
    if (field && !game.loading && !game.title)
        load_seen = false;
    // the game writes the autosave slot while its icon is up: the pins of the save being played go there too
    if (game.autosave && !autosave_seen)
        copy_pending = true;
    autosave_seen = game.autosave;
    // the save's flags that hold pins come back one a tick, as the bits the manifest hands over (a word asked for before
    // the slot changed belongs to the other save); read once the game is past its title (before it and on it the slot
    // is not yet the one the player loads) and the list has come
    if (slot >= 0 && !loaded && read_done && !moved && asked >= 0)
        read[static_cast<std::size_t>(asked)] = read_bits, read_k = asked + 1;
    asked = -1;
    const bool may_read = slot >= 0 && (title_seen || field) && !game.title && !game.title_level;
    if (may_read && !loaded && list_seen && Next(read_k) < 0) {
        for (int k = 0; k < Words; ++k) {
            const std::uint64_t w = read[static_cast<std::size_t>(k)];
            pins[static_cast<std::size_t>(2 * k)] = Decode(w);
            pins[static_cast<std::size_t>(2 * k + 1)] = Decode(w >> PinBits);
        }
        saved = read, save_left = 0, loaded = true;
        if (slot == AutoSlot)
            auto_words = read, auto_known = true;
    }

    // a drop is handed over until the manifest clears its flag (asked for here): plant it once
    if (dropped && !clearing)
        Plant(host, map, static_cast<std::int64_t>((at_bits >> AtYBits) * 4096 + (at_bits & ((1u << AtYBits) - 1))));
    clearing = dropped;
    if (tapped && on)
        Tap(host, map);
    if (picked >= 0 && pins[static_cast<std::size_t>(picked)].map != map)
        picked = -1;

    // the flags: read as above (the gate opens until the list has come); all 50 written for two ticks when one changed
    // (and into the autosave slot when the game autosaves, unless it already holds them), then the switches turned off
    // again before the manifest's gate closes
    busy = false;
    Int(host, "mlb.want.drop_clear", clearing);
    const bool reading = may_read && !loaded;
    if (reading && list_seen)
        asked = Next(read_k);
    Int(host, "mlb.want.pin_read", asked >= 0);
    if (asked >= 0) {
        Int(host, "pin.s", slot);
        Int(host, "pin.k", asked);
    }
    busy = reading;
    if (slot >= 0 && loaded) {
        std::array<std::uint64_t, Words> words{};
        for (int k = 0; k < Words; ++k) {
            const auto i = static_cast<std::size_t>(k);
            words[i] = Encode(pins[2 * i]) | Encode(pins[2 * i + 1]) << PinBits;
        }
        if (copy_pending && (!auto_known || words != auto_words))
            save_to |= 1u << AutoSlot, save_left = 2;
        copy_pending = false;
        for (int k = 0; k < Words; ++k) {
            const auto i = static_cast<std::size_t>(k);
            if (words[i] != saved[i])
                saved[i] = words[i], save_to |= 1u << slot, save_left = 2;
        }
        if (save_left > 0 && (save_to >> AutoSlot & 1))
            auto_words = words, auto_known = true;
        if (save_left > 0)
            for (int k = 0; k < Words; ++k)
                Int(host, "mlb.pin.word." + std::to_string(k), static_cast<std::int64_t>(words[static_cast<std::size_t>(k)]));
    }
    bool on_now = asked >= 0;
    for (int i = 0; i < Slots; ++i) {
        const bool sv = save_left > 0 && (save_to >> i & 1);
        Int(host, "mlb.pin.sv." + std::to_string(i), sv);
        on_now = on_now || sv;
    }
    busy = busy || on_now || switched;
    switched = on_now;
    if (save_left > 0 && --save_left == 0)
        save_to = 0;

    // the map's pins (the picked one apart, larger, with its arrow), the button, a pin flying back to it
    const bool shown = on && loaded && map > 0;
    Text(host, "pin.src", "module:mlb:pin/planted");
    int n = 0;
    for (int i = 0; shown && i < Capacity; ++i) {
        const Pin& p = pins[static_cast<std::size_t>(i)];
        if (p.map != map)
            continue;
        if (i == picked) {
            Int(host, "pin.pk", 1);
            Float(host, "pin.px", Quantised(p.u * MapUnits));
            Float(host, "pin.py", Quantised(-p.v * MapUnits));
            Text(host, "pin.psrc", "module:mlb:pin/picked");
            continue;
        }
        const std::string k = std::to_string(n++);
        Int(host, "pin.k" + k, 1);
        Float(host, "pin.x" + k, Quantised(p.u * MapUnits));
        Float(host, "pin.y" + k, Quantised(-p.v * MapUnits));
    }
    // the button (lit by the manifest while a pin is dragged out of it) and the count's digits centred under its pin
    const int left = loaded ? Left() : -1;
    const bool can = shown && left > 0;
    Text(host, "pin.btn", can ? "module:mlb:btn/pin/base" : "module:mlb:btn/pin/base/off");
    Int(host, "pin.can", can);
    const std::string digits = on && left >= 0 ? std::to_string(left) : std::string{};
    for (std::size_t i = 0; i < digits.size(); ++i) {
        const std::string n = std::to_string(i);
        Int(host, "pin.dn" + n, 1);
        Text(host, "pin.d" + n, std::string{"module:mlb:pin/digit/"} + digits[i]);
        Float(host, "pin.dx" + n, ButtonX + (static_cast<float>(i) - static_cast<float>(digits.size() - 1) / 2) * DigitPitch - DigitW / 2);
    }
    if (fly_tick >= 0) {
        const float t = static_cast<float>(fly_tick) / FlyTicks, e = t * t;
        const float x = fly_from[0] + (ButtonX - fly_from[0]) * e, y = fly_from[1] + (ButtonY - fly_from[1]) * e;
        Int(host, "pin.fly", 1);
        Float(host, "pin.fly_x", x - PinPx / 2);
        Float(host, "pin.fly_y", y - PinPx * TipY);
        if (++fly_tick > FlyTicks)
            fly_tick = -1;
    }
}

} // namespace MlbMapPins
