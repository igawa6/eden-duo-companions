// SPDX-License-Identifier: GPL-3.0-or-later
// DRAGON QUEST MONSTERS: The Dark Prince (0100A77018EA0000), update 1.0.6 (build 99C5DEFF): reads where the player is, what they have
// explored, the season and the party from the running game's memory. Read-only.
//
// Unity 2020.3 IL2CPP. The class list (main+0x9CD5E28) gives two single objects, each checked by its class name:
//   Scene.Field.Core            the field: party +0x30, screen +0x70, timer +0x88
//   SaveData.BookOfAdventure    the open save: player +0x28, explored ground +0x70 (the game keeps both up to date while walking)
#pragma once

#include "dqmdp_picture.h"

namespace dqmdp {

/// Reads guest memory: true when every byte was read.
using MemRead = std::function<bool(u64 address, void* out, std::size_t size)>;

struct Game {
    MemRead read;
    u64 core{}, book{};
};
/// The running game, or nothing while no save is open (title, loading); why says what is missing.
std::optional<Game> FindGame(const MemRead& read, u64 main_base, std::string* why = nullptr);

struct Place {
    int map = -1, season = 0;
    float x{}, z{}, facing{}; ///< metres; degrees clockwise from north
};
std::optional<Place> ReadPlace(const Game& g);

/// The floor the game's own map shows, from 1; 0 where an area has none.
int ReadFloor(const Game& g);

/// Fills in the explored grid; an area whose grid cannot be read counts as unexplored.
void ReadExplored(const Game& g, const Map& map, PictureKey& key);

struct Hidden { ///< what the story has not switched on yet
    std::vector<bool> parts, points;
};
Hidden ReadHidden(const Game& g, const Map& map);

/// The area's name in the player's language, "" if there is none.
std::string ReadAreaName(const Game& g);

/// Seconds until the season changes, or nothing while the game holds its clock.
std::optional<int> ReadSeasonSeconds(const Game& g);

struct Pin2 {
    float x{}, z{};
};
/// The story pins on the game's own map (at most four).
std::vector<Pin2> ReadStoryPins(const Game& g);

struct Monster {
    std::string name;
    int level = 0; ///< 0 = not known
    int hp{}, hp_max{}, mp{}, mp_max{};
    bool operator==(const Monster&) const = default;
};
std::vector<Monster> ReadParty(const Game& g);

/// The arrow as published. Every change redraws the bottom screen, which costs the game smooth frames, so it changes at most every
/// 250 ms and only after a visible step.
struct Arrow {
    double x{}, y{}, heading{};
    u64 at_ms{};
};
Arrow SteadyArrow(const std::optional<Arrow>& last, const Arrow& now);

} // namespace dqmdp
