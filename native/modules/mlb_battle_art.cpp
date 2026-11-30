// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_battle_art.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace MlbBattleArt {
namespace {

using MlbArt::Point;
constexpr float Pi = 3.14159265f;

std::vector<Point> Mirrored(std::vector<Point> p, float w, float h, bool fx, bool fy) {
    for (auto& q : p)
        q = {fx ? w - q.x : q.x, fy ? h - q.y : q.y};
    return p;
}

} // namespace

Image Logbook(std::uint32_t w, std::uint32_t h, Rgba top, Rgba bottom, float rows_top, float row_h) {
    MlbArt::Canvas c{w, h};
    const float W = static_cast<float>(w), H = static_cast<float>(h);
    c.Fill(MlbArt::RoundRect(10, 14, W, H, 28), {0, 0, 0, 0x50}, {0, 0, 0, 0x50});
    const auto cover = MlbArt::RoundRect(4, 4, W - 8, H - 8, 26);
    c.Fill(cover, top, bottom);
    c.Stroke(MlbArt::RoundRect(17, 17, W - 21, H - 21, 17), 3.5f, {0xFF, 0xE6, 0xB4, 0xC8}, true, 12);
    // the pages under the one in view, their edges a little to the right and below
    for (int k = 2; k >= 1; --k) {
        const float d = 5.0f * static_cast<float>(k);
        const auto sheet = MlbArt::RoundRect(36 + d, 32 + d, W - 36 + d, H - 36 + d, 10);
        c.Fill(sheet, {0xF2, 0xE2, 0xBC}, {0xE2, 0xCC, 0x9C});
        c.Stroke(sheet, 2, {0x8C, 0x64, 0x3C}, true);
    }
    const auto page = MlbArt::RoundRect(36, 32, W - 36, H - 36, 10);
    c.Fill(page, {0xFF, 0xFA, 0xEA}, {0xF5, 0xE6, 0xC0});
    c.Clip(page);
    for (float y = rows_top; y < H - 40; y += row_h) {
        const std::vector<Point> line{{36, y}, {W - 36, y}};
        c.Stroke(line, 2, {0x8E, 0xBC, 0xE4, 0x60});
    }
    // the gutter's shade along the spine
    for (int k = 0; k < 14; ++k) {
        const float x = 36.0f + static_cast<float>(k) * 2;
        const std::vector<Point> line{{x, 32}, {x, H - 36}};
        c.Stroke(line, 2.2f, {0x8C, 0x64, 0x3C, static_cast<std::uint8_t>(0x46 - k * 5)});
    }
    // the compass rose: eight points, faint
    const Point rose{W - 150, H - 150};
    std::vector<Point> star;
    for (int k = 0; k < 16; ++k) {
        const float a = Pi * static_cast<float>(k) / 8 - Pi / 2, r = k % 4 == 0 ? 104.0f : k % 2 == 0 ? 62.0f : 26.0f;
        star.push_back({rose.x + r * std::cos(a), rose.y + r * std::sin(a)});
    }
    c.Fill(star, {0x2E, 0x5A, 0x96, 0x1C}, {0x2E, 0x5A, 0x96, 0x1C});
    c.Stroke(MlbArt::Ellipse(rose, 72, 72), 3, {0x2E, 0x5A, 0x96, 0x1C}, true);
    c.Unclip();
    c.Stroke(page, 3, {0x8C, 0x64, 0x3C}, true);
    // the spine's straps across the cover's left edge
    for (const float y : {H * 0.3f, H * 0.7f}) {
        const auto strap = MlbArt::RoundRect(0, y - 15, 30, y + 15, 6);
        c.Fill(strap, {0x8A, 0x5A, 0x30}, {0x5E, 0x38, 0x1A});
        c.Stroke(strap, 3.5f, Outline, true);
        c.Fill(MlbArt::Ellipse({15, y}, 5, 5), {0xFF, 0xF0, 0xB8}, {0xC0, 0x88, 0x20});
    }
    c.Stroke(cover, 6, Outline, true);
    // brass corners with a rivet
    std::vector<Point> corner{{4, 74}, {4, 30}};
    for (const auto& p : MlbArt::Arc({30, 30}, 26, 180, 270, 12))
        corner.push_back(p);
    corner.insert(corner.end(), {{30, 4}, {74, 4}, {50, 26}, {26, 50}});
    for (int k = 0; k < 4; ++k) {
        const auto piece = Mirrored(corner, W - 4, H - 4, k & 1, k & 2);
        c.Fill(piece, {0xFF, 0xE6, 0x82}, {0xC8, 0x90, 0x20});
        c.Stroke(piece, 4, Outline, true);
        const Point rivet = Mirrored({{22, 22}}, W - 4, H - 4, k & 1, k & 2)[0];
        c.Fill(MlbArt::Ellipse(rivet, 6, 6), {0xFF, 0xF4, 0xC8}, {0xB0, 0x78, 0x18});
        c.Stroke(MlbArt::Ellipse(rivet, 6, 6), 2.5f, Outline, true);
    }
    return c.Finish();
}

