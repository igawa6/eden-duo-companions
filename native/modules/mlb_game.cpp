// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_game.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "mlb_assets.h"
#include "mlb_pin.h"

namespace MlbGame {
namespace {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using s32 = std::int32_t;
using u64 = std::uint64_t;
using s64 = std::int64_t;

// 1.0.1 code that addresses the roots: FNamePool's block table (a getter: adrp x0, add x0, ret),
// GUObjectArray (adrp x0, add x0, before a call) and GEngine (adrp x8, ldr x0)
constexpr u64 NameBlocksAt = 0xBE67D0, ObjectArrayAt = 0xDCB6C8, EngineAt = 0x2C17930;
constexpr u32 Ret = 0xD65F03C0;
// the reference controller of UWidget::MyWidget (a TWeakPtr<SWidget>, whose shared count is above zero while the
// widget's Slate widget lives, i.e. while it is on screen): not reflected in 4.27
constexpr u64 WidgetSlate = 0xE0;
constexpr s32 MaxLevels = 256, ScanSlice = 2000;
// game flags (rows of Flags/BitFlagDb): the pause menu opened by the story
constexpr u32 FlagMenuMain = 502;
// a level's managers are looked for once a second, for half a minute after it changes
// managers still missing are looked for once a second for half a minute after the levels change, then every 10 s
constexpr int RescanTicks = 60, MaxRescans = 30, IdleRescanTicks = 600;
constexpr u32 NoOffset = ~0u;
constexpr std::string_view LogoPrefix{"UiTX_TitleLogo_"};

// the UI manager's and the movie manager's widgets for pre-rendered movies, and the UI manager's dialogs that may
// come outside a field event
constexpr const char* MovieWidgets[]{"UiWD_Movie", "UiWD_MovieEvent", "UiWD_MovieSense"};
constexpr const char* MovieManagerWidgets[]{"MovieUI", "MovieBinkUI"};
constexpr const char* DialogWidgets[]{"UiWD_TutorialInfoPopup", "UiWD_TutorialCanvas", "UiWD_Tutorial_MultiFocus", "UiWD_CommonDialog"};

// research: the UI manager's and the game instance's widgets the trace reports while on screen, and the field event
// manager's flags it reports while set
constexpr const char* UiWidgets[]{"HomeWidgetBase", "UiWDChoicesList", "Monologue", "UiWD_TutorialCanvas", "UiWD_Tutorial_MultiFocus",
                                  "UiWD_TutorialInfoPopup", "UiWD_CommonDialog", "UiWD_EventPicture", "UiWD_Movie", "UiWD_MovieSense",
                                  "UiWD_MovieEvent", "UiWD_Skip_FastForward", "WipeWidget", "FadeWidget", "EventInputGuideWidget",
                                  "UiWD_PopupAction", "UiWDCommonToast", "UiWD_EventCaptionSeaArea", "UiWD_CaptionIsland",
                                  "UiWD_IslandFloorName", "UiWD_SubQuestStart", "MainMenuBase", "UiWD_BattleEncount"};
constexpr const char* UiWidgetLists[]{"BalloonRuby", "BalloonSystemRuby"};
constexpr const char* InstanceWidgets[]{"FadeWidget", "EncountFadeWidget", "MapFadeWidget", "LoadingWidget", "BattleLoadingWidget"};
constexpr const char* EventFlags[]{"IsPlay", "Playing", "PlayingFastForward", "IsPlayingSerifSkip", "IsHomeWidgetVisible", "IsPlayMapInEvent"};

} // namespace

u64 Game::Ptr(u64 at) const {
    u64 p{};
    return at && ue.Get(at, p) ? p : 0;
}

bool Game::Attach(const EdenDsmodHostApi& host) {
    u32 ret{};
    const u64 blocks = MlbPin::AdrpAdd(host, NameBlocksAt, 0);
    const u64 objects = MlbPin::AdrpAdd(host, ObjectArrayAt, 0);
    engine_global = MlbPin::AdrpLdr(host, EngineAt, 8);
    if (!blocks || !objects || !engine_global || !MlbPin::Read(host, host.main_base + NameBlocksAt + 8, &ret, 4) || ret != Ret)
        return false;
    return ue.Attach(host, blocks, objects);
}

std::string Game::ClassName(u64 object) {
    const u64 cls = ue.Class(object);
    if (!cls)
        return {};
    auto it = class_names.find(cls);
    if (it == class_names.end())
        it = class_names.emplace(cls, ue.ObjectName(cls)).first;
    return it->second;
}

u32 Game::Offset(u64 cls, std::string_view property) {
    const auto key = std::make_pair(cls, std::string{property});
    if (const auto it = offsets.find(key); it != offsets.end())
        return it->second;
    const u32 off = ue.PropertyOffset(cls, property).value_or(NoOffset);
    offsets.emplace(key, off);
    return off;
}

u64 Game::Field(u64 object, std::string_view property) {
    const u32 off = object ? Offset(ue.Class(object), property) : NoOffset;
    return off == NoOffset ? 0 : object + off;
}

u64 Game::StructField(u64 data, u64 strct, std::string_view property) {
    const u32 off = data && strct ? Offset(strct, property) : NoOffset;
    return off == NoOffset ? 0 : data + off;
}

std::string Game::NameAt(u64 at) {
    u32 fname[2]{};
    if (!at || !ue.Read(at, fname, sizeof fname) || !fname[0])
        return {};
    const std::string base = ue.Name(fname[0]);
    return base == "None" ? std::string{} : fname[1] ? base + "_" + std::to_string(fname[1] - 1) : base;
}

bool Game::OnScreen(u64 widget) {
    if (!widget)
        return false;
    u8 visibility{};
    s32 shared{};
    const u64 slate = Ptr(widget + WidgetSlate);
    // ESlateVisibility: 1 Collapsed, 2 Hidden
    return slate && ue.Get(slate + 8, shared) && shared > 0 && ue.Get(Field(widget, "Visibility"), visibility) && visibility != 1 &&
           visibility != 2;
}

bool Game::ReadLevels(u64 world, std::vector<u64>& out) {
    const u64 at = Field(world, "Levels");
    u64 data{};
    s32 count{};
    out.clear();
    if (!at || !ue.Get(at, data) || !ue.Get(at + 8, count) || count < 0 || count > MaxLevels)
        return false;
    out.resize(static_cast<std::size_t>(count));
    return !count || ue.Read(data, out.data(), out.size() * 8);
}

bool Game::ManagersGone() {
    const std::pair<u64, u64> managers[]{
        {ui_manager, ui_class}, {event_manager, event_class}, {balloon_manager, balloon_class}, {movie_manager, movie_class},
        {battle_main, battle_class}, {chart_actor, chart_class}, {sound_manager, sound_class}};
    return std::any_of(std::begin(managers), std::end(managers), [&](const auto& m) { return m.first && ue.Class(m.first) != m.second; });
}

void Game::FindManagers(u64 world) {
    ui_manager = ui_class = event_manager = event_class = balloon_manager = balloon_class = movie_manager = movie_class = 0;
    battle_main = battle_class = chart_actor = chart_class = sound_manager = sound_class = 0;
    // a field keeps its managers in one of its streamed sublevels
    std::vector<u64> lvls;
    if (!ReadLevels(world, lvls))
        return;
    for (const u64 lvl : lvls) {
        u64 data{};
        s32 num{};
        if (!lvl || !ue.Get(lvl + LevelActors, data) || !ue.Get(lvl + LevelActors + 8, num) || num < 0 || num > MaxActors)
            continue;
        std::vector<u64> actors(static_cast<std::size_t>(num));
        if (num && !ue.Read(data, actors.data(), actors.size() * 8))
            continue;
        for (const u64 actor : actors) {
            const std::string cls = actor ? ClassName(actor) : "";
            if (cls == "UserInterfaceManagerBP_C")
                ui_manager = actor, ui_class = ue.Class(actor);
            else if (cls == "FieldEventManager_C")
                event_manager = actor, event_class = ue.Class(actor);
            else if (cls == "BalloonManagerBP_C")
                balloon_manager = actor, balloon_class = ue.Class(actor);
            else if (cls == "VMMovieManagerBP_C")
                movie_manager = actor, movie_class = ue.Class(actor);
            else if (cls == "BattleMainBP_C")
                battle_main = actor, battle_class = ue.Class(actor);
            else if (cls == "NauticalChart3D_C")
                chart_actor = actor, chart_class = ue.Class(actor);
            else if (cls == "SoundManagerBP_C")
                sound_manager = actor, sound_class = ue.Class(actor);
        }
    }
}

bool Game::Location(u64 actor, float (&xyz)[3]) {
    // an attached root's relative location is its parent's: then the world transform's translation is read
    const u64 root = Ptr(Field(actor, "RootComponent"));
    const u64 at = !root ? 0 : Ptr(Field(root, "AttachParent")) ? root + WorldTranslation : Field(root, "RelativeLocation");
    return at && ue.Read(at, xyz, sizeof xyz) && std::isfinite(xyz[0]) && std::isfinite(xyz[1]);
}

void Game::ProbeKicks(const EdenDsmodHostApi& host) {
    if (probe && ue.Class(probe) != probe_class)
        probe = probe_class = 0;
    // a finished attack's object lingers a while: the newest one (highest object index) is the one playing
    if (probe_scans++ % 30 == 0) {
        u64 newest{};
        s32 newest_index{-1};
        for (const u64 lvl : levels) {
            u64 data{};
            s32 num{};
            if (!lvl || !ue.Get(lvl + LevelActors, data) || !ue.Get(lvl + LevelActors + 8, num) || num < 0 || num > MaxActors)
                continue;
            std::vector<u64> actors(static_cast<std::size_t>(num));
            if (num && !ue.Read(data, actors.data(), actors.size() * 8))
                continue;
            for (const u64 actor : actors) {
                s32 index{};
                if (actor && ClassName(actor) == "BattleObjBARedCarapace_C" && ue.Get(actor + 0xC, index) && index > newest_index)
                    newest = actor, newest_index = index;
            }
        }
        if (newest && newest != probe) {
            probe = newest, probe_class = ue.Class(newest);
            kick = {}, kick_prev_dist = -1;
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, "MLB DSMod kick: red shell attack found");
        }
    }
    if (!probe)
        return;
    Kick now;
    s32 m{}, l{};
    ue.Get(Field(probe, "Phase"), now.phase);
    ue.Get(Field(probe, "IsKickSucces"), now.success);
    ue.Get(Field(probe, "IsEndInputPart"), now.end);
    ue.Get(Field(probe, "IsLastInputSucces"), now.last);
    ue.Get(Field(probe, "RemainKickTime"), now.remain);
    if (ue.Get(Field(probe, "KickCntM"), m) && ue.Get(Field(probe, "KickCntL"), l))
        now.hits = m + l;
    // the kicker is a battle character whose actor is its outer (GetDistanceBetweenShell: XY distance to the shell)
    u64 kicker = Ptr(Field(probe, "ActKicker"));
    if (kicker && !Field(kicker, "RootComponent"))
        kicker = ue.Outer(kicker);
    float a[3]{}, b[3]{};
    if (kicker && Location(kicker, a) && Location(Ptr(Field(probe, "ActKickObj")), b))
        now.dist = std::hypot(a[0] - b[0], a[1] - b[1]);
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const double dt = kick_last_time ? (t - kick_last_time) * 1000 : 0;
    kick_last_time = t;
    auto log = [&](const char* what) {
        char line[256];
        std::snprintf(line, sizeof line, "MLB DSMod kick: %-6s phase=%u hits=%d dist=%.1f prev=%.1f remain=%.3f dt=%.1fms last=%u",
                      what, now.phase, now.hits, now.dist, kick.dist, now.remain, dt, now.last);
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
    };
    if (now.phase != kick.phase)
        log("phase");
    if (now.remain > 0 && kick.remain <= 0)
        log("early");  // a press out of range: the kick plays, and lands if the shell comes in range in time
    if (now.hits > kick.hits)
        log("hit");
    if (now.end && !kick.end)
        log(now.success ? "end-ok" : "end-ko");
    if (now.last != kick.last)
        log("last");
    // the closest the shell came on each pass, and frame hitches while it flies
    if (kick.dist >= 0 && now.dist > kick.dist && kick_prev_dist > kick.dist)
        log("pass");
    if (dt > 25 && !now.end)
        log("hitch");
    kick_prev_dist = kick.dist;
    kick = now;
    // from the finale on: the player camera manager's view target and cached point of view (location, rotation,
    // fov), whenever either moves
    if (now.phase < 4)
        return;
    const u64 instance = Ptr(Field(world, "OwningGameInstance"));
    u64 players{};
    if (!ue.Get(Field(instance, "LocalPlayers"), players))
        return;
    const u64 controller = Ptr(Field(Ptr(players), "PlayerController"));
    const u64 camera = Ptr(Field(controller, "PlayerCameraManager"));
    const u64 view = Field(camera, "ViewTarget"), cache = Field(camera, "CameraCachePrivate");
    float pov[7]{}, stamp{};
    if (!view || !cache || !ue.Read(cache + 0x10, pov, sizeof pov) || !ue.Get(cache, stamp))
        return;
    const u64 target = Ptr(view);
    float moved = 0;
    for (int k = 0; k < 6; ++k)
        moved = std::max(moved, std::abs(pov[k] - cam_pov[k]));
    if (target == cam_target && moved < 0.5f)
        return;
    char line[320];
    std::snprintf(line, sizeof line, "MLB DSMod kick: cam    phase=%u target=%s loc=(%.1f %.1f %.1f) rot=(%.2f %.2f %.2f) fov=%.1f stamp=%.3f",
                  now.phase, target ? ue.ObjectName(target).c_str() : "-", pov[0], pov[1], pov[2], pov[3], pov[4], pov[5], pov[6], stamp);
    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
    cam_target = target;
    std::copy(std::begin(pov), std::end(pov), cam_pov);
}

