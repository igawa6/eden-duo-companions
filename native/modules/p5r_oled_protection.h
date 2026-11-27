// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <chrono>
#include <optional>

namespace p5r_module {

class OledProtection {
public:
    using Clock = std::chrono::steady_clock;

    void Update(Clock::time_point now) {
        if (!view_started) {
            view_started = now;
        }
        active = now - *view_started >= ViewTime;
        if (active && !protection_started) {
            protection_started = now;
        }
        elapsed = protection_started
                      ? std::chrono::duration_cast<Milliseconds>(now - *protection_started)
                      : Milliseconds{-1};
    }

    bool Dismiss(Clock::time_point now) {
        if (!protection_started) {
            return false;
        }
        view_started = now;
        protection_started.reset();
        return true;
    }

    bool Active() const { return active; }
    std::chrono::milliseconds Elapsed() const { return elapsed; }

private:
    using Milliseconds = std::chrono::milliseconds;
    static constexpr std::chrono::minutes ViewTime{1};

    std::optional<Clock::time_point> view_started;
    std::optional<Clock::time_point> protection_started;
    bool active{};
    Milliseconds elapsed{-1};
};

} // namespace p5r_module
