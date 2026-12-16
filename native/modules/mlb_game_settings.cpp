// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Settings section's game side: VibrationUtil's SetVibrationEnable, the call the game's own Settings row makes for its
// rumble, bound for the load plan's hook (the call itself goes with the Items' batch, mlb_game_items.cpp, which also reads
// the rumble); and Luigi's battle button, the LuigiButton the developers left in BattleDebugParam (0: the game's own
// scheme, 2: B), written into its instance and its class default.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>

#include "mlb_game.h"

namespace MlbGame {
namespace {
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using s32 = std::int32_t;
// objects looked at a sample while VibrationUtil's default object is missing, and the samples before a new pass
constexpr s32 Slice = 4000;
constexpr u32 RetryTicks = 600;
// BattleDebugParam's objects: looked for a smaller slice a sample (all the time the game runs), checked every CheckTicks;
// E_BATTLE_BUTTON_TYPE None (the game's own scheme) and BTN_B
constexpr s32 LuigiSlice = 2000;
constexpr u32 CheckTicks = 300;
constexpr std::uint8_t GameScheme = 0, ButtonB = 2;
// the guard hook's words in the mailbox (native/mlb_hook.s mlb_guard): the characters' class, the brothers' test (an int
// above 0 at this offset in the target), the factors for a brother and for an enemy hit, the hits counted on each
constexpr u32 GuardClass = 0x4E0, GuardSide = 0x4E8, GuardTaken = 0x4EC, GuardDealt = 0x4F0, GuardHits = 0x4F4, GuardEnd = 0x500;
// E_BATTLE_COMMAND_TYPE::BROTHER_ATTACK, and the costs a Bros Attack may have
constexpr std::uint8_t BrosAttack = 4;
constexpr s32 MaxCost = 99, MaxRows = 4096;
} // namespace

bool Game::VibrationFunctions(const EdenDsmodHostApi& host, bool trace) {
    if (vibration_call.function && ClassName(vibration_call.object) == "VibrationUtil_C")
        return true;
    if (vibration_at < 0) {
        if (vibration_wait && --vibration_wait)
            return false;
        vibration_at = ue.Count();
    }
    std::vector<u64> objects;
    for (s32 left = Slice; left > 0 && vibration_at > 0;) {
        ue.ObjectsDown(vibration_at - 1, left, objects);
        if (objects.empty()) {
            vibration_at = 0;
            break;
        }
        vibration_at -= static_cast<s32>(objects.size()), left -= static_cast<s32>(objects.size());
        for (const u64 object : objects) {
            if (!object || ClassName(object) != "VibrationUtil_C" || !ue.ObjectName(object).starts_with("Default__"))
                continue;
            // on or off, world context
            const bool ok = Bind(vibration_call, object, "SetVibrationEnable", {"Bool", "Object"});
            if (trace && host.log) {
                std::string line = std::string{"MLB DSMod settings: SetVibrationEnable"} + (ok ? " bound, " + std::to_string(vibration_call.size) + " bytes" : ":");
                if (!ok)
                    if (const u64 fn = Function(ue.Class(object), "SetVibrationEnable"))
                        ue.Properties(fn, [&](const std::string& n, const std::string& type, u32 offset) { line += " " + n + ":" + type + "+" + std::to_string(offset); });
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
            }
            if (!ok)
                vibration_call = {};
            vibration_at = -1;
            return ok;
        }
    }
    if (vibration_at <= 0)
        vibration_at = -1, vibration_wait = RetryTicks;
    return false;
}

void Game::SampleLuigi(const EdenDsmodHostApi& host, bool trace) {
    const auto log = [&](const std::string& line) {
        if (trace && host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod settings: " + line).c_str());
    };
    // the objects known stay BattleDebugParam_C's, else they are looked for again
    if (!luigi_objects.empty() && ++luigi_check >= CheckTicks) {
        luigi_check = 0;
        for (const auto& [object, def] : luigi_objects)
            if (ClassName(object) != "BattleDebugParam_C") {
                log("BattleDebugParam gone, looked for again");
                luigi_objects.clear(), settings_last.luigi_read = false;
                break;
            }
    }
    if (luigi_objects.empty()) {
        if (luigi_at < 0) {
            if (luigi_wait && --luigi_wait)
                return;
            luigi_at = ue.Count(), luigi_found.clear();
        }
        std::vector<u64> objects;
        for (s32 left = LuigiSlice; left > 0 && luigi_at > 0;) {
            ue.ObjectsDown(luigi_at - 1, left, objects);
            if (objects.empty()) {
                luigi_at = 0;
                break;
            }
            luigi_at -= static_cast<s32>(objects.size()), left -= static_cast<s32>(objects.size());
            for (const u64 object : objects)
                if (object && ClassName(object) == "BattleDebugParam_C")
                    luigi_found.emplace_back(object, ue.ObjectName(object).starts_with("Default__"));
        }
        if (luigi_at > 0)
            return;
        luigi_at = -1;
        // the instance the battles read is there from the boot on: without it, a new pass a while later
        const auto off = luigi_found.empty() ? std::nullopt : ue.PropertyOffset(ue.Class(luigi_found.front().first), "LuigiButton");
        const bool instance = std::any_of(luigi_found.begin(), luigi_found.end(), [](const auto& o) { return !o.second; });
        if (!off || !instance) {
            luigi_wait = RetryTicks;
            return;
        }
        luigi_objects = std::move(luigi_found), luigi_offset = *off, luigi_check = 0;
        log("BattleDebugParam found, " + std::to_string(luigi_objects.size()) + " objects, LuigiButton +" + std::to_string(luigi_offset));
    }
    // the instance's value for the page; the one wanted written where it differs
    const int want = luigi_wanted.load();
    for (const auto& [object, def] : luigi_objects) {
        std::uint8_t v{};
        if (!ue.Get(object + luigi_offset, v))
            continue;
        if (!def)
            settings_last.luigi = v == ButtonB, settings_last.luigi_read = true;
        const std::uint8_t to = want == 1 ? ButtonB : GameScheme;
        if (want >= 0 && v != to && host.write_memory && host.write_memory(host.userdata, object + luigi_offset, &to, 1)) {
            log(std::string{"LuigiButton "} + std::to_string(v) + " -> " + std::to_string(to) + (def ? " (class default)" : ""));
            if (!def)
                settings_last.luigi = to == ButtonB;
        }
    }
}

void Game::SampleHard(const EdenDsmodHostApi& host, bool battle, bool trace) {
    const auto log = [&](const std::string& line) {
        if (trace && host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod hard: " + line).c_str());
    };
    if (!hard_known)
        return;
    HardBattle(host, battle);
    const bool scaled = hard_damage != 1.0f || hard_defense != 1.0f, costs = hard_bp != 0 || bros_extra != 0;
    if (++hard_check >= CheckTicks) {
        hard_check = 0;
        if (hard_class && (ue.ObjectName(hard_class) != "BattleCharaBase_C" || ClassName(hard_class) != "BlueprintGeneratedClass")) {
            log("BattleCharaBase_C gone, looked for again");
            hard_class = 0, hard_side = 0;
        }
    }
    // the class and the action data, looked for while one that is needed is missing (without a pause in a battle)
    if (((scaled && !hard_class) || (costs && !action_asset)) && (hard_at >= 0 || battle || !hard_wait || !--hard_wait)) {
        if (hard_at < 0)
            hard_at = ue.Count(), hard_class_found = 0, action_asset_found = 0;
        std::vector<u64> objects;
        for (s32 left = LuigiSlice; left > 0 && hard_at > 0;) {
            ue.ObjectsDown(hard_at - 1, left, objects);
            if (objects.empty()) {
                hard_at = 0;
                break;
            }
            hard_at -= static_cast<s32>(objects.size()), left -= static_cast<s32>(objects.size());
            for (const u64 object : objects) {
                if (!object)
                    continue;
                const std::string cls = ClassName(object);
                if (cls == "BlueprintGeneratedClass" && ue.ObjectName(object) == "BattleCharaBase_C")
                    hard_class_found = object;
                else if (cls == "BattleActionDataAsset" && !ue.ObjectName(object).starts_with("Default__"))
                    action_asset_found = object;
            }
        }
        if (hard_at <= 0) {
            hard_at = -1;
            if (!hard_class && hard_class_found)
                FindGuardClass(host, hard_class_found, trace);
            if (!action_asset && action_asset_found)
                FindCosts(host, action_asset_found, trace);
            if ((scaled && !hard_class) || (costs && !action_asset))
                hard_wait = RetryTicks;
        }
    }
    FeedGuard(host, trace);
    WriteCosts(host, trace);
}

void Game::HardBattle(const EdenDsmodHostApi& host, bool battle) {
    if (battle == hard_battle)
        return;
    hard_battle = battle;
    u32 hits[2]{};
    const bool counted = Hooked() && hook->mailbox_size >= GuardEnd && hook->load_u32(hook->userdata, GuardHits, &hits[0]) &&
                         hook->load_u32(hook->userdata, GuardHits + 4, &hits[1]);
    if (battle) {
        battle_hits[0] = hits[0], battle_hits[1] = hits[1], battle_counted = counted;
        return;
    }
    // a battle's end: what Hard Mode did in it, logged in every build
    const float damage = hard_damage, defense = hard_defense;
    const int extra = hard_bp;
    if ((damage == 1.0f && defense == 1.0f && extra == 0) || !host.log)
        return;
    char line[256];
    int n = std::snprintf(line, sizeof line, "MLB DSMod hard: battle over (damage x%.1f, defence x%.1f, +%d BP): ", damage, defense, extra);
    if (counted && battle_counted)
        n += std::snprintf(line + n, sizeof line - n, "hits scaled, brothers %u, enemies %u", hits[0] - battle_hits[0], hits[1] - battle_hits[1]);
    else
        n += std::snprintf(line + n, sizeof line - n, "hits not counted (no hook)");
    if (extra > 0) {
        int raised = 0;
        for (const auto& [at, own] : bros_costs) {
            s32 now{};
            if (action_asset && ue.Get(at, now) && now == own + extra)
                ++raised;
        }
        std::snprintf(line + n, sizeof line - n, "; Bros Attack costs raised %d of %d", raised, action_asset ? static_cast<int>(bros_costs.size()) : 0);
    }
    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
}

void Game::FindGuardClass(const EdenDsmodHostApi& host, u64 cls, bool trace) {
    // the brothers' test: CharaParam (a Blueprint struct, its members named <name>_<n>_<guid>).BPMax
    const auto param = ue.PropertyOffset(cls, "CharaParam");
    std::optional<u32> bp_max;
    if (const u64 strct = ue.PropertyStruct(cls, "CharaParam"))
        ue.Properties(strct, [&](const std::string& n, const std::string&, u32 offset) {
            if (!bp_max && n.starts_with("BPMax_"))
                bp_max = offset;
        });
    if (param && bp_max)
        hard_class = cls, hard_side = *param + *bp_max;
    if (trace && host.log)
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                 (param && bp_max ? "MLB DSMod hard: BattleCharaBase_C found, CharaParam +" + std::to_string(*param) + ", BPMax +" + std::to_string(*bp_max)
                                  : std::string{"MLB DSMod hard: BattleCharaBase_C without CharaParam.BPMax"})
                     .c_str());
}

void Game::FindCosts(const EdenDsmodHostApi& host, u64 asset, bool trace) {
    const auto [strct, size] = ue.ArrayStruct(ue.Class(asset), "DataAssetList");
    const auto type = strct ? ue.PropertyOffset(strct, "CommandType") : std::nullopt;
    const auto cost = strct ? ue.PropertyOffset(strct, "RequireCost") : std::nullopt;
    const u64 list = Field(asset, "DataAssetList");
    u64 data{};
    s32 n{};
    if (!type || !cost || !size || !list || !ue.Get(list, data) || !ue.Get(list + 8, n) || n <= 0 || n > MaxRows) {
        if (trace && host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, "MLB DSMod hard: BattleActionDataAsset not understood");
        return;
    }
    // each Bros Attack's cost: the game's own, or the one kept when this list was written before
    std::vector<std::pair<u64, s32>> found;
    for (s32 i = 0; i < n; ++i) {
        const u64 at = data + static_cast<u64>(size) * static_cast<u64>(i);
        std::uint8_t command{};
        s32 value{};
        if (!ue.Get(at + *type, command) || command != BrosAttack || !ue.Get(at + *cost, value) || value <= 0 || value > MaxCost)
            continue;
        const auto known = std::find_if(bros_costs.begin(), bros_costs.end(), [&](const auto& c) { return c.first == at + *cost; });
        found.emplace_back(at + *cost, known != bros_costs.end() && known->second + bros_extra == value ? known->second : value);
    }
    action_asset = asset, action_list = list, action_data = data, action_rows = n;
    bros_costs = std::move(found);
    if (trace && host.log) {
        std::string line = "MLB DSMod hard: BattleActionDataAsset found, " + std::to_string(n) + " actions, Bros Attacks' BP:";
        for (const auto& [at, value] : bros_costs)
            line += " " + std::to_string(value);
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
    }
}

void Game::FeedGuard(const EdenDsmodHostApi& host, bool trace) {
    if (!Hooked() || hook->mailbox_size < GuardEnd)
        return;
    const float taken = hard_damage, defense = hard_defense, dealt = defense > 0 ? 1.0f / defense : 1.0f;
    const u64 cls = (taken != 1.0f || dealt != 1.0f) && hard_class && hard_side ? hard_class : 0;
    if (!cls) {
        if (hard_mail_class && hook->store_u64(hook->userdata, GuardClass, 0))
            hard_mail_class = 0;
    } else if (cls != hard_mail_class || taken != hard_mail[0] || dealt != hard_mail[1]) {
        // the factors and the test first, the class last: the hook starts only once they are in
        u32 bits[2];
        std::memcpy(&bits[0], &taken, 4), std::memcpy(&bits[1], &dealt, 4);
        if (hook->store_u32(hook->userdata, GuardSide, hard_side) && hook->store_u32(hook->userdata, GuardTaken, bits[0]) &&
            hook->store_u32(hook->userdata, GuardDealt, bits[1]) && hook->store_u64(hook->userdata, GuardClass, cls)) {
            hard_mail_class = cls, hard_mail[0] = taken, hard_mail[1] = dealt;
            if (trace && host.log)
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                         ("MLB DSMod hard: guard on, brothers take x" + std::to_string(taken) + ", enemies x" + std::to_string(dealt)).c_str());
        }
    }
    // the hits the hook has scaled, logged as they come
    u32 hits[2]{};
    if (trace && host.log && hook->load_u32(hook->userdata, GuardHits, &hits[0]) && hook->load_u32(hook->userdata, GuardHits + 4, &hits[1]) &&
        (hits[0] != hard_hits[0] || hits[1] != hard_hits[1])) {
        hard_hits[0] = hits[0], hard_hits[1] = hits[1];
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                 ("MLB DSMod hard: hits scaled, brothers " + std::to_string(hits[0]) + ", enemies " + std::to_string(hits[1])).c_str());
    }
}

void Game::WriteCosts(const EdenDsmodHostApi& host, bool trace) {
    const int extra = hard_bp;
    if (!action_asset || bros_costs.empty() || !host.write_memory)
        return;
    // the asset and its list as found: else nothing is written (the costs' places may be freed) and it is looked for again
    u64 data{};
    s32 n{};
    if (ClassName(action_asset) != "BattleActionDataAsset" || !ue.Get(action_list, data) || data != action_data || !ue.Get(action_list + 8, n) ||
        n != action_rows) {
        if (trace && host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, "MLB DSMod hard: BattleActionDataAsset gone, looked for again");
        action_asset = 0;
        return;
    }
    bool all = true;
    for (const auto& [at, own] : bros_costs) {
        const s32 want = own + extra;
        s32 now{};
        if (ue.Get(at, now) && now != want && !host.write_memory(host.userdata, at, &want, sizeof want))
            all = false;
    }
    if (all && extra != bros_extra) {
        bros_extra = extra;
        if (trace && host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod hard: Bros Attacks cost " + std::to_string(extra) + " BP more").c_str());
    }
}

} // namespace MlbGame
