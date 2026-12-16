// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_item_art.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace MlbItemArt {
namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using MlbArt::FillRound;

// the game's menu colours: the dark edge round everything, the box's orange frame and cream page, the tabs, the cells,
// the brothers' frames and insides, the gauges
constexpr Rgba Edge{0x55, 0x03, 0x00}, FrameTop{0xF4, 0x9A, 0x3C}, FrameBottom{0xE5, 0x64, 0x1A}, Page{0xFB, 0xFA, 0xC9},
               PickedTop{0xF8, 0xA8, 0x4C}, IdleTop{0xE3, 0xDD, 0xA2}, IdleBottom{0xCC, 0xC6, 0x89}, IdleEdge{0x38, 0x08, 0x06};

struct CellColours {
    Rgba edge, top, bottom;
    float border;
};
constexpr CellColours CellNormal{{0xB0, 0x78, 0x48}, {0xFF, 0xFC, 0xEA}, {0xFB, 0xF1, 0xC6}, 2.5f};
constexpr CellColours CellPicked{Edge, {0xFF, 0xE6, 0x80}, {0xF7, 0xC2, 0x3A}, 3.5f};
constexpr CellColours CellOff{{0x8A, 0x84, 0x66}, {0xC9, 0xC4, 0xA4}, {0xB8, 0xB2, 0x91}, 2.5f};

struct BroColours {
    Rgba frame_top, frame_bottom, inner_top, inner_bottom, stats, dots, rim;
};
constexpr BroColours MarioColours{{0xF0, 0x4A, 0x63}, {0xEB, 0x30, 0x4E}, {0xFF, 0xE3, 0xD2}, {0xFF, 0xC6, 0xA9}, {0xFF, 0xCF, 0xB6},
                                  {0xE0, 0x86, 0x70}, {0x55, 0x03, 0x00}};
constexpr BroColours LuigiColours{{0x15, 0xA8, 0x72}, {0x01, 0x90, 0x64}, {0xF0, 0xF3, 0xBE}, {0xDC, 0xE0, 0x81}, {0xE3, 0xE6, 0x96},
                                  {0x9C, 0xAA, 0x48}, {0x00, 0x3A, 0x22}};

u8* At(Image& img, u32 x, u32 y) {
    return &img.rgba[(static_cast<std::size_t>(y) * img.w + x) * 4];
}

// `img`'s alpha cut to a rectangle with round corners of radius r covering it
void RoundMask(Image& img, float r) {
    const float hx = img.w / 2.0f - r, hy = img.h / 2.0f - r;
    for (u32 y = 0; y < img.h; ++y)
        for (u32 x = 0; x < img.w; ++x) {
            const float dx = std::max(std::fabs(x + 0.5f - img.w / 2.0f) - hx, 0.0f), dy = std::max(std::fabs(y + 0.5f - img.h / 2.0f) - hy, 0.0f);
            const float cover = std::clamp(r + 0.5f - std::hypot(dx, dy), 0.0f, 1.0f);
            u8* p = At(img, x, y);
            p[3] = static_cast<u8>(p[3] * cover + 0.5f);
        }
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

Image Fit(const Image& img, float w, float h) {
    if (!img.w || !img.h)
        return img;
    const float k = std::min(w / img.w, h / img.h);
    return MlbArt::Scale(img, std::max(1u, static_cast<u32>(std::lround(img.w * k))), std::max(1u, static_cast<u32>(std::lround(img.h * k))));
}

void Centred(Image& dst, const Image& src, float cx, float cy) {
    MlbArt::Blit(dst, src, static_cast<int>(std::lround(cx - src.w / 2.0f)), static_cast<int>(std::lround(cy - src.h / 2.0f)));
}

// a category tab, its body reaching down to `bottom` (hidden by the box below it, or joined to its frame)
Image Tab(bool picked, float bottom) {
    const float h = bottom;
    Image tab = MlbArt::Blank(TabW, static_cast<u32>(std::ceil(h)));
    FillRound(tab, 0, 0, TabW, h + 24, 22, picked ? Edge : IdleEdge, picked ? Edge : IdleEdge);
    FillRound(tab, 3, 3, TabW - 3.0f, h + 24, 19, picked ? PickedTop : IdleTop, picked ? FrameTop : IdleBottom);
    if (!picked)
        // the game's faint diagonal stripes on the idle tabs
        for (u32 y = 3; y < tab.h; ++y)
            for (u32 x = 3; x + 3 < tab.w; ++x)
                if ((x + y) % 14 < 5) {
                    u8* p = At(tab, x, y);
                    if (p[3] == 255 && p[0] > 0x90)
                        p[0] = static_cast<u8>(p[0] * 0.95f), p[1] = static_cast<u8>(p[1] * 0.95f), p[2] = static_cast<u8>(p[2] * 0.95f);
                }
    return tab;
}

} // namespace

