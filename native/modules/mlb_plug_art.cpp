// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_plug_art.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace MlbPlugArt {
namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;

// the game's Set Plugs colours: the list frame's white rim, outline (dark red at the top left, teal at the bottom right)
// and band (deep orange at the left, yellow at the right), the cream page; a row's edge (dark brown, violet), shadow and
// the picked row's yellow with its light rim
constexpr Rgba White{0xFF, 0xFF, 0xFF}, OutlineRed{0x55, 0x03, 0x00}, OutlineTeal{0x1E, 0x54, 0x60}, BandLeft{0xEA, 0x6B, 0x20},
               BandRight{0xFE, 0xD3, 0x53}, Page{0xFB, 0xFA, 0xC9}, RowDark{0x36, 0x09, 0x05}, RowViolet{0x68, 0x5E, 0xE8},
               RowShadow{0x6F, 0x4C, 0x3D}, PickedFill{0xFC, 0xDA, 0x49}, PickedRim{0xFF, 0xFF, 0x7E}, LitRing{0xFF, 0xF0, 0x3C},
               ArmedRing{0xF0, 0x28, 0x1E}, GhostFill{0x9C, 0x74, 0x24}, BoltEdge{0xFF, 0x5A, 0x1E}, BoltFill{0xFF, 0xE3, 0x4A},
               PillFill{0x3E, 0x08, 0x04};

u8* At(Image& img, u32 x, u32 y) {
    return &img.rgba[(static_cast<std::size_t>(y) * img.w + x) * 4];
}
const u8* At(const Image& img, u32 x, u32 y) {
    return &img.rgba[(static_cast<std::size_t>(y) * img.w + x) * 4];
}

float Mix(float a, float b, float t) {
    return a + (b - a) * t;
}
Rgba Mix(Rgba a, Rgba b, float t) {
    return {static_cast<u8>(std::lround(Mix(a.r, b.r, t))), static_cast<u8>(std::lround(Mix(a.g, b.g, t))),
            static_cast<u8>(std::lround(Mix(a.b, b.b, t))), static_cast<u8>(std::lround(Mix(a.a, b.a, t)))};
}
float Smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// how much of a pixel a rectangle with round corners covers (anti-aliased by distance)
float Cover(float x, float y, float x0, float y0, float x1, float y1, float r) {
    const float cx = std::clamp(x, x0 + r, x1 - r), cy = std::clamp(y, y0 + r, y1 - r);
    const float d = std::hypot(x - cx, y - cy);
    const bool inside_box = x >= x0 && x <= x1 && y >= y0 && y <= y1;
    if (d <= 0 && inside_box)
        return std::clamp(std::min({x - x0, x1 - x, y - y0, y1 - y}) + 0.5f, 0.0f, 1.0f);
    return std::clamp(r - d + 0.5f, 0.0f, 1.0f);
}

// a round-cornered rectangle laid over `img`, each pixel's colour from `colour(x, y)`
template <class F>
void Fill(Image& img, float x0, float y0, float x1, float y1, float r, F&& colour) {
    for (u32 y = static_cast<u32>(std::max(0.0f, std::floor(y0))); y < std::min<u32>(img.h, static_cast<u32>(std::ceil(y1))); ++y)
        for (u32 x = static_cast<u32>(std::max(0.0f, std::floor(x0))); x < std::min<u32>(img.w, static_cast<u32>(std::ceil(x1))); ++x) {
            const float a = Cover(x + 0.5f, y + 0.5f, x0, y0, x1, y1, r);
            if (a <= 0)
                continue;
            const Rgba c = colour(x + 0.5f, y + 0.5f);
            u8* p = At(img, x, y);
            const float ca = a * c.a / 255.0f, keep = 1 - ca, da = p[3] / 255.0f, oa = ca + da * keep;
            if (oa <= 0)
                continue;
            p[0] = static_cast<u8>(std::lround((c.r * ca + p[0] * da * keep) / oa));
            p[1] = static_cast<u8>(std::lround((c.g * ca + p[1] * da * keep) / oa));
            p[2] = static_cast<u8>(std::lround((c.b * ca + p[2] * da * keep) / oa));
            p[3] = static_cast<u8>(std::lround(oa * 255));
        }
}

// turned a quarter clockwise (what pointed up points right)
Image Turn(const Image& src) {
    Image out = MlbArt::Blank(src.h, src.w);
    for (u32 y = 0; y < src.h; ++y)
        for (u32 x = 0; x < src.w; ++x)
            std::copy_n(At(src, x, y), 4, At(out, src.h - 1 - y, x));
    return out;
}

