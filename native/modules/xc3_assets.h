// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Xenoblade Chronicles 3 romfs assets for the region map.
//   bf3.arh / bf3.ard  arh1 file system: XOR-masked path trie, file table, xbc1 (zstd/zlib) entries
//   menu/minimap/<map>.mi           floors: name, world box (min xyz, max xyz) per 0x48-byte entry
//   menu/minimap/<floor>_map.seg    tile grid: tile px w/h, columns, rows, padding px (u16 x, u16 z)
//   menu/image/<floor>[_s2|_s3]_map_<XX><ZZ>.wilay
//                                   LAHD with one Mibl (Tegra block-linear BC7) 256x256 tile, XX the
//                                   column (+x), ZZ the row (+z); _s2 / _s3 halve the scale again
//   menu/image/<floor>_ex[NN][_s2|_s3]_map_<XX><ZZ>.wilay
//                                   a variant of the floor: the tiles the story changes (a colony's
//                                   layout once it is there), drawn in place of the floor's own.
//                                   A tile two variants both change is <floor>_exNN_exMM...
// The base level is 2 map px per world unit; the tile grid starts at the world box minimum.
// A .mi entry named <floor>_coliNN is an extra box that also belongs to <floor>.
//   bdat/mnu.bdat, bdat/gb/game/menu.bdat
//                                   BDAT v4 tables with murmur-hashed names: the map menu's floor
//                                   list (floor id, title message id, up to four variants each
//                                   with the condition it shows under) and its English titles
//   menu/font/ascii.wifnt           LAFT: +0x0C glyph table, +0x14 glyph count, +0x24 texture
//                                   offset, +0x28 texture size; glyph = u16 codepoint, u8 left,
//                                   u8 advance (cell px). Texture: R8, 512 px wide, block-linear,
//                                   37 x 42 cells in glyph order, each glyph centred in its cell
//                                   with a baked glow, baseline 32 px below the cell top
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

namespace xc3 {

struct Image {
    std::uint32_t w = 0, h = 0;
    std::vector<std::uint8_t> rgba;
};

/// One BDAT v4 table: a header of 12 u32s ("BDAT", version, columns, rows, first row id, -,
/// column list, -, rows, row size, strings, strings size); columns are {u8 type, u16 name}.
/// Column types: 1 u8, 2 u16, 3 u32, 7 string, 13 u16 message id (a row of a text table).
struct BdatTable {
    std::span<const std::uint8_t> t;
    std::uint32_t cols = 0, rows = 0, base = 0, col_off = 0, row_off = 0, row_size = 0,
                  str_off = 0, str_size = 0;

    /// The byte offset in a row of the column with this name hash, if it has type `type`.
    std::optional<std::uint32_t> Column(std::uint32_t hash, std::uint8_t type) const;
    const std::uint8_t* Row(std::uint32_t r) const { return &t[row_off + std::size_t(r) * row_size]; }
    std::uint8_t U8(std::uint32_t r, std::uint32_t at) const { return Row(r)[at]; }
    std::uint32_t U16(std::uint32_t r, std::uint32_t at) const;
    std::string_view String(std::uint32_t off) const;
    /// The string column at `at` of the row with id `id` (rows are numbered from `base`).
    std::string_view Text(std::uint32_t id, std::uint32_t at) const;
};
/// The table of a BDAT file whose name hashes to `name_hash`.
std::optional<BdatTable> FindBdatTable(const std::vector<std::uint8_t>& file,
                                       std::uint32_t name_hash);

/// The `w` x `h` region of `src` at (x, y); transparent where it runs off `src`.
Image Crop(const Image& src, std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h);

inline constexpr std::string_view FontPath = "/menu/font/ascii.wifnt";

struct FontMetrics {
    std::uint32_t line_height = 0; ///< cap height in atlas px
    std::uint32_t first = 0;
    std::vector<EdenDsmodFontGlyph> glyphs; ///< dense from `first`
};
/// The metrics of a LAFT font (the bytes of a .wifnt).
std::optional<FontMetrics> ParseFont(const std::uint8_t* bytes, std::size_t size);
/// A LAFT font's glyph atlas: white, alpha = the glyph body without its glow.
std::optional<Image> FontAtlas(const std::vector<std::uint8_t>& wifnt);

/// A floor's map as the story changes it: its tile set and the row id (a hash) of the
/// fld.bdat condition list entry the game shows it under.
struct FloorVariant {
    std::string name; ///< "ma04a_01_ex"
    std::uint32_t condition = 0;
};

struct Floor {
    std::string name;   ///< "ma01a_01"
    std::string region; ///< "ma01a"
    std::string title;  ///< the map menu's English name, "Aetia Region"; "" when unknown
    float min_x = 0, min_z = 0, max_x = 0, max_z = 0; ///< world box of the whole tile grid
    std::uint32_t level = 0;                ///< the tile level FloorImage uses (Levels index)
    std::uint32_t base_cols = 0, base_rows = 0; ///< the base level's tile grid
    float box_max_x = 0, box_max_z = 0; ///< the .mi box's maximum (its minimum is min_x / min_z)
    std::vector<FloorVariant> variants; ///< in the game's order; a later one is drawn over an earlier
};

/// Base tiles per side of a floor's detail chunk: one chunk spans one FloorImage tile.
inline std::uint32_t DetailTiles(const Floor& f) {
    return 1u << f.level;
}
/// World units per side of a base tile.
inline constexpr float BaseTileUnits = 128.0f;

class Archive {
public:
    bool Open(const EdenDsmodHostApi& host);
    std::optional<std::vector<std::uint8_t>> Read(const EdenDsmodHostApi& host,
                                                  std::string_view path) const;

private:
    struct Node {
        std::int32_t next, prev;
    };
    struct Entry {
        std::uint64_t offset;
        std::uint32_t compressed, uncompressed;
    };
    std::optional<std::uint32_t> Lookup(std::string_view path) const;

