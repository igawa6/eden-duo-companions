// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"

#include "mlb_assets.h"
#include "mlb_battle_page.h"
#include "mlb_save_settings.h"
#include "mlb_field_page.h"
#include "mlb_fps.h"
#include "mlb_game.h"
#include "mlb_research.h"
#include "mlb_stats.h"
#include "mlb_tables.h"
#include "mlb_title.h"

namespace {
using namespace dsmod_sdk::int_types;

constexpr u64 TitleId = 0x01006D0017F7A000;
// 1.0.1, the only build verified
constexpr std::string_view BuildId{"BF0607AC795B593A3F685934C249147C00000000000000000000000000000000"};
constexpr std::array<u8, 16> BuildId16{0xBF, 0x06, 0x07, 0xAC, 0x79, 0x5B, 0x59, 0x3A,
                                       0x3F, 0x68, 0x59, 0x34, 0xC2, 0x49, 0x14, 0x7C};
constexpr std::string_view ImagePrefix{"module:mlb:"};
// MLB_DEV (CMake EDEN_MLB_BUILD_DEV) compiles in the research tools: the ue_* actions of gen_manifest.py --dev
// (reflection queries, guest writes, items, gear, HP and flags set by hand, frame rate and timing trials) and the
// state traces they turn on. Off in the release build, which refuses those actions.
#ifndef MLB_DEV
#define MLB_DEV 0
#endif

struct Module {
    Module(const EdenDsmodHostApi& host, bool dev) : assets{host}, trace{dev} {
        // the game's flag numbers and objective lines, read from the player's dump away from the emulation thread
        tables = std::thread{[this] {
            auto t = std::make_shared<MlbGame::Tables>();
            if (const auto flags = assets.Package("Vermillion/Content/Flags/BitFlagDb.uasset"))
                t->flags = MlbTables::FlagIndex(*flags);
            if (const auto lines = assets.Package("Vermillion/Content/Database/Island/RemindPurposeData.uasset"))
                t->reminders = MlbTables::Reminders(*lines);
            if (const auto challenges = assets.Package("Vermillion/Content/Database/Table/Battle/ChallengeDB.uasset"))
                t->challenges = MlbTables::Challenges(*challenges);
            for (const auto& step : assets.SubQuestData()->rows)
                if (!step.finish_notice.empty() || !step.finish.empty())
                    t->expiry.emplace(step.label, std::pair{step.finish_notice, step.finish});
            if (!t->flags.empty())
                game.SetTables(std::move(t));
            assets.ListGuideMaps();
        }};
    }
    MlbFps::FrameRate fps;
    MlbGame::Game game;
    MlbTitle::Page title;
    MlbFieldPage::Page field;
    MlbBattlePage::Page battle;
    MlbAssets::Store assets;
    // dev manifests (with the research actions) log every change of the game's state
    bool trace{};
    // the settings in persisted flags, handed over by the manifest on every open tick and taken once: the language
    // (mlb.lang.b<k>, the bits of MlbAssets::LanguageIndex: lang 0 starts, lang_bit k adds each set bit; 0 = none), which
    // the title page uses until the game's own logo is seen, written when it changes (unsaved); the earlier global Luigi's
    // battle button (mlb.luigi_b) and Hard Mode (mlb.hard.b<k>, packed as MlbSettingsPage::HardValue), now only the
    // settings of a save that has none of its own. -1: not read yet
    std::atomic<int> flag_lang{-1}, flag_luigi{-1}, flag_hard{-1};
    int saved_lang{-1}, global_luigi{-1}, global_hard{-1};
    bool unsaved{};
    // each save's own Luigi uses B and Hard Mode, and the settings last handed to the game
    MlbSaveSettings::Settings save_settings;
    std::optional<MlbSaveSettings::Values> applied;
    std::uint64_t samples{};
    MlbStats::Log stats;
#if MLB_DEV // research tools: off in the release build
    MlbUe::Reflection ue;
    MlbUe::Reflection::Roots roots;
    // research actions wait for the next sample, which has the host
    std::mutex research_mutex;
    std::string research;
#endif
    std::thread tables;
    ~Module() {
        if (tables.joinable())
            tables.join();
    }
};

#if MLB_DEV
// research (dev builds): which published values change from one sample to the next, logged every 5 s (a value changing on
// every tick keeps the runtime's per-widget scan running while nothing on the page moves)
struct Churn {
    const EdenDsmodHostApi* real{};
    std::unordered_map<std::string, std::string> last, now;
    std::unordered_map<std::string, int> changes;
    int samples{};
    void Record(const char* name, std::string value) {
        if (name)
            now[name] = std::move(value);
    }
    void End(const EdenDsmodHostApi& host) {
        for (const auto& [k, v] : now)
            if (const auto it = last.find(k); it == last.end() || it->second != v)
                ++changes[k];
        last.swap(now), now.clear();
        if (++samples < 300)
            return;
        std::vector<std::pair<int, std::string>> top;
        for (const auto& [k, n] : changes)
            top.push_back({n, k});
        std::sort(top.rbegin(), top.rend());
        std::string line = "MLB DSMod churn 5 s: " + std::to_string(last.size()) + " values;";
        for (std::size_t i = 0; i < top.size() && i < 16; ++i)
            line += " " + top[i].second + " x" + std::to_string(top[i].first);
        if (host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
        changes.clear(), samples = 0;
    }
};
Churn* churn{};
#endif

EdenDsmodBool SupportsBuild(const char* build_id) {
    return build_id && std::string_view{build_id} == BuildId ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}

void* Create(const EdenDsmodHostApi* host, const char* config_json) {
    try {
        if (!dsmod_sdk::HostAbiMatches(host) || host->title_id != TitleId || !host->read_romfs ||
            std::memcmp(host->build_id, BuildId16.data(), BuildId16.size()) != 0 ||
            std::any_of(host->build_id + 16, host->build_id + 32, [](u8 b) { return b != 0; }))
            return nullptr;
#if MLB_DEV
        const bool dev = config_json && std::string_view{config_json}.find("\"ue_scan\"") != std::string_view::npos;
#else
        static_cast<void>(config_json);
        const bool dev = false;
#endif
        return new Module{*host, dev};
    } catch (...) {
        return nullptr;
    }
}

void Destroy(void* p) {
    delete static_cast<Module*>(p);
}

void Sample(void* p, const EdenDsmodHostApi* real_host) {
    try {
        if (!p || !real_host || !real_host->publish_i64 || !real_host->publish_f64 || !real_host->publish_text)
            return;
        auto* m = static_cast<Module*>(p);
        // research: the published values recorded on their way to the host
        EdenDsmodHostApi recorded = *real_host;
#if MLB_DEV
        static Churn recorder;
        if (m->trace) {
            recorder.real = real_host, churn = &recorder;
            recorded.publish_i64 = [](void* ud, const char* n, std::int64_t v) { churn->Record(n, std::to_string(v)), churn->real->publish_i64(ud, n, v); };
            recorded.publish_f64 = [](void* ud, const char* n, double v) { churn->Record(n, std::to_string(v)), churn->real->publish_f64(ud, n, v); };
            recorded.publish_text = [](void* ud, const char* n, const char* v) { churn->Record(n, v ? v : ""), churn->real->publish_text(ud, n, v); };
        }
#endif
        const EdenDsmodHostApi* host = &recorded;
#if MLB_DEV
        std::string research;
        {
            std::scoped_lock lock{m->research_mutex};
            research.swap(m->research);
        }
        if (!research.empty())
            MlbResearch::Run(*host, research, m->ue, m->roots);
#endif
        const auto t0 = std::chrono::steady_clock::now();
        m->game.WantOcean(m->field.OceanShown());
        m->game.WantChallenges(m->field.ChallengesWanted());
        m->game.WantItems(m->field.ItemsWanted() || m->field.GearWanted() || m->field.PlugsWanted() || m->field.MissionsWanted() || m->field.SettingsWanted());
        m->game.WantMissions(m->field.MissionsWanted());
        m->game.WantSettings(m->field.SettingsWanted());
        m->game.WantGear(m->field.GearWanted());
        m->game.WantPlugs(m->field.PlugsWanted());
        m->game.Sample(*host, m->trace);
        const auto t1 = std::chrono::steady_clock::now();
        const MlbGame::State& game = m->game.Now();
        ++m->samples;
        if (const int v = m->flag_lang.exchange(-1); v >= 0 && m->saved_lang < 0)
            m->saved_lang = v;
        if (const int v = m->flag_luigi.exchange(-1); v >= 0 && m->global_luigi < 0)
            m->global_luigi = v;
        if (const int v = m->flag_hard.exchange(-1); v >= 0 && m->global_hard < 0)
            m->global_hard = MlbSettingsPage::HardClamp(v);
        const auto apply_hard = [&](int packed) {
            using namespace MlbSettingsPage;
            m->field.SetHard(packed);
            m->game.SetHard(HardFactors[HardValue(packed, HardDamage)], HardFactors[HardValue(packed, HardDefense)], HardValue(packed, HardBp));
        };
        // the save being played brings its own Luigi uses B and Hard Mode, handed to the game when they change
        using MlbSaveSettings::Values;
        const auto global = m->global_luigi >= 0 && m->global_hard >= 0 ? std::optional{Values{m->global_luigi == 1, m->global_hard}} : std::nullopt;
        m->save_settings.Sample(*host, game, global);
        if (const auto now = m->save_settings.Current(); now && now != m->applied) {
            m->applied = now;
            if (m->trace && host->log)
                host->log(host->userdata, EDEN_DSMOD_LOG_INFO,
                          ("MLB DSMod settings of save " + std::to_string(m->save_settings.Slot()) + ": Luigi uses B " + (now->luigi_b ? "on" : "off") +
                           ", Hard Mode " + std::to_string(now->hard))
                              .c_str());
            m->game.SetLuigiB(now->luigi_b);
            apply_hard(MlbSettingsPage::HardClamp(now->hard));
        }
        // the gate opens twice a second until the settings have arrived; the game's language is saved when it differs
        const bool load = (m->saved_lang < 0 || m->global_luigi < 0 || m->global_hard < 0 || m->save_settings.Reading()) && m->samples % 30 == 1;
        if (const int seen = MlbAssets::LanguageIndex(game.lang); seen > 0 && m->saved_lang >= 0 && seen != m->saved_lang)
            m->saved_lang = seen, m->unsaved = true;
        const std::string lang = !game.lang.empty() ? game.lang : std::string{MlbAssets::LanguageAt(m->saved_lang)};
        m->title.Sample(*host, game, lang);
        const auto t2 = std::chrono::steady_clock::now();
        m->field.Sample(*host, game, lang, m->assets);
        m->battle.Sample(*host, m->assets, game, m->applied && m->applied->luigi_b, lang);
        // the one page to show, the title page (loading screens and movies too) before a battle's: a battle's end starts
        // its loading screen a moment before the battle level goes, and must not change the page twice
        host->publish_i64(host->userdata, "page.show", m->title.On() ? 1 : m->battle.On() ? 2 : 0);
        if (m->battle.TakePlugOrder())
            m->game.PickPlugBlock();
        if (auto order = m->field.OceanTravel())
            m->game.Travel(std::move(*order));
        if (const auto fast = m->field.OceanSpeed())
            m->game.SetFast(*fast);
        if (auto warp = m->field.OceanWarpOrder())
            m->game.Warp(std::move(warp->first), warp->second[0], warp->second[1]);
        for (std::string& sound : m->field.OceanSounds())
            m->game.Sound(std::move(sound));
        if (auto use = m->field.ItemUse())
            m->game.UseItem(std::move(use->label), use->brother, std::move(use->sound));
        if (auto order = m->field.GearOrder())
            m->game.ChangeGear(std::move(*order));
        for (std::string& sound : m->field.GearSounds())
            m->game.Sound(std::move(sound));
        m->game.AskComparisons(m->field.GearAsks());
        if (auto order = m->field.PlugOrder())
            m->game.ChangePlug(std::move(*order));
        for (std::string& sound : m->field.PlugSounds())
            m->game.Sound(std::move(sound));
        if (auto seen = m->field.MissionSeen())
            m->game.SeeMission(std::move(*seen));
        if (const auto rumble = m->field.SettingsOrder(MlbSettingsPage::Rumble))
            m->game.SetRumble(*rumble);
        // a change made in the Settings section belongs to the save being played
        if (const auto luigi = m->field.SettingsOrder(MlbSettingsPage::LuigiB); luigi && m->applied) {
            Values v = *m->applied;
            v.luigi_b = *luigi;
            m->save_settings.Change(v), m->applied = v;
            m->game.SetLuigiB(*luigi);
        }
        if (const auto hard = m->field.HardOrder(); hard && m->applied) {
            Values v = *m->applied;
            v.hard = *hard;
            m->save_settings.Change(v), m->applied = v;
            apply_hard(*hard);
        }
        // the language is saved once known; a save's settings are written by MlbSaveSettings behind the same switch
        const bool lang_save = m->unsaved && m->saved_lang >= 0;
        if (lang_save)
            m->unsaved = false;
        const bool save = lang_save || m->save_settings.Writing();
        const auto t3 = std::chrono::steady_clock::now();
        const auto us = [](auto a, auto b) { return std::chrono::duration<double, std::micro>(b - a).count(); };
        m->stats.Sample(*host, game, m->game.Level(),
                        {us(t0, t1), m->game.TakeProbeMicros(), m->game.TakeFieldMicros(), us(t1, t2), us(t2, t3)},
                        m->field.OceanShown(), m->game.HookUpdateCount());
        // the field page greys out while the game plays a scene, shows a dialog, has its pause menu or its own chart up (a movie
        // gets the title page); its options come once the story opens the pause menu
        host->publish_i64(host->userdata, "game.veil", (game.event || game.dialog || game.pause_menu || game.chart_open) && !game.movie ? 1 : 0);
        host->publish_i64(host->userdata, "game.menu", game.menu_unlocked ? 1 : 0);
        // the manifest's enforce rules run what is asked for while the gate is open (one tick each)
        // the title's menu, a warp under way (the game's own Ocean Map) or the Gold Pipe tab asks for a pad button
        const std::string_view press = !m->title.Press().empty() ? m->title.Press() : !m->game.Press().empty() ? m->game.Press() : m->field.Press();
        const bool view_reset = m->field.WantsReset(), chart_reset = m->field.OceanWantsReset();
        const bool pins = m->field.PinsBusy();
        host->publish_i64(host->userdata, "mlb.press", press.empty() && !load && !save && !view_reset && !chart_reset && !pins ? 0 : 1);
        // the switches of the rule groups: the pad buttons and view resets, the settings' save, the pins' own switches
        host->publish_i64(host->userdata, "mlb.want.act", !press.empty() || view_reset || chart_reset ? 1 : 0);
        host->publish_i64(host->userdata, "mlb.want.save", save ? 1 : 0);
        host->publish_i64(host->userdata, "mlb.want.pin", pins ? 1 : 0);
        for (const char* b : {"up", "down", "a", "y", "minus", "zr"})
            host->publish_i64(host->userdata, (std::string{"mlb.want."} + b).c_str(), press == b ? 1 : 0);
        host->publish_i64(host->userdata, "mlb.want.view_reset", view_reset ? 1 : 0);
        host->publish_i64(host->userdata, "mlb.want.chart_reset", chart_reset ? 1 : 0);
        // the settings' flags as a save writes them
        const auto bit = [](int v, int k) { return v > 0 && (v >> k & 1) ? 1 : 0; };
        for (int k = 0; k < 4; ++k)
            host->publish_i64(host->userdata, ("mlb.set.lang.b" + std::to_string(k)).c_str(), bit(m->saved_lang, k));
        host->publish_i64(host->userdata, "build_match", 1);
#if MLB_DEV
        if (m->trace)
            recorder.End(*real_host);
#endif
    } catch (...) {
    }
}

void Tick(void* p, const EdenDsmodHostApi* host) {
    try {
        if (p && host)
            static_cast<Module*>(p)->fps.Tick(*host);
    } catch (...) {
    }
}

void Configure(void* p, const EdenDsmodHostExtensions* ext) {
    if (p)
        static_cast<Module*>(p)->game.SetHook(ext);
}

EdenDsmodBool OnAction(void* p, const char* action, std::int64_t argument) {
    if (!p || !action)
        return EDEN_DSMOD_FALSE;
    auto* m = static_cast<Module*>(p);
    // a refused touch (a zoom at its end) gets the runtime's "refused" haptic
    if (std::string_view{action} == "map_zoom" && (argument == 1 || argument == -1))
        return m->field.Touch(argument > 0 ? MlbFieldPage::ZoomIn : MlbFieldPage::ZoomOut) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "tab")
        return m->field.Tab(static_cast<int>(argument)) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "chal")
        return m->field.ChallengeTap(static_cast<int>(argument)) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    // the Items section: a category tab, a cell, a brother, a cell dropped on a brother, a finger on the slider, a tap on
    // empty space
    if (std::string_view{action} == "item_tab")
        return m->field.ItemTab(static_cast<int>(argument)) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    // a cell's payload is its index + 1
    if (std::string_view{action} == "item_cell")
        return m->field.ItemCell(static_cast<int>(argument) - 1) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "item_bro")
        return m->field.ItemBrother(static_cast<int>(argument)) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "item_drop_0" || std::string_view{action} == "item_drop_1")
        return m->field.ItemDrop(action[10] - '0', static_cast<int>(argument) - 1) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "item_pan")
        return m->field.ItemPan(argument) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "item_cancel")
        return m->field.ItemCancel() ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    // the Gear section: a tab, a cell, a brother, a slot (brother * 5 + slot), a cell dropped on a brother or on one of his
    // slots (gear_drop_<brother>[_<slot>]), a finger on the slider, a tap anywhere else
    if (std::string_view{action} == "gear_tab")
        return m->field.GearTab(static_cast<int>(argument)) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "gear_cell")
        return m->field.GearCell(static_cast<int>(argument) - 1) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "gear_bro")
        return m->field.GearBrother(static_cast<int>(argument)) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "gear_slot")
        return m->field.GearSlot(static_cast<int>(argument) / 5, static_cast<int>(argument) % 5) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (const std::string_view a{action}; a.starts_with("gear_drop_") && (a.size() == 11 || a.size() == 13)) {
        const int b = a[10] - '0', slot = a.size() == 13 ? a[12] - '0' : -1;
        return m->field.GearDrop(b, slot, static_cast<int>(argument) - 1) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    }
    if (std::string_view{action} == "gear_pan")
        return m->field.GearPan(argument) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "gear_cancel")
        return m->field.GearCancel() ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    // the Battle Plugs section: a cell, an outlet, a cell dropped on an outlet (plug_drop_<outlet>), a finger on the slider,
    // a tap anywhere else
    if (std::string_view{action} == "plug_cell")
        return m->field.PlugCell(static_cast<int>(argument) - 1) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "plug_outlet")
        return m->field.PlugOutlet(static_cast<int>(argument)) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (const std::string_view a{action}; a.starts_with("plug_drop_") && a.size() == 11)
        return m->field.PlugDrop(a[10] - '0', static_cast<int>(argument) - 1) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "plug_pan")
        return m->field.PlugPan(argument) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "plug_cancel")
        return m->field.PlugCancel() ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    // the Missions section: a tab of its list, a row (its payload: index + 1), a finger on the slider
    if (std::string_view{action} == "mission_tab")
        return m->field.MissionTab(static_cast<int>(argument)) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "mission_row")
        return m->field.MissionRow(static_cast<int>(argument) - 1) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "mission_pan")
        return m->field.MissionPan(argument) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    // the Settings section: a switch's OFF (0) or ON (1)
    if (std::string_view{action} == "settings_rumble")
        return m->field.SettingsTap(MlbSettingsPage::Rumble, static_cast<int>(argument)) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "settings_luigi")
        return m->field.SettingsTap(MlbSettingsPage::LuigiB, static_cast<int>(argument)) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    // each save's Luigi uses B and Hard Mode, handed over while the module asks
    if (m->save_settings.Action(action, argument))
        return EDEN_DSMOD_TRUE;
    // the earlier global Luigi's button and Hard Mode, handed over while the module asks
    if (std::string_view{action} == "luigi" && (argument == 0 || argument == 1)) {
        m->flag_luigi = static_cast<int>(argument);
        return EDEN_DSMOD_TRUE;
    }
    // Hard Mode: a column's value (column * 6 + value); the saved values, as "hard" 0 and then one "hard_bit" per set bit
    if (std::string_view{action} == "settings_hard" && argument >= 0 && argument < MlbSettingsPage::HardColumns * MlbSettingsPage::HardValues)
        return m->field.HardTap(static_cast<int>(argument) / MlbSettingsPage::HardValues, static_cast<int>(argument) % MlbSettingsPage::HardValues)
                   ? EDEN_DSMOD_TRUE
                   : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "hard") {
        m->flag_hard = 0;
        return EDEN_DSMOD_TRUE;
    }
    if (std::string_view{action} == "hard_bit" && argument >= 0 && argument < 9) {
        m->flag_hard = std::max(m->flag_hard.load(), 0) | 1 << argument;
        return EDEN_DSMOD_TRUE;
    }
    if (std::string_view{action} == "chart_tap") {
        m->field.OceanTap();
        return EDEN_DSMOD_TRUE;
    }
    if (std::string_view{action} == "chart_fast")
        return m->field.OceanFast() ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "chart_warp")
        return m->field.OceanWarp() ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "chart_zoom" && (argument == 1 || argument == -1))
        return m->field.OceanZoom(static_cast<int>(argument)) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action}.starts_with("pin_"))
        return m->field.PinAction(action, argument) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    if (std::string_view{action} == "title_tap" && argument >= 0 && argument <= 2) {
        m->title.Tap(static_cast<int>(argument));
        return EDEN_DSMOD_TRUE;
    }
    // the saved language arrives as "lang" 0 and then one "lang_bit" per set bit, on one tick
    if (std::string_view{action} == "lang") {
        m->flag_lang = 0;
        return EDEN_DSMOD_TRUE;
    }
    if (std::string_view{action} == "lang_bit" && argument >= 0 && argument < 4) {
        m->flag_lang = std::max(m->flag_lang.load(), 0) | 1 << argument;
        return EDEN_DSMOD_TRUE;
    }
