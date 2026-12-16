// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Items section's live state: the items owned, the brothers' stats as the game's own menu shows them, and the use of
// an item through the game's own function, both called through the load plan's hook (UObject::ProcessEvent).
#include <algorithm>
#include <cstring>
#include <string>

#include "mlb_game.h"

namespace MlbGame {
namespace {
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using s32 = std::int32_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
// the inventory read every quarter second, the stats asked for every half second
constexpr u32 ReadTicks = 15, StatsTicks = 30;
// GameParameter_C.ItemStorage, a TMap<FName, int32>: its elements {FName, count, hash links}, their sparse array's
// allocation bits (inline words, secondary) and free count
constexpr u64 StorageElement = 20, AllocInline = 0x10, AllocSecondary = 0x20, FreeCount = 0x34;
constexpr s32 MaxStorage = 4096, MaxParty = 8;
// UDataTable::RowMap (research: the consumables' row names)
constexpr u64 TableRowMap = 0x30;
// UStruct::Children, UField::Next, UFunction::ParmsSize (UE 4.27, not reflected)
constexpr u64 StructChildren = 0x48, FieldNext = 0x28, FunctionParmsSize = 0xB6;
constexpr int MaxChildren = 4096;
// the hook's calls (native/mlb_hook.s): request, done, count, the records (object, function, parameters) and the
// parameters' room; a batch not run after CallGiveUp samples is taken back
constexpr u32 CallRequest = 0x100, CallDone = 0x104, CallCount = 0x108, CallRecords = 0x110, CallParams = 0x800, CallEnd = 0x2000,
              MaxCalls = 40, CallGiveUp = 600;
// the comparisons' rooms at the mailbox's end, a few a batch: each keeps the map its last call filled
constexpr u32 CallRooms = 0x1800, CompareRooms = 8;
// a use waits at most this long for the calls before it
constexpr u32 UseWaitTicks = 120;
// the object array is searched for the function libraries a slice a sample, again a while later when they are missing
constexpr s32 UtilSlice = 4000;
constexpr u32 UtilRetryTicks = 600;
// E_PlayerID of Mario and Luigi; E_AVAIL_TYPE 1..8: HP, max HP, BP, max BP, POW, DEF, SPEED, STACHE
constexpr u8 PlayerIds[2]{1, 2};
constexpr int StatTypes = 8;
// a brother's voice on taking an item: the battle's VoiceIDs (BattlePlayerDB) are this one for every voice type
constexpr const char* UseVoices[2]{"Play_AUTO_START_MINIGAME_MARIO_WIN", "Play_AUTO_START_MINIGAME_LUIGI_WIN"};
// the equip menu's sounds (MainMenuEquip's table): Decide, EquipItem, NotDecide
constexpr const char* GearSounds[3]{"Play_SE_UI_DECISION", "Play_SE_UI_EQUIPMENT", "Play_SE_UI_DECISION_VOID"};

template <class T>
void Put(std::vector<u8>& params, u32 at, T v) {
    if (at + sizeof v <= params.size())
        std::memcpy(params.data() + at, &v, sizeof v);
}
} // namespace

u64 Game::Function(u64 cls, std::string_view name) {
    u64 child = Ptr(cls + StructChildren);
    for (int n = 0; child && n < MaxChildren; ++n, child = Ptr(child + FieldNext))
        if (ue.ObjectName(child) == name)
            return child;
    return 0;
}

bool Game::ItemFunctions(const EdenDsmodHostApi& host, bool trace) {
    const auto valid = [&](const Callable& c, std::string_view cls) { return c.function && c.object && ClassName(c.object) == cls; };
    // research builds walk the whole array once, for the consumables' table too
    if (valid(avail_call, "GameParameterUtilityBP_C") && valid(use_call, "GameItemUtil_C") && (!trace || item_table || util_passes))
        return true;
    if (util_at < 0) {
        if (util_wait && --util_wait)
            return false;
        util_at = ue.Count();
    }
    // the function libraries' default objects (their classes' only objects), a slice of the object array a sample
    std::vector<u64> objects;
    for (s32 left = UtilSlice; left > 0 && util_at > 0;) {
        ue.ObjectsDown(util_at - 1, left, objects);
        if (objects.empty()) {
            util_at = 0;
            break;
        }
        util_at -= static_cast<s32>(objects.size()), left -= static_cast<s32>(objects.size());
        for (const u64 object : objects) {
            if (!object)
                continue;
            const std::string cls = ClassName(object);
            if (trace && cls == "DataTable" && ue.ObjectName(object) == "ItemDataConsumableDB")
                item_table = object;
            if (trace && cls == "DataTable" && ue.ObjectName(object) == "ItemDataEquipmentDB")
                gear_table = object;
            Callable* c = cls == "GameParameterUtilityBP_C" ? &avail_call : cls == "GameItemUtil_C" ? &use_call : nullptr;
            if (!c || !ue.ObjectName(object).starts_with("Default__"))
                continue;
            const bool avail = c == &avail_call;
            const u64 fn = Function(ue.Class(object), avail ? "GetAvailParameter" : "UseItemField");
            const auto names = avail ? std::vector<std::string_view>{"InPlayerID", "InAvailType", "__WorldContext", "OutParameter"}
                                     : std::vector<std::string_view>{"InItemID", "InUser", "InTarget", "__WorldContext", "OutValid"};
            Callable found{object, fn};
            u16 size{};
            bool ok = fn && ue.Get(fn + FunctionParmsSize, size) && size > 0 && size <= 256;
            for (const std::string_view n : names) {
                const auto off = ok ? ue.PropertyOffset(fn, n) : std::nullopt;
                ok = off && *off < size;
                found.offsets.push_back(off.value_or(0));
            }
            found.size = size;
            if (ok)
                *c = std::move(found);
            if (trace && host.log)
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                         ("MLB DSMod items: " + cls + (ok ? " found, parameters " + std::to_string(size) + " bytes" : " without its function")).c_str());
        }
    }
    if (util_at <= 0) {
        util_at = -1, ++util_passes;
        if (!valid(avail_call, "GameParameterUtilityBP_C") || !valid(use_call, "GameItemUtil_C"))
            util_wait = UtilRetryTicks;
    }
    return valid(avail_call, "GameParameterUtilityBP_C") && valid(use_call, "GameItemUtil_C");
}

