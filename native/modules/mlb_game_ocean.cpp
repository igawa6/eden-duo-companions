// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Ocean Map's live state, from the game instance's DriftVariable: the island ship's place every tick and, every
// few seconds, what the game's chart draws from (the explored sea, the currents', connections', islands' and reefs'
// restore data, the game flags).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <tuple>

#include "mlb_game.h"

namespace MlbGame {
namespace {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using s32 = std::int32_t;
using u64 = std::uint64_t;

// a refresh every 5 s: the explored sea read in slices over the first ticks, then the currents, the connections, the
// islands and reefs, the flags
constexpr u32 RefreshTicks = 300, MaskSlices = 32;
constexpr u32 LinesTick = MaskSlices, LinksTick = LinesTick + 1, ObjectsTick = LinksTick + 1, FlagsTick = ObjectsTick + 1;
// UDriftAutoMapping's bytes (native members: data pointer and count) and their size, MlbChart::MaskSide squared
constexpr u64 MappingData = 0x50, MappingCount = 0x58;
constexpr s32 MaskBytes = 2048 * 2048;
constexpr u64 SliceBytes = MaskBytes / MaskSlices;
// TMap<FName, UObject*>: elements {FName, object, hash links}; the sparse array's allocation bits (inline words, the
// secondary words, the bit count) and its free slot count
constexpr u64 ElementSize = 0x18, AllocInline = 0x10, AllocSecondary = 0x20, AllocBits = 0x28, FreeCount = 0x34;
constexpr s32 MaxElements = 4096, MaxStretches = 64, MaxFlagWords = 4096;
// the game flags' words in their "Flag" variable (TArray<uint32> at +0x28)
constexpr u64 FlagWords = 0x28;
// a drift object's hidden byte (native, not reflected: UDriftIslandObject::IsDiscovered reads it beside the status), a
// current's "targeted" byte (UDriftLineObject::SetTargeted, which RequestSetLineMoveTarget calls on the old and new
// target)
constexpr u64 DriftHidden = 0x38, LineTargeted = 0x3E0;
// a drift object's label (FName, UDriftObject::GetLabel)
constexpr u64 DriftLabel = 0x3C;
// the load plan's hook (native/mlb_hook.s): the mailbox's request count, the last request run, its command and result,
// a current's label, a world point, the drift system's updates run; a request not run after HookGiveUp samples (the
// drift system not updating) is taken back. Sounds: their request count, the last one played, the AkComponent, the
// event's name (an FString and its UTF-16 text, up to MaxSoundName characters) and the playing id
constexpr u32 HookRequest = 0x00, HookDone = 0x04, HookCommand = 0x08, HookResult = 0x0C, HookLabel = 0x10, HookPoint = 0x18,
              HookUpdates = 0x28, HookGiveUp = 600;
constexpr u32 SoundRequest = 0x30, SoundDone = 0x34, SoundComponent = 0x38, SoundName = 0x40, SoundPlaying = 0x50,
              SoundText = 0x60, MaxSoundName = 63;
// the functions whose ProcessEvent serves the sounds and calls too (the UI manager's and the brothers' ReceiveTick), and
// those runs
constexpr u32 HookEventFunctions = 0xE0, HookEventRuns = 0xF8;
// UStruct::SuperStruct (UE 4.27, not reflected)
constexpr u64 StructSuper = 0x40;
enum : u32 { HookNone, HookTarget, HookCancel, HookWarp, HookOpacity, HookSpeed };
// UDataTable's RowStruct and RowMap (TMap<FName, uint8*>), the island pictures' count (UiTX_Icon_Island_Large, 4 by 11)
constexpr u64 TableRowStruct = 0x28, TableRowMap = 0x30;
constexpr int IslandCells = 44;
// the warp's steps, in samples: the game's map opening (and closing), the cursor finding the current, the ship flying
// and settling; a button pressed again when nothing came of it; the map's actor looked for every few samples
constexpr u32 WarpOpenTicks = 300, WarpCloseTicks = 900, WarpAimTicks = 120, WarpFlyTicks = 900, WarpSettleTicks = 90, WarpRepress = 90,
              WarpScanTicks = 10;
// a move shorter than this (world units) keeps the heading; a speed rate above FastRate is the faster sailing, whose
// rate is FastSpeed (the game's chart's IslandShipSpeedRates[1], seen live)
constexpr float TurnMove = 1, FastRate = 1.0001f, FastSpeed = 10, NormalSpeed = 1;

// labels as the tables spell them: FNames compare without case, and the game's own may be capitalised (Island_205)
std::string Lower(std::string s) {
    for (char& c : s)
        c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return s;
}

} // namespace

std::string OceanLabel(std::string_view label) {
    return Lower(std::string{label});
}

bool OceanChart::Flag(std::string_view name) const {
    if (!tables)
        return false;
    const auto it = tables->flags.find(std::string{name});
    return it != tables->flags.end() && (it->second >> 5) < flags.size() && (flags[it->second >> 5] >> (it->second & 31) & 1);
}

std::vector<std::pair<std::string, u64>> Game::Objects(u64 map) {
    std::vector<std::pair<std::string, u64>> out;
    u64 data{};
    s32 num{}, free{};
    if (!map || !ue.Get(map, data) || !ue.Get(map + 8, num) || num <= 0 || num > MaxElements || !ue.Get(map + FreeCount, free))
        return out;
    std::vector<u8> bytes(ElementSize * static_cast<u64>(num));
    if (!ue.Read(data, bytes.data(), bytes.size()))
        return out;
    // with removed elements, only the allocated slots count
    std::vector<u32> alloc;
    if (free > 0) {
        s32 bits{};
        u64 secondary{};
        alloc.resize(static_cast<std::size_t>((num + 31) / 32));
        if (!ue.Get(map + AllocBits, bits) || !ue.Get(map + AllocSecondary, secondary) ||
            !ue.Read(secondary ? secondary : map + AllocInline, alloc.data(), alloc.size() * 4))
            return out;
    }
    for (s32 i = 0; i < num; ++i) {
        if (!alloc.empty() && !(alloc[static_cast<std::size_t>(i >> 5)] >> (i & 31) & 1))
            continue;
        const u8* e = &bytes[ElementSize * static_cast<u64>(i)];
        u32 name[2];
        u64 object{};
        std::memcpy(name, e, sizeof name);
        std::memcpy(&object, e + 8, sizeof object);
        if (!object || !name[0])
            continue;
        const std::string base = ue.Name(name[0]);
        out.emplace_back(name[1] ? base + "_" + std::to_string(name[1] - 1) : base, object);
    }
    return out;
}

bool Game::IslandIcon(u64 instance, const std::string& label, int& cell, float& size) {
    if (!island_table || ClassName(island_table) != "DataTable")
        return false;
    if (island_rows_table != island_table) {
        island_rows.clear(), island_rows_table = island_table;
        for (const auto& [name, row] : Objects(island_table + TableRowMap))
            island_rows.emplace(Lower(name), row);
    }
    const auto it = island_rows.find(label);
    if (it == island_rows.end())
        return false;
    const u64 row_struct = Ptr(island_table + TableRowStruct);
    const auto at = [&](std::string_view property) { return StructField(it->second, row_struct, property); };
    const std::string flag = NameAt(at("IconChangeFlagLabel"));
    s32 icon = -1;
    if (!ue.Get(at(!flag.empty() && GameFlag(instance, flag) ? "ChangedIconIndex" : "IconIndex"), icon) || icon < 0 || icon >= IslandCells)
        return false;
    cell = icon;
    if (!ue.Get(at("IconSizeX"), size) || !(size > 0))
        size = 0;
    return true;
}

std::pair<u64, u64> Game::Restore(u64 object) {
    const u64 cls = object ? ue.Class(object) : 0;
    if (!cls)
        return {};
    auto it = restore_structs.find(cls);
    if (it == restore_structs.end())
        it = restore_structs.emplace(cls, ue.PropertyStruct(cls, "RestoreData")).first;
    return {Field(object, "RestoreData"), it->second};
}

bool Game::Bool(u64 data, u64 strct, std::string_view property) {
    if (!data || !strct)
        return false;
    const auto key = std::make_pair(strct, std::string{property});
    auto it = bools.find(key);
    if (it == bools.end())
        it = bools.emplace(key, ue.BoolProperty(strct, property).value_or(std::pair<u32, u8>{0, 0})).first;
    u8 byte{};
    return it->second.second && ue.Get(data + it->second.first, byte) && (byte & it->second.second);
}

bool Game::Hooked() const {
    return hook && hook->mailbox_address && hook->mailbox_size >= SoundText + 2 * (MaxSoundName + 1) && hook->load_u32 &&
           hook->store_u32 && hook->store_u64;
}

std::int64_t Game::HookUpdateCount() const {
    u32 updates{}, events{};
    return Hooked() && hook->load_u32(hook->userdata, HookUpdates, &updates) && hook->load_u32(hook->userdata, HookEventRuns, &events)
               ? static_cast<std::int64_t>(updates) + events
               : -1;
}

void Game::HookEvent(const EdenDsmodHostApi& host, bool battle, bool trace) {
    // the drift system ticks only where the island ship sails: the UI manager's and the brothers' ReceiveTick run every frame,
    // and the load plan's ProcessEvent entry serves the sounds and calls when it is given one of them (kept written: a new game
    // process has a new mailbox). Each override is looked for up its object's classes.
    if (!Hooked())
        return;
    // in a battle neither the UI manager nor the brothers' actors tick: their battle meshes' animation updates (the brothers'
    // characters are found by research builds) run every frame
    const auto anim = [&](int b) {
        const u64 actor = battle_chara[b] ? ue.Outer(battle_chara[b]) : 0, mesh = actor ? Ptr(Field(actor, "Mesh")) : 0;
        return mesh ? Ptr(Field(mesh, "AnimScriptInstance")) : u64{0};
    };
    const u64 objects[3]{battle ? anim(0) : ui_manager, battle ? anim(1) : mario, battle ? u64{0} : luigi};
    const char* event = battle ? "BlueprintUpdateAnimation" : "ReceiveTick";
    for (std::size_t k = 0; k < 3; ++k) {
        const u64 cls = objects[k] ? ue.Class(objects[k]) : 0;
        if (cls != tick_classes[k]) {
            tick_classes[k] = cls, tick_functions[k] = 0;
            std::string chain;
            for (u64 c = cls; c && !tick_functions[k] && chain.size() < 400; c = Ptr(c + StructSuper))
                chain += " " + ue.ObjectName(c), tick_functions[k] = Function(c, event);
            if (trace && host.log && cls)
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod hook: tick" + chain + (tick_functions[k] ? " found" : " missing")).c_str());
        }
        hook->store_u64(hook->userdata, HookEventFunctions + 8 * static_cast<u32>(k), tick_functions[k]);
    }
}

bool Game::HookSend(u32 command, u64 label, const float* point) {
    u32 request{}, done{};
    if (!hook->load_u32(hook->userdata, HookRequest, &request) || !hook->load_u32(hook->userdata, HookDone, &done) || request != done)
        return false;
    bool ok = hook->store_u64(hook->userdata, HookLabel, label);
    for (u32 i = 0; i < 3 && point && ok; ++i) {
        u32 bits{};
        std::memcpy(&bits, point + i, 4);
        ok = hook->store_u32(hook->userdata, HookPoint + 4 * i, bits);
    }
    if (!ok || !hook->store_u32(hook->userdata, HookCommand, command) || !hook->store_u32(hook->userdata, HookRequest, request + 1))
        return false;
    hook_pending = request + 1, hook_command = command, hook_waited = 0;
    return true;
}

void Game::HookPoll(const EdenDsmodHostApi& host, bool trace) {
    if (!hook_pending || !Hooked())
        return;
    u32 request{}, done{}, result{};
    if (!hook->load_u32(hook->userdata, HookRequest, &request) || !hook->load_u32(hook->userdata, HookDone, &done))
        return;
    if (request != hook_pending) {
        hook_pending = 0; // a new game process: a new mailbox
        return;
    }
    if (done == hook_pending) {
        hook->load_u32(hook->userdata, HookResult, &result);
        if (trace && host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                     ("MLB DSMod hook command " + std::to_string(hook_command) + (result == 1 ? " run" : " refused")).c_str());
        hook_pending = 0;
    } else if (++hook_waited == HookGiveUp && hook->store_u32(hook->userdata, HookCommand, HookNone) && trace && host.log) {
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod hook command " + std::to_string(hook_command) + " taken back").c_str());
    }
}

void Game::HookSound(const EdenDsmodHostApi& host, bool trace) {
    const auto log = [&](const std::string& line) {
        if (trace && host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod sound " + line).c_str());
    };
    std::string event;
    bool voice{};
    {
        std::scoped_lock lock{travel_mutex};
        if (!Hooked()) {
            sounds.clear();
            return;
        }
        u32 request{}, done{}, playing{};
        if (!hook->load_u32(hook->userdata, SoundRequest, &request) || !hook->load_u32(hook->userdata, SoundDone, &done) ||
            request != done)
            return;
        if (sound_pending && sound_pending == done && hook->load_u32(hook->userdata, SoundPlaying, &playing))
            log("playing id " + std::to_string(playing));
        sound_pending = 0;
        if (sounds.empty())
            return;
        std::tie(event, voice) = std::move(sounds.front());
        sounds.pop_front();
    }
    // the game's own sound effects or voice component (SoundManagerBP: their volumes follow the game's options)
    const u64 component = Ptr(Field(sound_manager, voice ? "VoiceAkComponent" : "SeAkComponent"));
    u32 request{};
    if (!component || event.empty() || event.size() > MaxSoundName || !hook->load_u32(hook->userdata, SoundRequest, &request))
        return log(event + " dropped");
    const auto chars = static_cast<u32>(event.size() + 1);
    bool ok = hook->store_u64(hook->userdata, SoundComponent, component) &&
              hook->store_u64(hook->userdata, SoundName, hook->mailbox_address + SoundText) &&
              hook->store_u64(hook->userdata, SoundName + 8, static_cast<u64>(chars) << 32 | chars);
    // the event names are ASCII: two UTF-16 units a word, the terminator included
    for (u32 i = 0; i < chars && ok; i += 2) {
        const u32 lo = i < event.size() ? static_cast<u8>(event[i]) : 0, hi = i + 1 < event.size() ? static_cast<u8>(event[i + 1]) : 0;
        ok = hook->store_u32(hook->userdata, SoundText + 2 * i, lo | hi << 16);
    }
    if (ok && hook->store_u32(hook->userdata, SoundRequest, request + 1))
        sound_pending = request + 1, log(event);
}

void Game::HideMiniChart(const EdenDsmodHostApi& host, u64 home, bool trace) {
    if (!home)
        return;
    // the HUD's own switch (HomeWidget.IsHiddenDriftSystemUI, a widget variable, not saved): the mini chart is not
    // opened again (after the game's chart, the pause menu, a scene); Minus still opens the game's chart
    if (const u64 cls = ue.Class(home); cls != hud_class)
        hud_class = cls, hud_hidden = ue.BoolProperty(cls, "IsHiddenDriftSystemUI");
    u8 byte{};
    if (hud_hidden && host.write_memory && ue.Get(home + hud_hidden->first, byte) && !(byte & hud_hidden->second)) {
        byte |= hud_hidden->second;
        host.write_memory(host.userdata, home + hud_hidden->first, &byte, 1);
    }
    // the mini chart already open: the panel inside it made see-through (the HUD's animations fade the mini chart widget
    // itself, never this panel, whose opacity multiplies it)
    const u64 panel = Ptr(Field(Ptr(Field(home, "WipeNautical")), "Panel_WipeAll"));
    float opacity{};
    if (!panel || hook_pending || !Hooked() || !ue.Get(Field(panel, "RenderOpacity"), opacity) || !(opacity > 0))
        return;
    const float none[3]{};
    if (HookSend(HookOpacity, panel, none) && trace && host.log) {
        u8 shown{};
        ue.Get(Field(panel, "Visibility"), shown);
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                 ("MLB DSMod mini chart hidden (opacity was " + std::to_string(opacity) + ", panel visibility " + std::to_string(shown) +
                  (OnScreen(panel) ? ", on screen)" : ", off screen)")).c_str());
    }
}

void Game::SampleWarp(const EdenDsmodHostApi& host, bool trace) {
    {
        std::scoped_lock lock{travel_mutex};
        if (warp_asked && warp_step == 0 && Hooked()) {
            // the game's WarpIslandShip at the drift system's next update: no map on screen
            const auto it = line_objects.find(warp_label);
            u64 name{};
            const float point[3]{warp_at[0], warp_at[1], ship_z};
            if (it == line_objects.end() || !ue.Get(it->second + DriftLabel, name) || !name || HookSend(HookWarp, name, point))
                warp_asked = false;
            if (!warp_asked && trace && host.log)
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod warp to " + warp_label + " through the hook").c_str());
            return;
        }
        if (warp_asked && warp_step == 0)
            warp_step = 1, warp_since = ocean_ticks, warp_pressed = 0;
        warp_asked = false;
    }
    if (warp_step == 0)
        return;
    const u32 age = ocean_ticks - warp_since;
    const auto log = [&](const std::string& what) {
        if (trace && host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod warp " + what).c_str());
    };
    const auto next = [&](int step) { warp_step = step, warp_since = ocean_ticks, warp_pressed = 0; };
    // a button once, then again only if nothing came of it a while later
    const auto press = [&](const char* button) {
        if (warp_pressed == 0 || ocean_ticks - warp_pressed >= WarpRepress)
            press_now = button, warp_pressed = ocean_ticks;
    };
    // the map's actor while it is open, and its cursor
    if (!chart_actor || ClassName(chart_actor) != "NauticalChart3D_C") {
        chart_actor = 0;
        if (age % WarpScanTicks == 0)
            for (const u64 lvl : levels) {
                u64 actors{};
                s32 num{};
                if (!lvl || !ue.Get(lvl + LevelActors, actors) || !ue.Get(lvl + LevelActors + 8, num) || num <= 0 || num > MaxActors)
                    continue;
                std::vector<u64> list(static_cast<std::size_t>(num));
                if (ue.Read(actors, list.data(), list.size() * 8))
                    for (const u64 a : list)
                        if (a && ClassName(a) == "NauticalChart3D_C")
                            chart_actor = a;
            }
    }
    // the map's mode (NauticalChart3D.CurrentMode): 1 open, 2 open for a story event, 3 the HUD's mini map
    const u64 cursor = Ptr(Field(chart_actor, "CursorRoot"));
    u8 mode{};
    const bool open = chart_actor && ue.Get(Field(chart_actor, "CurrentMode"), mode) && (mode == 1 || mode == 2);
    const u64 line = [&] {
        const auto it = line_objects.find(warp_label);
        return it == line_objects.end() ? 0 : it->second;
    }();
    switch (warp_step) {
    case 1: // the map opening
        if (open)
            next(2), log("map open");
        else if (age > WarpOpenTicks)
            warp_step = 0, log("map did not open");
        else
            press("minus");
        break;
    case 2: { // the cursor on the current: the game looks for what is under it on its next update
        if (!Bool(cursor, ue.Class(cursor), "bIsCursorActive")) {
            if (age > WarpAimTicks)
                next(4), log("cursor not active");
            break;
        }
        const float at[3]{warp_at[0], warp_at[1], 0};
        const u8 moved = 1;
        if (const u64 place = Field(cursor, "CursorLocation"))
            host.write_memory(host.userdata, place, at, sizeof at);
        if (const auto flag = ue.BoolProperty(ue.Class(cursor), "bHasCursorMoved"))
            host.write_memory(host.userdata, cursor + flag->first, &moved, 1);
        const u64 over = Ptr(Field(cursor, "OverlappedActor"));
        if (line && over && Ptr(Field(over, "LineObject")) == line)
            next(3), log("aimed at " + warp_label);
        else if (age > WarpAimTicks)
            next(4), log("could not aim at " + warp_label);
        break;
    }
    case 3: // the warp: the ship lands on the current
        if (line && Ptr(Field(drift, "IslandShipRidingLine")) == line && age > WarpSettleTicks)
            next(4), log("landed");
        else if (age > WarpFlyTicks)
            next(4), log("no warp");
        else if (warp_pressed == 0)
            press("y");
        break;
    case 4: // the map closing (once whatever it shows after the warp lets it)
        if (!open)
            warp_step = 0, log("map closed");
        else if (age > WarpCloseTicks)
            warp_step = 0, log("map did not close");
        else
            press("minus");
        break;
    default:
        warp_step = 0;
    }
}

void Game::SampleOcean(const EdenDsmodHostApi& host, u64 instance, Ocean& out, bool trace) {
    out = {};
    press_now.clear();
    if (!ocean_wanted || !drift || ue.Class(drift) != drift_class) {
        ocean_ticks = 0;
        return;
    }
    // the ship: its restore data's place, the heading from its last move
    const u64 ship = Ptr(Field(drift, "DriftIslandShip"));
    const auto [ship_data, ship_struct] = Restore(ship);
    float at[3]{};
    if (!ship_data || !ue.Read(StructField(ship_data, ship_struct, "Location"), at, sizeof at) || !std::isfinite(at[0]) || !std::isfinite(at[1]))
        return;
    const float dx = at[0] - ship_last[0], dy = at[1] - ship_last[1];
    if (std::hypot(dx, dy) >= TurnMove) {
        const float yaw = std::atan2(dy, dx) * 57.29578f;
        ship_heading = static_cast<int>(std::floor(std::fmod(yaw + 45 + 720, 360.0f) / 90)) & 3;
        ship_last[0] = at[0], ship_last[1] = at[1];
    }
    out.on = true, out.x = at[0], out.y = at[1], out.heading = ship_heading;
    ship_z = std::isfinite(at[2]) ? at[2] : 0;
    SampleWarp(host, trace);
    // the ship's speed (1 normal), and whether the story has given the faster sailing and the warps (the game's chart's
    // IslandShipSpeedUpEnableFlagLabel, JumpLineEnableFlagLabel and DivingLineEnableFlagLabel)
    ue.Get(StructField(ship_data, ship_struct, "SpeedRate"), out.speed);
    out.fast = out.speed > FastRate;
    if (ocean_ticks % RefreshTicks == FlagsTick)
        fast_open = GameFlag(instance, "Island001_Sce_0300"),
        warp_open = GameFlag(instance, "OPE_MENU_DRIFTWARPFLY") || GameFlag(instance, "OPE_MENU_DRIFTWARPDIVE");
    out.fast_unlocked = fast_open, out.warp_unlocked = warp_open;
    const auto label_of = [](const std::unordered_map<u64, std::string>& labels, u64 object) {
        const auto it = labels.find(object);
        return it == labels.end() ? std::string{} : it->second;
    };
    // a travel order: the game's RequestSetLineMoveTarget (or RequestCancelLineMove) through the hook, the route planned
    // at once; without the hook its writes minus the broadcast (the drift system plans the route again each time the
    // ship's next connection changes, so the ship heads there from the next connection on)
    {
        std::scoped_lock lock{travel_mutex};
        // the speed: the island ship's own setter through the hook (the top screen's wind and the ship's effects come with
        // it), else a write
        if (fast_asked) {
            const float rate[3]{fast_wanted ? FastSpeed : NormalSpeed};
            if (Hooked()) {
                fast_asked = !HookSend(HookSpeed, 0, rate);
            } else if (host.write_memory) {
                fast_asked = false;
                if (const u64 speed = StructField(ship_data, ship_struct, "SpeedRate"))
                    host.write_memory(host.userdata, speed, rate, 4);
            }
        }
        if (travel_asked && Hooked()) {
            const auto it = line_objects.find(travel);
            u64 name{};
            if (travel.empty() ? HookSend(HookCancel, 0, nullptr)
                               : it == line_objects.end() || !ue.Get(it->second + DriftLabel, name) || !name || HookSend(HookTarget, name, nullptr))
                travel_asked = false;
            if (!travel_asked && trace && host.log)
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                         ("MLB DSMod ocean travel to " + (travel.empty() ? std::string{"none"} : travel) + " through the hook").c_str());
        }
        if (travel_asked && !Hooked() && host.write_memory) {
            travel_asked = false;
            const u64 target_at = Field(drift, "LineMoveTarget");
            const u64 old = Ptr(target_at);
            const auto it = line_objects.find(travel);
            const u64 line = travel.empty() || it == line_objects.end() ? 0 : it->second;
            const u8 off = 0, on = 1;
            if (target_at && old != line && (travel.empty() || line)) {
                if (old)
                    host.write_memory(host.userdata, old + LineTargeted, &off, 1);
                host.write_memory(host.userdata, target_at, &line, 8);
                if (line)
                    host.write_memory(host.userdata, line + LineTargeted, &on, 1);
                if (trace && host.log)
                    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod ocean travel to " + (travel.empty() ? std::string{"none"} : travel)).c_str());
            }
        }
    }
    // where the ship is and where it heads, and the connections the game plans to take
    out.riding = label_of(line_labels, Ptr(Field(drift, "IslandShipRidingLine")));
    out.target = label_of(line_labels, Ptr(Field(drift, "LineMoveTarget")));
    out.moving = label_of(link_labels, Ptr(Field(drift, "MovingConnect")));
    if (const u64 plan = Field(drift, "LineMoveRoutePlanConnects")) {
        u64 items{};
        s32 n{};
        if (ue.Get(plan, items) && ue.Get(plan + 8, n) && n > 0 && n <= MaxStretches) {
            std::vector<u64> connects(static_cast<std::size_t>(n));
            if (ue.Read(items, connects.data(), connects.size() * 8))
                for (const u64 c : connects)
                    out.plan.push_back(label_of(link_labels, c));
        }
    }

    // the chart, a part at a time
    const u32 tick = ocean_ticks++ % RefreshTicks;
    if (tick < MaskSlices) {
        if (tick == 0)
            ocean_next = {}, ocean_next.mask.resize(MaskBytes);
        const u64 mapping = Ptr(Field(drift, "DriftAutoMapping"));
        const u64 bytes = Ptr(mapping + MappingData);
        s32 count{};
        if (!ocean_next.mask.empty() &&
            (!bytes || !ue.Get(mapping + MappingCount, count) || count != MaskBytes ||
             !ue.Read(bytes + tick * SliceBytes, ocean_next.mask.data() + tick * SliceBytes, SliceBytes)))
            ocean_next.mask.clear();
    } else if (tick == LinesTick) {
        line_labels.clear(), line_objects.clear();
        for (const auto& [label, line] : Objects(Field(drift, "DriftLines"))) {
            line_labels.emplace(line, Lower(label)), line_objects.emplace(Lower(label), line);
            const auto [data, strct] = Restore(line);
            OceanLine l{Bool(data, strct, "IsDiscovered"), Bool(data, strct, "IsRideable"), Bool(data, strct, "IsCompleteReaching")};
            u64 starts{}, ends{};
            s32 n{}, m{};
            const u64 s = StructField(data, strct, "ReachedSplineStartDistances"), e = StructField(data, strct, "ReachedSplineEndDistances");
            if (s && e && ue.Get(s, starts) && ue.Get(s + 8, n) && ue.Get(e, ends) && ue.Get(e + 8, m) && n == m && n > 0 && n <= MaxStretches) {
                std::vector<float> a(static_cast<std::size_t>(n)), b(static_cast<std::size_t>(n));
                if (ue.Read(starts, a.data(), a.size() * 4) && ue.Read(ends, b.data(), b.size() * 4))
                    for (s32 i = 0; i < n; ++i)
                        l.reached.push_back({a[static_cast<std::size_t>(i)], b[static_cast<std::size_t>(i)]});
            }
            ocean_next.lines.emplace(Lower(label), std::move(l));
        }
    } else if (tick == LinksTick) {
        link_labels.clear();
        for (const auto& [label, connect] : Objects(Field(drift, "DriftConnects"))) {
            link_labels.emplace(connect, Lower(label));
            const auto [data, strct] = Restore(connect);
            ocean_next.links.emplace(Lower(label), Bool(data, strct, "IsDiscovered"));
        }
    } else if (tick == ObjectsTick) {
        // the islands the drift system holds (the chart draws each of them; one linked to the ship is gone from it) and
        // the landmark reefs, named from their maps
        constexpr std::pair<const char*, const char*> Lists[]{{"DriftIslandsArray", "DriftIslands"}, {"DriftUniqueObjectsArray", "DriftUniqueObjects"}};
        for (const auto& [array, map] : Lists) {
            std::unordered_map<u64, std::string> labels;
            for (const auto& [label, object] : Objects(Field(drift, map)))
                labels.emplace(object, Lower(label));
            const u64 list = Field(drift, array);
            u64 items{};
            s32 n{};
            if (!list || !ue.Get(list, items) || !ue.Get(list + 8, n) || n <= 0 || n > MaxElements)
                continue;
            std::vector<u64> objects(static_cast<std::size_t>(n));
            if (!ue.Read(items, objects.data(), objects.size() * 8))
                continue;
            for (const u64 object : objects) {
                const auto label = labels.find(object);
                const auto [data, strct] = Restore(object);
                u8 status{}, hidden{};
                float place[2]{};
                if (label == labels.end() || !ue.Get(StructField(data, strct, "Status"), status) ||
                    !ue.Read(StructField(data, strct, "Location"), place, sizeof place) || !ue.Get(object + DriftHidden, hidden))
                    continue;
                OceanObject o{status, place[0], place[1], hidden != 0};
                if (status >= 4 && !hidden)
                    IslandIcon(instance, label->second, o.icon, o.size);
                ocean_next.objects.emplace(label->second, o);
            }
        }
    } else if (tick == FlagsTick) {
        u64 words{};
        s32 n{};
        GameFlag(instance, 0u); // finds the flags' variable when missing
        if (flags && ue.Get(flags + FlagWords, words) && ue.Get(flags + FlagWords + 8, n) && n > 0 && n <= MaxFlagWords) {
            ocean_next.flags.resize(static_cast<std::size_t>(n));
            if (!ue.Read(words, ocean_next.flags.data(), ocean_next.flags.size() * 4))
                ocean_next.flags.clear();
        }
        {
            std::scoped_lock lock{tables_mutex};
            ocean_next.tables = tables;
        }
        // a whole read: a new chart when anything differs
        std::string changed;
        if (ocean_chart) {
            const OceanChart& c = *ocean_chart;
            changed = std::string{c.mask != ocean_next.mask ? " mask" : ""} + (c.lines != ocean_next.lines ? " lines" : "") +
                      (c.links != ocean_next.links ? " links" : "") + (c.objects != ocean_next.objects ? " objects" : "") +
                      (c.flags != ocean_next.flags ? " flags" : "");
        }
        if (!ocean_chart || !changed.empty()) {
            ocean_chart = std::make_shared<const OceanChart>(std::move(ocean_next));
            ++ocean_version;
        }
        ocean_next = {};
        if (trace && host.log && ocean_chart) {
            const OceanChart& c = *ocean_chart;
            int found = 0, rideable = 0, complete = 0, links = 0;
            for (const auto& [k, l] : c.lines)
                found += l.discovered, rideable += l.rideable, complete += l.complete;
            for (const auto& [k, f] : c.links)
                links += f;
            int explored = 0;
            for (const u8 b : c.mask)
                explored += b < 128;
            std::string probe;
            for (const char* k : {"line04_01", "line01_01", "sea02_a", "sea02_b1"})
                if (const auto it = c.lines.find(k); it != c.lines.end()) {
                    char s[160];
                    std::snprintf(s, sizeof s, " %s=%d%d%d/%zu", k, it->second.discovered, it->second.rideable, it->second.complete,
                                  it->second.reached.size());
                    probe += s;
                    for (const auto& r : it->second.reached)
                        probe += "[" + std::to_string(static_cast<int>(r[0])) + "-" + std::to_string(static_cast<int>(r[1])) + "]";
                }
            probe += " shown:";
            for (const auto& [k, obj] : c.objects)
                if (obj.status >= 3 || obj.hidden)
                    probe += " " + k + "=" + std::to_string(obj.status) + (obj.hidden ? "h" : "") + (obj.icon >= 0 ? "/" + std::to_string(obj.icon) : "");
            probe += " some:";
            int listed = 0;
            for (const auto& [k, obj] : c.objects)
                if (!k.starts_with("landmark") && listed++ < 6)
                    probe += " " + k;
            for (const char* k : {"island_205", "island_008", "landmark_01_02", "landmark_03_04"})
                if (const auto it = c.objects.find(k); it != c.objects.end()) {
                    char s[120];
                    std::snprintf(s, sizeof s, " %s=%d@(%.0f,%.0f)", k, it->second.status, it->second.x, it->second.y);
                    probe += s;
                }
            float raw[3]{};
            ue.Read(ship + 0x44, raw, sizeof raw);
            u32 updates{};
            if (Hooked())
                hook->load_u32(hook->userdata, HookUpdates, &updates);
            char line[1400];
            std::snprintf(line, sizeof line,
                          "MLB DSMod ocean v%llu ship=(%.1f,%.1f) raw44=(%.1f,%.1f) heading=%d lines=%zu found=%d rideable=%d complete=%d "
                          "links=%zu/%d objects=%zu mask=%zu explored=%d flags=%zu riding=%s target=%s moving=%s plan=%zu speed=%.3f fast_open=%d "
                          "warp_open=%d hook=%d/%u changed:%s%s",
                          static_cast<unsigned long long>(ocean_version), at[0], at[1], raw[0], raw[1], ship_heading, c.lines.size(), found,
                          rideable, complete, c.links.size(), links, c.objects.size(), c.mask.size(), explored, c.flags.size(), out.riding.c_str(),
                          out.target.c_str(), out.moving.c_str(), out.plan.size(), out.speed, fast_open, warp_open, Hooked() ? 1 : 0, updates,
                          changed.c_str(), probe.c_str());
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
        }
    }
    out.chart = ocean_chart;
    out.version = ocean_version;
}

} // namespace MlbGame
