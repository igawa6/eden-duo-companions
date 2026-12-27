// DRAGON QUEST XI S (01006C300E9F0000): the area map pictures, decoded from the player's own game files.
// T_Hud_Map_*_Open.uexp is a cooked UE 4.18 Texture2D: PF_DXT1, one mip, stored untiled, inline bulk data.
// Pinned per picture (dq11_maps.inc): width/height, where the "PF_DXT1" FString starts and where the pixels start.
// Layout checked before decoding: {width, height, 1, 8} right before "PF_DXT1\0"; the bulk header
// {flags 0x48, count = size, size = data_bytes} right before the 8-byte offset that precedes the pixels;
// after the pixels {width, height}.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace dq11 {

using u8 = std::uint8_t;
using u32 = std::uint32_t;

struct TexPin {
    u32 width;
    u32 height;
    u32 format_at;  ///< first byte of "PF_DXT1"
    u32 data_at;    ///< first byte of the DXT1 blocks
    u32 data_bytes; ///< ceil(w/4) * ceil(h/4) * 8
};

struct Image {
    u32 width{};
    u32 height{};
    std::vector<u8> rgba; ///< straight RGBA8, row-major
};

/// One 8-byte BC1 block to 4x4 RGBA8 (row-major, 64 bytes).
void DecodeBc1Block(const u8* block, u8 out[64]);

/// The whole picture, every `step`-th pixel averaged over step x step (step 1 = full size, 2 = half).
std::optional<Image> DecodeMapTexture(std::span<const u8> uexp, const TexPin& pin, u32 step = 1,
                                      std::string* why = nullptr);

/// The step a map picture is shown at: whole up to 1100 px a side (the widget is 1080), else half (the largest is 2100).
constexpr u32 MapStep(const TexPin& pin) {
    return pin.width > 1100 || pin.height > 1100 ? 2 : 1;
}

} // namespace dq11
