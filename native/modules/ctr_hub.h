// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Crash Team Racing Nitro-Fueled 1.0.15: the Adventure hub (h100_hub): what the save has
// collected, where each warp pad stands, and the rules that open it.
// Live data (field offsets from each class's arkRegisterInitialize tables):
//   [main+0x4D5D7F8]  COctaneGameManager  +0xD60 _currentAdventureArea (1..5),
//                     +0xDC0 _slotSaveData (COctaneSaveSlotData): +0x0C trophies, +0x10 keys,
//                     +0x14 gems red/blue/purple/green/yellow, +0x54 / +0x55 Oxide beaten once/twice
//   [main+0x4D74030]  CZoneInfoSystem  +0x28 zone list (count u32 +0x0C, items +0x20)
//   CZoneInfo         +0x10 name ("octane/t111_crash_cove/..."), +0xA0 _displayName, +0xB0 _bossName (the game
//                     language), +0x160 _saveData
//   CZoneInfoSave     +0x10 _zoneName (the same), +0x20 user session 0
//   user session      +0x50 _collectiblesRewarded: the EZoneCollectibleType bits below
// The game draws its hub map from five area textures (400 units wide) and world bounds
// (H100_Hub_Minimap.igz); the textures sit 106 / 16 units off the projected origin. All five
// share one world space, so they join into a single map (WorldView below).

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

struct EdenDsmodHostApi;

namespace CtrHub {

/// EZoneCollectibleType, as kept per track in the save.
enum Collectible : std::uint32_t {
    Trophy = 0x2,
    BossKey = 0x4,
    RelicPlatinum = 0x8,
    RelicSapphire = 0x10,
    RelicGold = 0x20,
    TokenRed = 0x40,
    TokenBlue = 0x80,
    TokenPurple = 0x100,
    TokenGreen = 0x200,
    TokenYellow = 0x400,
    GemRed = 0x1000,
    GemBlue = 0x2000,
    GemPurple = 0x4000,
    GemGreen = 0x8000,
    GemYellow = 0x10000,
    OxideStar = 0x40000,
    AnyRelic = RelicPlatinum | RelicSapphire | RelicGold,
};

/// Token and gem colours, in the save's order.
enum Colour { Red, Blue, Purple, Green, Yellow, ColourCount };
constexpr std::uint32_t TokenBit(int colour) {
    return static_cast<std::uint32_t>(TokenRed) << colour;
}
constexpr std::uint32_t GemBit(int colour) {
    return static_cast<std::uint32_t>(GemRed) << colour;
}

inline constexpr int TrackCount = 22, ZoneCount = 32, AreaCount = 5;
inline constexpr int TrophyTotal = 16, KeyTotal = 4, TokenTotal = 20, RelicTotal = 18, GemTotal = 5;

struct Track {
    std::string_view id;   ///< the level's folder name
    std::string_view name; ///< shown when the game's own name cannot be read or drawn
};
extern const std::array<Track, TrackCount> Tracks;

enum class Kind : std::uint8_t { Race, Arena, Boss, Cup, Relic };
struct Zone {
    std::uint8_t track; ///< index into Tracks: where the zone's collectibles are recorded
    std::uint8_t area;  ///< 1..5
    Kind kind;
    std::int8_t colour; ///< the CTR token (Race, Arena) or gem (Cup) it gives
    std::uint8_t trophies, keys; ///< what opens it
    float x, y;         ///< world position of its warp pad
    std::string_view name; ///< Boss and Cup zones; races use the track's name
};
/// In the game's hub zone order, except that an area's zones are contiguous.
extern const std::array<Zone, ZoneCount> Zones;

struct Exit {
    std::uint8_t area, to, keys; ///< door of `area` leading to `to`, opened by `keys` boss keys
    float x, y;
};
inline constexpr int ExitCount = 10;
extern const std::array<Exit, ExitCount> Exits;

struct Area {
    std::string_view name;    ///< "N. SANITY BEACH"
    std::string_view texture; ///< the minimap texture's short name
    float left, top, right, bottom; ///< the minimap's world bounds
    std::uint8_t challenge_keys;    ///< boss keys that open its relic races and CTR challenges
};
extern const std::array<Area, AreaCount + 1> Areas; ///< [1..5]

/// World (x, y) -> 0..1 across an area's texture (may leave it), top-down.
void ProjectToArea(const Area& a, float x, float y, float& u, float& v);

/// What the loaded adventure save has collected.
struct Progress {
    int trophies{}, keys{};
    bool oxide_first{}, oxide_final{};
    std::array<std::uint32_t, TrackCount> rewarded{}; ///< Collectible bits per track
    std::array<std::string, TrackCount> names;        ///< the tracks' names in the game language
    std::array<std::string, TrackCount> bosses;       ///< their bosses' names, where there is one

    int Relics() const; ///< tracks with a relic of any tier
    int RelicTier(std::uint32_t tier) const; ///< tracks with that tier or a better one
    int Tokens(int colour) const;
    int Tokens() const;
    int Gems() const;
    std::uint64_t Hash() const;
    bool operator==(const Progress&) const = default;
};

enum class State : std::uint8_t {
    Locked,   ///< not open yet
    Open,     ///< nothing won here yet
    Won,      ///< its race is won; a token or a relic is left
    Complete, ///< everything it gives is collected
};
State ZoneState(const Progress& p, const Zone& z);
bool ZoneOpen(const Progress& p, const Zone& z);
/// The track's CTR challenge and relic race accept the player now.
bool ChallengeOpen(const Progress& p, const Zone& z);
/// A relic tier counts as collected with any better one.
bool HasRelic(std::uint32_t rewarded, std::uint32_t tier);

struct Tally {
    int have{}, total{};
};
Tally AreaTally(const Progress& p, int area);

/// Reads the live hub state. Statics are at `statics` + offset.
class HubReader {
public:
    struct Live {
        bool in_hub{};    ///< the hub level is the loaded (or loading) one
        bool adventure{}; ///< an adventure is being played (hub, its races and loading screens)
        int area{};       ///< 1..5, where the player is; 0 unknown
    };
    /// Cheap part, every sample. `level` is the client's level name.
    Live ReadLive(const EdenDsmodHostApi& host, std::uint64_t statics, std::uint64_t client,
                  const std::string& level);
    /// The save's collectibles; false (out untouched) when any part cannot be read.
    bool ReadProgress(const EdenDsmodHostApi& host, std::uint64_t statics, Progress& out);
    /// Where the last ReadProgress stopped ("" when it succeeded), for the log.
    const char* Problem() const {
        return problem;
    }

private:
    const char* problem{""};
    std::uint64_t list_items{};
    std::uint32_t list_count{};
    std::array<std::uint64_t, TrackCount> zone{}; ///< each track's CZoneInfo
    std::array<std::string, TrackCount> names, bosses;
};

} // namespace CtrHub