Image Box(const Image (&icons)[4], int picked) {
    // the idle tabs' top below the picked one's; the frame's corner; the round where the picked tab meets the frame's top
    constexpr float IdleTopY = 12, Corner = 26, Fillet = 12, Line = 3;
    Image out = MlbArt::Blank(BoxW, BoxH);
    const auto tab_x = [](int k) { return static_cast<float>(TabX + TabStep * static_cast<u32>(k)); };
    for (int k = 0; k < 4; ++k)
        if (k != picked) {
            MlbArt::Blit(out, Tab(false, BodyY + 20 - IdleTopY), static_cast<int>(tab_x(k)), static_cast<int>(IdleTopY));
            Centred(out, Fit(icons[k], 48, 48), tab_x(k) + TabW / 2.0f, (IdleTopY + BodyY) / 2 + 3);
        }
    const bool has = picked >= 0 && picked < 4;
    const float x0 = has ? tab_x(picked) : 0, x1 = x0 + TabW;
    // one dark outline round the frame and the picked tab, then their orange inside it
    FillRound(out, 0, BodyY, BoxW, BoxH, Corner, Edge, Edge);
    if (has)
        FillRound(out, x0, 0, x1, BodyY + 30.0f, 22, Edge, Edge);
    FillRound(out, Line, BodyY + Line, BoxW - Line, BoxH - Line, Corner - Line, FrameTop, FrameBottom);
    if (has) {
        FillRound(out, x0 + Line, Line, x1 - Line, BodyY + 30.0f, 22 - Line, FrameTop, FrameTop);
        // a round inner corner where a tab side meets the frame's straight top (none on the frame's own round corner)
        const u8 dark[4]{Edge.r, Edge.g, Edge.b, 255}, orange[4]{FrameTop.r, FrameTop.g, FrameTop.b, 255};
        for (const float side : {-1.0f, 1.0f}) {
            const float corner = side < 0 ? x0 : x1, cx = corner + side * Fillet, cy = BodyY - Fillet;
            if (cx < Corner || cx > BoxW - Corner)
                continue;
            const float left = side < 0 ? cx : corner - Line, right = side < 0 ? corner + Line : cx;
            for (int y = static_cast<int>(cy); y < static_cast<int>(BodyY + Line); ++y)
                for (int x = static_cast<int>(left); x < static_cast<int>(right); ++x) {
                    const float d = std::hypot(x + 0.5f - cx, y + 0.5f - cy);
                    const float edge = std::clamp(d - Fillet + 0.5f, 0.0f, 1.0f), fill = std::clamp(d - Fillet - Line + 0.5f, 0.0f, 1.0f);
                    if (edge <= 0)
                        continue;
                    u8* p = At(out, static_cast<u32>(x), static_cast<u32>(y));
                    for (int ch = 0; ch < 4; ++ch) {
                        const float over = dark[ch] + (orange[ch] - dark[ch]) * fill;
                        p[ch] = static_cast<u8>(p[ch] + (over - p[ch]) * edge + 0.5f);
                    }
                }
        }
        Centred(out, Fit(icons[picked], 54, 54), x0 + TabW / 2.0f, BodyY / 2.0f + 4);
    }
    // the cream page over the frame's inside (and the picked tab's foot)
    FillRound(out, Frame, BodyY + static_cast<float>(Frame), BoxW - static_cast<float>(Frame), BoxH - static_cast<float>(Frame), 14, Page, Page);
    return out;
}

