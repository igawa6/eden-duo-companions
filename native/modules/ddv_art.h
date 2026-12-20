// SPDX-License-Identifier: GPL-3.0-or-later
// Disney Dreamlight Valley companion: what the bottom-screen map takes from the player's own game
// files. Nothing here is shipped with the package: it is read from the installed game at runtime.
//
//   - The valley map: the nine pictures the game's own map menu (MapVillage04) puts together,
//     Texture2D objects in Data/StreamingAssets/aa/switch/ui-images-menu-map-hires_assets_all.bundle
//     (UnityFS, Unity 6000.0.62f1, no type trees; ASTC 6x6, Tegra block-linear). The bundle is read
//     with the shared Unity reader (chained_echoes_unity), the pictures decoded with the host's ASTC
//     decoder and scaled to the size the package's composite draws them at.
//   - Which area a spot on the map belongs to, from where each area's picture is opaque. Used only
//     until the game names the area itself (it does once the player first moves after loading).
//   - The area names, in English, from the game's own text: menu.locbin inside
//     Data/StreamingAssets/Localization/LocDB_en-US.zip (entries "label_village_area_*").
//
// Threading: LoadPiece runs on the host's asset worker; AreaName and AreaAt are read from the
// timing thread. Both sides only meet in atomics and in strings written once before a release store.
#pragma once
#include "chained_echoes_unity.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ddv {

// One piece of the game's map menu: its texture, the area it shows, and where the menu draws it
// (centre and size in map units: MapVillage04 is 4300 x 3300 units, origin at the centre, y up).
struct Piece {
    const char* key;     // image key "module:ddv:map/<key>"
    const char* texture; // Texture2D name in the bundle
    double cx, cy, w, h;
    int area; // VillageAreaType
};
// In the menu's draw order: later pieces lie on top.
inline constexpr std::array<Piece, 9> Pieces{{
    {"wetlands", "bg_map_part_wetlands", -1062.4, -1055, 1304, 1496, 1},
    {"beach", "bg_map_part_beach", 760.3, -729.4, 2472, 1896, 0},
    {"dark_mountains", "bg_map_part_dark_mountains", -1719, 1624, 2040, 2576, 6},
    {"meadow", "bg_map_part_meadow", -32, -538, 1640, 800, 2},
    {"forest", "bg_map_part_forest", 1064, 577, 1380, 1704, 5},
    {"savannah", "bg_map_part_savannah", -1156, 284, 1960, 1568, 4},
    {"snow_cliff", "bg_map_part_mountains", 1215, 1484, 1892, 1708, 7},
    {"plaza", "bg_map_part_plaza", 41, 270, 1008, 1032, 3},
    {"castle", "bg_map_part_castle", 39.5, 936.8, 588, 352, 3},
}};
inline constexpr double MapHalfW = 2150, MapHalfH = 1650;
inline constexpr double ArtScale = 0.7; // composite pixels per map unit (tools/disney-dreamlight-valley)
inline constexpr int AreaCount = 8;
inline constexpr std::string_view ImagePrefix = "module:ddv:map/";
inline constexpr std::string_view MapBundle =
    "Data/StreamingAssets/aa/switch/ui-images-menu-map-hires_assets_all.bundle";
inline constexpr std::string_view TextZip = "Data/StreamingAssets/Localization/LocDB_en-US.zip";
inline constexpr std::string_view TextFile = "menu.locbin";
// The text keys of the area names, by VillageAreaType.
inline constexpr std::array<std::string_view, AreaCount> AreaKeys{
    "label_village_area_beach",    "label_village_area_wetland",       "label_village_area_meadow",
    "label_village_area_urban",    "label_village_area_savannah",      "label_village_area_forest",
    "label_village_area_darkmountains", "label_village_area_cliff"};

// Pure parsers, exposed for the tests.
// A Texture2D object as Unity 6000.0 writes it for the Switch without type trees. nullopt unless
// every field reads and the walk ends exactly at the end of the object.
std::optional<ce_unity::TextureInfo> ParseTexture2D(std::span<const std::uint8_t> object);
// A member of a zip archive (stored or deflated, no zip64), read through `reader`.
std::optional<std::vector<std::uint8_t>> ReadZipMember(const ce_unity::RangeReader& reader,
                                                       std::string_view zip, std::string_view member);
// The values of `keys` in a .locbin text table (protobuf: repeated {1: key, 2: text}); empty
// strings for keys that are not there.
std::array<std::string, AreaCount> ParseLocBin(std::span<const std::uint8_t> table,
                                               const std::array<std::string_view, AreaCount>& keys);
// Lanczos-3 resize on premultiplied alpha (what the package generator used to do with Pillow).
ce_unity::Image Resize(const ce_unity::Image& in, std::uint32_t w, std::uint32_t h);
// The size a piece is handed over at: its composite rect, rounded as Python's round() does.
std::uint32_t ScaledSide(double units);

class Art {
public:
    explicit Art(ce_unity::RangeReader romfs);
    void SetAstcDecoder(ce_unity::AstcDecoder astc);

    // "module:ddv:map/<key>": the piece at its composite size. Also records where the piece is
    // opaque (AreaAt) and, the first time, reads the area names.
    std::optional<ce_unity::Image> LoadImage(std::string_view key);
    // The piece's texture at full size, top row first (tests and tools).
    std::optional<ce_unity::Image> LoadTexture(const Piece& piece);
    // Reads the area names once (any thread). True when they are there.
    bool LoadNames();

    // The game's name for an area (VillageAreaType), or nullptr while the names are not read.
    const char* AreaName(int area) const;
    // A piece was asked for and could not be read (the last time it was asked).
    bool MissingArt() const;
    // The area under a map position (map units) from the pieces read so far; -1 = none or unknown.
    int AreaAt(double map_x, double map_y) const;
    // Records piece `index`'s opaque cells (exposed for the tests).
    void AddCoverage(std::size_t index, const ce_unity::Image& texture);

    static constexpr int Cell = 25;
    static constexpr int Cols = static_cast<int>(2 * MapHalfW) / Cell;
    static constexpr int Rows = static_cast<int>(2 * MapHalfH) / Cell;

private:
    bool OpenBundleLocked();

    ce_unity::RangeReader romfs_;
    std::mutex mutex_; // bundle, file, index, astc (asset worker only)
    ce_unity::AstcDecoder astc_;
    std::shared_ptr<ce_unity::Bundle> bundle_;
    std::shared_ptr<ce_unity::SerializedFile> file_;
    std::array<std::atomic<std::uint8_t>, Pieces.size()> state_{}; // 0 not asked, 1 read, 2 failed
    std::mutex names_mutex_;
    bool names_tried_ = false;
    std::array<std::string, AreaCount> names_;
    std::atomic<bool> names_ready_{false};
    // Per cell: 1 + the draw index of the topmost piece that is opaque there, 0 = none.
    std::unique_ptr<std::atomic<std::uint8_t>[]> cells_;
};

} // namespace ddv
