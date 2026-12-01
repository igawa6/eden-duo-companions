// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// One debounced open/close gate per overlay sheet (conversation, event sheets).
//
//   CLOSED --on x OnSamples in a row--> OPEN (epoch + 1)
//   OPEN   --off for OffMs (any on resets the timer)--> CLOSED
//   OPEN   --Dismiss() (tab / backdrop tap)--> OPEN but hidden for this epoch
//   any    --Force() (Today chip tap)--> OPEN (epoch + 1)
//
// An off-on blip inside one talk never re-raises the sheet: while OPEN, a short off only starts
// the close timer and the next on cancels it (same epoch, so a dismissed sheet stays dismissed);
// once CLOSED, only OnSamples fresh ons in a row open it again, as a new epoch.
#pragma once

#include <cstdint>

namespace acnh {

struct SheetGate {
    static constexpr int OnSamples = 2;      ///< stable on: this many on samples in a row
    static constexpr uint64_t OffMs = 600;   ///< stable off: this long without an on sample
    int on_n = 0;
    bool open = false;
    uint64_t off_ms = 0;                     ///< steady ms the current off run began (0 none)
    uint32_t epoch = 0, dismissed = 0;

    /// One sample; returns whether the sheet shows.
    bool Step(bool on, uint64_t now) {
        if (on) {
            off_ms = 0;
            if (!open && ++on_n >= OnSamples) {
                open = true;
                ++epoch;
            }
        } else {
            on_n = 0;
            if (open) {
                if (!off_ms)
                    off_ms = now ? now : 1;
                else if (now - off_ms >= OffMs) {
                    open = false;
                    off_ms = 0;
                }
            }
        }
        return Shown();
    }
    /// A tap that opens the sheet at once (Today chip): a new epoch.
    void Force() {
        open = true;
        ++epoch;
        on_n = OnSamples;
        off_ms = 0;
    }
    /// A tab or backdrop tap: hide this epoch; the next rise is a new epoch.
    void Dismiss() {
        if (open)
            dismissed = epoch;
    }
    bool Shown() const { return open && dismissed != epoch; }
};

} // namespace acnh
