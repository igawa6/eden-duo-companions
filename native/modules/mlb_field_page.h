// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The field page (the overworld's bottom screen): the section tabs on the bar, and its Map section (the guide map
// picture, the brothers and the icons on it, the view the map frames: the whole island, or around the brothers when
// zoomed in; the header's pictures), its Ocean Map section (mlb_ocean_page), its Challenges section (mlb_challenge_page,
// on a taller bar), Items, Gear, Battle Plugs or Missions (mlb_mission_page, on a lower bar than Challenges'). A zoom step asks the manifest to bring a view the player moved back to the
// module's.
#pragma once

#include <atomic>
#include <string>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_assets.h"
#include "mlb_challenge_page.h"
#include "mlb_game.h"
#include "mlb_gear_page.h"
#include "mlb_plug_page.h"
#include "mlb_item_page.h"
#include "mlb_map_pins.h"
#include "mlb_mission_page.h"
#include "mlb_ocean_page.h"
#include "mlb_settings_page.h"

namespace MlbFieldPage {

// the buttons that press in when touched: the Map tab and the two zoom buttons
enum Button { MapTab = 0, ZoomIn = 1, ZoomOut = 2, ButtonCount = 3 };
// the sections the tabs open (the tabs: Map, Ocean Map, Challenges, Items, Gear, Battle Plugs, Missions, Gold Pipe,
// Settings)
enum Section {
    MapSection = 0, OceanSection = 1, ChallengeSection = 2, ItemSection = 3, GearSection = 4, PlugSection = 5, MissionSection = 6, SettingsSection = 8,
    SectionCount = 9
};
constexpr int TabCount = 9;
// the Gold Pipe tab opens no section: a tap uses the pipe as the game's ZR does
constexpr int PipeTab = 7;

class Page {
public:
    void Sample(const EdenDsmodHostApi& host, const MlbGame::State& game, const std::string& lang, MlbAssets::Store& store);
    // a touch (any thread): the Map tab brings the view back to the brothers, a zoom button steps the zoom; false
    // when the button is disabled (the zoom is at its end)
    bool Touch(Button button);
    // a tab (any thread): its section opens (the Map tab on the Map section brings the view back), the Gold Pipe's presses
    // ZR; false for a tab without a section yet
    bool Tab(int tab);
    // the pad button the page wants pressed on this tick ("zr": the Gold Pipe tab was tapped; empty: none)
    std::string_view Press() const { return press; }
    // the Ocean Map section: its zoom buttons, its chart pictures (the asset worker), whether it is on screen
    bool OceanZoom(int step) { return ocean.Zoom(step); }
    std::optional<MlbArt::Image> OceanPicture(std::string_view key, MlbAssets::Store& store) { return ocean.Picture(key, store); }
    void OceanDelivered(std::string_view key) { ocean.Delivered(key); }
    const std::string& OceanFailure() const { return ocean.Failure(); }
    void OceanTap() { ocean.Tap(); }
    std::optional<std::string> OceanTravel() { return ocean.TakeTravel(); }
    bool OceanFast() { return ocean.Fast(); }
    bool OceanWarp() { return ocean.Warp(); }
    std::optional<bool> OceanSpeed() { return ocean.TakeFast(); }
    std::optional<std::pair<std::string, MlbChart::Vec2>> OceanWarpOrder() { return ocean.TakeWarp(); }
    std::vector<std::string> OceanSounds() { return ocean.TakeSounds(); }
    bool OceanShown() const { return ocean_shown; }
    bool OceanWantsReset() const { return ocean.WantsReset(); }
    // the Challenges section: a tapped cell (any thread), and whether its section is picked (its state is read)
    bool ChallengeTap(int cell) { return challenges.Tap(cell); }
    bool ChallengesWanted() const { return section == ChallengeSection; }
    // the Items section: its touches (any thread), whether it is picked (the inventory and stats are read), a use asked for
    bool ItemTab(int tab) { return items.Tab(tab); }
    bool ItemCell(int cell) { return items.Cell(cell); }
    bool ItemBrother(int brother) { return items.Brother(brother); }
    bool ItemDrop(int brother, int cell) { return items.Drop(brother, cell); }
    bool ItemPan(std::int64_t moved) { return items.Pan(moved); }
    bool ItemCancel() { return items.Cancel(); }
    bool ItemsWanted() const { return section == ItemSection; }
    std::optional<MlbItemPage::Use> ItemUse() { return items.TakeUse(); }
    // the Gear section: its touches (any thread), whether it is picked (the inventory and the gear are read), the change of
    // gear asked for, the refusals' sounds and the comparisons it shows
    bool GearTab(int tab) { return gear.Tab(tab); }
    bool GearCell(int cell) { return gear.Cell(cell); }
    bool GearBrother(int brother) { return gear.Brother(brother); }
    bool GearSlot(int brother, int slot) { return gear.Slot(brother, slot); }
    bool GearDrop(int brother, int slot, int cell) { return gear.Drop(brother, slot, cell); }
    bool GearPan(std::int64_t moved) { return gear.Pan(moved); }
    bool GearCancel() { return gear.Cancel(); }
    bool GearWanted() const { return section == GearSection; }
    std::optional<MlbGame::GearOrder> GearOrder() { return gear.TakeOrder(); }
    std::vector<std::string> GearSounds() { return gear.TakeSounds(); }
    std::vector<MlbGame::GearAsk> GearAsks() { return gear.Asks(); }
    // the Battle Plugs section: its touches (any thread), whether it is picked (the inventory and the outlets are read), the
    // plug set or taken out, its sounds
    bool PlugCell(int cell) { return plugs.Cell(cell); }
    bool PlugOutlet(int outlet) { return plugs.Outlet(outlet); }
    bool PlugDrop(int outlet, int cell) { return plugs.Drop(outlet, cell); }
    bool PlugPan(std::int64_t moved) { return plugs.Pan(moved); }
    bool PlugCancel() { return plugs.Cancel(); }
    bool PlugsWanted() const { return section == PlugSection; }
    std::optional<MlbGame::PlugOrder> PlugOrder() { return plugs.TakeOrder(); }
    std::vector<std::string> PlugSounds() { return plugs.TakeSounds(); }
    // the Missions section: its touches (any thread), whether it is picked (the side quests are read), a new quest seen
    bool MissionTab(int tab) { return missions.Tab(tab); }
    bool MissionRow(int row) { return missions.Row(row); }
    bool MissionPan(std::int64_t moved) { return missions.Pan(moved); }
    bool MissionsWanted() const { return section == MissionSection; }
    std::optional<std::string> MissionSeen() { return missions.TakeSeen(); }
    // the Settings section: a tap on a switch's OFF or ON (any thread), whether it is picked (the rumble is read), a switch's
    // value asked for (MlbSettingsPage::Switch)
    bool SettingsTap(int which, int value) { return settings.Tap(static_cast<MlbSettingsPage::Switch>(which), value); }
    bool SettingsWanted() const { return section == SettingsSection; }
    std::optional<bool> SettingsOrder(int which) { return settings.TakeOrder(static_cast<MlbSettingsPage::Switch>(which)); }
    // Hard Mode: a tap on a column's value (any thread), the values saved (packed), the values asked for (packed)
    bool HardTap(int column, int value) { return settings.TapHard(column, value); }
    void SetHard(int packed) { settings.SetHard(packed); }
    std::optional<int> HardOrder() { return settings.TakeHardOrder(); }
    // the map view must glide back to the module's on this tick
    bool WantsReset() const { return reset; }
    // the manifest's pin actions (any thread), and the pins' flags being written or read
    bool PinAction(std::string_view action, std::int64_t argument) { return pins.Action(action, argument); }
    bool PinsBusy() const { return pins.Busy(); }

private:
    MlbMapPins::Pins pins;
    MlbOceanPage::Page ocean;
    MlbChallengePage::Page challenges;
    MlbItemPage::Page items;
    MlbGearPage::Page gear;
    MlbPlugPage::Page plugs;
    MlbMissionPage::Page missions;
    MlbSettingsPage::Page settings;
    std::atomic<int> section{MapSection};
    std::atomic<bool> pipe_asked{};
    std::string press;
    // the bar's height, eased from `bar_from` to the section's `bar_to` since `bar_since`
    float bar_h{}, bar_from{};
    int bar_to{};
    std::uint64_t bar_since{};
    bool bar_placed{};
    std::atomic<bool> ocean_shown{};
    std::uint64_t tab_pushed[TabCount]{~0ull, ~0ull, ~0ull, ~0ull, ~0ull, ~0ull, ~0ull, ~0ull, ~0ull};
    // how wide each tab is drawn, growing or shrinking, and when picked (0: TabSelW); the selected tab, the one before and
    // since when
    float tab_w[TabCount]{}, tab_wide[TabCount]{};
    bool tabs_placed{};
    int shown_tab{-1}, from_tab{-1};
    std::uint64_t shown_tab_since{};
    std::atomic<unsigned> tabs_touched{};
    std::atomic<int> zoom{};
    std::atomic<unsigned> touched{};
    std::uint64_t tick{};
    std::uint64_t pushed[ButtonCount]{~0ull, ~0ull, ~0ull};
    bool reset{};
    // the zoom the view was last set for, and a count of view changes the map redraws for
    int shown_zoom{-1};
    std::int64_t view_seq{};
    // the brothers' markers: where they are shown (map units) and their arrows' direction (0..31), kept until the
    // facing is well inside another one
    double shown_at[2][2]{};
    int shown_dir[2]{-1, -1};
};

} // namespace MlbFieldPage