Image Cell(const Image& icon, const Image& name, Look look, u32 w, u32 h) {
    constexpr float R = 14, IconPx = 68, IconTop = 8, NameFoot = 8;
    const CellColours& c = look == Look::Picked ? CellPicked : look == Look::Off ? CellOff : CellNormal;
    Image out = MlbArt::Blank(w, h);
    const float fw = static_cast<float>(w), fh = static_cast<float>(h);
    FillRound(out, 0, 0, fw, fh, R, c.edge, c.edge);
    if (look == Look::Picked) {
        // a light rim inside the dark edge
        FillRound(out, c.border, c.border, fw - c.border, fh - c.border, R - c.border, {0xFF, 0xFF, 0xF0}, {0xFF, 0xFF, 0xF0});
        FillRound(out, c.border + 2, c.border + 2, fw - c.border - 2, fh - c.border - 2, R - c.border - 2, c.top, c.bottom);
    } else
        FillRound(out, c.border, c.border, fw - c.border, fh - c.border, R - c.border, c.top, c.bottom);
    const Image pic = Fit(icon, IconPx, IconPx);
    MlbArt::Blit(out, look == Look::Off ? Faded(pic) : pic, static_cast<int>(std::lround((fw - pic.w) / 2)), static_cast<int>(IconTop));
    const Image line = name.w > w - 8 ? MlbArt::Scale(name, w - 8, name.h) : name;
    MlbArt::Blit(out, look == Look::Off ? Faded(line) : line, static_cast<int>(std::lround((fw - line.w) / 2)),
                 static_cast<int>(std::lround(fh - NameFoot - line.h)));
    return out;
}

Image Panel(bool luigi, const Image& picture, const Image& name, std::span<const Row> rows, const Image& dot) {
    constexpr float R = 24, Side = 13, HeadBottom = 74, WindowBottom = 320, StatsTop = 326;
    const BroColours& c = luigi ? LuigiColours : MarioColours;
    const float w = PanelW, h = PanelH;
    Image out = MlbArt::Blank(PanelW, PanelH);
    FillRound(out, 0, 0, w, h, R, Edge, Edge);
    FillRound(out, 3, 3, w - 3, h - 3, R - 3, c.frame_top, c.frame_bottom);
    // his name on the header band: the mask's fill white, its rim dark
    Image tag = MlbArt::Blank(name.w, name.h);
    for (std::size_t i = 0; i < name.rgba.size(); i += 4) {
        const float fill = name.rgba[i] / 255.0f, all = name.rgba[i + 1] / 255.0f;
        u8* p = &tag.rgba[i];
        p[0] = static_cast<u8>(c.rim.r + (255 - c.rim.r) * fill + 0.5f), p[1] = static_cast<u8>(c.rim.g + (255 - c.rim.g) * fill + 0.5f),
        p[2] = static_cast<u8>(c.rim.b + (255 - c.rim.b) * fill + 0.5f), p[3] = static_cast<u8>(255 * all + 0.5f);
    }
    Centred(out, Fit(MlbArt::Trim(tag), 196, 46), w / 2, (3 + HeadBottom) / 2 + 1);
    // his picture in the window, cut at the chest
    Image window = MlbArt::Blank(static_cast<u32>(w - 2 * Side), static_cast<u32>(WindowBottom - HeadBottom));
    FillRound(window, 0, 0, static_cast<float>(window.w), static_cast<float>(window.h), 0, c.inner_top, c.inner_bottom);
    const Image bust = MlbArt::Crop(picture, 0, 0, static_cast<int>(picture.w), static_cast<int>(picture.w * window.h / window.w));
    MlbArt::Blit(window, MlbArt::Scale(bust, window.w, window.h), 0, 0);
    RoundMask(window, 12);
    MlbArt::Blit(out, window, static_cast<int>(Side), static_cast<int>(HeadBottom));
    // the stats rows
    FillRound(out, Side, StatsTop, w - Side, h - Side, 12, c.stats, c.stats);
    for (std::size_t k = 0; k < rows.size(); ++k) {
        const float mid = PanelRowsY + PanelRowH * (k + 0.5f);
        const Image icon = Fit(rows[k].icon, 40, 40);
        Centred(out, icon, 18 + 20, mid);
        MlbArt::Blit(out, rows[k].label, 18 + 40 + 2, static_cast<int>(std::lround(mid - rows[k].label.h / 2.0f)));
        if (k + 1 < rows.size()) {
            const float y = PanelRowsY + PanelRowH * (k + 1);
            const Image dots = MlbArt::Scale(MlbArt::Trim(dot), 5, 5);
            for (float x = 24; x + 5 <= w - 24; x += 11) {
                Image d = dots;
                for (std::size_t i = 0; i < d.rgba.size(); i += 4)
                    d.rgba[i] = c.dots.r, d.rgba[i + 1] = c.dots.g, d.rgba[i + 2] = c.dots.b;
                MlbArt::Blit(out, d, static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y - 2.5f)));
            }
        }
    }
    return out;
}

