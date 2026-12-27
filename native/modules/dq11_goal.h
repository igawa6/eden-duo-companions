// DRAGON QUEST XI S: where the story sends the hero next, and which way out of an area leads there (dq11_goal.inc: numbers and
// ids only).
//
// The game keeps a list of hints ("Head for ..."), and shows the present one on its own map screen. It works out which one that is
// each time (GetBoukenGuideText and its script), and ReadGoal does the same from the save flags (dq11_live.h, read-only): the hints
// of the step the story is at, of these the last one whose cutscenes have been seen, whose items he carries and whose places he is
// at; if none is left, the step before in the same chapter. The flags of kind 14 only count how often the player has looked at a
// hint, so they say nothing of the present one. The hint's words are read at run time from the player's own game files.
#pragma once

#include <array>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "dq11_browse.h"

namespace dq11 {

struct GoalPin {
    const char* id;
    u32 text_at;
    int area;       ///< index into kAreas, -1: the hint names none
    bool gate_shut; ///< Heliodor's front gate (kGate) is no way for him then
    int step;       ///< index into kGoalSteps, -1: it stands only as one of kGoalsFirst
    int need, needs;
};
struct GoalStep {
    u32 flag; ///< FlagKey of its name
    int chapter;
};
/// kind 3, 5, 7: that save flag is up. 9: he carries the item. 1, 2: he is in the area, or on the map row (one of a hint's places will do).
struct GoalNeed {
    int kind;
    u32 flag;
    const char* id;
};
/// A hint that stands if its flag is up and the player has not looked at it yet; goal -1: if the flag is up, no more of these.
struct GoalFirst {
    int goal, kind;
    u32 flag;
};
struct WayPin {
    int from, to; ///< indexes into kAreas, never another act's copy
    int x, y, z;
    int pictures[3];
};
#include "dq11_goal.inc"

/// FNV-1a over a name's characters, plain letters as small ones: many of the flags' names are not ASCII.
u32 FlagKey(std::u32string_view name);
u32 FlagKey(std::string_view name);

/// Where the flags of kinds 3, 5, 7 and 14 are in the game's lists, worked out once.
struct GoalIndex {
    std::array<std::pair<u64, int>, 4> lists{};
    std::map<std::pair<int, u32>, int> at; ///< kind and FlagKey
};
/// Where he is, as the game's map has it: "C01", "C01_1F_01".
struct GoalPlace {
    std::string_view area, row;
};
/// The hint that stands now, index into kGoals; -1: none. Nothing if the flags cannot be read. `carries`: whether he has an item.
std::optional<int> ReadGoal(const MemRead& read, u64 main_base, GoalIndex& index, GoalPlace place, const std::function<bool(std::string_view)>& carries);

/// Every hint's words, per kGoals, from the decoded kGuideText; "" for one that cannot be read.
std::vector<std::string> GoalTexts(std::span<const u8> text);

/// The area after `from` on the shortest way to the goal's area, walking; -1: he is there, or no way is known.
int NextArea(int from, int goal);

struct GoalSpot {
    double x, y; ///< in the map widget's area (0..1000, y up)
};
/// Where to put the goal's sign on a map of `area`: the way out to take, the one nearest to the hero (x, y) if several lead there;
/// on the world map, the goal area's Zoom point. Nothing in the goal's own area, or where no way is known.
std::optional<GoalSpot> SpotFor(int goal, int area, int picture, int camera, const double* hero_xy);

/// How many quests can be had, or are under way, in an area's present copy.
int OpenQuests(const std::vector<Mark>& marks);

} // namespace dq11
