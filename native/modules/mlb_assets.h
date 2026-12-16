// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The module's pictures, made from the player's own romfs on the host's asset worker.
#pragma once

#include <array>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "mlb_art.h"
#include "mlb_iostore.h"
#include "mlb_pak.h"
#include "mlb_tables.h"

namespace MlbChart {
struct Data;
}

namespace MlbAssets {

using MlbArt::Image;

// A language of the game: its title logo suffix, localization culture and button font.
struct Language {
    std::string_view logo, culture, font;
};
const Language* FindLanguage(std::string_view logo);
// 1-based position in the module's language list (0: unknown), as saved in the mlb.lang.<n> flags
constexpr int LanguageCount = 14;
int LanguageIndex(std::string_view logo);
std::string_view LanguageAt(int index);

// a gametext string as the game draws it: grammar tags applied and dropped, Japanese readings left out
std::string Plain(std::string_view text);

// where a line may break: at a space (left out of both lines), or between two Japanese or Chinese characters unless
// the second one closes a phrase or the first one opens it; `stop` after a sentence's or a phrase's end
struct Break {
    std::size_t end, next;
    bool stop;
};
std::vector<Break> Breaks(std::string_view text);

// the battle page bar's buttons' places, at most three
using BarPlaces = std::array<int, 3>;

// the icons drawn in code (Store's icon/<name>): map, pin, lens, zoom_in, zoom_out, gear; 256 px times `zoom`
std::optional<Image> DrawIcon(std::string_view name, float zoom = 1);

// the game's guide-text and heading faces for a culture, and the module's own "select a current first", "tap it again to
// confirm" and "trip confirmed" in the guide-text one (mlb_assets_field.cpp)
std::string_view BodyFace(std::string_view culture);
std::string_view HeadingFace(std::string_view culture);
std::string_view PickFirst(std::string_view culture);
std::string_view TapAgain(std::string_view culture);
std::string_view TripConfirmed(std::string_view culture);
// guide map icon types (GuideMapIconType) whose pictures (mapicon/<type>) are the module's own: Connie's nest glows,
// the save block's letter is the language's (mapicon/9/<lang>)
constexpr int ConnieNestIcon = 8, SaveBlockIcon = 9;

// the side quests' steps in the table's order, by row label, and each quest's steps (their places, in that order)
struct SubQuestTable {
    std::vector<MlbTables::SubQuestRow> rows;
    std::unordered_map<std::string, std::size_t> by_label;
    std::unordered_map<std::string, std::vector<std::size_t>> by_category;
};

class Store {
public:
    explicit Store(const EdenDsmodHostApi& host);
    // `key` without "module:mlb:": title/logo/<lang>, title/btn/<lang>/<0|1|2>, sea/back, sea/front, island, bg/menu,
    // icon/map, icon/pin, icon/lens, icon/zoom_in, icon/zoom_out, icon/gear, icon/chart, icon/fast_on, icon/fast_off,
    // icon/warp, chart/lit[/<width>], chart/dark[/<width>], chal/... (MakeChallenge)
    std::optional<Image> Make(std::string_view key);
    // the nautical chart icon: 368x368 times `zoom`
    std::optional<Image> Chart(float zoom = 1);
    // the ship's fast travel toggle (on: orange fast forward to the left, off: green play and bar to the right),
    // 256x256 times `zoom`
    std::optional<Image> FastIcon(bool on, float zoom = 1);
    // the ship's instant travel between currents (a pale copy left behind, sparkles), 256x256 times `zoom`
    std::optional<Image> WarpIcon(float zoom = 1);

    // a texture under Resources/UI/ (`path` without ".uasset"), whole or a region of it
    std::optional<Image> UiTexture(std::string_view path);
    std::optional<Image> UiRegion(std::string_view path, std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h);
    // a texture anywhere under Resources/ (`path` without ".uasset"): the battle's command blocks live under Field/
    std::optional<Image> ResourceTexture(std::string_view path);
    // a cooked package's bytes (its ExportBundleData chunk), by its path in the container
    std::optional<std::vector<std::uint8_t>> Package(std::string_view path);
    // the Ocean Map chart's tables (mlb_assets_chart.cpp)
    MlbChart::Data ChartData();
    // a gametext entry in a culture (it, en-GB, ...) as the game shows it: grammar tags applied and dropped, Japanese
    // readings left out
    std::optional<std::string> GameText(std::string_view culture, std::string_view key);
    // a gametext entry as stored, its markup kept (colour spans, grammar tags)
    std::optional<std::string> GameMarkup(std::string_view culture, std::string_view key);
    // one line of game markup in a game font: the <span color="#rrggbb">...</Tag> runs in their colour, the rest in
    // `fill`, the grammar tags applied as GameText does; `baseline` gets the baseline's row
    std::optional<Image> RichText(std::string_view font, std::string_view markup, float px, MlbArt::Rgba fill,
                                  MlbArt::Rgba outline = {}, float outline_px = 0, int* baseline = nullptr);
    // the battle challenges in their order and the items their rewards name (ChallengeDB and the item tables), read once
    struct ChallengeTable {
        std::vector<MlbTables::Challenge> list;
        std::unordered_map<std::string, MlbTables::Item> items;
    };
    std::shared_ptr<const ChallengeTable> ChallengeData();
    // the items of the Items section's tables (consumables and valuables) in their menu order, each with its tab: 0
    // consumables, 1 beans, 2 DIY resources, 3 valuables (the game's GetItemMenuCategory); read once
    struct ItemEntry {
        MlbTables::ItemRow row;
        int tab{-1};
    };
    std::shared_ptr<const std::vector<ItemEntry>> ItemData();
    // the effects (AvailDB) by label: what each one changes and whom it reaches; read once
    std::shared_ptr<const std::unordered_map<std::string, MlbTables::Avail>> AvailData();
    // the gear (ItemDataEquipmentDB) in its menu order, read once
    std::shared_ptr<const std::vector<MlbTables::EquipRow>> GearData();
    // the battle plugs (ItemDataBattlePlugDB) in their menu order, read once
    std::shared_ptr<const std::vector<MlbTables::PlugRow>> PlugData();
    // the side quests' steps (SubQuestData) in the table's order, by row label and by quest, read once
    std::shared_ptr<const SubQuestTable> SubQuestData();
    // a text the Challenges or Items section shows in a culture, as stored (its markup kept): all of them are looked up
    // together the first time
    std::optional<std::string> MenuText(std::string_view culture, std::string_view key);
    // `text` in one of the game's fonts (UI/Font/<font>.ufont), trimmed to its ink
    std::optional<Image> FontText(std::string_view font, std::string_view text, float px, MlbArt::Rgba fill,
                                  MlbArt::Rgba outline = {}, float outline_px = 0, int* baseline = nullptr);
    // a game font's capital height at `px` em size, and how wide `text` runs in it (pen advance, no outline)
    float CapHeight(std::string_view font, float px);
    float TextWidth(std::string_view font, std::string_view text, float px);
    // a heading as the pause menu draws its island and sea names (Yuruka): cream over a dark red rim `rim` px wide
    // with the rim's copy `drop` px lower right, squeezed to `max_w` when wider
    std::optional<Image> Heading(std::string_view text, float px, float rim, float drop, std::uint32_t max_w,
                                 std::string_view font = "FOT-YurukaStd-UB");