Image GearPanel(bool luigi, const Image& picture, const Image& name, const Image& gear, const Image& accessories) {
    constexpr float R = 24, Side = 13, HeadBottom = GearPhotoY;
    const BroColours& c = luigi ? LuigiColours : MarioColours;
    const float w = PanelW, h = PanelH;
    Image out = MlbArt::Blank(PanelW, PanelH);
    FillRound(out, 0, 0, w, h, R, Edge, Edge);
    FillRound(out, 3, 3, w - 3, h - 3, R - 3, c.frame_top, c.frame_bottom);
    // his name on the band: the mask's fill white, its rim dark
    Image tag = MlbArt::Blank(name.w, name.h);
    for (std::size_t i = 0; i < name.rgba.size(); i += 4) {
        const float fill = name.rgba[i] / 255.0f, all = name.rgba[i + 1] / 255.0f;
        u8* p = &tag.rgba[i];
        p[0] = static_cast<u8>(c.rim.r + (255 - c.rim.r) * fill + 0.5f), p[1] = static_cast<u8>(c.rim.g + (255 - c.rim.g) * fill + 0.5f),
        p[2] = static_cast<u8>(c.rim.b + (255 - c.rim.b) * fill + 0.5f), p[3] = static_cast<u8>(255 * all + 0.5f);
    }
    Centred(out, Fit(MlbArt::Trim(tag), 170, 38), w / 2, (3 + HeadBottom) / 2 + 1);
    // his picture, cut at the chest
    Image window = MlbArt::Blank(static_cast<u32>(w - 2 * Side), static_cast<u32>(GearPhotoH));
    FillRound(window, 0, 0, static_cast<float>(window.w), static_cast<float>(window.h), 0, c.inner_top, c.inner_bottom);
    const Image bust = MlbArt::Crop(picture, 0, 0, static_cast<int>(picture.w), static_cast<int>(picture.w * window.h / window.w));
    MlbArt::Blit(window, MlbArt::Scale(bust, window.w, window.h), 0, 0);
    RoundMask(window, 12);
    MlbArt::Blit(out, window, static_cast<int>(Side), static_cast<int>(HeadBottom));
    // the slots' area and its two bands, each with its title
    FillRound(out, Side, GearBandY[0], w - Side, h - Side, 12, c.stats, c.stats);
    const Rgba band{static_cast<u8>(c.frame_bottom.r * 0.86f), static_cast<u8>(c.frame_bottom.g * 0.86f), static_cast<u8>(c.frame_bottom.b * 0.86f)};
    const Image* titles[2]{&gear, &accessories};
    for (int k = 0; k < 2; ++k) {
        FillRound(out, Side, GearBandY[k], w - Side, GearBandY[k] + GearBandH[k], k == 0 ? 12.0f : 6.0f, band, band);
        const float tw = w - 2 * Side - 16, th = GearBandH[k] - 6;
        Centred(out, titles[k]->w > tw || titles[k]->h > th ? Fit(*titles[k], tw, th) : *titles[k], w / 2, GearBandY[k] + GearBandH[k] / 2);
    }
    return out;
}

Image GearSlot(SlotLook look, const Image& icon, const Image& name) {
    constexpr float R = 14, Line = 3;
    constexpr Rgba Cream{0xFB, 0xFA, 0xC9}, Khaki{0xB8, 0xB2, 0x91}, Red{0xF2, 0x4E, 0x58}, RedBottom{0xD9, 0x2C, 0x3A};
    const float w = GearSlotW, h = GearSlotH;
    Image out = MlbArt::Blank(static_cast<u32>(w), static_cast<u32>(h));
    FillRound(out, 0, 0, w, h, R, Edge, Edge);
    const bool armed = look == SlotLook::Armed;
    FillRound(out, Line, Line, w - Line, h - Line, R - Line, look == SlotLook::Locked ? Khaki : armed ? Red : Cream,
              look == SlotLook::Locked ? Khaki : armed ? RedBottom : Cream);
    if (look == SlotLook::Locked) {
        Centred(out, Fit(icon, 40, 40), w / 2, h / 2);
        return out;
    }
    Centred(out, Fit(icon, GearIconPx, GearIconPx), 10 + GearIconPx / 2, h / 2);
    const Image text = name.w > GearTextW ? Fit(name, GearTextW, static_cast<float>(name.h)) : name;
    MlbArt::Blit(out, text, static_cast<int>(GearTextX), static_cast<int>(std::lround((h - text.h) / 2)));
    return out;
}

