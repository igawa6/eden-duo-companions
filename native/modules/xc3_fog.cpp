// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "xc3_fog.h"

#include <algorithm>
#include <charconv>
#include <cmath>

#include "xc3_layout.h"

namespace xc3 {
namespace {
using namespace xc3::layout;

/// Box blur radius in cells, applied twice per axis: about a 30-unit soft edge.
constexpr int BlurRadius = 2;

/// One box blur pass along the rows or the columns of a w x h field.
void BoxPass(std::vector<std::uint16_t>& v, int w, int h, bool columns) {
    const int n = columns ? h : w, lines = columns ? w : h;
    const size_t step = columns ? size_t(w) : 1, line_step = columns ? 1 : size_t(w);
    std::vector<std::uint16_t> line(static_cast<size_t>(n));
    for (int l = 0; l < lines; ++l) {
        std::uint16_t* p = v.data() + size_t(l) * line_step;
        for (int i = 0; i < n; ++i)
            line[size_t(i)] = p[size_t(i) * step];
        int sum = 0;
        for (int i = -BlurRadius; i <= BlurRadius; ++i)
            sum += i >= 0 && i < n ? line[size_t(i)] : 0;
        for (int i = 0; i < n; ++i) {
            p[size_t(i) * step] = std::uint16_t(sum / (2 * BlurRadius + 1));
            const int out = i - BlurRadius, in = i + BlurRadius + 1;
            sum += (in < n ? line[size_t(in)] : 0) - (out >= 0 ? line[size_t(out)] : 0);
        }
    }
}
} // namespace

std::optional<FogGrid> Fog::Grid(const Floor& floor) {
    const auto layers = std::find_if(std::begin(FogRegions), std::end(FogRegions),
                                     [&](const FogLayers& l) { return floor.region == l.region; });
    // "<region>_NN": the floor's bitmap is the region's NN-th.
    const std::string& name = floor.name;
    std::uint32_t number = 0;
    if (layers == std::end(FogRegions) || name.size() != floor.region.size() + 3 ||
        name[floor.region.size()] != '_' ||
        std::from_chars(name.data() + name.size() - 2, name.data() + name.size(), number).ec !=
            std::errc{} ||
        number < 1 || number > std::size(layers->sizes) || !layers->sizes[number - 1])
        return std::nullopt;
    FogGrid g{name, GameFog + layers->base, 0, 0, floor.min_x, floor.min_z};
    for (std::uint32_t i = 0; i + 1 < number; ++i)
        g.offset += layers->sizes[i];
    const float w = std::ceil((floor.box_max_x - floor.min_x) / FogCell),
                h = std::ceil((floor.box_max_z - floor.min_z) / FogCell);
    if (!(w >= 1 && h >= 1))
        return std::nullopt;
    g.w = (std::uint32_t(w) + 7) / 8 * 8;
    g.h = std::uint32_t(h);
    if (g.bytes() > layers->sizes[number - 1])
        return std::nullopt;
    return g;
}

std::shared_ptr<const Fog> Fog::Build(const FogGrid& grid, const std::vector<std::uint8_t>& bits) {
    if (!grid.w || bits.size() != grid.bytes())
        return nullptr;
    const int w = int(grid.w), h = int(grid.h);
    auto fog = std::make_shared<Fog>();
    fog->grid_ = grid;
    fog->bits_.resize(size_t(w) * h);
    std::vector<std::uint16_t> field(fog->bits_.size());
    for (size_t i = 0; i < fog->bits_.size(); ++i) {
        fog->bits_[i] = (bits[i / 8] >> (i % 8)) & 1;
        field[i] = fog->bits_[i] ? 255 : 0;
    }
    for (int pass = 0; pass < 2; ++pass) {
        BoxPass(field, w, h, false);
        BoxPass(field, w, h, true);
    }
    fog->soft_.resize(field.size());
    for (size_t i = 0; i < field.size(); ++i) // ramp up the blurred edge's inner half
        fog->soft_[i] = std::uint8_t(std::min(255, field[i] * 2));
    return fog;
}

float Fog::CellX(float x) const {
    return (x - grid_.x0) / FogCell - 0.5f;
}
float Fog::CellZ(float z) const {
    return (z - grid_.z0) / FogCell - 0.5f;
}

std::uint32_t Fog::At(float x, float z) const {
    const int w = int(grid_.w), h = int(grid_.h);
    const float fx = CellX(x), fz = CellZ(z);
    const int x0 = int(std::floor(fx)), z0 = int(std::floor(fz));
    const float tx = fx - float(x0), tz = fz - float(z0);
    const auto cell = [&](int cx, int cz) -> float {
        return cx >= 0 && cz >= 0 && cx < w && cz < h ? soft_[size_t(cz) * w + size_t(cx)] : 0;
    };
    const float top = cell(x0, z0) + (cell(x0 + 1, z0) - cell(x0, z0)) * tx;
    const float bottom = cell(x0, z0 + 1) + (cell(x0 + 1, z0 + 1) - cell(x0, z0 + 1)) * tx;
    return std::uint32_t(std::lround(top + (bottom - top) * tz));
}

bool Fog::Near(float x, float z, float radius) const {
    const int w = int(grid_.w), h = int(grid_.h);
    const int c0 = int(std::floor((x - radius - grid_.x0) / FogCell)),
              c1 = int(std::floor((x + radius - grid_.x0) / FogCell)),
              r0 = int(std::floor((z - radius - grid_.z0) / FogCell)),
              r1 = int(std::floor((z + radius - grid_.z0) / FogCell));
    for (int r = std::max(0, r0); r <= std::min(h - 1, r1); ++r)
        for (int c = std::max(0, c0); c <= std::min(w - 1, c1); ++c)
            if (bits_[size_t(r) * w + size_t(c)])
                return true;
    return false;
}

std::uint64_t Fog::Hash(float x0, float z0, float x1, float z1) const {
    const int w = int(grid_.w), h = int(grid_.h);
    const int c0 = std::max(0, int(std::floor(CellX(x0)))), c1 = std::min(w - 1, int(CellX(x1)) + 1),
              r0 = std::max(0, int(std::floor(CellZ(z0)))), r1 = std::min(h - 1, int(CellZ(z1)) + 1);
    std::uint64_t hash = 0xCBF29CE484222325ull;
    for (int r = r0; r <= r1; ++r)
        for (int c = c0; c <= c1; ++c) {
            hash ^= soft_[size_t(r) * w + size_t(c)];
            hash *= 0x100000001B3ull;
        }
    return hash;
}

void Fog::Apply(Image& img, float x0, float z0, float x1, float z1) const {
    if (!img.w || !img.h)
        return;
    const float sx = (x1 - x0) / float(img.w), sz = (z1 - z0) / float(img.h);
    for (std::uint32_t y = 0; y < img.h; ++y) {
        const float z = z0 + (float(y) + 0.5f) * sz;
        std::uint8_t* row = &img.rgba[size_t(y) * img.w * 4];
        for (std::uint32_t x = 0; x < img.w; ++x) {
            std::uint8_t& a = row[size_t(x) * 4 + 3];
            if (!a)
                continue;
            a = std::uint8_t(a * At(x0 + (float(x) + 0.5f) * sx, z) / 255);
        }
    }
}

} // namespace xc3
