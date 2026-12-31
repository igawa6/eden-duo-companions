// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Kirby and the Forgotten Land: turns the progress (kfl_progress.h) and the game's names
// (kfl_data.h) into the values the four pages bind (tools/gen_manifest.py). No guest access.
//
// Waddle Dees per stage: the hidden ones rescued, one per custom mission done, and 3 for the goal
// (none in a stage without missions); the worlds' sum is the game's own total.
#pragma once

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "kfl_data.h"
#include "kfl_progress.h"

namespace KflView {

struct Sink {
    std::function<void(const std::string&, long long)> number;
    std::function<void(const std::string&, const std::string&)> text;
};

/// The page's own choice on the STAGES page: world 1..6 (0 = the current stage's world, else 1),
/// stage 1..6 inside it (0 = the current stage if it is in that world, else the first).
struct Selection {
    int world{};
    int stage{};
    int ability{}; ///< CopyAbilitySubKind picked on the abilities page (0 = none)
    bool operator==(const Selection&) const = default;
};

inline constexpr int Worlds = 6;      // Level1 .. Level6, the worlds with missions
inline constexpr int MaxRows = 6;     // stages in a world
inline constexpr int Missions = 5;    // "Clear the stage" + the 4 custom missions

// COLLECTION: the 12 copy abilities (CopyAbilityKindType 3..14) and their 24 evolutions
// (CopyAbilitySubKindSerialId), in the order of the page's icons.
inline constexpr std::array<int, 12> AbilityKinds{3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14};
inline constexpr std::array<int, 24> Evolutions{2,  3,  5,  7,  8,  10, 11, 13, 14, 16, 17, 18,
                                                20, 21, 23, 24, 26, 27, 29, 31, 32, 33, 35, 36};
// TOWN: (UnlockPhaseArray index, Town.msbt label) for the eight places
struct Place {
    int unlock;
    const char* label;
};
inline constexpr std::array<Place, 8> Places{{{14, "Title_AbilityRoom"},
                                              {16, "Title_Pharmacy"},
                                              {15, "Title_FoodShop"},
                                              {17, "Title_Arena"},
                                              {18, "Title_TheaterRoom"},
                                              {23, "Title_CapsuleToy"},
                                              {22, "Title_MgameFish"},
                                              {20, "Title_StreetLive"}}};

/// The StoryStageKind index of the stage last picked on the world map, 0 when it is not a story
/// stage (a Treasure Road, say).
int NowStage(const KflProgress::Progress& p);

/// Remembers the stage being played after the player leaves it, until the game writes its map entry
/// (a moment later). Call once per sample before NowStage/Publish; sets p.recent_*.
struct Recent {
    int level{-1}, stage{-1};
    std::uint32_t category{}, map_level{}, map_index{}; // the map entry while the stage was played
};
void Track(Recent& r, KflProgress::Progress& p);

/// Keeps the stage being played and its live missions through a loading screen inside it (no place
/// yet, or the stage with nothing live), until another place or stage shows. Call once per sample,
/// before Track.
struct Held {
    bool on{};
    int level{-1}, stage{-1};
    std::array<std::uint8_t, KflProgress::MissionSlots> phase{};
    std::array<bool, KflProgress::RescueSlots> rescued{};
    std::array<int, KflProgress::MissionSlots> count{};
};
void Hold(Held& h, KflProgress::Progress& p);

/// Waddle Dees rescued in stage `i` and the most there are.
std::pair<int, int> StageDees(const KflProgress::Progress& p, const KflData::Data& d, int i);

/// Pictures the page draws instead of the game's (keys after "module:kfl:gen/"), white with
/// alpha so the manifest tints them: "round/<w>/<h>/<radius>" a rounded box (radius w/2 on a
/// square = a circle), "sky/<w>/<h>" the sky gradient (opaque). nullopt for anything else or a
/// size over 2048.
std::optional<KirbyAssets::Image> Generate(std::string_view key);

/// The figure pictures behind the short keys the figure list publishes ("f<FigureKind>", "q" for one
/// not found yet): a "lyt/..." key for the decoder, "" for anything else.
std::string FigureImage(std::string_view key);

/// The shop's Power / Rapid-Fire stars: the game's AbilityListStar shape (stored blue, coloured by the
/// layout), filled gold, half gold or empty. Keys "gen/star/full", "gen/star/half", "gen/star/empty".
enum class StarFill { Empty, Half, Full };
inline constexpr std::uint8_t StarGold[3]{0xFF, 0xC6, 0x1E};
inline constexpr std::uint8_t StarEmpty[3]{0xDD, 0xD5, 0xE6};
inline constexpr std::string_view StarSource = "lyt/AbilityList/Parts/AbilityListStar^u";
std::optional<StarFill> StarKey(std::string_view key);
KirbyAssets::Image Recolour(const KirbyAssets::Image& star, StarFill fill);

/// Publishes every page value (see the .cpp for the names). `d` may be null until the romfs has
/// been read: then the names are empty and the counts that need it are 0.
/// The words the module writes itself, in Spanish instead of English.
void SetSpanish(bool on);

void Publish(const KflProgress::Progress& p, const KflData::Data* d, const Selection& sel, const Sink& out);

} // namespace KflView
