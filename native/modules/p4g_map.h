// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The dungeon floor picture for the companion's map page ("module:p4g:map/<n>"), drawn from a
// p4g::FloorMap. Only cells the game's minimap has revealed are drawn: floor, walls on closed
// sides, closed doors, and a faint stub on open sides that lead somewhere not yet seen. The
// leader's arrow and the icons are separate widgets placed through Place(), so moving things
// never redraw this picture. Adapted from p4g_map.h of github.com/igawa6/eden-duo-companions.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "p4g_art.h"
#include "p4g_reader.h"

namespace p4g_map {

constexpr int Size = 840;         // the picture is Size x Size canvas px
constexpr int W = p4g::FloorMap::W, H = p4g::FloorMap::H;
constexpr int Wall = 8;           // wall thickness, px

/// Cells are scaled to fit the floor's footprint (the bounding box of all its floor cells: the
/// floor's size, not which parts are revealed) into the picture, centred.
struct Frame {
    int cell{Size / 24}, ox{}, oy{}; // px per cell; picture px of cell (0, 0)
};
inline Frame Fit(const p4g::FloorMap& m) {
    int x0 = W, y0 = H, x1 = -1, y1 = -1;
    for (int i = 0; i < W * H; ++i)
        if (m.kind[i] == 1) {
            x0 = std::min(x0, i % W); x1 = std::max(x1, i % W);
            y0 = std::min(y0, i / W); y1 = std::max(y1, i / W);
        }
    Frame f;
    if (x1 < 0) return f;
    const int w = x1 - x0 + 1, h = y1 - y0 + 1;
    f.cell = std::min(Size / std::max(w, h), 140);
    f.ox = (Size - w * f.cell) / 2 - x0 * f.cell;
    f.oy = (Size - h * f.cell) / 2 - y0 * f.cell;
    return f;
}

/// True when the drawn picture would differ (everything but the leader's position).
inline bool SamePicture(const p4g::FloorMap& a, const p4g::FloorMap& b) {
    return a.kind == b.kind && a.sides == b.sides && a.seen == b.seen && a.doors == b.doors && a.stairs == b.stairs;
}

inline p4g_art::Image Render(const p4g::FloorMap& m) {
    p4g_art::Image img{Size, Size, std::vector<uint8_t>(size_t(Size) * Size * 4, 0)};
    const uint8_t floor[4]{255, 226, 64, 255}, wall[4]{58, 36, 8, 255}, stub[4]{255, 226, 64, 90}, door[4]{214, 72, 32, 255};
    auto rect = [&](int x0, int y0, int x1, int y1, const uint8_t* c) {
        for (int y = std::max(0, y0); y < std::min(Size, y1); ++y)
            for (int x = std::max(0, x0); x < std::min(Size, x1); ++x)
                std::copy(c, c + 4, &img.rgba[(size_t(y) * Size + x) * 4]);
    };
    const Frame f = Fit(m);
    const int Cell = f.cell;
    auto visible = [&](int i) { return m.kind[i] == 1 && m.seen[i]; };
    for (int i = 0; i < W * H; ++i)
        if (visible(i)) rect(f.ox + (i % W) * Cell, f.oy + (i / W) * Cell, f.ox + (i % W) * Cell + Cell, f.oy + (i / W) * Cell + Cell, floor);
    // Open sides into floor not yet seen: a stub a third of a cell deep, half a cell wide.
    const int depth = Cell / 3, half = Cell / 4;
    for (int i = 0; i < W * H; ++i) {
        if (!visible(i)) continue;
        const int cx = i % W, cy = i / W;
        const int x0 = f.ox + cx * Cell, y0 = f.oy + cy * Cell, mx = x0 + Cell / 2, my = y0 + Cell / 2;
        auto unexplored = [&](int nx, int ny) {
            return nx >= 0 && nx < W && ny >= 0 && ny < H && m.kind[size_t(ny * W + nx)] == 1 && !m.seen[size_t(ny * W + nx)];
        };
        if ((m.sides[i] & 1) && unexplored(cx, cy - 1)) rect(mx - half, y0 - depth, mx + half, y0, stub);
        if ((m.sides[i] & 2) && unexplored(cx - 1, cy)) rect(x0 - depth, my - half, x0, my + half, stub);
        if ((m.sides[i] & 4) && unexplored(cx, cy + 1)) rect(mx - half, y0 + Cell, mx + half, y0 + Cell + depth, stub);
        if ((m.sides[i] & 8) && unexplored(cx + 1, cy)) rect(x0 + Cell, my - half, x0 + Cell + depth, my + half, stub);
    }
    for (int i = 0; i < W * H; ++i) {
        if (!visible(i)) continue;
        const int x0 = f.ox + (i % W) * Cell, y0 = f.oy + (i / W) * Cell, x1 = x0 + Cell, y1 = y0 + Cell;
        if (!(m.sides[i] & 1)) rect(x0 - Wall / 2, y0 - Wall / 2, x1 + Wall / 2 + 1, y0 + Wall / 2 + 1, wall);
        if (!(m.sides[i] & 2)) rect(x0 - Wall / 2, y0 - Wall / 2, x0 + Wall / 2 + 1, y1 + Wall / 2 + 1, wall);
        if (!(m.sides[i] & 4)) rect(x0 - Wall / 2, y1 - Wall / 2, x1 + Wall / 2 + 1, y1 + Wall / 2 + 1, wall);
        if (!(m.sides[i] & 8)) rect(x1 - Wall / 2, y0 - Wall / 2, x1 + Wall / 2 + 1, y1 + Wall / 2 + 1, wall);
    }
    // Stairs: three steps across the cell; the way on is on a dark plate.
    for (int i = 0; i < W * H; ++i) {
        if (!visible(i) || !m.stairs[size_t(i)]) continue;
        const int x0 = f.ox + (i % W) * Cell, y0 = f.oy + (i / W) * Cell, bar = std::max(2, Cell / 12);
        const bool on = m.stairs[size_t(i)] == 2; const int in = Cell / 8;
        if (on) rect(x0 + in, y0 + in, x0 + Cell - in, y0 + Cell - in, wall);
        for (int k = 1; k <= 3; ++k) rect(x0 + Cell / 4, y0 + Cell * k / 4 - bar / 2, x0 + Cell - Cell / 4, y0 + Cell * k / 4 - bar / 2 + bar, on ? floor : wall);
    }
    // Doors the leader has not opened, drawn across the passage.
    for (int i = 0; i < W * H; ++i) {
        const int closed = m.doors[size_t(i)];
        if (!visible(i) || !closed) continue;
        const int x0 = f.ox + (i % W) * Cell, y0 = f.oy + (i / W) * Cell, x1 = x0 + Cell, y1 = y0 + Cell, in = Cell / 5;
        if (closed & 1) rect(x0 + in, y0 - Wall / 2, x1 - in, y0 + Wall / 2 + 1, door);
        if (closed & 2) rect(x0 - Wall / 2, y0 + in, x0 + Wall / 2 + 1, y1 - in, door);
        if (closed & 4) rect(x0 + in, y1 - Wall / 2, x1 - in, y1 + Wall / 2 + 1, door);
        if (closed & 8) rect(x1 - Wall / 2, y0 + in, x1 + Wall / 2 + 1, y1 - in, door);
    }
    return img;
}

/// A world position as an offset in canvas px from the picture's top-left.
struct Point { int x{}, y{}; };
inline Point Place(const p4g::FloorMap& m, float x, float z) {
    const Frame f = Fit(m);
    return {f.ox + int(std::lround((x + 600.0f) / 1200.0f * f.cell)), f.oy + int(std::lround((z + 600.0f) / 1200.0f * f.cell))};
}
/// The centre of a cell, as Place().
inline Point Centre(const p4g::FloorMap& m, int cx, int cy) {
    const Frame f = Fit(m);
    return {f.ox + cx * f.cell + f.cell / 2, f.oy + cy * f.cell + f.cell / 2};
}

/// The leader's arrow: Place() of the leader, and heading in degrees clockwise from up (north,
/// -z), as the image widget's rotate_bind expects.
struct Marker { int x{}, y{}, degrees{}; };
inline Marker Leader(const p4g::FloorMap& m) {
    const Point p = Place(m, m.x, m.z);
    Marker k;
    k.x = p.x; k.y = p.y;
    const double deg = std::atan2(double(m.forward_x), double(-m.forward_z)) * 180.0 / 3.14159265358979323846;
    k.degrees = int(std::lround(deg < 0 ? deg + 360 : deg)) % 360;
    return k;
}

} // namespace p4g_map
