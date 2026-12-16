// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_title.h"

#include <algorithm>
#include <cmath>

namespace MlbTitle {
namespace {

constexpr double Pi = 3.141592653589793;
constexpr double Crest = 67.5; // the wave strip repeats every 67.5 px
// the front strip's ripples (one every two crests, on alternating rows) repeat every 270 px
constexpr double RippleSpan = 270;
// every motion repeats within 19.2 s (1152 ticks): crests and bobbing 2.4 s, rocking 4.8 s, front ripples 6.4 s
constexpr std::uint64_t Loop = 1152;
// ticks between a cursor press and the next step (the game moves its cursor within a few frames)
constexpr int StepTicks = 10, MaxSteps = 6;
// the page's invisible boost group animates for 5 s per flip: flipping it every 3 s keeps it moving (even when
// the game runs a little slow), so the host draws the page at 60 Hz instead of 30
constexpr std::uint64_t BoostTicks = 180;
// from the second button's place to the first's (manifest BUTTONS)
constexpr std::int64_t ButtonRise = -203;

double Wave(double t, double period, double phase = 0) {
    return std::sin(2 * Pi * t / period + phase);
}

} // namespace

void Page::Tap(int button) {
    if (button >= 0 && button <= 2)
        tapped = button;
}

void Page::Sample(const EdenDsmodHostApi& host, const MlbGame::State& game, const std::string& language) {
    auto pub = [&](const char* name, std::int64_t v) { host.publish_i64(host.userdata, name, v); };
    // the page: the title (any of its scenes, its save menu, until its level is left), the field's loading
    // screens (not the battle ones) and pre-rendered movies
    const bool loading = game.loading && !game.battle_loading;
    on = game.title || game.title_level || loading || game.movie;
    // the sea moves only while the page shows (the runtime's first page, from the boot until it is asked for, and whenever
    // it is asked for): its values still while the game page is up, which then has nothing to look at again on each tick
    asked = asked || on;
    const bool up = on || !asked;
    if (up)
        tick = (tick + 1) % (Loop * 1000);
    const double t = static_cast<double>(tick % Loop) / 60;

    // back sea: a crest per 2.4 s to the left, bobbing opposite the front sea (a crest per 1.6 s)
    pub("sea.back.x", -std::lround(std::fmod(t * Crest / 2.4, Crest)));
    pub("sea.back.y", std::lround(5 * Wave(t, 2.4, Pi)));
    pub("sea.front.x", -std::lround(std::fmod(t * Crest / 1.6, RippleSpan)));
    pub("sea.front.y", std::lround(5 * Wave(t, 2.4)));
    // the island floats and rocks between the two
    pub("isl.y", std::lround(7 * Wave(t, 2.4, 0.6)));
    host.publish_f64(host.userdata, "isl.r", 2 * Wave(t, 4.8));

    if (up && tick % BoostTicks == 0)
        boost = !boost;
    pub("title.boost", boost ? 1 : 0);
    // the warm white for the title's menus, black for loading screens, movies and the title's notice; the moments
    // with no menu in between (the title menu hands over to its load menu after half a second) keep the colour
    // they had: the page's black layer fades between the two
    const bool menu = game.title && game.scene == MlbGame::TitleMenu;
    const bool cutscene = game.title && (game.scene == MlbGame::OpeningMovie || game.scene == MlbGame::PrepareOpeningMovie ||
                                         game.scene == MlbGame::NoticeAutoSave);
    if (menu || game.load_menu)
        dark = false;
    else if (loading || cutscene || game.notice || game.movie)
        dark = true;
    pub("title.dark", dark ? 1 : 0);
    // logo and buttons wait for the language, so no other language's logo ever shows
    const bool lang = !language.empty();
    if (lang) {
        host.publish_text(host.userdata, "title.logo", ("module:mlb:title/logo/" + language).c_str());
        host.publish_text(host.userdata, "title.btn.0", ("module:mlb:title/btn/" + language + "/0").c_str());
        host.publish_text(host.userdata, "title.btn.1", ("module:mlb:title/btn/" + language + "/1").c_str());
        host.publish_text(host.userdata, "title.btn.2", ("module:mlb:title/btn/" + language + "/2").c_str());
    }
    // the buttons the game's own menu has, while that menu is up, and the notice's OK
    auto row = [&](int item) {
        const auto it = std::find(game.menu.begin(), game.menu.end(), static_cast<std::uint8_t>(item));
        return it == game.menu.end() ? -1 : static_cast<int>(it - game.menu.begin());
    };
    const bool shown[3]{menu && lang && row(MlbGame::Continue) >= 0, menu && lang && row(MlbGame::Beginning) >= 0,
                        game.notice && lang};
    pub("title.btn.on.0", shown[0] ? 1 : 0);
    pub("title.btn.on.1", shown[1] ? 1 : 0);
    pub("title.btn.on.2", shown[2] ? 1 : 0);
    // without a save the game's menu has New Game alone, on its first row: so does the page
    pub("title.btn.y.1", shown[1] && !shown[0] ? ButtonRise : 0);
    // the logo shows where the buttons do not: loading screens, cutscenes and the title's other moments
    pub("title.logo.on", lang && !menu && !game.notice ? 1 : 0);

    // a touched button sinks to 92% in 3 ticks and comes back in 5 (only on touch, never from the pad)
    press.clear();
    if (const int b = tapped.exchange(-1); b >= 0) {
        pushed[b] = tick;
        if (shown[b] && goal < 0)
            goal = b, wait = 0, steps = 0;
    }
    // OK confirms the notice; a menu button's tap moves the game's cursor to its row, one press at a time, then
    // presses A
    if (goal == 2) {
        if (game.notice)
            press = "a";
        goal = -1;
    } else if (goal >= 0) {
        const int target = row(goal);
        if (!menu || target < 0 || steps > MaxSteps)
            goal = -1;
        else if (wait > 0)
            --wait;
        else if (game.input && game.cursor != target)
            press = game.cursor < target ? "down" : "up", wait = StepTicks, ++steps;
        else if (game.input)
            press = "a", goal = -1;
    }
    for (int i = 0; i < 3; ++i) {
        double scale = 1;
        if (const auto q = static_cast<double>(tick - pushed[i]); tick >= pushed[i] && q < 8)
            scale = q < 3 ? 1 - 0.08 * q / 3 : 0.92 + 0.08 * (q - 3) / 5;
        pub(("title.scale." + std::to_string(i)).c_str(), std::lround(scale * 1000));
    }
}

} // namespace MlbTitle