    // the field page's island box in a map picture made (map/<path>): left, top, right, bottom as fractions
    std::optional<std::array<float, 4>> MapBox(const std::string& path);
    // a picked tab's width for its name, once that name's picture is made (`name_key`: tab/name/<index>/<lang>/<room>)
    std::optional<std::uint32_t> TabWidth(std::string_view name_key);
    // the battle page's bar: its buttons' places from the bar's left (-1: none), once the bar's picture is made
    // (`bar_key`: battle/bar/<lang>/<prompts>)
    std::optional<BarPlaces> BarButtons(std::string_view bar_key);
    // the guide maps' numbers, as the pins keep their maps: a GuideMapData package's place (1-based) among all of them
    // sorted by path; 0 when unknown or before ListGuideMaps (which reads the container: call it off the emulation thread)
    void ListGuideMaps();
    int MapNumber(std::string_view data_path);

private:
    // the field page's pictures (mlb_assets_field.cpp): map/, mapicon/, bro/, hdr/, tab/, zr, bar, btn/, hint/
    std::optional<Image> MakeField(std::string_view key);
    std::optional<Image> MakeHeader(std::string_view key);
    // the Ocean Map section's pictures (mlb_assets_chart.cpp): chart/lit, chart/dark
    std::optional<Image> MakeChart(std::string_view key);
    // the Challenges section's pictures (mlb_assets_challenges.cpp), `key` after "chal/"
    std::optional<Image> MakeChallenge(std::string_view key);
    // the Items section's pictures (mlb_assets_items.cpp), `key` after "item/"
    std::optional<Image> MakeItem(std::string_view key);
    // the Battle Plugs section's pictures (mlb_assets_plugs.cpp), `key` after "plug/"
    std::optional<Image> MakePlug(std::string_view key);
    // the Missions section's pictures (mlb_assets_missions.cpp), `key` after "mission/"
    std::optional<Image> MakeMission(std::string_view key);
    // the Settings section's pictures (mlb_assets_settings.cpp), `key` after "set/"
    std::optional<Image> MakeSettings(std::string_view key);
    // the battle page's pictures (mlb_assets_battle.cpp), `key` after "battle/"
    std::optional<Image> MakeBattle(std::string_view key);
    bool Open();
    std::optional<Image> Texture(const std::string& path);
    std::optional<Image> TextureRegion(const std::string& path, std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h);
    std::optional<Image> Ripple();
    const MlbArt::Font* LoadFont(std::string_view name);
    std::optional<std::string> Text(std::string_view culture, std::string_view key, bool plain = true);

    MlbUe::FileReader read;
    std::mutex mutex;
    bool opened{}, failed{};
    MlbUe::Container container;
    // the last atlas TextureRegion read (under `mutex`)
    std::string region_path;
    std::vector<std::uint8_t> region_pkg, region_bulk;
    MlbUe::Pak pak;
    std::map<std::string, std::unique_ptr<MlbArt::Font>, std::less<>> fonts;
    std::mutex boxes_mutex;
    std::map<std::string, std::array<float, 4>, std::less<>> map_boxes;
    std::mutex tabs_mutex;
    std::map<std::string, std::uint32_t, std::less<>> tab_widths;
    std::map<std::string, BarPlaces, std::less<>> bar_buttons;
    std::mutex maps_mutex;
    std::vector<std::string> guide_maps;
    std::mutex challenges_mutex;
    std::shared_ptr<const ChallengeTable> challenges;
    std::mutex items_mutex;
    std::shared_ptr<const std::vector<ItemEntry>> items;
    std::shared_ptr<const std::unordered_map<std::string, MlbTables::Avail>> avails;
    std::shared_ptr<const std::vector<MlbTables::EquipRow>> gear;
    std::shared_ptr<const std::vector<MlbTables::PlugRow>> plugs;
    std::shared_ptr<const SubQuestTable> subquests;
    std::mutex texts_mutex;
    std::string menu_culture;
    std::unordered_map<std::string, std::string> menu_texts;
};

} // namespace MlbAssets
