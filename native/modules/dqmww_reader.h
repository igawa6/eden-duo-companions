// SPDX-License-Identifier: GPL-3.0-or-later
// DRAGON QUEST MONSTERS: The Withered World (01000F1021FB0000), update 1.0.1 (build 0AB1F8E1): reads where the player is, what they have
// uncovered, the pins on the game's own map and the party from the running game's memory. Read-only.
//
// Unreal Engine 5. The way in: main+0xA7FF870 is the game instance; its world lists the open levels; the script of level "L_Field" holds
// the field's data (player, screen with the minimap). Every step checks the object's class by name. The saved game itself is plain data:
// uncovered ground next to the game instance, the party behind main+0xA800150 (each number is stored as two halves that are XORed).
#pragma once

#include "dqmww_picture.h"

namespace dqmww {

/// Reads guest memory: true when every byte was read.
using MemRead = std::function<bool(u64 address, void* out, std::size_t size)>;

struct Game {
    MemRead read;
    u64 main{};
};

enum class Where {
    Nowhere, ///< the game is starting, or something cannot be read
    Title,
    Away,    ///< in the adventure, but not in the field: a battle, a scene, a loading screen
    Field,
};
struct Live {
    Where where = Where::Nowhere;
    u64 field = 0; ///< the field's data while `where` is Field
};
Live FindField(const Game& g, std::string* why = nullptr);

struct Place {
    std::string map;           ///< the game's own short name of the area picture
    u64 widget{};              ///< the minimap's picture
    int row = -1;              ///< the area's number in the game's table
    double x{}, y{}, facing{}; ///< world units (y runs down the map); degrees clockwise from up
};
std::optional<Place> ReadPlace(const Game& g, u64 field);

struct Area {
    double x{}, y{}, size{}; ///< world units: the middle and the side of the square picture
    bool fog = false;        ///< the game hides what was not walked yet
    float reach = 0;         ///< the brush that uncovers ground, in squares
};
std::optional<Area> ReadArea(const Game& g, const Place& place);

/// The squares the player has uncovered; all covered if the game has no entry for the area.
Cells ReadExplored(const Game& g, int row);

struct Texture {
    u64 object{};     ///< the Unreal object, to check later that it is still the same picture
    std::string name;
    u32 width{}, height{};
    u64 pixels{}, bytes{};
    bool operator==(const Texture&) const = default;
};
/// The picture of the area the minimap shows.
std::optional<Texture> ReadPicture(const Game& g, const Place& place);
/// The pixels, if the picture is still the one it was before and after copying.
std::optional<std::vector<u8>> CopyPixels(const Game& g, const Texture& texture);

struct Pin {
    int kind{};
    double x{}, y{}; ///< world units
    Texture picture;
};
inline constexpr int kGoal = 0, kExit = 0x13;
/// Every pin the game has for its minimap here, wherever the player stands.
std::vector<Pin> ReadPins(const Game& g, const Place& place);

/// The area's name in the player's language, "" if there is none.
std::string ReadAreaName(const Game& g, u64 field);

struct Monster {
    std::string name;
    int level{}, hp{}, hp_max{}, mp{}, mp_max{};
    bool operator==(const Monster&) const = default;
};
struct Party {
    std::vector<Monster> front, reserve; ///< at most four each
};
Party ReadParty(const Game& g);

/// The arrow as published, in thousandths of the picture. Every change redraws the bottom screen, which costs the game smooth frames, so it
/// changes at most every 250 ms and only after a visible step.
struct Arrow {
    double x{}, y{}, heading{};
    u64 at_ms{};
};
Arrow SteadyArrow(const std::optional<Arrow>& last, const Arrow& now);

} // namespace dqmww