bool Game::ReadComparison(u64 at, int type, GearDiff& out) {
    // FScriptMap: the sparse array (data, num, max, allocation bits inline or secondary, first free, free count), elements
    // {key, value, hash links}
    u64 data{}, secondary{};
    s32 num{}, free{};
    if (!ue.Get(at, data) || !ue.Get(at + 8, num) || num < 0 || num > 16 || !ue.Get(at + FreeCount, free))
        return false;
    u8 bytes[16 * 16]{};
    u32 alloc{};
    if (num && !ue.Read(data, bytes, 16 * static_cast<std::size_t>(num)))
        return false;
    if (free > 0 && !(ue.Get(at + AllocSecondary, secondary) && ue.Get(secondary ? secondary : at + AllocInline, alloc)))
        return false;
    out = {};
    for (s32 i = 0; i < num; ++i) {
        if (free > 0 && !(alloc >> i & 1))
            continue;
        const u8 key = bytes[16 * i];
        s32 v{};
        std::memcpy(&v, &bytes[16 * i + 4], sizeof v);
        // E_AVAIL_TYPE: max HP, max BP, attack (JUMP for boots, HAMMER for hammers, both for the rest), DEF, SPEED, STACHE
        switch (key) {
        case 2: out[0] = v; break;
        case 4: out[1] = v; break;
        case 5:
            if (type != 2)
                out[2] = v;
            if (type != 1)
                out[3] = v;
            break;
        case 6: out[4] = v; break;
        case 7: out[5] = v; break;
        case 8: out[6] = v; break;
        default: break;
        }
    }
    return true;
}