Image Badge(const Image& icon, const Image& number, bool up) {
    constexpr float H = BadgeH, Line = 2.5f, IconPx = 30, ArrowW = 14, ArrowH = 20;
    const float w = 8 + IconPx + 4 + ArrowW + 3 + number.w + 10;
    Image out = MlbArt::Blank(static_cast<u32>(std::ceil(w)), static_cast<u32>(H));
    FillRound(out, 0, 0, w, H, H / 2, Edge, Edge);
    FillRound(out, Line, Line, w - Line, H - Line, H / 2 - Line, {0xFF, 0xFD, 0xF0}, {0xF4, 0xEC, 0xCC});
    Centred(out, Fit(icon, IconPx, IconPx), 8 + IconPx / 2, H / 2);
    // the arrow: a head and a stem, pointing up or down, in its colour
    const Rgba c = up ? BadgeUp : BadgeDown;
    const float ax = 8 + IconPx + 4, ay = (H - ArrowH) / 2;
    for (u32 y = 0; y < out.h; ++y)
        for (u32 x = 0; x < out.w; ++x) {
            constexpr int Sub = 3;
            int in = 0;
            for (int sy = 0; sy < Sub; ++sy)
                for (int sx = 0; sx < Sub; ++sx) {
                    const float px = x + (sx + 0.5f) / Sub - ax, py0 = y + (sy + 0.5f) / Sub - ay, py = up ? py0 : ArrowH - py0;
                    if (px < 0 || px > ArrowW || py < 0 || py > ArrowH)
                        continue;
                    const float head = ArrowH * 0.5f;
                    const bool tip = py <= head && std::fabs(px - ArrowW / 2) <= (py / head) * ArrowW / 2;
                    const bool stem = py > head - 0.5f && px >= ArrowW * 0.3f && px <= ArrowW * 0.7f;
                    in += tip || stem;
                }
            if (!in)
                continue;
            const float a = static_cast<float>(in) / (Sub * Sub);
            u8* p = At(out, x, y);
            for (int k = 0; k < 3; ++k) {
                const u8 v = k == 0 ? c.r : k == 1 ? c.g : c.b;
                p[k] = static_cast<u8>(p[k] + (v - p[k]) * a + 0.5f);
            }
        }
    MlbArt::Blit(out, number, static_cast<int>(ax + ArrowW + 3), static_cast<int>(std::lround((H - number.h) / 2)));
    return out;
}

Image Puff(int frame) {
    const float t = std::clamp((frame + 0.5f) / PuffFrames, 0.0f, 1.0f), e = 1 - (1 - t) * (1 - t);
    const float alpha = std::min(1.0f, t / 0.12f) * (1 - std::clamp((t - 0.45f) / 0.55f, 0.0f, 1.0f));
    Image out = MlbArt::Blank(PuffW, PuffH);
    // per cloud: out from the corner, up, radius, each from start to end
    constexpr float Clouds[3][6]{{0, 22, -2, -12, 6, 13}, {-4, 10, 3, -2, 5, 9}, {4, 30, 6, 2, 4, 7}};
    struct Ball {
        float x, y, r;
    };
    std::vector<Ball> balls;
    for (const float side : {-1.0f, 1.0f}) {
        const float cx = side < 0 ? PuffX : PuffX + GearSlotW;
        for (const auto& c : Clouds)
            balls.push_back({cx + side * (c[0] + (c[1] - c[0]) * e), PuffFoot + c[2] + (c[3] - c[2]) * e, c[4] + (c[5] - c[4]) * e});
    }
    constexpr Rgba Rim{0x8E, 0xA2, 0xB8}, Low{0xD8, 0xE4, 0xF0};
    for (u32 y = 0; y < PuffH; ++y)
        for (u32 x = 0; x < PuffW; ++x) {
            // the union of the clouds: its inside white shading to blue-grey low down, a thin rim round it
            float inside = 0, rim = 0, low = 0;
            for (const Ball& b : balls) {
                const float d = std::hypot(x + 0.5f - b.x, y + 0.5f - b.y);
                const float in = std::clamp(b.r - 1.5f - d + 0.5f, 0.0f, 1.0f);
                if (in > inside)
                    inside = in, low = std::clamp((y + 0.5f - b.y) / b.r * 0.9f, 0.0f, 1.0f);
                rim = std::max(rim, std::clamp(b.r + 0.5f - d, 0.0f, 1.0f));
            }
            if (rim <= 0)
                continue;
            u8* p = At(out, x, y);
            for (int k = 0; k < 3; ++k) {
                const float white = 255 + ((k == 0 ? Low.r : k == 1 ? Low.g : Low.b) - 255.0f) * low;
                const float edge = k == 0 ? Rim.r : k == 1 ? Rim.g : Rim.b;
                p[k] = static_cast<u8>(edge + (white - edge) * inside + 0.5f);
            }
            p[3] = static_cast<u8>(255 * alpha * rim + 0.5f);
        }
    return out;
}

