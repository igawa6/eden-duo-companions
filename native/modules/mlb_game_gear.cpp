// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Gear section's live state: what each brother wears (GameParameter_C.PlayersInfo) and the game's own functions its
// menu calls, bound for the load plan's hook (the calls themselves go with the Items' batch, mlb_game_items.cpp).
#include <algorithm>
#include <cstring>
#include <string>
#include <tuple>

#include "mlb_game.h"

namespace MlbGame {
namespace {
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using s32 = std::int32_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
// UFunction::ParmsSize (UE 4.27, not reflected)
constexpr u64 FunctionParmsSize = 0xB6;
constexpr s32 MaxPlayers = 8, MaxOthers = 8;
// E_PlayerID of Mario and Luigi
constexpr u8 PlayerIds[2]{1, 2};
// BattleSaveParam's fields (user struct names: these prefixes and a GUID)
constexpr const char* PlayerFields[4]{"PlayerID_", "EquipBoots_", "EquipHammer_", "EquipOthers_"};
} // namespace

bool Game::Bind(Callable& c, u64 object, std::string_view function, std::initializer_list<std::string_view> types) {
    // the class's own function, or the one it inherits
    u64 fn = 0;
    for (u64 cls = ue.Class(object); cls && !fn; cls = ue.Super(cls))
        fn = Function(cls, function);
    u16 size{};
    if (!fn || !ue.Get(fn + FunctionParmsSize, size) || !size || size > 256)
        return false;
    Callable found{object, fn, size};
    auto want = types.begin();
    bool ok = true;
    ue.Properties(fn, [&](const std::string&, const std::string& type, u32 offset) {
        if (want == types.end())
            return; // the function's locals
        const std::string_view w = *want++;
        const bool match = type == std::string{w} + "Property" || (w == "Byte" && type == "EnumProperty");
        ok = ok && match && offset < size;
        found.offsets.push_back(offset);
    });
    if (!ok || want != types.end())
        return false;
    c = std::move(found);
    return true;
}

bool Game::GearFunctions(const EdenDsmodHostApi& host, bool trace) {
    if (equip_call.function && remove_call.function && compare_call.function)
        return true;
    // looked for again a while later when missing
    if (gear_bind_wait && --gear_bind_wait)
        return false;
    gear_bind_wait = 600;
    const u64 util = avail_call.object, items = use_call.object;
    if (!util || !items)
        return false;
    // player, type, gear, index among the others (slot - 2), world context; valid, the gear it replaced
    const bool equip = Bind(equip_call, util, "SetPlayerEquipmentID", {"Byte", "Byte", "Name", "Int", "Object", "Bool", "Name"});
    // player, gear, world context; removed
    const bool remove = Bind(remove_call, util, "RemoveEquipment", {"Byte", "Name", "Object", "Bool"});
    // slot, player, world context; open
    const bool open = Bind(open_call, util, "IsEquipmentSlotEnable", {"Int", "Byte", "Object", "Bool"});
    // player, slot, gear, world context; the changes by E_AVAIL_TYPE (kept in the call's own room: see SampleItems)
    const bool compare = Bind(compare_call, items, "GetEquipmentComparison", {"Byte", "Int", "Name", "Object", "Map"}) &&
                         compare_call.offsets[4] % 8 == 0 &&
                         std::all_of(compare_call.offsets.begin(), compare_call.offsets.begin() + 4, [&](u32 o) { return o < compare_call.offsets[4]; });
    if (trace && host.log) {
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                 ("MLB DSMod gear: functions" + std::string{equip ? "" : " (no SetPlayerEquipmentID)"} + (remove ? "" : " (no RemoveEquipment)") +
                  (open ? "" : " (no IsEquipmentSlotEnable)") + (compare ? ", comparison " + std::to_string(compare_call.size) + " bytes" : " (no GetEquipmentComparison)"))
                     .c_str());
        // research: a function not bound, as the game has it
        for (const auto& [ok, object, name] : {std::tuple{equip, util, "SetPlayerEquipmentID"}, std::tuple{remove, util, "RemoveEquipment"},
                                                std::tuple{open, util, "IsEquipmentSlotEnable"}, std::tuple{compare, items, "GetEquipmentComparison"}}) {
            if (ok)
                continue;
            std::string line = std::string{"MLB DSMod gear: "} + name + ":";
            if (const u64 fn = Function(ue.Class(object), name))
                ue.Properties(fn, [&](const std::string& n, const std::string& type, u32 offset) { line += " " + n + ":" + type + "+" + std::to_string(offset); });
            else
                line += " missing";
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
        }
    }
    if (!compare)
        compare_call = {};
    if (!open)
        open_call = {};
    if (equip && remove && compare)
        gear_bind_wait = 0;
    return equip && remove && compare;
}

