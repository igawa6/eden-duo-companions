// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Xenoblade Chronicles 3 area map fog: a floor's explored-cells bitmap (xc3_layout.h GameFog) as a
// smoothed 0..255 field, applied to the map pictures so only explored ground shows, as on the
// game's area map.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "xc3_assets.h"

namespace xc3 {

/// Where a floor's bitmap is and the world box it covers.
struct FogGrid {
    std::string floor;
    std::uint64_t offset = 0; ///< from the game data block
    std::uint32_t w = 0, h = 0; ///< cells; w is a multiple of 8
    float x0 = 0, z0 = 0;      ///< world position of cell (0, 0)

    std::size_t bytes() const { return std::size_t(w) * h / 8; }
    bool operator==(const FogGrid&) const = default;
};

class Fog {
public:
    /// The bitmap of a floor; none for a floor the game keeps no fog for.
    static std::optional<FogGrid> Grid(const Floor& floor);
    /// The fog of a grid's bitmap; null when `bits` is not a whole bitmap.
    static std::shared_ptr<const Fog> Build(const FogGrid& grid, const std::vector<std::uint8_t>& bits);

    const std::string& floor() const { return grid_.floor; }
    /// 0 unexplored .. 255 explored, at a world point.
    std::uint32_t At(float x, float z) const;
    /// Whether any cell within `radius` world units of the point is explored.
    bool Near(float x, float z, float radius) const;
    /// A hash of the field over a world box: it changes when the box's look changes.
    std::uint64_t Hash(float x0, float z0, float x1, float z1) const;
    /// Scales `img`'s alpha by the field; the picture spans x0..x1 left to right and z0..z1 top
    /// to bottom.
    void Apply(Image& img, float x0, float z0, float x1, float z1) const;

private:
    float CellX(float x) const;
    float CellZ(float z) const;

    FogGrid grid_;
    std::vector<std::uint8_t> bits_; ///< one byte per cell, 0 or 1
    std::vector<std::uint8_t> soft_; ///< the bits blurred over a few cells, 0..255
};

} // namespace xc3
