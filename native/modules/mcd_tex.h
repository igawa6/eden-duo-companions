// SPDX-License-Identifier: GPL-3.0-or-later
//
// Cooked Unreal 4.22 texture reader for the Minecraft Dungeons companion module: the .uexp of a Texture2D from a Switch pak, its
// Tegra block-linear (GOB) layout, the BGRA8, DXT1 and DXT5 decoders and a box resampler. All of it works on bytes already in
// memory, decodes into RGBA8 in memory and stores nothing. ASTC (PF_ASTC_6x6) is recognised and refused: the host offers a
// decoder, but no ASTC texture of this game could be checked against a reference (module README, "What is not verified").
//
// The Python reference is art-probe/tex.py (parse_tex, unswizzle, dxt5, decode2). The file is untrusted: every size is range
// checked, dimensions and mip counts are capped, no allocation is sized by an unchecked field.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace McdArt {

enum class PixelFormat { Unknown, BGRA8, DXT1, DXT5, ASTC6x6 };

struct TexLimits {
    static constexpr std::uint32_t kMaxSide = 4096;       // of any mip
    static constexpr std::uint32_t kMaxMips = 16;
    static constexpr std::uint64_t kMaxPixels = 1u << 22; // decoded pixels of one mip (4 Mi = 16 MiB of RGBA8)
    static constexpr std::size_t kHeaderScan = 8192;      // how far into the file "PF_" is searched for
};

struct Mip {
    std::uint32_t w{}, h{};
    std::uint64_t offset{}; // of the swizzled bytes in the .uexp
    std::uint32_t size{};   // their count (padded to whole GOBs)
    bool inline_data{};     // false: the bytes live elsewhere (not served)
};

struct CookedTexture {
    PixelFormat format{PixelFormat::Unknown};
    std::string format_name;
    std::uint32_t w{}, h{}; // of the full texture (mip 0 of the source)
    std::vector<Mip> mips;  // as serialised; mips[0] is the largest one present
};

struct Image {
    std::uint32_t w{}, h{};
    std::vector<std::uint8_t> rgba; // w * h * 4, straight alpha, row 0 on top
    bool Valid() const { return w != 0 && h != 0 && rgba.size() == static_cast<std::size_t>(w) * h * 4; }
};

// Parses the platform data of a cooked 4.22 Texture2D (the .uexp). False (with *why) on anything out of range.
bool ParseCooked(const std::uint8_t* data, std::size_t n, CookedTexture& out, std::string* why = nullptr);

// Block-linear to row-linear. `cap_bh` is the largest block height in GOBs (16 for 4-byte pixels, 8 for block formats). The bytes
// are the padded layout of one mip: whole GOBs (64 x 8 bytes) per row of gob columns, `block_height` GOBs high. The gob column
// count is not stored; it follows from `size`. Output: `width_blocks * bytes_per_block` bytes per row, `height_blocks` rows.
bool Deswizzle(const std::uint8_t* src, std::size_t size, std::uint32_t width_blocks, std::uint32_t height_blocks,
               std::uint32_t bytes_per_block, std::uint32_t cap_bh, std::vector<std::uint8_t>& out);

// Linear block bytes to RGBA8 (width and height in pixels; the blocks cover them, partial blocks are cropped).
bool DecodeBgra8(const std::uint8_t* lin, std::size_t size, std::uint32_t w, std::uint32_t h, Image& out);
bool DecodeDxt1(const std::uint8_t* lin, std::size_t size, std::uint32_t w, std::uint32_t h, Image& out);
bool DecodeDxt5(const std::uint8_t* lin, std::size_t size, std::uint32_t w, std::uint32_t h, Image& out);

// One mip of a parsed texture, deswizzled and decoded. `file` is the whole .uexp.
bool DecodeMip(const std::uint8_t* file, std::size_t file_size, const CookedTexture& tex, std::size_t mip, Image& out,
               std::string* why = nullptr);

// Area-average resample (premultiplied alpha) to w x h. Both dimensions 1..4096 and w * h at most TexLimits::kMaxPixels. Every output
// pixel is the coverage-weighted mean of the source texels under it (a box filter), so a downscale by any ratio is exact area
// averaging; an upscale repeats texels.
bool BoxResample(const Image& src, std::uint32_t w, std::uint32_t h, Image& out);

// Greyscale (Rec. 601 luma) times percent / 100 (1..100), alpha kept: the dimmed icon the game draws for a cooling or unusable slot.
void GreyDim(Image& img, unsigned percent);

// The mip to use for a target size: the smallest mip that is at least as large as the target in both dimensions and is
// decodable (inline, format supported); falls back to the largest. -1 when there is none.
int PickMip(const CookedTexture& tex, std::uint32_t target_w, std::uint32_t target_h);

} // namespace McdArt