Image Scaled(const Image& img, float k) {
    return MlbArt::Scale(img, std::max(1u, static_cast<u32>(std::lround(img.w * k))), std::max(1u, static_cast<u32>(std::lround(img.h * k))));
}

// greyed as the game greys what cannot be used: no colour, lighter, see-through
Image Faded(Image img) {
    for (std::size_t i = 0; i < img.rgba.size(); i += 4) {
        u8* p = &img.rgba[i];
        const float l = 0.3f * p[0] + 0.59f * p[1] + 0.11f * p[2];
        const auto v = static_cast<u8>(std::min(255.0f, l * 0.75f + 60));
        p[0] = p[1] = p[2] = v, p[3] = static_cast<u8>(p[3] * 0.6f);
    }
    return img;
}

// the plug sheet's cells (UiTX_Plug_PlugIcon: body, masks, shadow; 160 x 200 each), its body's ink and the arch's middle
constexpr u32 SheetCell = 160, SheetH = 200;
constexpr float BodyLeft = 18, BodyRight = 142, BodyBottom = 180, ArchX = 79.5f, ArchY = 116, IconPx = 64;

// one channel of the mask cell as an alpha picture in `colour` (0 R, 1 G, 2 B), minus another (-1 none)
Image Channel(const Image& sheet, int ch, int minus, Rgba colour) {
    Image out = MlbArt::Blank(SheetCell, SheetH);
    for (u32 y = 0; y < SheetH && y < sheet.h; ++y)
        for (u32 x = 0; x < SheetCell; ++x) {
            const u8* s = At(sheet, SheetCell + x, y);
            const int a = std::max(0, s[ch] - (minus >= 0 ? s[minus] : 0));
            u8* p = At(out, x, y);
            p[0] = colour.r, p[1] = colour.g, p[2] = colour.b, p[3] = static_cast<u8>(a * colour.a / 255);
        }
    return out;
}

} // namespace

Image Box() {
    constexpr float Rim = 3, Outline = 5, Band = 11, Corner = 24;
    const float w = BoxW, h = BoxH;
    Image out = MlbArt::Blank(BoxW, BoxH);
    Fill(out, 0, 0, w, h, Corner, [](float, float) { return White; });
    // the outline: dark red at the top and left, teal at the bottom and right, turning at the other two corners
    Fill(out, Rim, Rim, w - Rim, h - Rim, Corner - Rim, [&](float x, float y) { return Mix(OutlineRed, OutlineTeal, Smooth(-0.12f, 0.12f, x / w + y / h - 1)); });
    const float b0 = Rim + Outline;
    Fill(out, b0, b0, w - b0, h - b0, Corner - b0, [&](float x, float) { return Mix(BandLeft, BandRight, x / w); });
    // a light line inside the band, then the page
    const float p0 = b0 + Band;
    Fill(out, p0 - 1.5f, p0 - 1.5f, w - p0 + 1.5f, h - p0 + 1.5f, 12, [&](float x, float) { return Mix(Mix(BandLeft, BandRight, x / w), White, 0.45f); });
    Fill(out, p0, p0, w - p0, h - p0, 11, [](float, float) { return Page; });
    return out;
}

Image Cell(const Image& icon, const Image& name, Look look) {
    constexpr float R = 16, Edge = 3;
    const float w = CellW, h = CellH - static_cast<float>(CellShadow);
    Image out = MlbArt::Blank(CellW, CellH);
    // the brown shadow under it, then its edge (dark at the top left, violet at the bottom right) and its inside
    Fill(out, 0, CellShadow, w, h + CellShadow, R, [](float, float) { return RowShadow; });
    Fill(out, 0, 0, w, h, R, [&](float x, float y) { return Mix(RowDark, RowViolet, Smooth(-0.25f, 0.35f, x / w + y / h - 1)); });
    if (look == Look::Picked) {
        Fill(out, Edge, Edge, w - Edge, h - Edge, R - Edge, [](float, float) { return PickedRim; });
        Fill(out, Edge + 2.5f, Edge + 2.5f, w - Edge - 2.5f, h - Edge - 2.5f, R - Edge - 2.5f, [](float, float) { return PickedFill; });
    } else
        Fill(out, Edge, Edge, w - Edge, h - Edge, R - Edge, [](float, float) { return Page; });
    const float k = CellIconPx / std::max(icon.w, icon.h);
    const Image pic = Scaled(icon, k);
    MlbArt::Blit(out, look == Look::Off ? Faded(pic) : pic, static_cast<int>(std::lround(CellIconX + (CellIconPx - pic.w) / 2)),
                 static_cast<int>(std::lround(CellIconY + (CellIconPx - pic.h) / 2)));
    const Image line = name.w > CellW - 10 ? MlbArt::Scale(name, CellW - 10, name.h) : name;
    MlbArt::Blit(out, look == Look::Off ? Faded(line) : line, static_cast<int>(std::lround((w - line.w) / 2)),
                 static_cast<int>(std::lround(h - CellNameFoot - line.h)));
    if (look == Look::Off)
        Fill(out, 0, 0, w, h, R, [](float, float) { return Rgba{0xFB, 0xFA, 0xC9, 0x50}; });
    return out;
}

