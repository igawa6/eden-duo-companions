// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The field page's Ocean Map section: the game's chart as the save shows it (a picture composed from the live state on
// the asset worker, swapped in once the runtime has it, so the map never blanks), the ship as the map's marker, the
// reefs, islands and pins as markers, the view at the game's three zoom levels (still while the ship is in it,
// following the ship when it leaves), and the bar's hint and zoom buttons.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_assets.h"
#include "mlb_chart.h"
#include "mlb_game.h"

namespace MlbOceanPage {

// the manifest's marker groups, bottom to top: the world's name board (the overview only), the reefs, then the
// billboards close up and in the overview: the islands, the water under the ship, the ship, the pins
enum Group { World, Reefs, Islands, WideIslands, Water, WideWater, Ship, WideShip, Pins, WidePins, GroupCount };
constexpr const char* GroupNames[GroupCount]{"world", "reef", "isl", "islw", "water", "waterw", "ship", "shipw", "pin", "pinw"};
constexpr int GroupSlots[GroupCount]{1, 24, 16, 16, 1, 1, 1, 1, 8, 8};
// the markers' world sizes: the world's board is a square as wide as the board, a reef's picture is padded to the
// biggest reef's box, the water spans MlbShipArt::WaterSpan ship sizes
constexpr float GroupSizes[GroupCount]{3640, 340, 300, 750, 600, 1500, 200, 500, 200, 500};
// the route's light is laid over the chart in GlowCols x GlowRows tiles (the manifest's overlays, row 0 at the chart's
// foot), pictures as fine as the chart's own
constexpr int GlowCols = 4, GlowRows = 3, GlowTiles = GlowCols * GlowRows;
// a tile's world box
MlbChart::Box GlowTile(int tile);

class Page {
public:
    // publishes the section's values; `shown`: the section is the one on screen
    void Sample(const EdenDsmodHostApi& host, const MlbGame::State& game, bool shown, const std::string& lang);
    // a zoom button (any thread): false at the zoom's end
    bool Zoom(int step);
    // the section was opened: the view goes back to the ship
    void Open() { reopen = true, reopened = true; }
    // a zoom step or the opening wants a view the player dragged or pinched brought back (the manifest's view_reset)
    bool WantsReset() const { return reset; }
    // a chart/save/<n> or chart/glow/<n>/<tile> picture (the asset worker), and that the runtime has it
    std::optional<MlbArt::Image> Picture(std::string_view key, MlbAssets::Store& store);
    void Delivered(std::string_view key);
    // a tap on the chart (any thread): picks a current (its route shows), then sends the ship there on a second tap
    void Tap() { tapped = true; }
    // the ship's travel order the last sample gave (OceanLabel; empty: stay on its current), once
    std::optional<std::string> TakeTravel() { return std::exchange(order, std::nullopt); }
    // the speed and warp buttons (any thread): false when the button is not there; the faster sailing wanted, once
    bool Fast() { return fast_shown && (fast_tapped = true); }
    bool Warp() { return warp_shown && (warp_tapped = true); }
    std::optional<bool> TakeFast() { return std::exchange(fast_order, std::nullopt); }
    // the warp the last sample gave: the current (OceanLabel) and where on it, once
    std::optional<std::pair<std::string, MlbChart::Vec2>> TakeWarp() { return std::exchange(warp_order, std::nullopt); }
    // the sound effects the last sample asked for, as the game's own chart plays them (Wwise event names), once
    std::vector<std::string> TakeSounds() { return std::exchange(sounds, {}); }
    // research: why the last picture was not made (the asset worker)
    const std::string& Failure() const { return failure; }

private:
    struct Slot {
        std::string src;
        float x{}, y{};
    };
    using Marks = std::array<std::vector<Slot>, GroupCount>;
    std::atomic<int> level{MlbChart::OpeningLevel};
    std::atomic<bool> reopen{true}, reopened{};
    std::atomic<unsigned> touched{};
    bool reset{};
    std::uint64_t tick{};
    std::uint64_t pushed[2]{~0ull, ~0ull};
    // the ship's marker: its place as shown (moved when the ship has gone a pixel: each move redraws the map), its wake's
    // frame; the ship's place as last seen and when it last moved
    float ship_x{}, ship_y{};
    int ship_heading{-1};
    int wake_frame{};
    float seen_x{}, seen_y{};
    std::uint64_t ship_moved_tick{};
    // a speed burst (the faster sailing switched on) and a warp's flight while they last (moved every tick): when they
    // began, the flight's ends and the view's centre then
    std::optional<std::uint64_t> burst_tick, flight_tick;
    MlbChart::Vec2 flight_from{}, flight_to{}, flight_view{};
    // the ship as drawn on this tick: map place (world), lift above the water (world units for a ship of 200), heading,
    // its picture and the water's
    struct ShipLook {
        float x, y, lift;
        int heading;
        std::string ship, water;
    };
    ShipLook Look(const MlbGame::Ocean& o) const;
    bool Flying() const;
    // the view: its world centre, the zoom it was set for, a count of changes the map redraws for
    float view_x{}, view_y{};
    int shown_level{-1};
    std::int64_t view_seq{};
    // the chart picture: the state's version asked for and the one on screen; the one the runtime has (asset worker),
    // and the tick it was first seen (the runtime files it a few ticks after it is handed over). A new state whose
    // picture would look the same (the islands drifting) only remakes the markers: the state and language the last
    // picture was asked for, the last version judged and how, the flags the picture reads (once the tables are in)
    std::uint64_t asked{}, asked_tick{}, shown_picture{}, landed{}, landed_tick{};
    std::shared_ptr<const MlbGame::OceanChart> pictured;
    std::string pictured_lang;
    std::uint64_t judged{};
    bool same_picture{};
    std::vector<std::string> picture_flags;
    bool SamePicture(const MlbGame::OceanChart& a, const MlbGame::OceanChart& b) const;
    std::atomic<std::uint64_t> delivered{};
    // taps: the current picked (its route shown), a travel order for the module and the current it was for (lit until
    // the game takes it, or for a while), the toast shown and until when
    std::atomic<bool> tapped{};
    std::string picked;
    std::optional<std::string> order;
    std::string sent;
    std::uint64_t sent_tick{};
    std::string toast;
    std::uint64_t toast_until{};
    // the pill on screen: the toast, else a picked current's "tap it again" (kept while it fades out)
    std::string pill;
    // the speed and warp buttons: shown (any thread reads), tapped, the speed wanted
    std::atomic<bool> fast_shown{}, warp_shown{}, fast_tapped{}, warp_tapped{};
    std::optional<bool> fast_order;
    std::optional<std::pair<std::string, MlbChart::Vec2>> warp_order;
    std::vector<std::string> sounds;
    // where the picked current was tapped (world)
    MlbChart::Vec2 picked_at{};
    std::uint64_t pushed_more[2]{~0ull, ~0ull};
    // the route's light: what it was lit for, when and from where the ship was then; the tiles on screen and those coming,
    // swapped in once the runtime has them all
    struct GlowSet {
        std::uint64_t version{};
        std::vector<int> tiles;
    };
    std::string glow_for;
    std::uint64_t glow_tick{}, glow_version{}, glow_ready{};
    MlbChart::Vec2 glow_ship{};
    GlowSet glow_shown, glow_next;
    // shared with the asset worker: the ways lit by version (the route's points, the picked current as the tables spell
    // it) and the tiles the runtime has
    struct Way {
        std::vector<MlbChart::Vec2> route;
        std::string picked;
        // a confirmed trip's way (lit fully), not a pick waiting for its second tap
        bool trip{};
    };
    std::map<std::uint64_t, Way> ways;
    std::set<std::pair<std::uint64_t, int>> glow_delivered;
    // shared with the asset worker: the latest chart state and language, the markers of the last picture made, the
    // tables once read
    std::mutex mutex;
    std::shared_ptr<const MlbGame::OceanChart> latest;
    std::uint64_t latest_version{};
    std::string latest_lang;
    Marks marks;
    // the version the markers are of (a picture made late keeps its older ones to itself)
    std::uint64_t marks_version{};
    // a state's markers (the islands, reefs, pins, the world's name) and, when asked for, the sea name boards the picture
    // lays on the sea
    Marks MakeMarks(const MlbGame::OceanChart& chart, const MlbChart::Data& data, const std::string& lang,
                    std::vector<MlbChart::Mark>* boards) const;
    void SetMarks(Marks&& next, std::uint64_t version);
    std::shared_ptr<const MlbChart::Data> tables;
    // the asset worker's own: the tables and the two papers
    std::optional<MlbChart::Data> data;
    std::optional<MlbArt::Image> lit, dark;
    std::string failure;
};

// the chart's look of a save's state, for MlbChart
MlbChart::State ChartState(const MlbGame::OceanChart& chart, const MlbChart::Data& data);

} // namespace MlbOceanPage
