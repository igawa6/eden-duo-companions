// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_challenge_page.h"

#include <algorithm>
#include <cmath>

#include "mlb_field_art.h"

namespace MlbChallengePage {

bool Page::Tap(int cell) {
    if (cell < 0 || cell >= cells.load())
        return false;
    selected = cell;
    tapped |= 1u << cell;
    return true;
}

void Page::Sample(const EdenDsmodHostApi& host, const MlbGame::Challenges& state, bool on, bool info, const std::string& lang) {
    ++tick;
    const int n = on && state.read ? static_cast<int>(std::min<std::size_t>(state.look.size(), Slots)) : 0;
    cells = n;
    const unsigned taps = tapped.exchange(0);
    for (int i = 0; i < Slots; ++i)
        if (taps >> i & 1)
            pushed[i] = tick;
    host.publish_i64(host.userdata, "chal.on", on);
    if (!n)
        return;
    // only what shows is published: a value left out hides its widget (a scale left out is 1)
    const int sel = std::clamp(selected.load(), 0, n - 1);
    for (int i = 0; i < n; ++i) {
        const std::string num = std::to_string(i);
        const std::string src = "module:mlb:chal/cell/" + num + "/" + std::to_string(state.look[static_cast<std::size_t>(i)]);
        host.publish_text(host.userdata, ("chal.src." + num).c_str(), src.c_str());
        host.publish_i64(host.userdata, ("chal.cell." + num).c_str(), 1);
        if (const double k = MlbFieldArt::PushScale(tick, pushed[i]); k != 1)
            host.publish_i64(host.userdata, ("chal.scale." + num).c_str(), std::lround(k * 1000));
    }
    host.publish_i64(host.userdata, ("chal.focus." + std::to_string(sel)).c_str(), 1);
    // the selected challenge's info: one picture per look, a locked one's challenge to clear first, an open one's counter
    const auto at = static_cast<std::size_t>(sel);
    const int look = state.look[at];
    const int count = look == 1 && at < state.count.size() ? state.count[at] : 0;
    const int after = look == 0 && at < state.after.size() ? state.after[at] : -1;
    const std::string key = "module:mlb:chal/info/" + std::to_string(sel) + "/" + lang + "/" + std::to_string(look) + "/" +
                            std::to_string(count) + "/" + std::to_string(after);
    host.publish_text(host.userdata, "chal.info.src", key.c_str());
    host.publish_i64(host.userdata, "chal.info", info);
}

} // namespace MlbChallengePage
