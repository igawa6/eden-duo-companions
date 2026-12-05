// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace ffr {

struct MinimapSwitch {
    enum Mode { Shown, Zone, Auto } mode = Shown;
    bool known = false, hidden = false, field = false;
    bool pending = false, tapped = false;
    int map_id = -1;
    uint64_t inner = 0, old_inner = 0;
    uint64_t check_ms = 0, pressed_ms = 0, deadline = 0, arrival_ms = 0;

    bool Tap(uint64_t now) {
        if (!known || !field || pending) return false;
        mode = mode == Shown ? Zone : mode == Zone ? Auto : Shown;
        pending = hidden != (mode != Shown);
        tapped = pending;
        deadline = now + 1500;
        return true;
    }

    // One RS request at a time. A new widget on the same map (e.g. after a battle) is not a new zone.
    bool Observe(int map, uint64_t widget, bool collapsed, bool free, bool button_free, uint64_t now) {
        const bool changed_map = map > 0 && map_id > 0 && map != map_id;
        if (map > 0) map_id = map;
        if (changed_map) {
            pending = mode != Shown;
            if (mode == Zone) mode = Shown;
            tapped = false;
            deadline = 0;
            old_inner = inner;
            arrival_ms = now;
        }
        known = widget != 0;
        field = known && free;
        if (!known) return false;
        inner = widget;
        hidden = collapsed;

        // A map id can arrive one sample before the game replaces or resets its minimap.
        if (pending && !tapped && inner == old_inner && now - arrival_ms < 600) return false;
        if (pending && field && !deadline) deadline = now + 15000;
        const bool expired = deadline && now >= deadline;
        if (pending && (expired || (field && hidden == (mode != Shown)))) pending = false;
        if (!pending) {
            if (field && mode != Auto) mode = hidden ? Zone : Shown;
            return false;
        }
        const uint64_t pace = tapped ? 600 : 1500;
        if (!field || !button_free || now - pressed_ms <= pace) return false;
        pressed_ms = now;
        if (tapped) deadline = now + 600;  // accept the observed result before sending another tap
        return true;
    }

    const char* Icon() const {
        if (!known) return "btn:hud_na";
        if (mode == Auto) return hidden ? "btn:hud_auto_off" : "btn:hud_auto";
        return hidden ? "btn:hud_off" : "btn:hud";
    }
};

}  // namespace ffr
