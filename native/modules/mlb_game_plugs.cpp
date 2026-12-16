// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Battle Plugs section's live state: the Snoutlet's open outlets, the plug set in each outlet of the tap in use, the
// plugs' charges and the ones recharging (GameParameter_C), and the game's own SetTapSlotInfo its menu calls, bound for the
// load plan's hook (the call itself goes with the Items' batch, mlb_game_items.cpp).
#include <algorithm>
#include <cstring>
#include <string>

#include "mlb_game.h"

namespace MlbGame {
namespace {
using u8 = std::uint8_t;
using s32 = std::int32_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
// the flags the game counts for the open outlets (ItemPlugUtil.GetEnablePlugSlotNum)
constexpr const char* OutletFlags[5]{"OPE_MENU_PLUG", "BTL_TAPSLOT_01", "BTL_TAPSLOT_02", "BTL_TAPSLOT_03", "BTL_TAPSLOT_04"};
// MiracleTapSetting's fields
constexpr const char* TapFields[3]{"MiracleTapID", "SlotPlugIDs", "RecastIndices"};
// PlugRecasts, a TMap<FName, BattlePlugRecast>: its elements {key, value (BattlePlugID, Recasts, Remains, RecastTurns), hash
// links}, their sparse array's allocation bits (inline words, secondary) and free count
constexpr u64 RecastElement = 72, RecastValue = 8, RecastRemains = 8 + 24, RecastTurns = 8 + 40;
constexpr u64 AllocInline = 0x10, AllocSecondary = 0x20, FreeCount = 0x34;
constexpr s32 MaxTaps = 16, MaxSlots = 8, MaxRecasts = 512, MaxCopies = 16, MaxUnavail = 256;
} // namespace

bool Game::PlugFunctions(const EdenDsmodHostApi& host, bool trace) {
    if (plug_call.function)
        return true;
    // looked for again a while later when missing
    if (plug_bind_wait && --plug_bind_wait)
        return false;
    plug_bind_wait = 600;
    const u64 util = avail_call.object;
    if (!util)
        return false;
    // tap, slot, plug (None: empty), the plug's copy, world context; valid
    const bool ok = Bind(plug_call, util, "SetTapSlotInfo", {"Name", "Int", "Name", "Int", "Object", "Bool"});
    if (trace && host.log) {
        std::string line = std::string{"MLB DSMod plugs: SetTapSlotInfo"} + (ok ? " bound, " + std::to_string(plug_call.size) + " bytes" : ":");
        if (!ok) {
            if (const u64 fn = Function(ue.Class(util), "SetTapSlotInfo"))
                ue.Properties(fn, [&](const std::string& n, const std::string& type, u32 offset) { line += " " + n + ":" + type + "+" + std::to_string(offset); });
            else
                line += " missing";
        }
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
    }
    if (!ok)
        plug_call = {};
    else
        plug_bind_wait = 0;
    return ok;
}

void Game::SamplePlugs(const EdenDsmodHostApi& host, u64 instance, bool trace) {
    const auto log = [&](const std::string& line) {
        if (trace && host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod plugs: " + line).c_str());
    };
    const u64 p = Parameters(host, instance, trace);
    if (!p)
        return;
    // an FName as a label ("" for None), its index and number kept for the calls
    const auto name = [&](const u32 (&raw)[2]) {
        if (!raw[0])
            return std::string{};
        const std::string base = ue.Name(raw[0]);
        if (base == "None")
            return std::string{};
        std::string label = raw[1] ? base + "_" + std::to_string(raw[1] - 1) : base;
        item_names[label] = raw[0] | static_cast<u64>(raw[1]) << 32;
        return label;
    };
    const auto ints = [&](u64 at, s32 max) {
        std::vector<s32> out;
        u64 data{};
        s32 n{};
        if (ue.Get(at, data) && ue.Get(at + 8, n) && n > 0 && n <= max) {
            out.resize(static_cast<std::size_t>(n));
            if (!ue.Read(data, out.data(), out.size() * sizeof(s32)))
                out.clear();
        }
        return out;
    };
    Plugs now = plugs_last;
    now.outlets = 0;
    for (const char* flag : OutletFlags)
        now.outlets += GameFlag(instance, flag) ? 1 : 0;
    // MiracleTapSetting's layout, once per class
    if (ue.Class(p) != taps_class) {
        taps_class = ue.Class(p), tap_size = 0;
        const auto [strct, size] = ue.ArrayStruct(taps_class, "TapSettings");
        u32 found = 0;
        std::string fields;
        if (strct)
            ue.Properties(strct, [&](const std::string& n, const std::string& type, u32 offset) {
                fields += " " + n + ":" + type + "+" + std::to_string(offset);
                for (int k = 0; k < 3; ++k)
                    if (n == TapFields[k] && !(found >> k & 1))
                        tap_fields[k] = offset, found |= 1u << k;
            });
        if (found == 7 && size && size <= 1024)
            tap_size = size;
        log((tap_size ? "tap settings " : "tap settings not understood ") + std::to_string(size) + " bytes:" + fields);
    }
    // the tap in use and its outlets' plugs
    u32 tap[2]{};
    ue.Read(Field(p, "EquipedTap"), tap, sizeof tap);
    tap_in_use = tap[0] | static_cast<u64>(tap[1]) << 32;
    now.set = {}, now.copy = {};
    const u64 list = Field(p, "TapSettings");
    u64 data{};
    s32 n{};
    if (tap_size && list && tap[0] && ue.Get(list, data) && ue.Get(list + 8, n) && n > 0 && n <= MaxTaps)
        for (s32 i = 0; i < n; ++i) {
            const u64 at = data + static_cast<u64>(tap_size) * static_cast<u64>(i);
            u32 id[2]{};
            if (!ue.Read(at + tap_fields[0], id, sizeof id) || id[0] != tap[0] || id[1] != tap[1])
                continue;
            u64 slots{};
            s32 count{};
            const std::vector<s32> copies = ints(at + tap_fields[2], MaxSlots);
            if (ue.Get(at + tap_fields[1], slots) && ue.Get(at + tap_fields[1] + 8, count) && count > 0 && count <= MaxSlots)
                for (s32 k = 0; k < count && k < 5; ++k) {
                    u32 plug[2]{};
                    if (ue.Read(slots + 8 * static_cast<u64>(k), plug, sizeof plug))
                        now.set[static_cast<std::size_t>(k)] = name(plug);
                    if (static_cast<std::size_t>(k) < copies.size())
                        now.copy[static_cast<std::size_t>(k)] = std::max<s32>(0, copies[static_cast<std::size_t>(k)]);
                }
            break;
        }
    // each plug's charges left and recharge turns, per copy
    now.charges.clear();
    const u64 map = Field(p, "PlugRecasts");
    s32 free{};
    if (map && ue.Get(map, data) && ue.Get(map + 8, n) && n >= 0 && n <= MaxRecasts && ue.Get(map + FreeCount, free)) {
        std::vector<u8> bytes(RecastElement * static_cast<u64>(n));
        std::vector<u32> alloc;
        bool ok = !n || ue.Read(data, bytes.data(), bytes.size());
        if (ok && free > 0) {
            u64 secondary{};
            alloc.resize(static_cast<std::size_t>((n + 31) / 32));
            ok = ue.Get(map + AllocSecondary, secondary) && ue.Read(secondary ? secondary : map + AllocInline, alloc.data(), alloc.size() * 4);
        }
        for (s32 i = 0; ok && i < n; ++i) {
            if (!alloc.empty() && !(alloc[static_cast<std::size_t>(i >> 5)] >> (i & 31) & 1))
                continue;
            const u64 at = RecastElement * static_cast<u64>(i);
            u32 key[2], id[2];
            std::memcpy(key, &bytes[at], sizeof key), std::memcpy(id, &bytes[at + RecastValue], sizeof id);
            // the value names its plug again (the game's SetPlugRecast): a mismatch means the layout is not the one known
            if (key[0] != id[0] || key[1] != id[1])
                continue;
            const std::string label = name(key);
            if (label.empty())
                continue;
            PlugCharges c;
            c.remains = ints(data + at + RecastRemains, MaxCopies), c.turns = ints(data + at + RecastTurns, MaxCopies);
            now.charges[label] = std::move(c);
        }
    }
    // the plugs recharging
    now.recharging.clear();
    const u64 unavail = Field(p, "UnavailPlugList");
    if (unavail && ue.Get(unavail, data) && ue.Get(unavail + 8, n) && n > 0 && n <= MaxUnavail) {
        std::vector<u32> raw(2 * static_cast<std::size_t>(n));
        if (ue.Read(data, raw.data(), raw.size() * 4))
            for (s32 i = 0; i < n; ++i) {
                const u32 one[2]{raw[2 * static_cast<std::size_t>(i)], raw[2 * static_cast<std::size_t>(i) + 1]};
                if (std::string label = name(one); !label.empty())
                    now.recharging.push_back(std::move(label));
            }
    }
    now.read = true;
    if (trace && (now.outlets != plugs_last.outlets || now.set != plugs_last.set || now.copy != plugs_last.copy || now.recharging != plugs_last.recharging ||
                  now.charges != plugs_last.charges || !plugs_last.read)) {
        std::string line = "outlets " + std::to_string(now.outlets) + ", tap " + name(tap) + ":";
        for (int k = 0; k < 5; ++k)
            line += " " + (now.set[static_cast<std::size_t>(k)].empty() ? std::string{"-"} : now.set[static_cast<std::size_t>(k)] + "#" + std::to_string(now.copy[static_cast<std::size_t>(k)]));
        line += " | charges " + std::to_string(now.charges.size());
        for (const auto& [label, c] : now.charges) {
            if (c.remains.empty() && c.turns.empty())
                continue;
            line += " " + label + "=";
            for (std::size_t k = 0; k < c.remains.size(); ++k)
                line += (k ? "," : "") + std::to_string(c.remains[k]) + "/" + (k < c.turns.size() ? std::to_string(c.turns[k]) : "?");
        }
        line += " | recharging";
        for (const std::string& r : now.recharging)
            line += " " + r;
        log(line);
    }
    plugs_last = std::move(now);
}

} // namespace MlbGame