#if MLB_DEV // research actions (gen_manifest.py --dev): the release module refuses them
    if (std::string_view{action} == "ue_gear") {
        // research: a few pieces of gear of each kind, to try the Gear section
        m->game.GiveGear();
        return EDEN_DSMOD_TRUE;
    }
    if (std::string_view{action} == "ue_give") {
        // research: one more of every consumable, to try the Items section's slider
        m->game.Give();
        return EDEN_DSMOD_TRUE;
    }
#endif
    if (std::string_view{action} == "battle_plug")
        return m->battle.TapPlugs() ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
#if MLB_DEV
    if (std::string_view{action} == "ue_ail" && argument >= 0) {
        // research: an ailment attached in battle (argument: brother << 8 | E_BATTLE_AILMENT_ID)
        m->game.Ailment(static_cast<int>(argument));
        return EDEN_DSMOD_TRUE;
    }
    if (std::string_view{action} == "ue_hurt" || std::string_view{action} == "ue_one") {
        // research: both brothers' HP and BP halved (or down to 1), to try the Items section's healing
        m->game.Hurt(std::string_view{action} == "ue_one");
        return EDEN_DSMOD_TRUE;
    }
    if (std::string_view{action} == "ue_warp_unlock") {
        // research: the warps' unlocks (the game's chart's JumpLineEnableFlagLabel and DivingLineEnableFlagLabel)
        m->game.SetFlags({"OPE_MENU_DRIFTWARPFLY", "OPE_MENU_DRIFTWARPDIVE"});
        return EDEN_DSMOD_TRUE;
    }
    if (std::string_view{action}.starts_with("ue_shift_")) {
        const std::string_view mode = std::string_view{action}.substr(9);
        int frames = 1;
        if (mode == "far")
            frames = MlbGame::Game::FarTest;
        else
            std::from_chars(mode.data(), mode.data() + mode.size(), frames);
        m->game.SetShift(frames);
        return EDEN_DSMOD_TRUE;
    }
    if (std::string_view{action} == "ue_framelock_on" || std::string_view{action} == "ue_framelock_off") {
        m->game.SetFrameLock(std::string_view{action} == "ue_framelock_on");
        return EDEN_DSMOD_TRUE;
    }
    if (const std::string_view a{action}; a == "ue_fps30" || a == "ue_fps60" || a == "ue_fps60v") {
        using F = MlbFps::FrameRate;
        m->fps.SetMode(a == "ue_fps30" ? F::Game30 : a == "ue_fps60v" ? F::Vsync60 : F::Free60);
        return EDEN_DSMOD_TRUE;
    }
    if (std::string_view{action}.starts_with("ue_")) {
        std::scoped_lock lock{m->research_mutex};
        m->research = action;
        return EDEN_DSMOD_TRUE;
    }
