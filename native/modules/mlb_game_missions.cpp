// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Missions section's live state: the side quests' save entries (GameParameter_C.SubQuestData, one per step) with
// their steps' expiry flags, and the game's own SetSubQuestNewLineup its list calls when its cursor lands on a new quest,
// bound for the load plan's hook (the call itself goes with the Items' batch, mlb_game_items.cpp).
#include <cstring>
#include <string>

#include "mlb_game.h"

namespace MlbGame {
namespace {
using u8 = std::uint8_t;
using s32 = std::int32_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
// SubQuestSaveData, 0x24 bytes: State, DataLabel, CategoryLabel, Index, ReceiveIndex, then the bools Acceptance, Close,
// NewNotice, NewLineup, DeadlineNotice, IsGossip
constexpr u64 EntrySize = 0x24, EntryStep = 4, EntryCategory = 12, EntryIndex = 20, EntrySeen = 31;
constexpr s32 MaxEntries = 512;
} // namespace

bool Game::MissionFunctions(const EdenDsmodHostApi& host, bool trace) {
    if (mission_call.function)
        return true;
    // looked for again a while later when missing
    if (mission_bind_wait && --mission_bind_wait)
        return false;
    mission_bind_wait = 600;
    const u64 util = avail_call.object;
    if (!util)
        return false;
    // the quests, seen, world context
    const bool ok = Bind(mission_call, util, "SetSubQuestNewLineup", {"Array", "Bool", "Object"});
    if (trace && host.log) {
        std::string line = std::string{"MLB DSMod missions: SetSubQuestNewLineup"} + (ok ? " bound, " + std::to_string(mission_call.size) + " bytes" : ":");
        if (!ok) {
            if (const u64 fn = Function(ue.Class(util), "SetSubQuestNewLineup"))
                ue.Properties(fn, [&](const std::string& n, const std::string& type, u32 offset) { line += " " + n + ":" + type + "+" + std::to_string(offset); });
            else
                line += " missing";
        }
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
    }
    if (!ok)
        mission_call = {};
    else
        mission_bind_wait = 0;
    return ok;
}

void Game::SampleMissions(const EdenDsmodHostApi& host, u64 instance, bool trace) {
    const u64 p = Parameters(host, instance, trace);
    const u64 list = p ? Field(p, "SubQuestData") : 0;
    u64 data{};
    s32 n{};
    if (!list || !ue.Get(list, data) || !ue.Get(list + 8, n) || n < 0 || n > MaxEntries)
        return;
    std::vector<u8> bytes(EntrySize * static_cast<u64>(n));
    if (n && !ue.Read(data, bytes.data(), bytes.size()))
        return;
    std::shared_ptr<const Tables> t;
    {
        std::scoped_lock lock{tables_mutex};
        t = tables;
    }
    const auto name = [&](const u8* raw, bool keep) {
        u32 v[2];
        std::memcpy(v, raw, sizeof v);
        const std::string base = v[0] ? ue.Name(v[0]) : std::string{};
        if (base.empty() || base == "None")
            return std::string{};
        std::string label = v[1] ? base + "_" + std::to_string(v[1] - 1) : base;
        if (keep)
            mission_names[label] = v[0] | static_cast<u64>(v[1]) << 32;
        return label;
    };
    Missions now = missions_last;
    now.entries.clear();
    for (s32 i = 0; i < n; ++i) {
        const u8* e = &bytes[EntrySize * static_cast<u64>(i)];
        MissionEntry m{name(e + EntryStep, false), name(e + EntryCategory, true), e[0]};
        std::memcpy(&m.index, e + EntryIndex, sizeof m.index);
        m.seen = e[EntrySeen] != 0;
        if (t)
            if (const auto x = t->expiry.find(m.step); x != t->expiry.end())
                m.expiring = !x->second.first.empty() && GameFlag(instance, x->second.first),
                m.expired = !x->second.second.empty() && GameFlag(instance, x->second.second);
        if (!m.category.empty())
            now.entries.push_back(std::move(m));
    }
    now.read = true;
    if (trace && host.log && (now.entries != missions_last.entries || !missions_last.read)) {
        std::string line = "MLB DSMod missions: " + std::to_string(now.entries.size()) + " entries:";
        for (const MissionEntry& m : now.entries)
            line += " " + m.step + "=" + std::to_string(m.state) + "#" + std::to_string(m.index) + (m.seen ? "s" : "") + (m.expiring ? "!" : "") + (m.expired ? "x" : "");
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
    }
    missions_last = std::move(now);
}

} // namespace MlbGame