void Game::SampleItems(const EdenDsmodHostApi& host, u64 instance, Items& out, Gear& gear_out, Plugs& plugs_out, Missions& missions_out, Settings& settings_out,
                       bool trace) {
    const auto log = [&](const std::string& line) {
        if (trace && host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod items: " + line).c_str());
    };
    Items& now = items_last;
    Gear& gear = gear_last;
    // a batch of calls run: the stats it asked for, the game's word on the use and on the gear, the slots open, the
    // comparisons
    if (call_pending && Hooked()) {
        u32 request{}, done{};
        if (hook->load_u32(hook->userdata, CallRequest, &request) && hook->load_u32(hook->userdata, CallDone, &done)) {
            if (request != call_pending) {
                calls.clear(), call_pending = 0, use_sent.reset(), gear_sent.reset(), plug_sent.reset(), mission_sent.reset(), rumble_sent.reset(); // a new game process: a new mailbox
            } else if (done == call_pending) {
                bool stats = false;
                const auto before = now.brothers;
                std::shared_ptr<std::unordered_map<std::string, GearDiff>> fresh;
                for (const Sent& c : calls) {
                    if (c.kind == 6) {
                        GearDiff d{};
                        if (compare_call.function && ReadComparison(hook->mailbox_address + c.at + compare_call.offsets[4], c.stat, d)) {
                            if (!fresh)
                                fresh = std::make_shared<std::unordered_map<std::string, GearDiff>>(diffs ? *diffs : std::unordered_map<std::string, GearDiff>{});
                            (*fresh)[c.ask] = d, diff_versions[c.ask] = gear_version;
                        }
                        continue;
                    }
                    u8 buf[256]{};
                    if (!ue.Read(hook->mailbox_address + c.at, buf, c.size))
                        continue;
                    if (c.kind == 0) {
                        s32 v{};
                        std::memcpy(&v, buf + avail_call.offsets[3], sizeof v);
                        now.brothers[static_cast<std::size_t>(c.stat / StatTypes)][static_cast<std::size_t>(c.stat % StatTypes)] = v;
                        stats = true;
                    } else if (c.kind == 1 && use_sent) {
                        const bool taken = buf[use_call.offsets[4]] != 0;
                        log("used " + use_sent->label + " on " + (use_sent->brother ? "Luigi" : "Mario") + (taken ? "" : ": refused"));
                        if (taken) {
                            ++now.used, item_ticks = 0;
                            if (!use_sent->sound.empty())
                                Sound(use_sent->sound);
                            Sound(UseVoices[use_sent->brother & 1], true);
                        }
                    } else if (c.kind == 4 && gear_sent) {
                        const bool taken = buf[gear_sent->remove ? remove_call.offsets[3] : equip_call.offsets[5]] != 0;
                        log(std::string{gear_sent->remove ? "took " : "put "} + gear_sent->label + (gear_sent->remove ? " off " : " on ") +
                            (gear_sent->brother ? "Luigi" : "Mario") + " (slot " + std::to_string(gear_sent->slot) + ")" + (taken ? "" : ": refused"));
                        // the game's menu sounds: Decide, and EquipItem for a gear put on; NotDecide when refused
                        if (taken) {
                            ++gear.taken;
                            Sound(GearSounds[0]);
                            if (!gear_sent->remove)
                                Sound(GearSounds[1]);
                        } else {
                            ++gear.refused;
                            Sound(GearSounds[2]);
                        }
                        item_ticks = stat_ticks = 0; // the gear, the inventory and the stats again at once
                    } else if (c.kind == 5) {
                        gear.open[static_cast<std::size_t>(c.stat / 5)][static_cast<std::size_t>(c.stat % 5)] = buf[open_call.offsets[3]] != 0;
                    } else if (c.kind == 8 && plug_sent) {
                        // the page plays the plug's own sounds with its animation; NotDecide when refused
                        const bool taken = buf[plug_call.offsets[5]] != 0;
                        log(std::string{plug_sent->remove ? "took out of" : "set " + plug_sent->label + "#" + std::to_string(plug_sent->copy) + " in"} + " outlet " +
                            std::to_string(plug_sent->outlet) + (taken ? "" : ": refused"));
                        if (taken)
                            ++plugs_last.taken;
                        else
                            ++plugs_last.refused, Sound(GearSounds[2]);
                        item_ticks = 0; // the outlets and the inventory again at once
                    } else if (c.kind == 10 && rumble_sent) {
                        // the game's Decide, as its Settings row plays it
                        log(std::string{"rumble "} + (*rumble_sent ? "on" : "off"));
                        ++settings_last.changed, item_ticks = 0, Sound(GearSounds[0]);
                    } else if (c.kind == 9 && mission_sent) {
                        log("quest " + *mission_sent + " marked as seen");
                        ++missions_last.marked, item_ticks = 0; // the quests again at once
                    }
                }
                if (fresh)
                    diffs = std::move(fresh);
                // HP or BP changed while the page is up (a use, a change of gear, research): the HUD's bars follow, a rise with
                // the game's heal animation
                if (stats && hud_base)
                    for (int b = 0; b < 2; ++b) {
                        const auto& was = before[static_cast<std::size_t>(b)];
                        const auto& is = now.brothers[static_cast<std::size_t>(b)];
                        HudFix fix{b, is[0] > was[0] || is[2] > was[2], {was[0], was[1], was[2], was[3]}, {is[0], is[1], is[2], is[3]}};
                        if (fix.before != fix.after)
                            hud_fixes.push_back(fix);
                    }
                hud_base = hud_base || stats;
                if (stats && trace) {
                    std::string line = "stats";
                    for (const auto& b : now.brothers)
                        for (int k = 0; k < StatTypes; ++k)
                            line += (k ? " " : " | ") + std::to_string(b[static_cast<std::size_t>(k)]);
                    if (!now.stats || line != traced_stats)
                        log(line), traced_stats = line;
                }
                now.stats = now.stats || stats;
                calls.clear(), call_pending = 0, use_sent.reset(), gear_sent.reset(), plug_sent.reset();
            } else if (++call_waited >= CallGiveUp) {
                log("calls taken back");
                hook->store_u32(hook->userdata, CallCount, 0);
                calls.clear(), call_pending = 0, use_sent.reset(), gear_sent.reset(), plug_sent.reset(), mission_sent.reset(), rumble_sent.reset();
            }
        }
    }
    if (!items_wanted) {
        item_ticks = stat_ticks = 0;
        hud_base = false, hud_fixes.clear();
        out = {}, gear_out = {}, plugs_out = {}, missions_out = {}, settings_out = {};
        return;
    }
    // the inventory, the party and the gear worn
    if (item_ticks++ % ReadTicks == 0) {
        const u64 storage = Field(Parameters(host, instance, trace), "ItemStorage");
        u64 data{};
        s32 num{}, free{};
        std::vector<OwnedItem> owned;
        if (storage && ue.Get(storage, data) && ue.Get(storage + 8, num) && num >= 0 && num <= MaxStorage && ue.Get(storage + FreeCount, free)) {
            std::vector<u8> bytes(StorageElement * static_cast<u64>(num));
            std::vector<u32> alloc;
            bool ok = !num || ue.Read(data, bytes.data(), bytes.size());
            if (ok && free > 0) {
                // with removed elements, only the allocated slots count
                u64 secondary{};
                alloc.resize(static_cast<std::size_t>((num + 31) / 32));
                ok = ue.Get(storage + AllocSecondary, secondary) && ue.Read(secondary ? secondary : storage + AllocInline, alloc.data(), alloc.size() * 4);
            }
            for (s32 i = 0; ok && i < num; ++i) {
                if (!alloc.empty() && !(alloc[static_cast<std::size_t>(i >> 5)] >> (i & 31) & 1))
                    continue;
                u32 name[2];
                s32 count{};
                std::memcpy(name, &bytes[StorageElement * static_cast<u64>(i)], sizeof name);
                std::memcpy(&count, &bytes[StorageElement * static_cast<u64>(i) + 8], sizeof count);
                if (!name[0] || count <= 0)
                    continue;
                const std::string base = ue.Name(name[0]);
                std::string label = name[1] ? base + "_" + std::to_string(name[1] - 1) : base;
                item_names[label] = name[0] | static_cast<u64>(name[1]) << 32;
                owned.push_back({std::move(label), count});
            }
            if (ok) {
                std::sort(owned.begin(), owned.end(), [](const OwnedItem& a, const OwnedItem& b) { return a.label < b.label; });
                if (trace && (!now.read || owned != now.owned)) {
                    std::string line = std::to_string(owned.size()) + " owned:";
                    for (const OwnedItem& o : owned)
                        line += " " + o.label + "x" + std::to_string(o.count);
                    log(line);
                }
                now.owned = std::move(owned), now.read = true;
            }
        }
        // the brothers in the party (PartyInfo: the members' E_PlayerID numbers)
        const u64 party = Field(params, "PartyInfo");
        s32 members{};
        u64 list{};
        if (party && ue.Get(party, list) && ue.Get(party + 8, members) && members >= 0 && members <= MaxParty) {
            s32 ids[MaxParty]{};
            if (!members || ue.Read(list, ids, sizeof(s32) * static_cast<std::size_t>(members))) {
                const bool luigi = std::find(ids, ids + members, PlayerIds[1]) != ids + members;
                if (luigi != now.luigi)
                    log(luigi ? "Luigi in the party" : "Luigi out of the party");
                now.luigi = luigi;
                gear.party = {std::find(ids, ids + members, PlayerIds[0]) != ids + members, luigi};
            }
        }
        if (gear_wanted)
            SampleGear(host, instance, trace);
        if (plugs_wanted)
            SamplePlugs(host, instance, trace);
        if (missions_wanted)
            SampleMissions(host, instance, trace);
        if (settings_wanted) {
            u8 on{};
            if (const u64 at = Field(Parameters(host, instance, trace), "VibrationEnable"); at && ue.Get(at, on)) {
                if (trace && host.log && (!settings_last.read || settings_last.rumble != (on != 0)))
                    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, (std::string{"MLB DSMod settings: rumble "} + (on ? "on" : "off")).c_str());
                settings_last.rumble = on != 0, settings_last.read = true;
            }
        }
    }
    // what the comparisons depend on: the gear worn, the slots open, the stats; a change makes the known ones stale (still
    // shown until made again)
    if (gear_wanted && gear.read) {
        std::string key;
        for (int b = 0; b < 2; ++b) {
            for (int k = 0; k < 5; ++k)
                key += gear.worn[static_cast<std::size_t>(b)][static_cast<std::size_t>(k)] + (gear.open[static_cast<std::size_t>(b)][static_cast<std::size_t>(k)] ? "+" : "-");
            for (const s32 v : now.brothers[static_cast<std::size_t>(b)])
                key += std::to_string(v) + ",";
        }
        if (key != diffs_for)
            diffs_for = std::move(key), ++gear_version;
    }
    // a batch of calls: the use or the gear asked for, the stats (every StatsTicks, and after a use or a change of gear), the
    // slots open (with the stats), and a few comparisons in their own rooms
    std::optional<Use> use;
    std::optional<GearOrder> order;
    std::optional<PlugOrder> plug;
    std::optional<std::string> seen;
    std::optional<bool> rumble;
    std::vector<GearAsk> asks;
    bool hurt = false;
    {
        std::scoped_lock lock{travel_mutex};
        if (!call_pending) {
            use.swap(use_order), hurt = std::exchange(hurt_asked, false), use_waited = 0;
            order.swap(gear_order), gear_waited = 0;
            plug.swap(plug_order), plug_waited = 0;
            seen.swap(mission_order), mission_waited = 0;
            rumble.swap(rumble_order), rumble_waited = 0;
        } else {
            // an order waiting behind calls the game is not running is dropped, never played late
            if (use_order && ++use_waited > UseWaitTicks) {
                log("use of " + use_order->label + " dropped");
                use_order.reset(), use_waited = 0;
            }
            if (gear_order && ++gear_waited > UseWaitTicks) {
                log("gear " + gear_order->label + " dropped");
                gear_order.reset(), gear_waited = 0;
            }
            if (plug_order && ++plug_waited > UseWaitTicks) {
                log("plug for outlet " + std::to_string(plug_order->outlet) + " dropped");
                plug_order.reset(), plug_waited = 0;
            }
            if (rumble_order && ++rumble_waited > UseWaitTicks) {
                log("rumble change dropped");
                rumble_order.reset(), rumble_waited = 0;
            }
            if (mission_order && ++mission_waited > UseWaitTicks) {
                log("quest " + *mission_order + " not marked: dropped");
                mission_order.reset(), mission_waited = 0;
            }
        }
        if (gear_wanted)
            asks = gear_asks;
#if MLB_DEV
        if (std::exchange(give_asked, false) && item_table) {
            // research: every row of the consumables' table (its RowMap's keys, no rows removed)
            u64 rows{};
            s32 n{};
            if (ue.Get(item_table + TableRowMap, rows) && ue.Get(item_table + TableRowMap + 8, n) && n > 0 && n <= MaxStorage) {
                std::vector<u8> bytes(24 * static_cast<std::size_t>(n));
                if (ue.Read(rows, bytes.data(), bytes.size()))
                    for (s32 i = 0; i < n; ++i) {
                        u64 name{};
                        std::memcpy(&name, &bytes[24 * static_cast<std::size_t>(i)], sizeof name);
                        to_give.push_back(name);
                    }
            }
            log("giving " + std::to_string(to_give.size()) + " items");
        }
        if (std::exchange(give_gear_asked, false) && gear_table) {
            // research: a few of each kind (row label, count) from the gear table's RowMap keys
            constexpr std::pair<const char*, int> Gift[]{
                {"EqBoots_NoEffect03", 1},  {"EqBoots_Local01", 2},      {"EqBoots_Craft01", 1},      {"EqHammer_NoEffect02", 1},
                {"EqHammer_Drop01", 2},     {"EqHammer_Drop03", 1},      {"EqWear_NoEffect03", 1},    {"EqWear_Effect02", 1},
                {"EqGlove_Effect01", 1},    {"EqGlove_Effect03", 2},     {"EqPlatinum_02", 1},        {"EqAccessory_Effect02", 1},
                {"EqAccessory_Effect05", 2}, {"EqAccessory_Effect17", 1}};
            u64 rows{};
            s32 n{};
            if (ue.Get(gear_table + TableRowMap, rows) && ue.Get(gear_table + TableRowMap + 8, n) && n > 0 && n <= MaxStorage) {
                std::vector<u8> bytes(24 * static_cast<std::size_t>(n));
                if (ue.Read(rows, bytes.data(), bytes.size()))
                    for (s32 i = 0; i < n; ++i) {
                        u32 name[2];
                        std::memcpy(name, &bytes[24 * static_cast<std::size_t>(i)], sizeof name);
                        const std::string base = ue.Name(name[0]), label = name[1] ? base + "_" + std::to_string(name[1] - 1) : base;
                        for (const auto& [want, count] : Gift)
                            if (label == want)
                                for (int k = 0; k < count; ++k)
                                    to_give.push_back(name[0] | static_cast<u64>(name[1]) << 32);
                    }
            }
            log("giving " + std::to_string(to_give.size()) + " pieces of gear");
        }
#endif
    }
    // the function libraries are looked for a slice a sample until found
    const bool ready = Hooked() && hook->mailbox_size >= CallEnd && instance && ItemFunctions(host, trace);
    const bool gear_ready = ready && gear_wanted && GearFunctions(host, trace);
    if (order && !gear_ready) {
        log("gear " + order->label + " dropped: the game's functions are missing");
        order.reset();
    }
    const bool plugs_ready = ready && plugs_wanted && PlugFunctions(host, trace);
    if (plug && (!plugs_ready || !tap_in_use)) {
        log("plug for outlet " + std::to_string(plug->outlet) + " dropped: the game's function or its tap is missing");
        plug.reset();
    }
    const bool missions_ready = ready && missions_wanted && MissionFunctions(host, trace);
    if (seen && (!missions_ready || !mission_names.count(*seen))) {
        log("quest " + *seen + " not marked: the game's function or the quest is missing");
        seen.reset();
    }
    // VibrationUtil is looked for while the Settings section is up; a change waits for it a few seconds at most
    const bool settings_ready = ready && settings_wanted && VibrationFunctions(host, trace);
    if (rumble && !settings_ready) {
        std::scoped_lock lock{travel_mutex};
        if (++rumble_tries > UseWaitTicks)
            log("rumble change dropped: the game's VibrationUtil is missing"), rumble_tries = 0;
        else if (!rumble_order)
            rumble_order = rumble;
        rumble.reset();
    }
    const bool due = stat_ticks++ % StatsTicks == 0;
    // the comparisons missing or made before the gear last changed, in the page's order, none beside an order (the gear it
    // changes)
    const u32 room = (compare_call.size + 7) & ~7u;
    std::vector<const GearAsk*> todo;
    if (gear_ready && !order && room && gear.read)
        for (const GearAsk& a : asks) {
            const auto v = diff_versions.find(a.Key());
            if ((v == diff_versions.end() || v->second != gear_version) && item_names.count(a.label) && a.brother >= 0 && a.brother < 2 &&
                todo.size() < CompareRooms && CallRooms + room * (todo.size() + 1) <= CallEnd)
                todo.push_back(&a);
        }
    // the home widget's bar functions, bound again for each new widget class
    const u64 home = hud_fixes.empty() ? 0 : Ptr(Field(ui_manager, "HomeWidgetBase"));
    if (home && ue.Class(home) != bars_class) {
        bars_class = ue.Class(home);
        // player, HP before, after, max, BP before, after, max, show the HUD; is Luigi, HP, max HP
        const bool heal = Bind(heal_call, home, "NotifyHealStatus", {"Byte", "Int", "Int", "Int", "Int", "Int", "Int", "Bool"});
        const bool status = Bind(status_call, home, "SetCharacterStatus", {"Bool", "Int", "Int"});
        if (!heal)
            heal_call = {};
        if (!status)
            status_call = {};
        if (trace && host.log && (!heal || !status))
            for (const char* name : {"NotifyHealStatus", "SetCharacterStatus"}) {
                std::string line = std::string{"MLB DSMod items: HUD "} + name + ":";
                if (const u64 fn = Function(bars_class, name))
                    ue.Properties(fn, [&](const std::string& n, const std::string& type, u32 offset) { line += " " + n + ":" + type + "+" + std::to_string(offset); });
                else
                    line += " missing";
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
            }
    }
    if (!home)
        hud_fixes.clear();
    if (!call_pending && (use || due || hurt || !to_give.empty() || order || plug || seen || rumble || !todo.empty() || !hud_fixes.empty()) && ready) {
        std::vector<std::vector<u8>> params;
        calls.clear();
        const auto add = [&](int kind, int stat, const Callable& fn, std::vector<u8> p, u64 function = 0) {
            params.push_back(std::move(p));
            calls.push_back({0, fn.size, kind, stat, fn.object, function ? function : fn.function});
        };
        // the HUD's bars, a heal with the game's animation
        for (const HudFix& f : hud_fixes) {
            const Callable& fn = f.heal ? heal_call : status_call;
            if (!fn.function || fn.object != home)
                continue;
            std::vector<u8> p(fn.size);
            const auto& o = fn.offsets;
            if (f.heal) {
                Put(p, o[0], PlayerIds[f.brother]), Put(p, o[1], f.before[0]), Put(p, o[2], f.after[0]), Put(p, o[3], f.after[1]);
                Put(p, o[4], f.before[2]), Put(p, o[5], f.after[2]), Put(p, o[6], f.after[3]), Put(p, o[7], u8{1});
            } else {
                Put(p, o[0], static_cast<u8>(f.brother == 1)), Put(p, o[1], f.after[0]), Put(p, o[2], f.after[1]);
            }
            log(std::string{"HUD "} + (f.heal ? "heal " : "status ") + (f.brother ? "Luigi " : "Mario ") + std::to_string(f.before[0]) + "->" +
                std::to_string(f.after[0]) + "/" + std::to_string(f.after[1]) + " HP, " + std::to_string(f.before[2]) + "->" + std::to_string(f.after[2]) +
                "/" + std::to_string(f.after[3]) + " BP");
            add(7, 0, fn, std::move(p));
        }
        std::vector<HudFix> fixes = std::move(hud_fixes);
        hud_fixes.clear();
        if (use) {
            const auto name = item_names.find(use->label);
            if (name != item_names.end() && use->brother >= 0 && use->brother < 2) {
                std::vector<u8> p(use_call.size);
                const auto& o = use_call.offsets;
                Put(p, o[0], name->second), Put(p, o[1], PlayerIds[use->brother]), Put(p, o[2], PlayerIds[use->brother]), Put(p, o[3], instance);
                add(1, 0, use_call, std::move(p));
            } else {
                log("cannot use " + use->label);
                use.reset();
            }
        }
        if (order) {
            const auto name = item_names.find(order->label);
            if (name != item_names.end() && order->brother >= 0 && order->brother < 2 && order->slot >= 0 && order->slot < 5) {
                const Callable& fn = order->remove ? remove_call : equip_call;
                std::vector<u8> p(fn.size);
                const auto& o = fn.offsets;
                if (order->remove)
                    Put(p, o[0], PlayerIds[order->brother]), Put(p, o[1], name->second), Put(p, o[2], instance);
                else
                    Put(p, o[0], PlayerIds[order->brother]), Put(p, o[1], static_cast<u8>(order->type)), Put(p, o[2], name->second),
                        Put(p, o[3], static_cast<s32>(order->slot - 2)), Put(p, o[4], instance);
                add(4, 0, fn, std::move(p));
            } else {
                log("cannot change gear " + order->label);
                order.reset();
            }
        }
        if (plug) {
            // the tap in use, the outlet, the plug's copy (None and 0 to empty it), the world context
            const auto name = plug->remove ? item_names.end() : item_names.find(plug->label);
            if ((plug->remove || name != item_names.end()) && plug->outlet >= 0 && plug->outlet < 5) {
                std::vector<u8> p(plug_call.size);
                const auto& o = plug_call.offsets;
                Put(p, o[0], tap_in_use), Put(p, o[1], static_cast<s32>(plug->outlet)), Put(p, o[2], plug->remove ? u64{0} : name->second),
                    Put(p, o[3], static_cast<s32>(plug->remove ? 0 : plug->copy)), Put(p, o[4], instance);
                add(8, 0, plug_call, std::move(p));
            } else {
                log("cannot set " + plug->label + " in outlet " + std::to_string(plug->outlet));
                plug.reset();
            }
        }
        if (rumble) {
            // on or off, the world context
            std::vector<u8> p(vibration_call.size);
            Put(p, vibration_call.offsets[0], static_cast<u8>(*rumble ? 1 : 0)), Put(p, vibration_call.offsets[1], instance);
            add(10, 0, vibration_call, std::move(p));
        }
        if (seen) {
            // the quests (an array of one name: the name sits after the parameters, the array's pointer set once its room is
            // known), seen, the world context
            const u32 room = (mission_call.size + 7) & ~7u;
            std::vector<u8> p(room + 8);
            const auto& o = mission_call.offsets;
            Put(p, o[0] + 8, s32{1}), Put(p, o[0] + 12, s32{1}), Put(p, o[1], u8{1}), Put(p, o[2], instance), Put(p, room, mission_names[*seen]);
            params.push_back(std::move(p));
            calls.push_back({0, room + 8, 9, 0, mission_call.object, mission_call.function});
        }
#if MLB_DEV
        // research: SetBaseParameter's parameters by their types (player, stat, value, world context)
        const u64 set = hurt && now.stats ? Function(ue.Class(avail_call.object), "SetBaseParameter") : 0;
        u16 set_size{};
        if (set && ue.Get(set + FunctionParmsSize, set_size) && set_size <= 256) {
            std::vector<u32> bytes, ints, objects;
            ue.Properties(set, [&](const std::string& name, const std::string& type, u32 offset) {
                log("SetBaseParameter " + name + " " + type + " +" + std::to_string(offset));
                (type == "ByteProperty" || type == "EnumProperty" ? bytes : type == "IntProperty" ? ints : type == "ObjectProperty" ? objects : bytes).push_back(offset);
            });
            if (bytes.size() >= 2 && !ints.empty() && !objects.empty())
                for (int b = 0; b < 2; ++b)
                    for (const int stat : {0, 2}) {
                        std::vector<u8> p(set_size);
                        Put(p, bytes[0], PlayerIds[b]), Put(p, bytes[1], static_cast<u8>(stat + 1)), Put(p, objects[0], instance);
                        Put(p, ints[0], hurt_to_one ? 1 : now.brothers[static_cast<std::size_t>(b)][static_cast<std::size_t>(stat + 1)] / 2);
                        params.push_back(std::move(p));
                        calls.push_back({0, set_size, 2, 0, avail_call.object, set});
                    }
        }
        // research: AddItemCount's parameters by their types (item, count, world context), a few items a batch
        const u64 give = to_give.empty() ? 0 : Function(ue.Class(avail_call.object), "AddItemCount");
        u16 give_size{};
        if (give && ue.Get(give + FunctionParmsSize, give_size) && give_size <= 256) {
            std::vector<u32> names, ints, objects;
            ue.Properties(give, [&](const std::string&, const std::string& type, u32 offset) {
                (type == "NameProperty" ? names : type == "IntProperty" ? ints : type == "ObjectProperty" ? objects : names).push_back(offset);
            });
            for (int k = 0; k < 20 && !to_give.empty() && !names.empty() && !ints.empty() && !objects.empty(); ++k) {
                std::vector<u8> p(give_size);
                Put(p, names[0], to_give.back()), Put(p, ints[0], s32{1}), Put(p, objects[0], instance);
                to_give.pop_back();
                params.push_back(std::move(p));
                calls.push_back({0, give_size, 3, 0, avail_call.object, give});
            }
        }
#endif
        if (due || use || hurt || order)
            for (int b = 0; b < 2; ++b)
                for (int k = 0; k < StatTypes; ++k) {
                    std::vector<u8> p(avail_call.size);
                    const auto& o = avail_call.offsets;
                    Put(p, o[0], PlayerIds[b]), Put(p, o[1], static_cast<u8>(k + 1)), Put(p, o[2], instance);
                    add(0, b * StatTypes + k, avail_call, std::move(p));
                }
        // the slots that open with the story or a bonus: the hammer's and the second accessory's
        if (gear_ready && open_call.function && (due || order))
            for (int b = 0; b < 2; ++b)
                for (const int slot : {1, 4}) {
                    std::vector<u8> p(open_call.size);
                    const auto& o = open_call.offsets;
                    Put(p, o[0], static_cast<s32>(slot)), Put(p, o[1], PlayerIds[b]), Put(p, o[2], instance);
                    add(5, b * 5 + slot, open_call, std::move(p));
                }
        // each comparison's inputs only: its room keeps the map the game filled last time (its allocation, reused by the next
        // call, never lost)
        for (const GearAsk* a : todo) {
            std::vector<u8> p(compare_call.offsets[4]);
            const auto& o = compare_call.offsets;
            Put(p, o[0], PlayerIds[a->brother]), Put(p, o[1], static_cast<s32>(a->slot)), Put(p, o[2], item_names[a->label]), Put(p, o[3], instance);
            params.push_back(std::move(p));
            calls.push_back({0, compare_call.size, 6, a->type, compare_call.object, compare_call.function, a->Key()});
        }
        // each call's parameters at its own 8-byte aligned room
        u32 at = CallParams, rooms = 0;
        bool ok = calls.size() <= MaxCalls;
        u32 request{}, done{};
        ok = ok && hook->load_u32(hook->userdata, CallRequest, &request) && hook->load_u32(hook->userdata, CallDone, &done) && request == done;
        for (std::size_t i = 0; ok && i < calls.size(); ++i) {
            Sent& c = calls[i];
            std::vector<u8>& p = params[i];
            u32 where = at;
            if (c.kind == 6) {
                where = CallRooms + room * rooms++;
                p.resize((p.size() + 3) & ~std::size_t{3});
            } else {
                const u32 size = (c.size + 7) & ~7u;
                if (at + size > CallRooms) {
                    ok = false;
                    break;
                }
                p.resize(size);
                at += size;
            }
            c.at = where;
            if (c.kind == 9)
                Put(p, mission_call.offsets[0], hook->mailbox_address + where + ((mission_call.size + 7) & ~7u));
            for (u32 w = 0; ok && w < p.size(); w += 4) {
                u32 word{};
                std::memcpy(&word, p.data() + w, 4);
                ok = hook->store_u32(hook->userdata, where + w, word);
            }
            const u32 record = CallRecords + 24 * static_cast<u32>(i);
            ok = ok && hook->store_u64(hook->userdata, record, c.object) && hook->store_u64(hook->userdata, record + 8, c.function) &&
                 hook->store_u64(hook->userdata, record + 16, hook->mailbox_address + where);
        }
        if (ok && hook->store_u32(hook->userdata, CallCount, static_cast<u32>(calls.size())) &&
            hook->store_u32(hook->userdata, CallRequest, request + 1)) {
            call_pending = request + 1, call_waited = 0, use_sent = std::move(use), gear_sent = std::move(order), plug_sent = std::move(plug);
            mission_sent = std::move(seen), rumble_sent = std::move(rumble), rumble_tries = 0;
        } else {
            calls.clear();
            // tried again on the next sample
            hud_fixes = std::move(fixes);
            std::scoped_lock lock{travel_mutex};
            if (use && !use_order)
                use_order = std::move(use);
            if (order && !gear_order)
                gear_order = std::move(order);
            if (plug && !plug_order)
                plug_order = std::move(plug);
            if (seen && !mission_order)
                mission_order = std::move(seen);
            if (rumble && !rumble_order)
                rumble_order = std::move(rumble);
        }
    }
    out = now;
    if (gear_wanted) {
        gear.diffs = diffs;
        gear_out = gear;
    } else {
        gear_out = {};
    }
    plugs_out = plugs_wanted ? plugs_last : Plugs{};
    missions_out = missions_wanted ? missions_last : Missions{};
    settings_out = settings_wanted ? settings_last : Settings{};
}

} // namespace MlbGame
