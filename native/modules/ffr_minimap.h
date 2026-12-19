// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace ffr {

// The game's minimap on the top screen: shown or hidden, as the player last left it (by RS, or by the Map tab's switch). The game
// shows it again by itself (a new zone, a battle, a scene); a player who hid it keeps it hidden until they show it themselves.
// Nothing tells who switched it, so a change counts as the player's only when it came with nothing else: in the field, some time
// after it was entered, and with the same place, widget and field for a second after it. The game never hides it, so a hidden one is
// the player's choice as soon as two samples show it.
struct MinimapSwitch {
    static constexpr uint64_t kSettleMs = 3000;   // after an arrival, a minimap that shows is the game's doing
    static constexpr uint64_t kConfirmMs = 1000;  // showing it is the player's doing once nothing else changed for this long
    static constexpr uint64_t kHideMs = 150;      // and hiding it, after this long
    static constexpr uint64_t kArriveMs = 600;    // a map id can arrive before the game replaces or resets its minimap
    static constexpr uint64_t kPaceMs = 1500;     // between two presses that hide it again
    static constexpr int kMaxTries = 8;           // presses in one arrival (then the choice waits for the next)

    bool known = false, hidden = false, field = false;
    bool want_hidden = false;
    bool pending = false;     // a tap's press is still to send, or to show its result
    bool tapped = false;      // the press Observe just asked for is a tap's (it has a sound)
    bool candidate = false;   // a change that may be the player's, seen at candidate_ms
    int map_id = -1, area_id = -1, tries = 0;
    uint64_t inner = 0;
    uint64_t check_ms = 0, pressed_ms = 0, arrival_ms = 0, candidate_ms = 0, deadline = 0;

    bool Restoring() const { return known && field && want_hidden && !hidden && !candidate && !pending && tries < kMaxTries; }

    bool Tap(uint64_t now) {
        if (!known || !field || pending || Restoring()) return false;
        want_hidden = !hidden;
        pending = true, candidate = false;
        tries = 0;
        deadline = now + 1500;
        return true;
    }

    // One sample of the game's minimap. True: press RS now.
    bool Observe(int map, int area, uint64_t widget, bool collapsed, bool free, bool button_free, uint64_t now) {
        tapped = false;
        const bool ready = widget && free && map > 0;
        bool arrived = ready && (!field || widget != inner);
        if (map > 0) {
            arrived = arrived || (map_id > 0 && map != map_id) || (area >= 0 && area_id >= 0 && area != area_id);
            map_id = map;
            if (area >= 0) area_id = area;
        }
        const bool flipped = field && ready && !arrived && collapsed != hidden;
        known = widget != 0;
        field = ready;
        if (known) inner = widget, hidden = collapsed;
        if (arrived) {
            arrival_ms = now, tries = 0;
            candidate = false, pending = false;  // (whatever changed just before came with the arrival: not the player's)
        }
        if (!field) {
            candidate = pending = false;
            return false;
        }
        if (pending && (hidden == want_hidden || now >= deadline)) {
            // a press that did not take: to show it, the player can tap again; to hide it, the tries below go on
            if (hidden != want_hidden && !want_hidden) want_hidden = hidden;
            pending = false;
        } else if (!pending && hidden == want_hidden) {
            candidate = false;
        } else if (!pending && !candidate) {
            const bool settled = now - arrival_ms >= kSettleMs && (!pressed_ms || now - pressed_ms >= kPaceMs);
            candidate = hidden || (flipped && settled);
            candidate_ms = now;
        }
        if (candidate) {
            if (now - candidate_ms < (hidden ? kHideMs : kConfirmMs)) return false;
            want_hidden = hidden, candidate = false;
        }
        if (hidden == want_hidden || !button_free) return false;
        if (pending) {
            if (pressed_ms >= deadline - 1500) return false;  // (one press a tap)
            tapped = true;
        } else if (!want_hidden || tries >= kMaxTries || now - arrival_ms < kArriveMs || (pressed_ms && now - pressed_ms < kPaceMs)) {
            return false;  // (the companion only ever hides it again by itself, it never shows it)
        }
        ++tries;
        pressed_ms = now;
        return true;
    }

    const char* Icon() const { return !known ? "btn:hud_na" : hidden ? "btn:hud_off" : "btn:hud"; }
};

}  // namespace ffr
