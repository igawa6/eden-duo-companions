// SPDX-License-Identifier: GPL-3.0-or-later
// OCTOPATH TRAVELER companion: the world map. The places, where they are on the picture and when the game shows them all come
// from the player's own game files; a place nobody has been to only shows when the game's own map would show it.
#pragma once

#include <string>
#include <vector>

#include "ot1_area.h"
#include "ot1_data.h"
#include "ot1_tales.h"

namespace ot1 {

// The part of the game's map that has places on it, in its own units from the picture's centre (x to the right, y down).
constexpr int kLandW = 2820, kLandH = 1880;  // the whole picture
constexpr int kLandX0 = -1160, kLandX1 = 1264, kLandY0 = -780, kLandY1 = 830;
constexpr int kLandSpanX = kLandX1 - kLandX0, kLandSpanY = kLandY1 - kLandY0;

struct Site {
    std::string row, name, region, icon;  // icon: a label of Data::icons
    PlaceKind kind = PlaceKind::Other;
    int x = 0, y = 0;                      // from the lower left corner of the part above, y up
    int town = -1;
    std::vector<int> levels;               // the maps it is made of
    std::vector<std::pair<int, int>> goal;  // the story leads here once the first flag is set, until the second one is
};
struct Start {  // a traveler's chapter that can begin at a place
    int character = 0, chapter = 0, advised = 0;
    bool joined = false;
    bool operator==(const Start&) const = default;
};
struct Spot {  // a place as the map shows it now
    int site = -1;
    bool here = false, goal = false, visited = false;
    std::vector<Start> starts;
    std::vector<std::string> sides;  // the side stories under way there
    bool operator==(const Spot&) const = default;
};
struct SpotFacts {  // what the save knows about a place's maps
    bool known = false;
    int danger = 0, chests = 0, opened = 0;
    bool all = true;  // chests also counts the ones that are not opened
    std::vector<std::pair<Trade, std::string>> stores;
    void Add(const Area& a);
    bool operator==(const SpotFacts&) const = default;
};

class Atlas {
public:
    bool Load(const GameFiles& files, const Data& data, std::string& err);
    const std::vector<Site>& sites() const { return sites_; }
    int SiteOf(int level) const;  // -1: none
    // The places to show: fields, dungeons, towns, then where the story leads, then where the party is.
    std::vector<Spot> At(int level, const Journal& j, const Story& story) const;

private:
    std::vector<Site> sites_;
};

} // namespace ot1
