// DRAGON QUEST XI S: looking at any area's map: the list of areas, their maps, the Zoom points on the world map, and what to
// mark on a map the hero is not on (dq11_browse.inc: numbers and ids only).
//
// How far the player is comes from the game's save flags (dq11_live.h, read-only):
//   kind 13: one flag per area and per map row, up once it was visited
//   kind 4:  "/Rura/Rura0008": a Zoom point, up once it can be used
//   kind 3:  the latest step of the story, as text: "/A010/" (act and chapter), a bracket, "050" (the step)
#pragma once

#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "dq11_live.h"
#include "dq11_maps.h"
#include "dq11_ui.h"

namespace dq11 {

struct AreaPin {
    const char* id; ///< "M01"; its world is "PL_M01"
    int group;      ///< index into kAreaGroups
    const char* icon;
    int base;       ///< the area this is a copy of for another act, -1: none
    int title_row;  ///< index into kRows
    int parts;      ///< how much of that title is the area's name: 1: up to the first " - "
    int first, count; ///< into kAreaRows
};
inline constexpr const char* kAreaGroups[] = {"", "Towns and Castles", "Fields and Seas", "Caves and Dungeons"};
struct ZoomPin {
    double x, y; ///< in the map widget's area on the world map (0..1000, y up)
    int area;    ///< index into kAreas
    bool sea;
    const char* flags[4];
};
struct StorySpan {
    int from, to; ///< StoryKey: from <= now < to
};
struct LevelWhen {
    StorySpan spans[3];
};
struct StoryPin {
    int pickup, acts;
};
/// Bits of StoryPin::acts. Cobblestone after act 1's fire is a world of its own.
inline constexpr int kActA = 1, kActB = 2, kActC = 4, kRuins = 8;
#include "dq11_browse.inc"
static_assert(std::size(kLevelWhen) == std::size(kLevels), "run gen_browse.py after gen_pickups.py");
inline constexpr int kWorldMap = 0; ///< index into kAreas; its copy is the world map of act 2

/// The story's order: act 1 (A), what the others do meanwhile (S), act 2 (B), act 3 (C).
struct Story {
    int act; ///< 0..3
    int chapter, step;
    int Key() const { return act * 1000000 + chapter * 1000 + step; }
    int Bit() const { return act == 0 ? kActA : act == 3 ? kActC : kActB; }
};
/// "/A010/" + anything short that holds no digit + "050..."; nothing for other text.
std::optional<Story> ParseStory(std::u32string_view text);

struct Progress {
    std::optional<Story> story;
    std::vector<bool> rows;  ///< per kRows: visited
    std::vector<bool> zooms; ///< per kZooms: can be used
    std::vector<u64> zoom_flags; ///< per kZooms: the name (FName) of the flag that says so, 0: none
};
/// Where the flags are in the game's lists, worked out once per list.
struct ProgressIndex {
    u64 rows_data = 0, zooms_data = 0;
    int rows_count = 0, zooms_count = 0;
    std::vector<int> rows;                 ///< per kRows, -1: none
    std::vector<std::vector<int>> zooms;   ///< per kZooms
};
std::optional<Progress> ReadProgress(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, ProgressIndex& index);

/// The map row to show for each picture of an area, in the game's order; `all`: also those not visited.
std::vector<int> AreaMaps(int area, const Progress& progress, bool all);
/// The copy of an area to show in the present act: the one that fits it best among those with a map to show; -1: none.
int PresentCopy(int area, const Progress& progress, bool all);
/// The area a row belongs to, or -1.
int AreaOfRow(int row);

struct AreaEntry {
    int area = -1;    ///< -1: a heading
    std::string text;
};
/// The list: the world map, then each group's areas by name under its heading. `titles`: the decoded title text.
std::vector<AreaEntry> AreaList(std::span<const u8> titles, const Progress& progress, bool all);
std::string AreaName(std::span<const u8> titles, int area);
/// The title at an offset of the text: ItemName without the game's text macros.
std::string TitleAt(std::span<const u8> titles, int at);
/// A map's title.
std::string TitleOf(std::span<const u8> titles, int row);

/// What to mark on an area's maps while the hero is in another world: by the part of the story, as the game would load it.
std::vector<Mark> MarksElsewhere(int area, const std::optional<Story>& story, const std::vector<bool>& flagged);

} // namespace dq11
