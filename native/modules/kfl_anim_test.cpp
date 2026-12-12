// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The page motions: waves, twinkles, slide-in order and counting numbers.
#include "kfl_anim.h"

#include <cassert>
#include <cmath>
#include <cstdio>

namespace {
using namespace KflAnim;

void WavesStayInRangeAndDifferByPhase() {
    double lo = 1e9, hi = -1e9;
    for (int t = 0; t < 1000; ++t) {
        const double s = Sway(t, 0);
        const int b = Breathe(t, 2);
        assert(std::fabs(s) <= SwayDeg + 1e-9 && b >= 1000 - BreatheRise && b <= 1000 + BreatheRise);
        lo = std::fmin(lo, s), hi = std::fmax(hi, s);
    }
    assert(hi > SwayDeg * 0.9 && lo < -SwayDeg * 0.9); // it really moves
    assert(std::fabs(Sway(10, 0) - Sway(10, 1)) > 0.5);   // phases are apart
    assert(std::fabs(Sway(5, 0) - Sway(5 + SwayTicks, 0)) < 1e-9);
}

void TwinkleSwellsOncePerPeriod() {
    for (int phase = 0; phase < 4; ++phase) {
        int peaks = 0, peak_at = -1, max = 0;
        for (int t = 0; t < TwinklePeriod; ++t) {
            const int v = Twinkle(t, phase);
            assert(v >= 1000 && v <= 1000 + TwinkleRise);
            if (v > max)
                max = v, peak_at = t;
            peaks += v > 1000;
        }
        assert(max > 1000 + TwinkleRise / 2);
        assert(peaks > 0 && peaks <= TwinkleLength);
        assert(Twinkle(peak_at + TwinklePeriod, phase) == max);
    }
    int first = -1, second = -1;
    for (int t = 0; t < TwinklePeriod; ++t) {
        if (first < 0 && Twinkle(t, 0) > 1000)
            first = t;
        if (second < 0 && Twinkle(t, 1) > 1000)
            second = t;
    }
    assert(first != second);
}

void CardsSlideInOneAfterAnother() {
    assert(!SlideIn(0, 0) && !SlideIn(SlideFirst - 1, 0));
    assert(SlideIn(SlideFirst, 0) && !SlideIn(SlideFirst, 1));
    assert(SlideIn(SlideFirst + SlideStep, 1));
    assert(SlideIn(100000, 7));
}

void CounterShowsTheFirstValueAtOnce() {
    Counter c;
    assert(c.Step(4288) == 4288);
    assert(!c.Moving() && c.Hop() == 0.0);
}

void CounterCountsUpWithAHop() {
    Counter c;
    c.Step(100);
    long long last = 100;
    bool hopped = false;
    for (int t = 0; t < Counter::Duration; ++t) {
        const long long v = c.Step(160);
        assert(v >= last && v <= 160);
        last = v;
        hopped |= c.Hop() > 1.0;
        assert(c.Hop() >= 0.0 && c.Hop() <= Counter::HopPx + 1e-9);
    }
    assert(last == 160 && hopped);
    assert(c.Step(160) == 160 && !c.Moving() && c.Hop() == 0.0);
}

void CounterCountsDownAndRetargets() {
    Counter c;
    c.Step(50);
    for (int t = 0; t < 10; ++t)
        assert(c.Step(20) <= 50);
    long long v = 0;
    for (int t = 0; t < Counter::Duration; ++t)
        v = c.Step(30); // a new target mid-count starts from what is shown
    assert(v == 30);
}
} // namespace

int main() {
    WavesStayInRangeAndDifferByPhase();
    TwinkleSwellsOncePerPeriod();
    CardsSlideInOneAfterAnother();
    CounterShowsTheFirstValueAtOnce();
    CounterCountsUpWithAHop();
    CounterCountsDownAndRetargets();
    std::puts("kfl_anim_test: all passed");
}