// each block's front face across the strip sheet (where the next block meets it) and its socket's middle; the strip's
// ink from the sockets' top to the front's foot
constexpr int Front[5][2]{{14, 192}, {261, 437}, {514, 687}, {763, 939}, {1008, 1186}};
constexpr float SocketMid[5]{121.5f, 359.5f, 600, 839.5f, 1077.5f};
constexpr int Top = 12, Foot = 165;

int FirstBlock(int n) {
    return (5 - std::clamp(n, 1, 5)) / 2;
}

// the outlets' blocks as the game lays them: whole, their front faces side by side (each block's own perspective then
// joins its top face to its neighbour's); a block's place along the strip and the strip's length, in sheet pixels
float BlockAt(int n, int k) {
    float x = 0;
    for (int j = 0; j < k; ++j)
        x += static_cast<float>(Front[FirstBlock(n) + j][1] - Front[FirstBlock(n) + j][0]);
    return x;
}

float OutletMid(int n, int k) {
    n = std::clamp(n, 1, 5), k = std::clamp(k, 0, n - 1);
    const int b = FirstBlock(n) + k;
    // the blocks scaled together to n * OutletPitch
    const float scale = n * OutletPitch / BlockAt(n, n);
    return (BlockAt(n, k) + SocketMid[b] - static_cast<float>(Front[b][0])) * scale;
}

Image Strip(const Image& blocks, int n) {
    n = std::clamp(n, 1, 5);
    const int first = FirstBlock(n);
    // the outer blocks first: an inner one covers the side face its neighbour shows towards the middle (the sheet's blocks
    // are seen from above the middle one)
    std::vector<int> order(static_cast<std::size_t>(n));
    for (int k = 0; k < n; ++k)
        order[static_cast<std::size_t>(k)] = k;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return std::abs(first + a - 2) > std::abs(first + b - 2); });
    Image flat = MlbArt::Blank(static_cast<u32>(std::lround(BlockAt(n, n))), static_cast<u32>(Foot - Top));
    for (const int k : order) {
        const int b = first + k;
        MlbArt::Blit(flat, MlbArt::Crop(blocks, 240 * b, Top, 240, Foot - Top), static_cast<int>(std::lround(BlockAt(n, k))) - (Front[b][0] - 240 * b), 0);
    }
    // turned, the sockets face right
    return MlbArt::Scale(Turn(flat), StripW, static_cast<u32>(std::lround(OutletPitch * n)));
}