void Game::SampleGear(const EdenDsmodHostApi& host, u64 instance, bool trace) {
    const auto log = [&](const std::string& line) {
        if (trace && host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod gear: " + line).c_str());
    };
    const u64 p = Parameters(host, instance, trace);
    if (!p)
        return;
    // PlayersInfo's element layout, once per class
    if (ue.Class(p) != players_class) {
        players_class = ue.Class(p), player_size = 0;
        const auto [strct, size] = ue.ArrayStruct(players_class, "PlayersInfo");
        u32 found = 0;
        if (strct && size)
            ue.Properties(strct, [&](const std::string& name, const std::string&, u32 offset) {
                for (int k = 0; k < 4; ++k)
                    if (name.starts_with(PlayerFields[k]) && !(found >> k & 1))
                        player_fields[k] = offset, found |= 1u << k;
            });
        if (found == 0xF && size <= 4096)
            player_size = size;
        std::string fields;
        if (strct)
            ue.Properties(strct, [&](const std::string& name, const std::string& type, u32 offset) { fields += " " + name + ":" + type + "+" + std::to_string(offset); });
        log((player_size ? "players' records " : "players' records not understood ") + std::to_string(size) + " bytes, struct " +
            std::to_string(strct) + ":" + fields);
    }
    const u64 list = Field(p, "PlayersInfo");
    u64 data{};
    s32 n{};
    if (!player_size || !list || !ue.Get(list, data) || !ue.Get(list + 8, n) || n < 0 || n > MaxPlayers)
        return;
    std::vector<u8> bytes(static_cast<std::size_t>(player_size) * static_cast<std::size_t>(n));
    if (n && !ue.Read(data, bytes.data(), bytes.size()))
        return;
    std::array<std::array<std::string, 5>, 2> worn;
    const auto name = [&](u64 at) {
        u32 fname[2]{};
        if (!ue.Read(at, fname, sizeof fname) || !fname[0])
            return std::string{};
        const std::string base = ue.Name(fname[0]);
        if (base == "None")
            return std::string{};
        std::string label = fname[1] ? base + "_" + std::to_string(fname[1] - 1) : base;
        item_names[label] = fname[0] | static_cast<u64>(fname[1]) << 32;
        return label;
    };
    for (s32 i = 0; i < n; ++i) {
        const u64 at = data + static_cast<u64>(player_size) * static_cast<u64>(i);
        const u8 id = bytes[static_cast<std::size_t>(player_size) * static_cast<std::size_t>(i) + player_fields[0]];
        const int b = id == PlayerIds[0] ? 0 : id == PlayerIds[1] ? 1 : -1;
        if (b < 0)
            continue;
        auto& slots = worn[static_cast<std::size_t>(b)];
        slots[0] = name(at + player_fields[1]), slots[1] = name(at + player_fields[2]);
        // the others: wear, then the accessories
        u64 others{};
        s32 count{};
        if (ue.Get(at + player_fields[3], others) && ue.Get(at + player_fields[3] + 8, count) && count >= 0 && count <= MaxOthers)
            for (s32 k = 0; k < count && k < 3; ++k)
                slots[static_cast<std::size_t>(2 + k)] = name(others + 8 * static_cast<u64>(k));
    }
    if (trace && (!gear_last.read || worn != gear_last.worn)) {
        std::string line = "worn";
        for (int b = 0; b < 2; ++b) {
            line += b ? " | Luigi" : " Mario";
            for (const std::string& s : worn[static_cast<std::size_t>(b)])
                line += " " + (s.empty() ? std::string{"-"} : s);
        }
        log(line);
    }
    gear_last.worn = worn, gear_last.read = true;
}

} // namespace MlbGame