Image Note() {
    constexpr std::uint32_t W = 186, H = 88;
    constexpr float FW = W, FH = H;
    MlbArt::Canvas c{W, H};
    c.Fill(MlbArt::RoundRect(9, 11, FW - 1, FH - 1, 4), {0, 0, 0, 0x38}, {0, 0, 0, 0x38});
    const std::vector<Point> paper{{3, 3}, {FW - 9, 3}, {FW - 9, FH - 30}, {FW - 31, FH - 8}, {3, FH - 8}};
    c.Fill(paper, {0xFF, 0xF6, 0x9A}, {0xFF, 0xE0, 0x4E});
    c.Stroke(paper, 2, {0xC0, 0x98, 0x24}, true);
    const std::vector<Point> fold{{FW - 9, FH - 30}, {FW - 31, FH - 30}, {FW - 31, FH - 8}};
    c.Fill(fold, {0xF2, 0xCE, 0x40}, {0xD8, 0xAE, 0x2C});
    c.Stroke(fold, 2, {0xC0, 0x98, 0x24}, true);
    // a strip of tape across its top
    const std::vector<Point> tape{{64, -2}, {122, -2}, {124, 16}, {62, 16}};
    c.Fill(tape, {0xFF, 0xFF, 0xFF, 0x90}, {0xF0, 0xF0, 0xF0, 0x90});
    return c.Finish();
}

Image Lifebuoy(int percent) {
    constexpr float R = 58, r = 35, S = 2 * R + 12;
    constexpr auto Size = static_cast<std::uint32_t>(S);
    MlbArt::Canvas c{Size, Size};
    const Point o{S / 2, S / 2};
    const auto ring = [&](float from, float to) {
        std::vector<Point> p = MlbArt::Arc(o, R, from, to, 48);
        const auto in = MlbArt::Arc(o, r, from, to, 48);
        p.insert(p.end(), in.rbegin(), in.rend());
        return p;
    };
    c.Fill(MlbArt::Ellipse({o.x + 3, o.y + 5}, R, R), {0, 0, 0, 0x40}, {0, 0, 0, 0x40});
    c.Fill(ring(0, 360), {0xFF, 0xFC, 0xF2}, {0xE6, 0xDC, 0xCC});
    if (percent > 0)
        c.Fill(ring(-90, -90 + 360.0f * static_cast<float>(std::min(percent, 100)) / 100), {0xFF, 0x5A, 0x48}, {0xD0, 0x26, 0x1C});
    c.Cut(MlbArt::Ellipse(o, r, r));
    for (int k = 0; k < 4; ++k) {
        const float a = Pi / 4 + Pi / 2 * static_cast<float>(k);
        const std::vector<Point> band{{o.x + (r - 4) * std::cos(a - 0.12f), o.y + (r - 4) * std::sin(a - 0.12f)},
                                      {o.x + (R + 5) * std::cos(a - 0.07f), o.y + (R + 5) * std::sin(a - 0.07f)},
                                      {o.x + (R + 5) * std::cos(a + 0.07f), o.y + (R + 5) * std::sin(a + 0.07f)},
                                      {o.x + (r - 4) * std::cos(a + 0.12f), o.y + (r - 4) * std::sin(a + 0.12f)}};
        c.Fill(band, {0xE8, 0xC8, 0x8C}, {0xB8, 0x8E, 0x50});
        c.Stroke(band, 2.5f, Outline, true);
    }
    c.Stroke(MlbArt::Ellipse(o, R, R), 4.5f, Outline, true);
    c.Stroke(MlbArt::Ellipse(o, r, r), 4.5f, Outline, true);
    return c.Finish();
}

Image Tinted(Image face, Rgba tint, float k) {
    const float colour[3]{static_cast<float>(tint.r), static_cast<float>(tint.g), static_cast<float>(tint.b)};
    for (std::size_t i = 0; i + 3 < face.rgba.size(); i += 4) {
        const float g = (face.rgba[i] * 0.30f + face.rgba[i + 1] * 0.59f + face.rgba[i + 2] * 0.11f) / 255;
        const float lift = 0.35f + 0.85f * g;
        for (std::size_t ch = 0; ch < 3; ++ch)
            face.rgba[i + ch] = static_cast<std::uint8_t>(std::min(255.0f, face.rgba[i + ch] * (1 - k) + std::min(255.0f, colour[ch] * lift) * k));
    }
    return face;
}

Image Grey(Image img, float dim) {
    for (std::size_t i = 0; i + 3 < img.rgba.size(); i += 4) {
        const auto g = static_cast<std::uint8_t>(std::min(255.0f, (img.rgba[i] * 0.30f + img.rgba[i + 1] * 0.59f + img.rgba[i + 2] * 0.11f) * dim));
        img.rgba[i] = img.rgba[i + 1] = img.rgba[i + 2] = g;
    }
    return img;
}

} // namespace MlbBattleArt