float HopLift(float ms) {
    if (ms <= 0 || ms >= HopUpMs + HopDownMs)
        return 0;
    if (ms < HopUpMs) {
        const float t = ms / HopUpMs;
        return HopPx * (1 - (1 - t) * (1 - t));
    }
    const float t = (ms - HopUpMs) / HopDownMs;
    return HopPx * (1 - t * t);
}

Image Gauge(bool bp, float fill, u32 w, u32 h) {
    constexpr Rgba Track{0x4A, 0x22, 0x14}, BlueTop{0x7A, 0xC0, 0xFF}, BlueBottom{0x2F, 0x86, 0xE8}, YellowTop{0xFF, 0xEC, 0x86},
                   YellowBottom{0xF2, 0xC2, 0x1E};
    const float fw = static_cast<float>(w), fh = static_cast<float>(h), r = fh / 2;
    Image out = MlbArt::Blank(w, h);
    FillRound(out, 0, 0, fw, fh, r, Edge, Edge);
    FillRound(out, 2, 2, fw - 2, fh - 2, r - 2, Track, Track);
    if (fill > 0)
        FillRound(out, 2, 2, 2 + (fw - 4) * std::min(fill, 1.0f), fh - 2, r - 2, bp ? YellowTop : BlueTop, bp ? YellowBottom : BlueBottom);
    return out;
}

Image Track(u32 w, u32 h) {
    Image out = MlbArt::Blank(w, h);
    const float fw = static_cast<float>(w), fh = static_cast<float>(h);
    FillRound(out, 0, 0, fw, fh, fw / 2, {0x9C, 0x6B, 0x3C}, {0x9C, 0x6B, 0x3C});
    FillRound(out, 1.5f, 1.5f, fw - 1.5f, fh - 1.5f, fw / 2 - 1.5f, {0xEA, 0xD6, 0xA6}, {0xDE, 0xC6, 0x8E});
    return out;
}

Image Thumb(u32 w, u32 h) {
    Image out = MlbArt::Blank(w, h);
    const float fw = static_cast<float>(w), fh = static_cast<float>(h);
    FillRound(out, 0, 0, fw, fh, fw / 2, {0x4A, 0x1C, 0x08}, {0x4A, 0x1C, 0x08});
    FillRound(out, 2, 2, fw - 2, fh - 2, fw / 2 - 2, {0xA8, 0x64, 0x30}, {0x7A, 0x3E, 0x16});
    FillRound(out, fw * 0.28f, 7, fw * 0.46f, fh - 7, fw * 0.09f, {0xE0, 0xAE, 0x78, 0xB0}, {0xE0, 0xAE, 0x78, 0x50});
    return out;
}

Image Ghost(const Image& icon) {
    const Image big = Fit(icon, GhostPx, GhostPx);
    Image shadow = big;
    for (std::size_t i = 0; i < shadow.rgba.size(); i += 4)
        shadow.rgba[i] = shadow.rgba[i + 1] = shadow.rgba[i + 2] = 0, shadow.rgba[i + 3] = static_cast<u8>(shadow.rgba[i + 3] * 0.35f);
    Image out = MlbArt::Blank(GhostW, GhostH);
    const int x = static_cast<int>(GhostPx - big.w) / 2, y = static_cast<int>(GhostPx - big.h) / 2;
    MlbArt::Blit(out, shadow, x + 6, y + 8);
    MlbArt::Blit(out, big, x, y);
    return out;
}

