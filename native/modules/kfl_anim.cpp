// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "kfl_anim.h"

#include <cmath>

namespace KflAnim {
namespace {
constexpr double Pi = 3.14159265358979323846;

double Wave(int tick, int phase, int period) {
    return std::sin(2.0 * Pi * (static_cast<double>(tick % period) / period + phase / 4.0));
}
} // namespace

double Sway(int tick, int phase) {
    return SwayDeg * Wave(tick, phase, SwayTicks);
}

int Breathe(int tick, int phase) {
    return 1000 + static_cast<int>(std::lround(BreatheRise * Wave(tick, phase, BreatheTicks)));
}

int Twinkle(int tick, int phase) {
    // each phase swells at its own moment of the period (37 ticks apart)
    const int p = (tick + phase * 37) % TwinklePeriod;
    if (p >= TwinkleLength)
        return 1000;
    return 1000 + static_cast<int>(std::lround(TwinkleRise * std::sin(Pi * p / TwinkleLength)));
}

bool SlideIn(int ticks, int group) {
    return ticks >= SlideFirst + group * SlideStep;
}

long long Counter::Step(long long target) {
    if (!seen_) {
        seen_ = true;
        from_ = to_ = shown_ = target;
        tick_ = Duration;
        return shown_;
    }
    if (target != to_) { // a new value: count from what is shown now
        from_ = shown_;
        to_ = target;
        tick_ = 0;
    }
    if (tick_ < Duration) {
        ++tick_;
        const double x = static_cast<double>(tick_) / Duration;
        const double eased = 1.0 - (1.0 - x) * (1.0 - x) * (1.0 - x);
        shown_ = tick_ == Duration ? to_ : from_ + std::llround(static_cast<double>(to_ - from_) * eased);
    }
    return shown_;
}

double Counter::Hop() const {
    return tick_ < Duration ? HopPx * std::sin(Pi * tick_ / Duration) : 0.0;
}

} // namespace KflAnim
