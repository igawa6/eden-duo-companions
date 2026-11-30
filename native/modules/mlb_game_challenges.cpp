// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The battle challenges' state for the Challenges section: cleared, open or locked, and each one's counter.
#include <algorithm>
#include <string>

#include "mlb_game.h"

namespace MlbGame {
namespace {
using u8 = std::uint8_t;
using s32 = std::int32_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
// a read every quarter second: the state only changes in battles
constexpr u32 ReadTicks = 15;
constexpr s32 MaxChallenges = 256;
} // namespace

u64 Game::Parameters(const EdenDsmodHostApi& host, u64 instance, bool trace) {
    // the game instance's variable of class GameParameter_C (it lives as long as the instance)
    if (params && ue.Class(params) != params_class)
        params = 0;
    if (!params)
        for (const auto& [key, object] : Objects(Field(instance, "m_GameVariables")))
            if (ClassName(object) == "GameParameter_C") {
                params = object, params_class = ue.Class(object);
                if (trace && host.log)
                    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod game parameters in variable " + key).c_str());
                break;
            }
    return params;
}

void Game::SampleChallenges(const EdenDsmodHostApi& host, u64 instance, Challenges& out, bool trace) {
    if (!challenges_wanted && !trace) {
        challenges_last = {};
        challenge_ticks = 0;
        return;
    }
    if (challenge_ticks++ % ReadTicks != 0) {
        out = challenges_last;
        return;
    }
    std::shared_ptr<const Tables> t;
    {
        std::scoped_lock lock{tables_mutex};
        t = tables;
    }
    if (!instance || !t || t->challenges.empty()) {
        challenges_last = out;
        return;
    }
    Parameters(host, instance, trace);
    const auto array = [&]<class T>(std::string_view name, std::vector<T>& v) {
        const u64 at = params ? Field(params, name) : 0;
        u64 data{};
        s32 num{};
        if (!at || !ue.Get(at, data) || !ue.Get(at + 8, num) || num < 0 || num > MaxChallenges)
            return false;
        v.resize(static_cast<std::size_t>(num));
        return num == 0 || ue.Read(data, v.data(), v.size() * sizeof(T));
    };
    std::vector<u8> got;
    std::vector<s32> counters;
    if (!array("ChallengeGet", got) || !array("ChallengeCounter", counters)) {
        challenges_last = out;
        return;
    }
    out.read = true;
    const auto cleared = [&](const MlbTables::Challenge& c) { return c.id >= 1 && static_cast<std::size_t>(c.id - 1) < got.size() && got[c.id - 1]; };
    for (const auto& c : t->challenges) {
        // open: the story flag set and the challenges before it cleared (the table's OpenFlagLabel and UnlockCond)
        const bool done = cleared(c);
        // the first of those not cleared yet (one missing from the table never clears)
        int after = -1;
        bool waiting = false;
        for (const std::string& label : c.unlock) {
            const auto pre = std::find_if(t->challenges.begin(), t->challenges.end(), [&](const MlbTables::Challenge& x) { return x.label == label; });
            if (pre == t->challenges.end() || !cleared(*pre)) {
                after = pre == t->challenges.end() ? -1 : static_cast<int>(pre - t->challenges.begin());
                waiting = true;
                break;
            }
        }
        const bool open = done || ((c.open_flag.empty() || GameFlag(instance, c.open_flag)) && !waiting);
        out.look.push_back(done ? 2 : open ? 1 : 0);
        out.count.push_back(c.id >= 0 && static_cast<std::size_t>(c.id) < counters.size() ? counters[static_cast<std::size_t>(c.id)] : 0);
        out.after.push_back(static_cast<std::int16_t>(done || open ? -1 : after));
    }
    if (trace && host.log && out != challenges_last) {
        std::string line = "MLB DSMod challenges: look ";
        for (const u8 l : out.look)
            line += "LOC"[l];
        line += " | get";
        for (const u8 g : got)
            line += " " + std::to_string(g);
        line += " | counter";
        for (const s32 n : counters)
            line += " " + std::to_string(n);
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
    }
    challenges_last = out;
}

} // namespace MlbGame
