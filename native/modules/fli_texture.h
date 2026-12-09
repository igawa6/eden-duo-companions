// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// A cooked UE 4.27 Texture2D (zen package export, pixels inline or in a bulk chunk) decoded to straight RGBA8.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace FliTex {

struct Image {
    std::uint32_t w{}, h{};
    std::vector<std::uint8_t> rgba;
};

struct TextureInfo {
    std::string format; // "PF_BC7", "PF_DXT1", "PF_B8G8R8A8", ...
    std::uint32_t w{}, h{}, mips{};
};

std::optional<TextureInfo> InspectTexture(std::span<const std::uint8_t> package);

// Mip 0 decoded to RGBA8. When `max_side` is non-zero the result is at most that many pixels on its longer side:
// a smaller stored mip is used as is, otherwise mip 0 is box-filtered down by powers of two (alpha weighted).
// `bulk` is the package's BulkData chunk (may be empty when the pixels are inline).
std::optional<Image> DecodeTexture(std::span<const std::uint8_t> package, std::span<const std::uint8_t> bulk,
                                   std::uint32_t max_side = 0);

// Halves `img` (2x2 alpha-weighted box filter) until its longer side is at most `max_side`.
void Downscale(Image& img, std::uint32_t max_side);

} // namespace FliTex
