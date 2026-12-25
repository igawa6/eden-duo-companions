// DRAGON QUEST XI S: where the story sends the hero next, and which way out of an area leads there (dq11_goal.inc: numbers and
// ids only).
//
// The game keeps a list of hints ("Head for ..."), one at a time, and shows the present one on its own map screen. Which one it is
// comes from the save flags (dq11_live.h, read-only) of kind 14: "A010_00600" is "f" until its hint comes up, then 1 or 2 for good
// (2, it seems, once he has seen it), so the last one up is the one that stands. The hint's words are read at run time from the player's own game files.
#pragma once

#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dq11_browse.h"

namespace dq11 {

struct GoalPin {
    const char* id;
    u32 text_at;
    int area;       ///< index into kAreas, -1: the hint names none
    bool gate_shut; ///< Heliodor's front gate (kGate) is no way for him then
};
struct WayPin {
    int from, to; ///< indexes into kAreas, never another act's copy
    int x, y, z;
    int pictures[3];
};
#include "dq11_goal.inc"

/// Where each hint's flag is in the game's list, worked out once.
struct GoalIndex {
    u64 data = 0;
    int count = 0;
    std::vector<int> at; ///< per kGoals, -1: none
};
/// The hint that stands now: the last one up in the story's order; -1: none. Nothing if the flags cannot be read.
std::optional<int> ReadGoal(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, GoalIndex& index);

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