namespace {
struct FxColours {
    Rgba base, light;
};
// the photo's stronger colours and the stats' (pink, green, light blue)
constexpr FxColours PhotoPink{{0xFF, 0x3C, 0xAA}, {0xFF, 0xF0, 0xFA}}, PhotoGreen{{0x14, 0xD2, 0x50}, {0xEC, 0xFF, 0xF0}},
                    PhotoBlue{{0x1E, 0xA6, 0xFF}, {0xEE, 0xFA, 0xFF}}, StatPink{{0xFF, 0x4F, 0xB4}, {0xFF, 0xE6, 0xF5}},
                    StatGreen{{0x22, 0xD6, 0x5C}, {0xE2, 0xFF, 0xE8}}, StatBlue{{0x2E, 0xAE, 0xFF}, {0xE4, 0xF6, 0xFF}};
const FxColours& Colours(Fx fx, bool photo) {
    if (photo)
        return fx == Fx::Hp ? PhotoPink : fx == Fx::Bp ? PhotoGreen : PhotoBlue;
    return fx == Fx::Hp ? StatPink : fx == Fx::Bp ? StatGreen : StatBlue;
}

Rgba Mix(Rgba a, Rgba b, float t) {
    const auto m = [t](u8 x, u8 y) { return static_cast<u8>(x + (y - x) * std::clamp(t, 0.0f, 1.0f) + 0.5f); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b)};
}

// the signed distance from a rounded box (x0, y0, x1, y1, radius r), negative inside
float BoxDistance(float px, float py, float x0, float y0, float x1, float y1, float r) {
    const float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    const float qx = std::fabs(px - cx) - ((x1 - x0) / 2 - r), qy = std::fabs(py - cy) - ((y1 - y0) / 2 - r);
    return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
}

// light round a rounded box, `halo` px out: near white at its edge turning to the effect's colour (`turn` of the way per
// halo) as it fades (to the power `falloff`); inside it a rim of light (`rim` at the edge, fading over `reach` px) over an
// even veil (`veil`, of the light tinted `tint` of the way)
struct BoxLight {
    float halo, falloff, turn, rim, veil, reach, tint;
};
Image BoxGlow(const FxColours& c, u32 w, u32 h, float r, const BoxLight& l) {
    const auto halo = static_cast<u32>(l.halo);
    Image out = MlbArt::Blank(w + 2 * halo, h + 2 * halo);
    const float x0 = l.halo, y0 = x0, x1 = x0 + w, y1 = y0 + h;
    for (u32 y = 0; y < out.h; ++y)
        for (u32 x = 0; x < out.w; ++x) {
            const float d = BoxDistance(x + 0.5f, y + 0.5f, x0, y0, x1, y1, r);
            float a;
            Rgba col;
            if (d > 0) {
                const float t = std::min(d / l.halo, 1.0f);
                a = std::pow(1 - t, l.falloff), col = Mix(c.light, c.base, std::min(1.0f, t * l.turn));
            } else {
                a = l.veil + l.rim * std::exp(d / l.reach), col = Mix(c.light, c.base, l.tint);
            }
            u8* p = At(out, x, y);
            p[0] = col.r, p[1] = col.g, p[2] = col.b, p[3] = static_cast<u8>(std::clamp(a, 0.0f, 1.0f) * 255 + 0.5f);
        }
    return out;
}
} // namespace

Image PhotoGlow(Fx fx) {
    return BoxGlow(Colours(fx, true), PhotoW, PhotoH, 12, {FxHalo, 1.3f, 1.5f, 0.75f, 0.16f, 22, 0.3f});
}

Image BarGlow(Fx fx) {
    return BoxGlow(Colours(fx, false), static_cast<u32>(PanelGaugeW), static_cast<u32>(PanelGaugeH), PanelGaugeH / 2,
                   {BarHalo, 1.6f, 2.2f, 0.35f, 0.2f, 3, 0.25f});
}

