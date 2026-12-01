// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// A cooked UE 4.27 Texture2D (zen package + optional bulk data chunk) decoded to straight RGBA8.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace MlbUe {

struct Image {
    std::uint32_t w{}, h{};
    std::vector<std::uint8_t> rgba;
};

struct TextureInfo {
    std::string format; // "PF_BC7", ...
    std::uint32_t w{}, h{}, mips{};
};

std::optional<TextureInfo> InspectTexture(std::span<const std::uint8_t> package);
// The largest mip whose data is present, or the first one no wider than `max_w` when given.
std::optional<Image> DecodeTexture(std::span<const std::uint8_t> package, std::span<const std::uint8_t> bulk,
                                   std::uint32_t max_w = 0);
// Only a region of the largest mip (decodes just the blocks it covers).
std::optional<Image> DecodeTextureRegion(std::span<const std::uint8_t> package, std::span<const std::uint8_t> bulk,
                                         std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h);

} // namespace MlbUe
