// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "xc3_fog.h"

#include <algorithm>
#include <cmath>

#include "xc3_layout.h"

namespace xc3 {
namespace {
using namespace xc3::layout;

constexpr int W = int(FogRowCells), H = int(FogRows);
/// Box blur radius in cells, applied twice per axis: about a 30-unit soft edge.
constexpr int BlurRadius = 2;

/// One box blur pass along the rows or the columns of a W x H field.
void BoxPass(std::vector<std::uint16_t>& v, bool columns) {
    const int n = columns ? H : W, lines = columns ? W : H;
    const size_t step = columns ? size_t(W) : 1, line_step = columns ? 1 : size_t(W);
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

float CellX(float x) {
    return (x - FogOriginX) / FogCell - 0.5f;
}
float CellZ(float z) {
    return (z - FogOriginZ) / FogCell - 0.5f;
}
} // namespace

std::shared_ptr<const Fog> Fog::Build(const std::vector<std::uint8_t>& bits) {
    if (bits.size() != size_t(W) * H / 8)
        return nullptr;
    auto fog = std::make_shared<Fog>();
    fog->bits_.resize(size_t(W) * H);
    std::vector<std::uint16_t> field(fog->bits_.size());
    for (size_t i = 0; i < fog->bits_.size(); ++i) {
        fog->bits_[i] = (bits[i / 8] >> (i % 8)) & 1;
        field[i] = fog->bits_[i] ? 255 : 0;
    }
    for (int pass = 0; pass < 2; ++pass) {
        BoxPass(field, false);
        BoxPass(field, true);
    }
    fog->soft_.resize(field.size());
    for (size_t i = 0; i < field.size(); ++i) // ramp up the blurred edge's inner half
        fog->soft_[i] = std::uint8_t(std::min(255, field[i] * 2));
    return fog;
}

bool Fog::Covers(std::string_view region) {
    return region == FogRegion;
}

std::uint32_t Fog::At(float x, float z) const {
    const float fx = CellX(x), fz = CellZ(z);
    const int x0 = int(std::floor(fx)), z0 = int(std::floor(fz));
    const float tx = fx - float(x0), tz = fz - float(z0);
    const auto cell = [&](int cx, int cz) -> float {
        return cx >= 0 && cz >= 0 && cx < W && cz < H ? soft_[size_t(cz) * W + size_t(cx)] : 0;
    };
    const float top = cell(x0, z0) + (cell(x0 + 1, z0) - cell(x0, z0)) * tx;
    const float bottom = cell(x0, z0 + 1) + (cell(x0 + 1, z0 + 1) - cell(x0, z0 + 1)) * tx;
    return std::uint32_t(std::lround(top + (bottom - top) * tz));
}

bool Fog::Near(float x, float z, float radius) const {
    const int c0 = int(std::floor((x - radius - FogOriginX) / FogCell)),
              c1 = int(std::floor((x + radius - FogOriginX) / FogCell)),
              r0 = int(std::floor((z - radius - FogOriginZ) / FogCell)),
              r1 = int(std::floor((z + radius - FogOriginZ) / FogCell));
    for (int r = std::max(0, r0); r <= std::min(H - 1, r1); ++r)
        for (int c = std::max(0, c0); c <= std::min(W - 1, c1); ++c)
            if (bits_[size_t(r) * W + size_t(c)])
                return true;
    return false;
}

std::uint64_t Fog::Hash(float x0, float z0, float x1, float z1) const {
    const int c0 = std::max(0, int(std::floor(CellX(x0)))), c1 = std::min(W - 1, int(CellX(x1)) + 1),
              r0 = std::max(0, int(std::floor(CellZ(z0)))), r1 = std::min(H - 1, int(CellZ(z1)) + 1);
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (int r = r0; r <= r1; ++r)
        for (int c = c0; c <= c1; ++c) {
            h ^= soft_[size_t(r) * W + size_t(c)];
            h *= 0x100000001B3ull;
        }
    return h;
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
