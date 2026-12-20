// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: what the map shows, read from the player's own game files.
//
//   - Hubs: one map per world (White Orchard, Velen & Novigrad, Skellige, Kaer Morhen, Toussaint,
//     the Isle of Mists, the Spiral, the Royal Palace in Vizima), picked by the world's file name.
//     A hub's tiles cover the square [-S/2, S/2] x [-S/2, S/2] of world units, north up, where S
//     is the hub's "world size" in gameplay\globals\minimap_settings.csv (startup.bundle).
//     Toussaint has no row there; its size, 8000, was fitted on the Blood and Wine tiles by
//     laying its signposts and notice boards over them (every one on a road or in a village).
//   - Pins: game\hub_pins\<hub>.w2em (Toussaint's in the add-on), CR2W CEntityMapPinsResource:
//     mappinsInfo = [SEntityMapPinInfo {entityName, entityTags, entityPosition, entityRadius,
//     entityType, ...}]. Hearts of Stone's extra Velen pins sit in the second add-on, which the
//     companion host does not open ("aoc:" is the lowest add-on only), so they are not shown.
//   - Icons: the world map screen's own pictures. panel_worldmap.redswf (r4gui.bundle) holds two
//     ASTC 6x6 atlases; each pin type's frame in the screen's icon sprite cuts one rectangle
//     from one atlas. The rectangles below were read from that sprite; they are used only when
//     the file's SHA-256 matches, so a different file never gives wrong pictures.
#pragma once
#include "w3_files.h"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace w3 {

struct Pin {
    std::string type;
    float x{}, y{};
};
/// Every pin in a .w2em; stops (keeping what it read) at the first malformed byte.
std::vector<Pin> ParsePins(std::span<const std::uint8_t> w2em);

struct HubSettings {
    std::string key;
    double size{};
    int min_lod{}, max_lod{};
};
/// The rows of minimap_settings.csv (';'-separated, padded with tabs), without "none".
std::vector<HubSettings> ParseMinimapSettings(std::string_view csv);

struct Hub {
    const char* id;         // area id in the package, also the map folder
    const char* world;      // the world's file name
    const char* prefix;     // where the hub's gui files live ("" or "dlc\bob\data\")
    const char* settings;   // its row in minimap_settings.csv ("" = none)
    double fixed_size;      // world size when there is no row
    const char* name;       // shown on the map
    const char* pins_from;  // bundle holding the pins
    const char* pins_file;  // .w2em inside it
    const char* tiles;      // map folder name under gui_new\maps
};
std::span<const Hub> Hubs();
const Hub* HubForWorld(std::string_view world_file);
std::string TileName(const Hub& hub, int level, int x, int y);

inline constexpr std::string_view SettingsBundle = "content/content0/bundles/startup.bundle";
inline constexpr std::string_view SettingsFile = "gameplay\\globals\\minimap_settings.csv";

struct IconRect {
    int atlas; // 0 or 1, see WorldmapSwf
    int x0, y0, x1, y1;
};
std::optional<IconRect> IconFor(std::string_view type);

struct AtlasPin {
    std::uint64_t offset;
    std::uint32_t width, height, size;
};
struct SwfPin {
    std::array<std::uint8_t, 32> sha256;
    std::array<AtlasPin, 2> atlases;
};
inline constexpr std::string_view WorldmapBundle = "content/content0/bundles/r4gui.bundle";
inline constexpr std::string_view WorldmapFile =
    "gameplay\\gui_new\\swf\\worldmap\\panel_worldmap.redswf";
extern const SwfPin WorldmapSwf;
/// Atlas `atlas` of a hash-checked file as linear ASTC 6x6 blocks; nullopt if the file is not
/// the pinned one.
std::optional<Bytes> SwfAtlas(std::span<const std::uint8_t> file, const SwfPin& pin, int atlas,
                              std::uint32_t& width, std::uint32_t& height);

} // namespace w3