std::string Game::Callee(u64 function) {
    // UStruct::Script (in-memory bytecode) at +0x60; an entry point calls its event with EX_LocalFinalFunction or
    // EX_FinalFunction followed by the UFunction pointer
    u64 data{};
    s32 num{};
    if (!function || !ue.Get(function + 0x60, data) || !ue.Get(function + 0x68, num) || num <= 0 || num > 0x1000)
        return {};
    std::vector<u8> code(static_cast<std::size_t>(num));
    if (!ue.Read(data, code.data(), code.size()))
        return {};
    for (std::size_t i = 0; i + 13 <= code.size(); ++i) {
        if (code[i] == 0x46 || code[i] == 0x1C) {
            u64 target{};
            std::memcpy(&target, &code[i + 1], 8);
            if (target && ClassName(target) == "Function")
                return ue.ObjectName(target);
        } else if (code[i] == 0x45 || code[i] == 0x1B) {
            // EX_LocalVirtualFunction / EX_VirtualFunction: an FScriptName (comparison index, display index, number)
            u32 index{};
            std::memcpy(&index, &code[i + 1], 4);
            const std::string name = ue.Name(index);
            if (!name.empty() && name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos)
                return name;
        }
    }
    return {};
}

void Game::LogSequence(const EdenDsmodHostApi& host, u64 sequence, const std::string& name) {
    auto log = [&](const std::string& line) { host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod seq " + line).c_str()); };
    const u64 scene = Ptr(Field(sequence, "MovieScene"));
    s32 rate[4]{};
    ue.Read(Field(scene, "TickResolution"), rate, 8);
    ue.Read(Field(scene, "DisplayRate"), rate + 2, 8);
    char head[160];
    std::snprintf(head, sizeof head, "%s at %llX tick=%d/%d display=%d/%d", name.c_str(), static_cast<unsigned long long>(sequence), rate[0],
                  rate[1], rate[2], rate[3]);
    log(head);
    // master tracks, then each binding's (FMovieSceneBinding: guid, name, tracks at +0x20, 0x30 bytes)
    std::vector<u64> tracks;
    auto add = [&](u64 at) {
        u64 data{};
        s32 num{};
        if (!at || !ue.Get(at, data) || !ue.Get(at + 8, num) || num <= 0 || num > 256)
            return;
        std::vector<u64> list(static_cast<std::size_t>(num));
        if (ue.Read(data, list.data(), list.size() * 8))
            tracks.insert(tracks.end(), list.begin(), list.end());
    };
    add(Field(scene, "MasterTracks"));
    const u64 bindings_at = Field(scene, "ObjectBindings");
    u64 bindings{};
    s32 nbindings{};
    if (bindings_at && ue.Get(bindings_at, bindings) && ue.Get(bindings_at + 8, nbindings) && nbindings > 0 && nbindings < 256)
        for (s32 i = 0; i < nbindings; ++i)
            add(bindings + 0x30 * static_cast<u64>(i) + 0x20);
    if (name.starts_with("BS_BA_RedCarapace_"))
        for (const u64 track : tracks) {
            u64 sections{};
            s32 nsections{};
            const u64 at = track && ClassName(track) == "MovieSceneAkAudioEventTrack" ? Field(track, "Sections") : 0;
            if (!at || !ue.Get(at, sections) || !ue.Get(at + 8, nsections) || nsections <= 0 || nsections > 256)
                continue;
            for (s32 i = 0; i < nsections; ++i) {
                const u64 section = Ptr(sections + 8 * static_cast<u64>(i));
                // EventName: an FString of UTF-16 units, its length counting the terminator
                const u64 field = Field(section, "EventName");
                u64 text{};
                s32 len{};
                std::string event;
                std::vector<char16_t> wide;
                if (field && ue.Get(field, text) && ue.Get(field + 8, len) && len > 1 && len < 128)
                    wide.resize(static_cast<std::size_t>(len - 1));
                if (!wide.empty() && ue.Read(text, wide.data(), wide.size() * 2))
                    for (const char16_t c : wide)
                        event += c < 128 ? static_cast<char>(c) : '?';
                // the section's TSharedPtr<FWwiseEventTracker>, not reflected
                audio.push_back({sequence, Ptr(section + 0xE0), name.substr(18) + ":" + event});
            }
        }
    auto bound = [](u8 type, s32 value) { return type == 2 ? std::string{"open"} : std::to_string(value) + (type == 0 ? "i" : "x"); };
    for (const u64 track : tracks) {
        if (!track || ClassName(track) != "MovieSceneEventTrack")
            continue;
        u64 sections{};
        s32 nsections{};
        const u64 at = Field(track, "Sections");
        if (!at || !ue.Get(at, sections) || !ue.Get(at + 8, nsections) || nsections <= 0 || nsections > 256)
            continue;
        for (s32 i = 0; i < nsections; ++i) {
            const u64 section = Ptr(sections + 8 * static_cast<u64>(i));
            const std::string cls = section ? ClassName(section) : "";
            u8 range[16]{};
            ue.Read(Field(section, "SectionRange"), range, 16);
            s32 lo{}, hi{};
            std::memcpy(&lo, range + 4, 4), std::memcpy(&hi, range + 12, 4);
            std::string line = "  " + std::string{cls == "MovieSceneEventRepeaterSection" ? "repeat " : "trigger"} + " [" +
                               bound(range[0], lo) + ", " + bound(range[8], hi) + ") @" + std::to_string(section % 0x1000000);
            if (cls == "MovieSceneEventRepeaterSection") {
                const u64 fn = Ptr(Field(section, "Event"));
                line += " " + (fn ? ue.ObjectName(fn) : std::string{"-"}) + " -> " + Callee(fn);
            } else {
                const u64 channel = Field(section, "EventChannel");
                u64 times{}, values{};
                s32 ntimes{}, nvalues{};
                if (channel && ue.Get(channel + 8, times) && ue.Get(channel + 0x10, ntimes) && ue.Get(channel + 0x18, values) &&
                    ue.Get(channel + 0x20, nvalues) && ntimes == nvalues && ntimes > 0 && ntimes <= 64)
                    for (s32 k = 0; k < ntimes; ++k) {
                        s32 t{};
                        ue.Get(times + 4 * static_cast<u64>(k), t);
                        line += " " + std::to_string(t) + ":" + Callee(Ptr(values + 0x28 * static_cast<u64>(k)));
                    }
            }
            log(line);
        }
        // the cooked evaluation field the compiler uses (0x20-byte entries: section, range, ...)
        u64 entries{};
        s32 nentries{};
        const u64 field = Field(track, "EvaluationField");
        if (field && ue.Get(field, entries) && ue.Get(field + 8, nentries) && nentries > 0 && nentries <= 256) {
            std::string line = "  field";
            for (s32 k = 0; k < nentries; ++k) {
                u8 e[0x20]{};
                ue.Read(entries + 0x20 * static_cast<u64>(k), e, sizeof e);
                s32 lo{}, hi{};
                std::memcpy(&lo, e + 0xC, 4), std::memcpy(&hi, e + 0x14, 4);
                u64 sec{};
                std::memcpy(&sec, e, 8);
                line += " @" + std::to_string(sec % 0x1000000) + "[" + bound(e[8], lo) + "," + bound(e[0x10], hi) + ")";
            }
            log(line);
        }
    }
}

// Battle sequences evaluate with sub-frames at 30 frames a second. At 60 fps every other evaluation falls between two
// frames: the animated properties move on each one, but a director event that runs every frame of a window (a
// repeater) only runs on those that reach a new frame. An event that moves an animated camera from where the sequence
// put it (BS_BA_RedCarapace_04_Success: CameraOffset) then shows on every other frame only and the view jumps back and
// forth. Sequences whose repeaters read buttons or move things are frame locked instead (EMovieSceneEvaluationType 0;
// not the end of battle screens, BS_RS_*: one of their events opens a dialog on a single frame), which keeps the
// camera still. Bros Attack finales also judge inside their sequence (BS_BA_RedCarapace_03: CheckKickFail [0,17),
// CheckKickSuccess [17,26)): at 60 fps the picture reaches the player sooner, so success windows start ShiftFrames
// earlier and the fail windows before them end as much earlier. The cooked track evaluation field is what the
// compiler reads; a new movie scene signature makes the game compile it again.
constexpr int ShiftSlice = 2000;
constexpr const char* SuccessEvents[]{"CheckKickSuccess", "CheckButtonInput", "CheckButtonInputSuccess"};
constexpr const char* FailEvents[]{"CheckKickFail", "CheckButtonInputFail"};

// A Wwise sequencer section (UMovieSceneAkAudioEventSection) keeps an FWwiseEventTracker (TSharedPtr at +0xE0). When
// an evaluation's time is not past the tracker's last evaluated time, it stops the event's playing ids and posts it
// again from the matching point, or posts it again once it has ended while the section goes on (unless the time since
// the last post has passed the event's duration). A frame-locked sequence at 60 fps evaluates each frame twice, and
// many times while the game slows it down (the red shell's overhead kick), so its sounds stutter or replay their last
// part. So once an event of known length plays, the module takes its playing ids out of the tracker and marks the
// last post as long ago (Detached): Wwise has nothing to stop and refuses to post again. The ids go back for the
// section's last frame, so the section's end still stops the sound. Loops (a known length of hours) stay with Wwise,
// whose last evaluated time is set just below the time it holds after each sample instead (a frame evaluated again
// then counts as moving on, unless it comes before the next sample).
constexpr u64 SectionTracker = 0xE0, TrackerIds = 0x8, TrackerIdCount = 0x10, TrackerLastPost = 0x9C,
              TrackerLastTime = 0xA0;
constexpr float LastTimeNudge = 0.001f, Detached = -1e6f, LoopLength = 600, SectionEndLead = 0.05f;
constexpr int MaxIds = 4;

bool FrameLockEvent(const std::string& e) {
    for (const char* key : {"Push", "Input", "Button", "CheckKick", "Offset"})
        if (e.find(key) != std::string::npos)
            return true;
    return e.starts_with("SetLocationTo");
}

template <typename F>
void Game::Tracks(u64 scene, std::string_view cls, F&& visit) {
    std::vector<u64> tracks;
    auto add = [&](u64 at) {
        u64 data{};
        s32 num{};
        if (!at || !ue.Get(at, data) || !ue.Get(at + 8, num) || num <= 0 || num > 256)
            return;
        std::vector<u64> list(static_cast<std::size_t>(num));
        if (ue.Read(data, list.data(), list.size() * 8))
            tracks.insert(tracks.end(), list.begin(), list.end());
    };
    add(Field(scene, "MasterTracks"));
    // FMovieSceneBinding: guid, name, then its tracks at +0x20 (0x30 bytes)
    const u64 bindings_at = Field(scene, "ObjectBindings");
    u64 bindings{};
    s32 nbindings{};
    if (bindings_at && ue.Get(bindings_at, bindings) && ue.Get(bindings_at + 8, nbindings) && nbindings > 0 && nbindings < 256)
        for (s32 i = 0; i < nbindings; ++i)
            add(bindings + 0x30 * static_cast<u64>(i) + 0x20);
    for (const u64 track : tracks)
        if (track && ClassName(track) == cls)
            visit(track);
}

void Game::ShiftSequence(const EdenDsmodHostApi& host, u64 sequence, const std::string& name) {
    const u64 scene = Ptr(Field(sequence, "MovieScene"));
    s32 rate[4]{};
    if (!scene || !ue.Read(Field(scene, "TickResolution"), rate, 8) || !ue.Read(Field(scene, "DisplayRate"), rate + 2, 8) || rate[0] <= 0 ||
        rate[1] <= 0 || rate[2] <= 0 || rate[3] <= 0)
        return;
    // one display frame in ticks
    const s32 frame = static_cast<s32>(static_cast<s64>(rate[0]) * rate[3] / (static_cast<s64>(rate[1]) * rate[2]));
    const int mode = shift_applied;
    auto write = [&](u64 at, s32 value) { return at && host.write_memory(host.userdata, at, &value, 4); };
    std::string done;
    bool lock = false, windows = false;
    Tracks(scene, "MovieSceneEventTrack", [&](u64 track) {
        u64 sections{}, entries{};
        s32 nsections{}, nentries{};
        const u64 at = Field(track, "Sections"), field = Field(track, "EvaluationField");
        if (!at || !ue.Get(at, sections) || !ue.Get(at + 8, nsections) || nsections <= 0 || nsections > 256)
            return;
        if (field && (!ue.Get(field, entries) || !ue.Get(field + 8, nentries) || nentries < 0 || nentries > 256))
            nentries = 0;
        for (s32 i = 0; i < nsections; ++i) {
            const u64 section = Ptr(sections + 8 * static_cast<u64>(i));
            if (!section || ClassName(section) != "MovieSceneEventRepeaterSection")
                continue;
            const std::string event = Callee(Ptr(Field(section, "Event")));
            lock = lock || FrameLockEvent(event);
            const bool success = std::any_of(std::begin(SuccessEvents), std::end(SuccessEvents), [&](const char* e) { return event == e; });
            const bool fail = std::any_of(std::begin(FailEvents), std::end(FailEvents), [&](const char* e) { return event == e; });
            if (!success && !fail)
                continue;
            // TRange<FFrameNumber>: lower {u8 type, s32 value}, upper {u8 type, s32 value}; type 2 = open
            const u64 range = Field(section, "SectionRange");
            u8 r[16]{};
            if (!range || !ue.Read(range, r, sizeof r) || r[0] == 2 || r[8] == 2)
                continue;
            s32 lo{}, hi{};
            std::memcpy(&lo, r + 4, 4), std::memcpy(&hi, r + 12, 4);
            const auto origin = window_origin.try_emplace(section, lo, hi).first;
            lo = origin->second.first, hi = origin->second.second;
            s32 nlo = lo, nhi = hi;
            if (mode == FarTest) {
                // the fail window grows to where the success one now starts, well after the usual press
                const s32 far = hi + 14 * frame;
                nlo = success ? far : lo, nhi = success ? far + frame : far;
            } else if (success) {
                nlo = lo - mode * frame;
            } else {
                nhi = std::max(hi - mode * frame, lo + 1);
            }
            if (!write(range + 4, nlo) || !write(range + 12, nhi))
                continue;
            // the same section's entries in the track's evaluation field (0x20 bytes: section, range, ...)
            for (s32 k = 0; k < nentries; ++k) {
                const u64 entry = entries + 0x20 * static_cast<u64>(k);
                if (Ptr(entry) == section)
                    write(entry + 0xC, nlo), write(entry + 0x14, nhi);
            }
            done += " " + event + " [" + std::to_string(lo) + "," + std::to_string(hi) + ")->[" + std::to_string(nlo) + "," + std::to_string(nhi) + ")";
            windows = true;
        }
    });
    // EMovieSceneEvaluationType: 0 frame locked, 1 with sub-frames
    const u64 evaluation = Field(scene, "EvaluationType");
    u8 type{0xFF};
    const u8 want = frame_lock_applied ? 0 : 1;
    if (lock && !name.starts_with("BS_RS_") && ue.Get(evaluation, type) && type <= 1 && type != want &&
        host.write_memory(host.userdata, evaluation, &want, 1))
        done += want ? " sub-frames" : " frame-locked", type = want;
    std::erase_if(trackers, [&](const Tracker& t) { return t.sequence == sequence; });
    if (lock && type == 0)
        Tracks(scene, "MovieSceneAkAudioEventTrack", [&](u64 track) {
            u64 sections{};
            s32 nsections{};
            const u64 at = Field(track, "Sections");
            if (!at || !ue.Get(at, sections) || !ue.Get(at + 8, nsections) || nsections <= 0 || nsections > 256)
                return;
            for (s32 i = 0; i < nsections; ++i) {
                const u64 section = Ptr(sections + 8 * static_cast<u64>(i));
                if (const u64 tracker = section ? Ptr(section + SectionTracker) : 0)
                    trackers.push_back({sequence, section, ue.Class(section), tracker});
            }
        });
    if (done.empty())
        return;
    // FGuid Signature (UMovieSceneSignedObject): a new value marks the compiled data stale
    const u64 signature = Field(scene, "Signature");
    u32 d{};
    if (windows && signature && ue.Get(signature + 12, d))
        ++d, host.write_memory(host.userdata, signature + 12, &d, 4);
    if (host.log)
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod timing: " + name + done).c_str());
}

void Game::ShiftWindows(const EdenDsmodHostApi& host) {
    // only in battle, a slice of the object array per sample: a Bros Attack loads its sequences seconds before its
    // finale plays
    if (!battle_main || !host.write_memory)
        return;
    // a new mode patches every loaded Bros Attack sequence again, from the windows' original bounds
    if (const int mode = shift_mode; mode != shift_applied)
        shift_applied = mode, shifted.clear();
    if (const bool on = frame_lock_mode; on != frame_lock_applied)
        frame_lock_applied = on, shifted.clear();
    const s32 count = ue.Count();
    if (shift_scan_at <= 0 || shift_scan_at > count)
        shift_scan_at = count;
    std::vector<u64> objects;
    ue.ObjectsDown(shift_scan_at - 1, ShiftSlice, objects);
    if (objects.empty()) {
        shift_scan_at = 0;
        return;
    }
    shift_scan_at -= static_cast<s32>(objects.size());
    for (const u64 object : objects) {
        const u64 cls = object ? ue.Class(object) : 0;
        if (!cls || (sequence_class ? cls != sequence_class : ClassName(object) != "LevelSequence"))
            continue;
        sequence_class = cls;
        const u32 name = ue.NameIndex(object);
        if (const auto it = shifted.find(object); it != shifted.end() && it->second == name)
            continue;
        shifted[object] = name;
        const std::string text = ue.ObjectName(object);
        if (text.starts_with("BS_"))
            ShiftSequence(host, object, text);
    }
}

void Game::SteadyAudio(const EdenDsmodHostApi& host) {
    if (trackers.empty() || !host.write_memory)
        return;
    // a section that is gone (its battle over) or reused no longer holds its tracker
    std::erase_if(trackers, [&](const Tracker& t) { return !t.cls || ue.Class(t.section) != t.cls || Ptr(t.section + SectionTracker) != t.at; });
    auto write = [&](u64 at, const void* value, std::size_t size) { return host.write_memory(host.userdata, at, value, size); };
    for (Tracker& t : trackers) {
        // FWwiseEventTracker: playing ids {buffer +0x8, count +0x10}, known length {set +0x28, min +0x2C, set +0x30,
        // max +0x34}, section end +0x94 (seconds), last post +0x9C, last evaluated time +0xA0 (-1: none since the
        // section started or ended), stop at the section's end +0xAC
        u8 b[0xB0];
        if (!ue.Read(t.at, b, sizeof b))
            continue;
        auto f32 = [&](u64 at) {
            float v;
            std::memcpy(&v, b + at, 4);
            return v;
        };
        u64 buffer{};
        s32 count{};
        std::memcpy(&buffer, b + TrackerIds, 8), std::memcpy(&count, b + TrackerIdCount, 4);
        const float post = f32(TrackerLastPost), last = f32(TrackerLastTime), end = f32(0x94), length = f32(0x34);
        if (t.taken) {
            if (post != Detached) {
                // torn down, stopped or posted again: the tracker is Wwise's again
                t.taken = 0;
            } else {
                if (last < t.latest - SectionEndLead) {
                    // the sequence went back: the event may post again from there
                    const float none = -1;
                    write(t.at + TrackerLastPost, &none, 4);
                    t.taken = 0;
                } else if (!t.given_back && b[0xAC] && last >= end - SectionEndLead && buffer == t.buffer) {
                    write(buffer, t.ids, 4 * static_cast<std::size_t>(t.taken));
                    write(t.at + TrackerIdCount, &t.taken, 4);
                    t.given_back = true;
                }
                t.latest = std::max(t.latest, last);
                continue;
            }
        }
        const bool known = b[0x28] == 1 && b[0x30] == 1 && length > 0 && f32(0x2C) == length;
        if (known && length < LoopLength) {
            const s32 none = 0;
            if (post >= 0 && count > 0 && count <= MaxIds && buffer && ue.Read(buffer, t.ids, 4 * static_cast<std::size_t>(count)) &&
                write(t.at + TrackerLastPost, &Detached, 4) && write(t.at + TrackerIdCount, &none, 4))
                t.taken = count, t.buffer = buffer, t.given_back = false, t.latest = last;
            continue;
        }
        if (last >= 0 && last != t.written) {
            const float below = last - LastTimeNudge;
            if (write(t.at + TrackerLastTime, &below, 4))
                t.written = below;
        }
    }
}

void Game::ProbeSequences(const EdenDsmodHostApi& host) {
    // a slice of the object array per sample, from the end
    const s32 count = ue.Count();
    if (seq_scan_at <= 0 || seq_scan_at > count)
        seq_scan_at = count;
    std::vector<u64> objects;
    ue.ObjectsDown(seq_scan_at - 1, 20000, objects);
    if (objects.empty()) {
        seq_scan_at = 0;
        return;
    }
    seq_scan_at -= static_cast<s32>(objects.size());
    for (const u64 object : objects) {
        if (!object || ClassName(object) != "LevelSequence")
            continue;
        const std::string name = ue.ObjectName(object);
        if (!name.starts_with("BS_"))
            continue;
        if (const auto it = seq_seen.find(object); it != seq_seen.end() && it->second == name)
            continue;
        seq_seen[object] = name;
        LogSequence(host, object, name);
    }
}

void Game::ProbeAudio(const EdenDsmodHostApi& host) {
    auto log = [&](const std::string& line) { host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod audio: " + line).c_str()); };
    if (sequence_class)
        std::erase_if(audio, [&](const AudioSection& a) { return ue.Class(a.sequence) != sequence_class; });
    for (AudioSection& a : audio) {
        // FWwiseEventTracker: PlayingIDs {data +0x8, num +0x10}, ScrubbingIDs num +0x20, the last post's time +0x9C,
        // the last evaluated time +0xA0, the duration estimate +0xA4, the part left after the last seek +0xA8
        u8 t[0xB0]{};
        if (!a.tracker || !ue.Read(a.tracker, t, sizeof t))
            continue;
        s32 ids{}, scrub{};
        u64 data{};
        u32 newest{};
        float f[4]{};
        std::memcpy(&data, t + 0x8, 8), std::memcpy(&ids, t + 0x10, 4), std::memcpy(&scrub, t + 0x20, 4), std::memcpy(f, t + 0x9C, 16);
        if (ids > 0 && ids < 64 && data)
            ue.Get(data + 4 * static_cast<u64>(ids - 1), newest);
        u8 key[sizeof a.last]{};
        std::memcpy(key, &ids, 4), std::memcpy(key + 4, &scrub, 4), std::memcpy(key + 8, &newest, 4), std::memcpy(key + 12, f, 16);
        if (std::memcmp(key, a.last, sizeof key) == 0)
            continue;
        std::memcpy(a.last, key, sizeof key);
        char line[320];
        std::snprintf(line, sizeof line, "%s ids=%d newest=%u scrub=%d start=%.4f prev=%.4f dur=%.4f left=%.4f", a.name.c_str(), ids, newest,
                      scrub, f[0], f[1], f[2], f[3]);
        log(line);
    }
}

bool Game::GameFlag(u64 instance, u32 index) {
    // the "Flag" variable lives as long as the game instance: looked for once a second until it is there
    if (!flags || ue.Class(flags) != flags_class) {
        flags = flags_class = 0;
        const u64 map = Field(instance, "m_GameVariables");
        u64 data{};
        s32 num{};
        if (flag_searches++ % 60 != 0 || !map || !ue.Get(map, data) || !ue.Get(map + 8, num) || num < 0 || num > MaxVariables)
            return false;
        for (s32 i = 0; i < num && !flags; ++i) {
            const u64 at = data + VariableSize * static_cast<u64>(i);
            u32 key{};
            if (ue.Get(at, key) && ue.Name(key) == "Flag")
                flags = Ptr(at + 8), flags_class = ue.Class(flags);
        }
        if (!flags)
            return false;
    }
    u64 bits{};
    s32 words{};
    u32 word{};
    return ue.Get(flags + FlagBits, bits) && ue.Get(flags + FlagBits + 8, words) && static_cast<s32>(index >> 5) < words &&
           ue.Get(bits + 4 * static_cast<u64>(index >> 5), word) && (word >> (index & 31) & 1);
}

std::string Game::TraceUi(u64 instance) {
    std::string ui;
    for (const char* name : UiWidgets)
        if (OnScreen(Ptr(Field(ui_manager, name))))
            ui += std::string{name} + ",";
    for (const char* name : UiWidgetLists) {
        const u64 at = Field(ui_manager, name);
        u64 data{};
        s32 num{};
        if (!at || !ue.Get(at, data) || !ue.Get(at + 8, num))
            continue;
        for (s32 i = 0; i < std::min(num, 16); ++i)
            if (OnScreen(Ptr(data + 8 * static_cast<u64>(i))))
                ui += std::string{name} + "[" + std::to_string(i) + "],";
    }
    for (const char* name : InstanceWidgets)
        if (OnScreen(Ptr(Field(instance, name))))
            ui += "gi." + std::string{name} + ",";
    u8 flag{};
    for (const char* name : EventFlags)
        if (ue.Get(Field(event_manager, name), flag) && flag)
            ui += "fe." + std::string{name} + ",";
    if (Ptr(Field(event_manager, "CurrentEventTrigger")))
        ui += "fe.trigger,";
    if (ue.Get(Field(balloon_manager, "IsShowBalloon"), flag) && flag)
        ui += "bm.show,";
    for (const char* name : MovieManagerWidgets)
        if (OnScreen(Ptr(Field(movie_manager, name))))
            ui += "mm." + std::string{name} + ",";
    if (movie_manager)
        ui += "mm,";
    return ui;
}

std::string Game::ScanLanguage() {
    // the title's logos are among the newest objects: walk the array from its end, a slice per sample
    const s32 count = ue.Count();
    if (scan_at <= 0 || scan_at > count)
        scan_at = count;
    std::vector<u64> objects;
    for (s32 left = ScanSlice; left > 0 && scan_at > 0;) {
        ue.ObjectsDown(scan_at - 1, left, objects);
        if (objects.empty()) {
            scan_at = 0;
            break;
        }
        scan_at -= static_cast<s32>(objects.size()), left -= static_cast<s32>(objects.size());
        for (const u64 object : objects) {
            if (!object || ClassName(object) != "Texture2D")
                continue;
            const std::string name = ue.ObjectName(object);
            if (!name.starts_with(LogoPrefix))
                continue;
            // only a language's logo (not the masks or the particles)
            const std::string suffix = name.substr(LogoPrefix.size());
            if (MlbAssets::FindLanguage(suffix) && std::find(logos.begin(), logos.end(), suffix) == logos.end())
                logos.push_back(suffix);
        }
    }
    // the widget loads the Japanese logo at once and the player's language's one a moment later: another
    // language decides at once, only Japanese after three whole walks of the array
    for (const std::string& s : logos)
        if (s != "ja") {
            scan_at = 0, ja_walks = 0;
            logos.clear();
            return s;
        }
    if (scan_at <= 0) {
        const bool ja = !logos.empty();
        logos.clear();
        if (ja && ++ja_walks >= 3) {
            ja_walks = 0;
            return "ja";
        }
    }
    return {};
}

void Game::Sample(const EdenDsmodHostApi& host, bool trace) {
    if (!state.attached) {
        // the name pool fills in during boot: try once a second until it is there (warn after a minute)
        if (attempts++ % 60 != 0)
            return;
        state.attached = Attach(host);
        if (!state.attached && attempts > 3600 && !failed && host.log) {
            failed = true;
            host.log(host.userdata, EDEN_DSMOD_LOG_WARNING, "MLB DSMod game: UE roots not found yet");
        }
        if (!state.attached)
            return;
    }
    State now;
    now.attached = true;
    now.lang = state.lang;

    const u64 engine = Ptr(engine_global);
    const u64 viewport = Ptr(Field(engine, "GameViewport"));
    const u64 world = Ptr(Field(viewport, "World"));
    const u64 lvl = Ptr(Field(world, "PersistentLevel"));
    // a room change streams sublevels in and out under the same persistent level, with new managers
    u64 sign{};
    if (ReadLevels(world, levels)) {
        sign = levels.size();
        for (const u64 l : levels)
            sign = sign * 0x100000001B3ull ^ l;
    }
    if (lvl != level || sign != levels_sign || ManagersGone()) {
        // new levels bring and drop classes: names and offsets are looked up again
        class_names.clear(), offsets.clear(), restore_structs.clear(), bools.clear();
        level = lvl, levels_sign = sign, FindManagers(world), rescans = 0;
    } else if (lvl && (!ui_manager || !event_manager || !movie_manager)) {
        // actors come a moment after their level
        ++rescans;
        if (rescans % (rescans < MaxRescans * RescanTicks ? RescanTicks : IdleRescanTicks) == 0)
            FindManagers(world);
    }
    if (world != this->world)
        this->world = world, world_name = ue.ObjectName(world);
    // a battle's manager comes with its loading screen, without a level change of its own
    if (!battle_main && state.battle_loading && ++rescans % 30 == 0)
        FindManagers(world);
    ShiftWindows(host);
    SteadyAudio(host);
    now.title_level = world_name == "scene_title";
    now.battle = world_name.starts_with("BattleField");
    if (trace)
        now.level = world_name;

    const u64 active = Ptr(Field(ui_manager, "ActiveWidget"));
    const std::string active_class = active ? ClassName(active) : "";
    if (trace)
        now.active = active_class;
    now.notice = now.title_level && active_class == "UiWD_SaveDialog_C";
    now.load_menu = now.title_level && active_class == "SaveLoadMenu_C";
    if (active_class == "WidgetTitleMenu_C") {
        const u64 title = Ptr(Field(active, "UiWD_Title"));
        const u64 rows_at = Field(title, "TitleMenu");
        u8 scene{}, input{};
        s32 cursor{}, count{};
        u64 rows{};
        if (title && rows_at && ue.Get(Field(active, "TitleScene"), scene) && ue.Get(Field(title, "SelectMenuID"), cursor) &&
            ue.Get(Field(title, "InputValidFlag"), input) && ue.Get(rows_at, rows) && ue.Get(rows_at + 8, count) && count >= 0 &&
            count <= 8) {
            now.title = true;
            now.scene = scene, now.cursor = cursor, now.input = input != 0;
            now.menu.resize(static_cast<std::size_t>(count));
            if (count && !ue.Read(rows, now.menu.data(), now.menu.size()))
                now.title = false;
        }
    }

    const u64 instance = Ptr(Field(engine, "GameInstance"));
    if (const u64 loading = Ptr(Field(instance, "LoadingWidget"))) {
        u8 constructed{};
        now.loading = ue.Get(Field(loading, "IsConstructed"), constructed) && constructed;
    }
    // the battle loading widget keeps its visibility once the battle is up: only its Slate widget goes
    now.battle_loading = OnScreen(Ptr(Field(instance, "BattleLoadingWidget")));
    // the field event manager plays every scene, talk and slideshow (balloons only show inside them)
    u8 playing{};
    now.event = ue.Get(Field(event_manager, "Playing"), playing) && playing;
    now.dialog = std::any_of(std::begin(DialogWidgets), std::end(DialogWidgets),
                             [&](const char* name) { return OnScreen(Ptr(Field(ui_manager, name))); });
    now.movie = std::any_of(std::begin(MovieWidgets), std::end(MovieWidgets),
                            [&](const char* name) { return OnScreen(Ptr(Field(ui_manager, name))); }) ||
                std::any_of(std::begin(MovieManagerWidgets), std::end(MovieManagerWidgets),
                            [&](const char* name) { return OnScreen(Ptr(Field(movie_manager, name))); });
    now.pause_menu = OnScreen(Ptr(Field(ui_manager, "MainMenuBase")));
    // the game's chart (NauticalChart3D.CurrentMode: 1 opened with Minus, 2 opened by a scene, 3 the HUD's mini chart)
    u8 chart_mode{};
    now.chart_open = chart_actor && ue.Get(Field(chart_actor, "CurrentMode"), chart_mode) && (chart_mode == 1 || chart_mode == 2);
    HookPoll(host, trace);
    HookEvent(host, now.battle, trace);
    HookSound(host, trace);
    HideMiniChart(host, Ptr(Field(ui_manager, "HomeWidgetBase")), trace);
    now.menu_unlocked = GameFlag(instance, FlagMenuMain);
    now.autosave = OnScreen(Ptr(Field(Ptr(Field(ui_manager, "HomeWidgetBase")), "Wd_AutoSaveIcon")));
    u8 slot{};
    now.save_slot = instance && ue.Get(instance + PlayingSaveSlot, slot) ? slot : -1;
    const auto field_start = std::chrono::steady_clock::now();
    SampleField(instance, now.field);
    SampleOcean(host, instance, now.ocean, trace);
    SampleChallenges(host, instance, now.challenges, trace);
    SampleLuigi(host, trace);
    SampleHard(host, now.battle || now.battle_loading, trace);
    SampleBattle(host, now.battle, now.battle_info, trace);
    SampleItems(host, instance, now.items, now.gear, now.plugs, now.missions, now.settings, trace);
#if MLB_DEV
    // research: game flags set by hand (a test save's unlocks)
    std::vector<std::string> set_flags;
    {
        std::scoped_lock lock{travel_mutex};
        set_flags.swap(flags_to_set);
    }
    if (!set_flags.empty() && host.write_memory) {
        std::shared_ptr<const Tables> t;
        {
            std::scoped_lock lock{tables_mutex};
            t = tables;
        }
        u64 bits{};
        GameFlag(instance, 0u);
        for (const std::string& name : set_flags) {
            const auto it = t ? t->flags.find(name) : decltype(t->flags.end()){};
            u32 word{};
            const u64 at = t && it != t->flags.end() && flags && ue.Get(flags + FlagBits, bits) ? bits + 4 * static_cast<u64>(it->second >> 5) : 0;
            const bool ok = at && ue.Get(at, word) && (word |= 1u << (it->second & 31), host.write_memory(host.userdata, at, &word, 4));
            if (host.log)
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod flag " + name + (ok ? " set" : " not set")).c_str());
        }
    }
#endif
    field_micros += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - field_start).count();

    // the player's language's logo is loaded with the menu (before it, e.g. during the opening movie, only the
    // Japanese one is there)
    if (now.title && now.scene == TitleMenu && now.lang.empty())
        now.lang = ScanLanguage();
    const auto probe_start = std::chrono::steady_clock::now();
    if (trace)
        now.ui = TraceUi(instance);
    state = std::move(now);

    if (trace && host.log) {
        ProbeKicks(host);
        ProbeSequences(host);
        ProbeAudio(host);
        std::string menu;
        for (u8 m : state.menu)
            menu += std::to_string(m);
        char line[1024];
        std::snprintf(line, sizeof line,
                      "MLB DSMod state level=%s active=%s title=%d scene=%d cursor=%d menu=%s input=%d title_level=%d notice=%d "
                      "loading=%d battle=%d event=%d dialog=%d movie=%d pause=%d chart=%d unlocked=%d slot=%d autosave=%d lang=%s ui=%s",
                      state.level.c_str(), state.active.c_str(), state.title, state.scene, state.cursor, menu.c_str(), state.input,
                      state.title_level, state.notice, state.loading, state.battle_loading, state.event, state.dialog, state.movie,
                      state.pause_menu, state.chart_open, state.menu_unlocked, state.save_slot, state.autosave,
                      state.lang.c_str(), state.ui.c_str());
        if (traced != line)
            traced = line, host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
    }
    if (trace)
        probe_micros += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - probe_start).count();
}

} // namespace MlbGame