    std::vector<std::uint8_t> strings_;
    std::vector<Node> dict_;
    std::vector<Entry> files_;
};

/// The number of textures in a LAHD / LAGP (.wilay); 0 when it is not one.
std::uint32_t WilayTextureCount(const std::vector<std::uint8_t>& wilay);
/// Decodes one texture of a LAHD / LAGP (.wilay) to RGBA8: BC1-BC4, BC7 and RGBA8 surfaces.
std::optional<Image> DecodeWilay(const std::vector<std::uint8_t>& wilay, std::uint32_t index = 0);
/// Decodes the picture of a streamed LAHD (strm_*.wilay: a JPEG) to RGBA8.
std::optional<Image> DecodeWilayPicture(const std::vector<std::uint8_t>& wilay);
/// One picture from a menu element's textures (empty = undecodable). The game stores a
/// stretchable element in pieces: nine (top, bottom, left, right, centre, then the corners top
/// left, bottom left, top right, bottom right) are put together as the whole frame, three of one
/// height (left cap, right cap, middle) as the whole bar. Anything else gives its largest texture.
std::optional<Image> AssembleSet(const std::vector<Image>& parts);

class Assets {
public:
    /// Every floor of every region map, read once.
    const std::vector<Floor>& Floors(const EdenDsmodHostApi& host);
    /// The map.areas JSON: one area per floor, y = -z so that north (-z) is up, with the picture
    /// `image(floor)` and the members `extra(floor)` (each with a leading comma) appended.
    std::string AreasJson(const EdenDsmodHostApi& host,
                          const std::function<std::string(const Floor&)>& image,
                          const std::function<std::string(const Floor&)>& extra);
    /// A floor's whole map, scaled to fit the host's image limits. Bit i of `variants` draws
    /// the floor's variant i.
    std::optional<Image> FloorImage(const EdenDsmodHostApi& host, std::string_view floor,
                                    std::uint32_t variants = 0);
    /// The detail chunk (cx, cz) of a floor: its DetailTiles() x DetailTiles() base tiles at full
    /// resolution, transparent where a tile is missing.
    std::optional<Image> DetailImage(const EdenDsmodHostApi& host, std::string_view floor,
                                     std::uint32_t cx, std::uint32_t cz, std::uint32_t variants = 0);
    /// A floor by name; null before Floors() has finished. Never blocks.
    const Floor* FindFloor(std::string_view floor) const;
    /// The floor of `region` whose smallest .mi box holds the point, else `keep` when it is one
    /// of the region's (the player walking past a box's edge stays on its floor), else the
    /// region's first floor; "" before Floors() has finished. Never blocks or reads the romfs.
    std::string_view FloorAt(std::string_view region, float x, float y, float z,
                             std::string_view keep = {}) const;
    /// A floor's title; "" before Floors() has finished or when the game has none.
    std::string_view FloorTitle(std::string_view floor) const;
    /// Any archive file, e.g. FontPath.
    std::optional<std::vector<std::uint8_t>> ReadFile(const EdenDsmodHostApi& host,
                                                      std::string_view path);
    /// The first texture of /menu/image/<name>.wilay, or its streamed picture.
    std::optional<Image> UiImage(const EdenDsmodHostApi& host, std::string_view name);
    /// /menu/image/<name>.wilay as one picture (AssembleSet), or its streamed picture.
    std::optional<Image> UiSet(const EdenDsmodHostApi& host, std::string_view name);

private:
    struct Zone {
        std::size_t floor; ///< index into floors_
        float box[6];      ///< min xyz, max xyz
    };
    bool Ready(const EdenDsmodHostApi& host);

    std::mutex mutex_;
    Archive archive_;
    bool opened_ = false, open_failed_ = false, floors_read_ = false;
    std::vector<Floor> floors_;
    std::vector<Zone> zones_;
    /// Set once floors_ and zones_ are final; they are read without the mutex after that.
    std::atomic<bool> floors_ready_ = false;
};

} // namespace xc3