Image Plug(const Image& sheet, const Image& icon, PlugLook look) {
    // the body (or the ghost's hatched shape) with its ring, upright at the sheet's size; turned and scaled at the end
    Image up = MlbArt::Blank(SheetCell, SheetH);
    if (look == PlugLook::Lit || look == PlugLook::Armed || look == PlugLook::Ghost)
        MlbArt::Blit(up, Channel(sheet, 0, -1, look == PlugLook::Armed ? ArmedRing : LitRing), 0, 0);
    if (look == PlugLook::Ghost) {
        // the game's see-through shape with darker stripes going down to the right
        Image shape = Channel(sheet, 1, -1, GhostFill);
        for (u32 y = 0; y < shape.h; ++y)
            for (u32 x = 0; x < shape.w; ++x) {
                u8* p = At(shape, x, y);
                const bool stripe = (x + y) % 26 < 13;
                p[3] = static_cast<u8>(p[3] * (stripe ? 0.62f : 0.48f));
            }
        // the ring stays only outside the shape
        for (u32 y = 0; y < up.h; ++y)
            for (u32 x = 0; x < up.w; ++x)
                if (At(sheet, SheetCell + x, y)[1] > 128)
                    At(up, x, y)[3] = 0;
        MlbArt::Blit(up, shape, 0, 0);
    } else {
        Image body = MlbArt::Crop(sheet, 0, 0, SheetCell, SheetH);
        if (look == PlugLook::Armed)
            // a red wash over the white body; the grey cap and the yellow arch keep their colours
            for (std::size_t i = 0; i < body.rgba.size(); i += 4) {
                u8* p = &body.rgba[i];
                const float white = Smooth(200, 235, static_cast<float>(std::min({p[0], p[1], p[2]})));
                p[1] = static_cast<u8>(p[1] * (1 - 0.58f * white)), p[2] = static_cast<u8>(p[2] * (1 - 0.6f * white));
            }
        MlbArt::Blit(up, body, 0, 0);
    }
    Image out = Turn(up);
    // the icon upright in the turned arch
    if (look != PlugLook::Ghost && icon.w && icon.h) {
        const Image pic = Scaled(icon, IconPx / std::max(icon.w, icon.h));
        const float cx = SheetH - 1 - ArchY, cy = ArchX;
        MlbArt::Blit(out, pic, static_cast<int>(std::lround(cx - pic.w / 2.0f)), static_cast<int>(std::lround(cy - pic.h / 2.0f)));
    }
    // to the page's scale: PlugW x PlugH with the base PlugBase px in
    const Image small = Scaled(out, PlugScale);
    Image fit = MlbArt::Blank(PlugW, PlugH);
    const float base = (SheetH - BodyBottom) * PlugScale;
    MlbArt::Blit(fit, small, static_cast<int>(std::lround(PlugBase - base)), static_cast<int>(std::lround((PlugH - small.h) / 2.0f)));
    return fit;
}

Image Prongs(const Image& pins, float out) {
    // the pins hang from the base's middle (UiTX_Plug_PlugIcon02: two bars from row 4 to their tips at row 67, 80 x 72);
    // turned they point left, their roots under the base past the picture's right edge
    constexpr float Tips = 72 - 1 - 67;
    const Image turned = Scaled(Turn(pins), PlugScale);
    Image fit = MlbArt::Blank(ProngsW, PlugH);
    MlbArt::Blit(fit, turned, static_cast<int>(std::lround(ProngsW - ProngsLen - Tips * PlugScale)), static_cast<int>(std::lround((PlugH - turned.h) / 2.0f)));
    // what is still in the socket (the tips' side) is hidden
    const float cut = ProngsW - std::clamp(out, 0.0f, ProngsLen);
    for (u32 y = 0; y < fit.h; ++y)
        for (u32 x = 0; x < fit.w; ++x)
            if (x + 0.5f < cut)
                At(fit, x, y)[3] = 0;
    return fit;
}

Image Flash(const Image& sheet) {
    Image up = Channel(sheet, 1, -1, White);
    const Image small = Scaled(Turn(up), PlugScale);
    Image fit = MlbArt::Blank(PlugW, PlugH);
    const float base = (SheetH - BodyBottom) * PlugScale;
    MlbArt::Blit(fit, small, static_cast<int>(std::lround(PlugBase - base)), static_cast<int>(std::lround((PlugH - small.h) / 2.0f)));
    return fit;
}

Image Burst(const Image& burst) {
    return Scaled(burst, 0.5f);
}

Image Bolt(const Image& bolt) {
    // R: the bolt with its edge, G: its inside
    Image out = MlbArt::Blank(bolt.w, bolt.h);
    for (u32 y = 0; y < bolt.h; ++y)
        for (u32 x = 0; x < bolt.w; ++x) {
            const u8* s = At(bolt, x, y);
            const Rgba c = Mix(BoltEdge, BoltFill, s[1] / 255.0f);
            u8* p = At(out, x, y);
            p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = s[0];
        }
    return Scaled(out, 0.42f);
}

Image Pill(const Image& text) {
    Image out = MlbArt::Blank(PillW, PillH);
    Fill(out, 0, 0, PillW, PillH, 6, [](float, float) { return PillFill; });
    const Image line = text.w > PillW - 16 ? MlbArt::Scale(text, PillW - 16, text.h) : text;
    MlbArt::Blit(out, line, static_cast<int>(PillW - line.w) / 2, static_cast<int>(PillH - line.h) / 2);
    return out;
}

} // namespace MlbPlugArt
