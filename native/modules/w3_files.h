// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 (0100E67012924000) companion: reading the player's own game files. Nothing here
// is shipped with the package; every byte comes from the installed game at runtime.
//
//   - Bundles (content/*/bundles/*.bundle, "POTATO70"): a 0x20-byte header (u32 table size at 16),
//     then 0x140-byte entries (name 0x100, u32 size 0x114, packed size 0x118, file offset 0x11c,
//     compression 0x13c). Data is stored raw, as a zstd frame or as an Oodle Kraken stream.
//   - Texture caches (content/*/texture.cache, "HCXT" version 6): a 32-byte footer (u64 crc,
//     u32 pages, u32 entries, u32 name-table size, u32 mip entries, "HCXT", u32 6) after the
//     52-byte entries, after the name table. An entry: u32 hash, name offset, page (4096 bytes),
//     stored size, unpacked size, alignment, u16 width, u16 height, ... A stored texture is a
//     10-byte header (u32 stored size - 10, u32 unpacked size, u16) and a Kraken stream, or the
//     bytes themselves when stored and unpacked sizes are equal.
//   - The map tiles (gameplay\gui_new\maps\<hub>\level<L>\tile<X>x<Y>.jpg, Blood and Wine's under
//     dlc\bob\data\) are 1024 x 1024 ASTC 6x6, Tegra block-linear.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace w3 {

/// Partial reader over the host's sources. `size` = file size (nullopt = missing); `read` fills
/// exactly `n` bytes at `offset` and returns false on any failure.
struct Romfs {
    std::function<std::optional<std::uint64_t>(std::string_view path)> size;
    std::function<bool(std::string_view path, std::uint64_t offset, std::uint8_t* out, std::size_t n)>
        read;
};
using Bytes = std::vector<std::uint8_t>;

std::optional<Bytes> ReadRange(const Romfs& romfs, std::string_view path, std::uint64_t offset,
                               std::size_t n);
/// Raw (comp 0), zstd frame or Oodle stream -> exactly `size` bytes; nullopt on any mismatch.
std::optional<Bytes> Unpack(std::span<const std::uint8_t> packed, std::uint32_t size,
                            std::uint32_t comp);

struct BundleEntry {
    std::string name;
    std::uint32_t size{}, packed{}, offset{}, comp{};
};
/// Empty when the bundle is missing or malformed.
std::vector<BundleEntry> ListBundle(const Romfs& romfs, std::string_view bundle);
std::optional<Bytes> ReadBundleFile(const Romfs& romfs, std::string_view bundle,
                                    std::string_view name);

struct TileEntry {
    std::string cache;
    std::uint64_t offset{};
    std::uint32_t packed{}, size{}, width{}, height{};
};
/// Every map texture (name contains "gui_new\maps\") in `caches`, by name; a later cache's
/// entry replaces an earlier one's (patch0 over content0..12). Missing caches are skipped.
std::unordered_map<std::string, TileEntry> MapTiles(const Romfs& romfs,
                                                    std::span<const std::string> caches);
/// The tile's ASTC 6x6 blocks in linear order (ceil(w/6) * ceil(h/6) * 16 bytes).
std::optional<Bytes> ReadTileBlocks(const Romfs& romfs, const TileEntry& tile);
/// Tegra block-linear -> linear for 16-byte texels. `gobs` = block height in GOBs.
Bytes Deswizzle(std::span<const std::uint8_t> src, std::uint32_t blocks_w, std::uint32_t blocks_h,
                std::uint32_t gobs);
/// The block height (GOBs) the Switch picks for a texture `rows` texels tall.
std::uint32_t BlockHeightFor(std::uint32_t rows);
/// Bytes a block-linear 16-byte-texel image of blocks_w x blocks_h occupies.
std::size_t SwizzledSize(std::uint32_t blocks_w, std::uint32_t blocks_h, std::uint32_t gobs);

} // namespace w3
