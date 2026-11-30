// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_settings_page.h"

#include <cmath>
#include <utility>

#include "mlb_field_art.h"

namespace MlbSettingsPage {
namespace {

// a value tapped stays shown this long at most while the game has not taken it
constexpr float AskedMs = 3000;

void Int(const EdenDsmodHostApi& host, const std::string& name, std::int64_t v) {
    host.publish_i64(host.userdata, name.c_str(), v);
}
void Text(const EdenDsmodHostApi& host, const std::string& name, const std::string& v) {
    host.publish_text(host.userdata, name.c_str(), v.c_str());
}

} // namespace

bool Page::Tap(Switch which, int value) {
    std::scoped_lock lock{mutex};
    if (which < 0 || which >= Switches || (value != 0 && value != 1))
        return false;
    State& s = states[which];
    s.pushed[value] = tick;
    const bool want = value == 1;
    if (want != s.asked.value_or(s.value))
        s.order = want, s.asked = want, s.asked_at = Clock::now();
    return true;
}

std::optional<bool> Page::TakeOrder(Switch which) {
    std::scoped_lock lock{mutex};
    return which >= 0 && which < Switches ? std::exchange(states[which].order, std::nullopt) : std::nullopt;
}

bool Page::TapHard(int column, int value) {
    std::scoped_lock lock{mutex};
    if (hard < 0 || column < 0 || column >= HardColumns || value < 0 || value >= HardValues)
        return false;
    hard_pushed[column][value] = tick;
    if (HardValue(hard, column) != value) {
        hard = (hard & ~(7 << (3 * column))) | value << (3 * column);
        hard_order = hard;
    }
    return true;
}

void Page::SetHard(int packed) {
    std::scoped_lock lock{mutex};
    hard = HardClamp(packed);
}

std::optional<int> Page::TakeHardOrder() {
    std::scoped_lock lock{mutex};
    return std::exchange(hard_order, std::nullopt);
}

void Page::Sample(const EdenDsmodHostApi& host, const MlbGame::Settings& state, bool on, const std::string& lang) {
    std::scoped_lock lock{mutex};
    ++tick;
    const bool known[Switches]{state.read, state.luigi_read}, value[Switches]{state.rumble, state.luigi};
    for (int w = 0; w < Switches; ++w) {
        const std::string i = std::to_string(w);
        State& s = states[w];
        Int(host, "settings.on." + i, on && known[w]);
        if (!on || !known[w])
            continue;
        s.value = value[w];
        if (s.asked && (*s.asked == s.value || std::chrono::duration<float, std::milli>(Clock::now() - s.asked_at).count() > AskedMs))
            s.asked.reset();
        const bool shown = s.asked.value_or(s.value);
        Text(host, "settings.panel." + i, "module:mlb:set/panel/" + i + "/" + lang);
        for (int k = 0; k < 2; ++k) {
            const std::string n = i + "." + std::to_string(k);
            Text(host, "settings.btn.src." + n, "module:mlb:set/btn/" + std::to_string(k) + "/" + lang + "/" + ((k == 1) == shown ? "1" : "0"));
            if (const double scale = MlbFieldArt::PushScale(tick, s.pushed[k]); scale != 1)
                Int(host, "settings.scale." + n, std::lround(scale * 1000));
        }
    }
    Int(host, "settings.hard.on", on && hard >= 0);
    if (!on || hard < 0)
        return;
    Text(host, "settings.hard.panel", "module:mlb:set/hard/" + lang);
    for (int c = 0; c < HardColumns; ++c)
        for (int k = 0; k < HardValues; ++k) {
            const std::string n = std::to_string(c) + "." + std::to_string(k);
            Text(host, "settings.hard.src." + n,
                 "module:mlb:set/hbtn/" + std::to_string(c) + "/" + std::to_string(k) + "/" + lang + "/" + (HardValue(hard, c) == k ? "1" : "0"));
            if (const double scale = MlbFieldArt::PushScale(tick, hard_pushed[c][k] ? hard_pushed[c][k] : ~0ull); scale != 1)
                Int(host, "settings.hard.scale." + n, std::lround(scale * 1000));
        }
}

} // namespace MlbSettingsPage