Image IconGlow(Fx fx) {
    const FxColours& c = Colours(fx, false);
    const u32 n = IconPx + 2 * IconHalo;
    Image out = MlbArt::Blank(n, n);
    const float mid = n / 2.0f, inner = IconPx / 2.0f - 2;
    for (u32 y = 0; y < n; ++y)
        for (u32 x = 0; x < n; ++x) {
            const float d = std::hypot(x + 0.5f - mid, y + 0.5f - mid);
            float a;
            Rgba col;
            if (d < inner) {
                a = 0.15f, col = c.light;
            } else {
                const float t = std::min((d - inner) / IconHalo, 1.0f);
                a = std::pow(1 - t, 1.6f), col = Mix(c.light, c.base, std::min(1.0f, t * 2.2f));
            }
            u8* p = At(out, x, y);
            p[0] = col.r, p[1] = col.g, p[2] = col.b, p[3] = static_cast<u8>(std::clamp(a, 0.0f, 1.0f) * 255 + 0.5f);
        }
    return out;
}

Image Spark(Fx fx, bool photo) {
    const FxColours& c = Colours(fx, photo);
    const u32 px = photo ? PhotoSparkPx : StatSparkPx;
    // the halo's strength and spread
    const float glow_a = photo ? 0.9f : 0.7f, glow_r = photo ? 10.0f : 7.5f;
    Image out = MlbArt::Blank(px, px);
    const float mid = px / 2.0f, r = mid - 3;
    constexpr int Sub = 4;
    for (u32 y = 0; y < px; ++y)
        for (u32 x = 0; x < px; ++x) {
            // the star (an astroid: four concave points), sampled Sub x Sub times: white at its heart, the effect's colour at
            // its points; a soft halo of that colour under it
            float cover = 0, shade = 0;
            for (int sy = 0; sy < Sub; ++sy)
                for (int sx = 0; sx < Sub; ++sx) {
                    const float u = std::fabs(x + (sx + 0.5f) / Sub - mid) / r, v = std::fabs(y + (sy + 0.5f) / Sub - mid) / r;
                    const float sum = std::pow(u, 2.0f / 3) + std::pow(v, 2.0f / 3);
                    if (sum <= 1)
                        cover += 1, shade += sum;
                }
            const float t = cover > 0 ? std::pow(shade / cover, 0.7f) : 1;
            cover /= Sub * Sub;
            const float d = std::hypot(x + 0.5f - mid, y + 0.5f - mid), halo = glow_a * std::exp(-d / glow_r);
            const Rgba star = Mix({0xFF, 0xFF, 0xFF}, c.base, t), glow = Mix(c.light, c.base, 0.6f);
            const float a = cover + halo * (1 - cover);
            const auto ch = [&](u8 s, u8 g) { return static_cast<u8>((s * cover + g * halo * (1 - cover)) / std::max(a, 1e-4f) + 0.5f); };
            u8* p = At(out, x, y);
            p[0] = ch(star.r, glow.r), p[1] = ch(star.g, glow.g), p[2] = ch(star.b, glow.b), p[3] = static_cast<u8>(std::clamp(a, 0.0f, 1.0f) * 255 + 0.5f);
        }
    return out;
}

float SparkScale(float ms) {
    if (ms <= 0 || ms >= SparkLifeMs)
        return 0;
    return std::pow(std::sin(3.14159265f * ms / SparkLifeMs), 1.5f);
}

float SparkTurn(float ms) {
    return -15 + 30 * std::clamp(ms / SparkLifeMs, 0.0f, 1.0f);
}

Image Lit(u32 w, u32 h) {
    const float fw = static_cast<float>(w + 2 * Glow), fh = static_cast<float>(h + 2 * Glow);
    Image out = MlbArt::Blank(w + 2 * Glow, h + 2 * Glow);
    // rings from the outside in, each a little brighter: a warm halo that is brightest at the panel's edge
    for (u32 k = 0; k < Glow; ++k) {
        const float t = static_cast<float>(k + 1) / Glow;
        const auto a = static_cast<u8>(std::lround(60 * t + 40 * t * t));
        FillRound(out, static_cast<float>(k), static_cast<float>(k), fw - k, fh - k, 24.0f + Glow - k, {0xFF, 0xE8, 0x40, a}, {0xFF, 0xD8, 0x30, a});
    }
    return out;
}

Image Shade(u32 w, u32 h) {
    Image out = MlbArt::Blank(w, h);
    FillRound(out, 0, 0, static_cast<float>(w), static_cast<float>(h), 24, {0x20, 0x10, 0x08, 0x78}, {0x20, 0x10, 0x08, 0x78});
    return out;
}

} // namespace MlbItemArt
