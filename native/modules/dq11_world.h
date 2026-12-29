// DRAGON QUEST XI S (01006C300E9F0000), build 1719AABF: the hero and the area the game's own map shows, read from
// live memory (read-only), and where the hero lands on that area's picture.
//
// UE 4.18, offsets found live (December 2026):
//   GEngine (main+0x8501D88) → GameInstance +0xC90 → LocalPlayers +0x48 → [0] → PlayerController +0x40
//     → Pawn +0x3A0 → RootComponent +0x170 → ComponentToWorld +0x1C0 (rotation x, y, z, w; place x, y, z)
//     → MyHUD +0x420 → UMGManager +0x610 → MapController +0x218 → current DT_UIMapInfo row (FName) +0x1D0
//   GNames (main+0x781A810) → TNameEntryArray (16384 names per chunk); FNameEntry {i32 Index, HashNext*, char name[]}.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "dq11_pak.h"

namespace dq11 {

/// Reads guest memory: true when every byte was read.
using MemRead = std::function<bool(u64 address, void* out, std::size_t size)>;

inline constexpr u64 kGEngine = 0x8501D88; ///< from main's base
inline constexpr u64 kGNames = 0x781A810;

struct HeroState {
    float x, y, z;   ///< world units
    float yaw;       ///< degrees, 0 = +X (picture right), 90 = +Y (picture down)
    std::string row; ///< DT_UIMapInfo row the game's map shows, e.g. "D01_3F_01"
    std::string area{}; ///< and its area, "D01"; "" if it cannot be read
};

/// The narrow name of FName index i (row, level and class names are plain ASCII, under 64 characters).
std::optional<std::string> NameOf(const MemRead& read, u64 main_base, std::uint32_t i);

/// The hero and the current map row, or nothing while there is no hero (title screen, loading); why says which link failed.
std::optional<HeroState> ReadHero(const MemRead& read, u64 main_base, std::string* why = nullptr);

struct MapView {
    int picture;    ///< index into kPictures
    int camera;     ///< index into kCameras, -1: none
    bool marker;    ///< false: the row has no camera, show the picture without the hero
    double x, y;    ///< the hero in the map widget's area: 0..1000 across the picture, y up
    double heading; ///< degrees clockwise from up
    int row = -1;   ///< index into kRows
};

/// The picture for the hero's row and the hero's place on it; nothing for a row without a picture.
std::optional<MapView> PlaceHero(const HeroState& hero);

/// Degrees clockwise from up (the arrow picture points up) for a world yaw.
double HeadingFromYaw(double yaw);

/// The hero's arrow as published. Each change redraws the bottom screen, which costs the game smooth frames, so (as in
/// the Witcher companion) it changes at most every ArrowMinMs, and only once he has moved ArrowStep area units
/// (about 2 px at zoom 1) or turned ArrowStepDeg.
struct Arrow {
    double x, y, heading;
    std::uint64_t at_ms;
};
inline constexpr std::uint64_t ArrowMinMs = 250;
inline constexpr double ArrowStep = 2.0, ArrowStepDeg = 4.0;
Arrow SteadyArrow(const std::optional<Arrow>& last, const Arrow& now);

} // namespace dq11
