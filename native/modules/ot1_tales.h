// SPDX-License-Identifier: GPL-3.0-or-later
// OCTOPATH TRAVELER companion: the travelers' stories so far and the side stories, as the game's own journal lists them.
// The tables and texts come from the player's own game files; only what the save says has happened is ever put in a Story.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "ot1_data.h"

namespace ot1 {

constexpr int kChapters = 4;

struct TaleStep {
    std::string title, detail, place;
    bool operator==(const TaleStep&) const = default;
};
struct Tale {
    int character = 0;
    bool joined = false;
    int percent = 0;                       // the journal's own gauge
    std::vector<TaleStep> steps[kChapters];  // what has happened, the oldest first
    std::string purpose;                   // what to do now, while this story is being played
    int chapter = 1;                       // the one under way or the next one; kChapters + 1: all are done
    bool under_way = false;
    std::string town;                      // where the next one begins
    int town_id = -1;                      // the same as the TownTable's row
    int advised = 0;                       // and the level the game recommends for it
    int Reached() const;                   // the last chapter with a step, 0 for none
    bool operator==(const Tale&) const = default;
};
struct SideStory {
    std::string title, detail, result, client, place, region;
    std::string spot;                       // the place's row in the WorldMapTable
    bool done = false;
    int money = 0;                          // the reward, once it is done
    std::vector<std::pair<int, int>> items;  // item id, how many
    bool operator==(const SideStory&) const = default;
};
struct Story {
    bool known = false;  // the save has been read
    std::vector<Tale> tales;       // the travelers who have joined, then the others
    std::vector<SideStory> sides;  // under way, then done; the latest first
    int Done() const;
    uint64_t Hash() const;
    bool operator==(const Story&) const = default;
};

class Tales {
public:
    bool Load(const GameFiles& files, const Data& data, std::string& err);
    // `playing`: whose story is being played (0: nobody's) and what to do now, from Areas::Purpose.
    Story At(const GameState& s, const Journal& j, const std::pair<int, std::string>& playing) const;

private:
    struct Step { int chapter, flag, progress; double gauge; bool listed; TaleStep text; };
    struct Next { std::string town; int id = -1; std::vector<std::pair<int, int>> advised; };  // from this progress of the game on, this level
    struct Side { int number = 0; SideStory story; std::vector<std::string> results; };
    std::vector<Step> steps_[9];  // by character
    Next next_[9][kChapters + 1];
    std::vector<std::vector<Side>> sides_;  // by region, in the save's order
};

} // namespace ot1
