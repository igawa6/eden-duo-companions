// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Small motions for the pages, all driven by the module's 60 Hz tick: icons that sway and bob,
// stars that twinkle now and then, numbers that count to a new value with a little hop, and
// the cards of a page sliding in one after another when the page opens.
#pragma once

namespace KflAnim {

/// Gentle sway in degrees (about the picture's bottom centre), +-SwayDeg, period SwayTicks.
/// `phase` 0..3 shifts icons apart so they do not move in step.
double Sway(int tick, int phase);
/// A slow breath: scale x1000 between 1000 - BreatheRise and 1000 + BreatheRise, period
/// BreatheTicks. Scaling is drawn smoothly, where a px offset this slow would step pixel by pixel.
int Breathe(int tick, int phase);
/// Scale x1000 of a twinkling star: 1000 at rest, a short swell to 1000 + TwinkleRise once per
/// TwinklePeriod ticks, at a different moment for each phase.
int Twinkle(int tick, int phase);
/// Whether card group `group` of a page shown for `ticks` ticks is in (slides in once, groups
/// one after another).
bool SlideIn(int ticks, int group);

constexpr double SwayDeg = 4.0;
constexpr int SwayTicks = 150;
constexpr int BreatheRise = 35;
constexpr int BreatheTicks = 110;
constexpr int TwinklePeriod = 150;
constexpr int TwinkleLength = 24;
constexpr int TwinkleRise = 180;
constexpr int SlideFirst = 2; ///< the page switches without a fade; its cards come right away
constexpr int SlideStep = 2;

/// A shown number that counts to its target. The first value is shown at once.
class Counter {
public:
    /// One tick toward `target`; returns the value to show.
    long long Step(long long target);
    /// Upward offset in px for the hop while counting (0 at rest).
    double Hop() const;
    bool Moving() const { return tick_ < Duration; }

    static constexpr int Duration = 36; ///< ticks for a count (0.6 s)
    static constexpr double HopPx = 8.0;

private:
    bool seen_{};
    long long from_{}, to_{}, shown_{};
    int tick_{Duration};
};

} // namespace KflAnim