#endif
    return EDEN_DSMOD_FALSE;
}

EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
    try {
        const std::string_view k = key ? std::string_view{key} : std::string_view{};
        if (!p || !sink || !k.starts_with(ImagePrefix))
            return EDEN_DSMOD_FALSE;
        auto* m = static_cast<Module*>(p);
        const std::string_view name = k.substr(ImagePrefix.size());
        const auto start = std::chrono::steady_clock::now();
        // the Ocean Map's chart as the save shows it and the route's light, made by its section
        const bool chart = name.starts_with("chart/save/") || name.starts_with("chart/glow/");
        std::optional<MlbArt::Image> img;
        try {
            img = chart ? m->field.OceanPicture(name, m->assets) : m->assets.Make(name);
        } catch (const std::exception& e) {
            if (chart && m->trace && host && host->log)
                host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, ("MLB DSMod chart picture failed: " + std::string{e.what()}).c_str());
            throw;
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        m->stats.Image(ms * 1000, name.starts_with("chart/save/"));
        if (chart && m->trace && host && host->log) {
            const std::string line = "MLB DSMod chart picture " + std::string{name} + ": " +
                                     (img ? std::to_string(img->w) + "x" + std::to_string(img->h) : "none (" + m->field.OceanFailure() + ")") + " in " +
                                     std::to_string(static_cast<int>(ms)) + " ms";
            host->log(host->userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
        }
        if (!img || !img->w || !img->h || img->w > 4096 || img->h > 4096) {
            if (m->trace && host && host->log)
                host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, ("MLB DSMod picture not made: " + std::string{name}).c_str());
            return EDEN_DSMOD_FALSE;
        }
        sink(receiver, img->w, img->h, img->rgba.data(), img->rgba.size());
        if (chart)
            m->field.OceanDelivered(name);
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

const EdenDsmodModuleApi ModuleApi{EDEN_DSMOD_MODULE_ABI_VERSION,
                                   sizeof(EdenDsmodModuleApi),
                                   0,
                                   EDEN_DSMOD_MODULE_ABI_HASH,
                                   TitleId,
                                   "Mario & Luigi: Brothership DSMod",
                                   // the frame rate is kept at 60 even while the second screen is hidden
                                   EDEN_DSMOD_CAP_WRITE_MEMORY | EDEN_DSMOD_CAP_TICK_WHEN_HIDDEN | EDEN_DSMOD_CAP_EXTENSIONS |
                                       EDEN_DSMOD_CAP_ROMFS_READ,
                                   &SupportsBuild,
                                   &Create,
                                   &Destroy,
                                   &Sample,
                                   &Tick};
const EdenDsmodModuleExtensions ModuleExtensions{EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions),
                                                 EDEN_DSMOD_EXT_HASH,    &Configure,
                                                 &OnAction,              &LoadImage};
} // namespace

DSMOD_SDK_EXPORT_MODULE(ModuleApi)
DSMOD_SDK_EXPORT_EXTENSIONS(ModuleExtensions)
