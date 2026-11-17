// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Xenoblade Chronicles 3 area map fog: the explored-cells bitmap (xc3_layout.h GameFog) as a
// smoothed 0..255 field, applied to the map pictures so only explored ground shows, as on the
// game's area map.
#pragma once

#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#include "xc3_assets.h"

namespace xc3 {

class Fog {
public:
    /// The fog of Progress::fog(); null when `bits` is not a whole bitmap.
    static std::shared_ptr<const Fog> Build(const std::vector<std::uint8_t>& bits);
    /// Whether the region's maps are fogged (its bitmap is mapped).
    static bool Covers(std::string_view region);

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
    std::vector<std::uint8_t> bits_; ///< one byte per cell, 0 or 1
    std::vector<std::uint8_t> soft_; ///< the bits blurred over a few cells, 0..255
};

} // namespace xc3
