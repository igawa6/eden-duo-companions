// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_assets.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <unordered_set>
#include <vector>

#include "mlb_locres.h"
#include "mlb_texture.h"

namespace MlbAssets {
namespace {

const std::string Paks = "Vermillion/Content/Paks/Vermillion-Switch";
const std::string Ui = "Vermillion/Content/Resources/UI/";

// the title menu's text style (TextStyle_jaMain_XL_W_TitleSelect): cream over dark brown
constexpr MlbArt::Rgba TextFill{0xFB, 0xFA, 0xC9}, TextOutline{0x4D, 0x2B, 0x26};
// the pause menu's island and sea names (TextStyle_jaMain_XL_W_IslandName, _L_W_SeaAreaName): Yuruka in the same cream,
// with the dark red rim of the guide texts (TextStyle_jaMain_M_W_Guide)
constexpr MlbArt::Rgba HeadingRim{0x73, 0x23, 0x00};
// the most an atlas' package may weigh to be kept for its next region (the challenges' badges, the icons)
constexpr std::size_t RegionCacheBytes = 4 << 20;

} // namespace

// <cap> and <decap> change the next letter's case, the other tags (<articleinfo>, <nondecap>) only carry grammar, and
// Japanese readings ({base|reading}) are left out
std::string Plain(std::string_view s) {
    std::string out;
    int recase = 0; // the next letter: 1 upper case, -1 lower case
    for (std::size_t i = 0; i < s.size();) {
        if (s[i] == '<' || s[i] == '{') {
            const std::size_t end = s.find(s[i] == '<' ? '>' : '}', i);
            if (end == std::string_view::npos)
                break;
            const std::string_view inner = s.substr(i + 1, end - i - 1);
            if (s[i] == '{')
                out += inner.substr(0, inner.find('|'));
            else if (inner == "cap" || inner == "decap")
                recase = inner == "cap" ? 1 : -1;
            else if (inner == "nondecap" || inner.starts_with('/'))
                recase = 0;
            i = end + 1;
            continue;
        }
        const auto c = static_cast<unsigned char>(s[i]);
        const auto next = i + 1 < s.size() ? static_cast<unsigned char>(s[i + 1]) : 0;
        if (recase && (c | 0x20) >= 'a' && (c | 0x20) <= 'z') {
            out += static_cast<char>(recase > 0 ? c & ~0x20 : c | 0x20);
            recase = 0, ++i;
        } else if (recase && c == 0xC3 && next >= 0x80 && next <= 0xBE && (next & 0x1F) != 0x17 && next != 0x9F) {
            // a Latin-1 letter (U+00C0..U+00FE, its two cases 0x20 apart)
            out += s[i];
            out += static_cast<char>(recase > 0 ? next & ~0x20 : next | 0x20);
            recase = 0, i += 2;
        } else
            out += s[i++];
    }
    return out;
}

namespace {

constexpr std::array<Language, LanguageCount> Languages{{
    {"it", "it", "FOT-SeuratProN-EB"},          {"euen", "en-GB", "FOT-SeuratProN-EB"},
    {"usen", "en-US", "FOT-SeuratProN-EB"},     {"de", "de", "FOT-SeuratProN-EB"},
    {"eufr", "fr", "FOT-SeuratProN-EB"},        {"usfr", "fr-CA", "FOT-SeuratProN-EB"},
    {"eues", "es", "FOT-SeuratProN-EB"},        {"ussp", "es-419", "FOT-SeuratProN-EB"},
    {"uspt", "pt-BR", "FOT-SeuratProN-EB"},     {"nl", "nl", "FOT-SeuratProN-EB"},
    {"ja", "ja", "FOT-SeuratProN-EB"},          {"ko", "ko", "KOSE005_AsiaKSDNR-B"},
    {"cn", "zh-Hans", "CKSE003_DFP_GB_Y9"},     {"tw", "zh-Hant", "CHSE003_DFPT_Y7"},
}};

// the loading icon's ripples (UiTX_LoadingShip, frame 0): light marks over the light sea, both colours known
constexpr std::uint32_t RippleX = 218, RippleY = 211, RippleW = 49, RippleH = 18;
constexpr MlbArt::Rgba Sea{0x48, 0xB8, 0xF8}, RippleInk{0xA8, 0xE8, 0xF8};
// on the front sea strip: 1.2 times the icon's size (as the island), two staggered rows, one every two crests
constexpr std::uint32_t RippleOutW = 59, RippleOutH = 22, RippleStep = 135;
constexpr int RippleRows[2]{82, 110};

// the main menu's backdrop (UiTX_SubMenuBG, 1600x900) on the 1240x1080 page: scaled to the page's height and cut to
// its middle, with the soft light rim it has on every side redrawn on the two cut ones
constexpr std::uint32_t PageW = 1240, PageH = 1080, MenuBgW = 1600, MenuBgH = 900, RimW = 48;
constexpr MlbArt::Rgba RimInk{0xFF, 0xFA, 0xAA};
constexpr float RimAlpha = 0.55f;

// page layout (manifest): logo 663x321 (its ink 620 wide), buttons 745x120, island 276x237, seas 1080x160 strips
constexpr std::uint32_t LogoW = 663, LogoH = 321, ButtonW = 745, ButtonH = 120, IslandW = 276, IslandH = 237;

// The paper map icon, drawn in the style of the game's icons (UiTX_Icon): thick dark outline, fills lit from the top.
using MlbArt::Point;
constexpr std::uint32_t IconSize = 256;
constexpr MlbArt::Rgba Ink{0x33, 0x01, 0x01};
// three panels folded in a zigzag, the middle one turned away from the light
constexpr Point FoldTop[4]{{28, 66}, {98, 46}, {158, 66}, {228, 46}}, FoldBottom[4]{{28, 214}, {98, 194}, {158, 214}, {228, 194}};
// the map's content is laid out flat on FlatW x FlatH and bent over the panels
constexpr float FlatW = 200, FlatH = 150;

Point Fold(Point flat) {
    const float p = std::clamp(flat.x / FlatW, 0.0f, 1.0f) * 3, v = std::clamp(flat.y / FlatH, 0.0f, 1.0f);
    const int i = std::min(static_cast<int>(p), 2);
    const float s = p - i;
    const auto lerp = [](Point a, Point b, float t) { return Point{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; };
    return lerp(lerp(FoldTop[i], FoldTop[i + 1], s), lerp(FoldBottom[i], FoldBottom[i + 1], s), v);
}

// every segment cut in 2-unit steps, so lines bend at the folds
std::vector<Point> Fold(const std::vector<Point>& flat, bool closed) {
    std::vector<Point> out;
    const std::size_t n = flat.size();
    for (std::size_t i = 0; i < (closed ? n : n - 1); ++i) {
        const Point a = flat[i], b = flat[(i + 1) % n];
        const int steps = std::max(1, static_cast<int>(std::hypot(b.x - a.x, b.y - a.y) / 2));
        for (int k = 0; k < steps; ++k)
            out.push_back(Fold({a.x + (b.x - a.x) * k / steps, a.y + (b.y - a.y) * k / steps}));
    }
    if (!closed)
        out.push_back(Fold(flat.back()));
    return out;
}

std::vector<Point> Shrunk(const std::vector<Point>& knots, Point centre, float by, float lift) {
    std::vector<Point> out;
    for (const Point& k : knots)
        out.push_back({centre.x + (k.x - centre.x) * by, centre.y + (k.y - centre.y) * by - lift});
    return out;
}

Image MapIcon(float zoom) {
    constexpr MlbArt::Rgba PaperLit[2]{{0xFF, 0xFB, 0xE6}, {0xF2, 0xCC, 0x7A}}, PaperShade[2]{{0xEE, 0xD3, 0x9A}, {0xCF, 0x9E, 0x50}};
    constexpr MlbArt::Rgba Wave{0x6C, 0xC4, 0xF0}, Sand[2]{{0xFF, 0xE6, 0x96}, {0xF0, 0xB8, 0x4E}},
                           Grass[2]{{0x9A, 0xE6, 0x5E}, {0x3C, 0xA4, 0x38}}, Route{0xE8, 0x3A, 0x2E}, Crease{0xB8, 0x80, 0x40},
                           Glint{0xFF, 0xFF, 0xFF, 0xC8};
    MlbArt::Canvas c{IconSize, IconSize, zoom, zoom > 2 ? 2 : 4};
    const std::vector<Point> sheet{FoldTop[0], FoldTop[1], FoldTop[2], FoldTop[3], FoldBottom[3], FoldBottom[2], FoldBottom[1], FoldBottom[0]};
    c.Stroke(sheet, 22, Ink, true);
    for (int i = 0; i < 3; ++i) {
        const Point panel[4]{FoldTop[i], FoldTop[i + 1], FoldBottom[i + 1], FoldBottom[i]};
        const auto& paper = i == 1 ? PaperShade : PaperLit;
        c.Fill(panel, paper[0], paper[1]);
    }
    c.Clip(sheet);
    for (const Point w : {Point{126, 28}, Point{30, 128}, Point{182, 80}, Point{112, 140}}) {
        std::vector<Point> tilde;
        for (int k = 0; k <= 12; ++k)
            tilde.push_back({w.x - 11 + 22.0f * k / 12, w.y - 2.5f * std::sin(2 * 3.14159265f * k / 12)});
        c.Stroke(Fold(tilde, false), 5, Wave);
    }
    const auto island = [&](const std::vector<Point>& knots, Point centre) {
        const auto shore = Fold(MlbArt::Smooth(knots), true), grass = Fold(MlbArt::Smooth(Shrunk(knots, centre, 0.62f, 3)), true);
        c.Stroke(shore, 8, Ink, true);
        c.Fill(shore, Sand[0], Sand[1]);
        c.Fill(grass, Grass[0], Grass[1]);
    };
    island({{22, 76}, {36, 50}, {64, 42}, {90, 56}, {94, 86}, {72, 108}, {40, 106}}, {58, 76});
    island({{146, 42}, {154, 26}, {172, 24}, {182, 40}, {172, 54}, {152, 54}}, {163, 40});
    c.Stroke(Fold(MlbArt::Smooth(std::vector<Point>{{86, 98}, {104, 120}, {130, 126}, {152, 116}}, false), false), 6, Route, false, 9);
    const Point x = Fold({164, 108});
    for (const auto& [width, color] : {std::pair{15.0f, Ink}, std::pair{7.0f, Route}})
        for (const float d : {-1.0f, 1.0f}) {
            const Point bar[2]{{x.x - 10, x.y - 10 * d}, {x.x + 10, x.y + 10 * d}};
            c.Stroke(bar, width, color);
        }
    c.Unclip();
    for (int i = 1; i < 3; ++i) {
        const Point crease[2]{{FoldTop[i].x, FoldTop[i].y + 8}, {FoldBottom[i].x, FoldBottom[i].y - 8}};
        c.Stroke(crease, 4, Crease);
    }
    // the light catching the first panel's left edge, as on the game's pipes and chests
    const Point glint[2]{{40, 82}, {40, 122}}, dot[1]{{40, 136}};
    c.Stroke(glint, 7, Glint);
    c.Stroke(dot, 7, Glint);
    return c.Finish();
}

// a map pin: red ball on a steel needle
Image PinIcon(float zoom) {
    constexpr MlbArt::Rgba Ball[2]{{0xFF, 0x6E, 0x5A}, {0xC8, 0x14, 0x2E}}, Steel[2]{{0xF4, 0xF7, 0xFB}, {0x98, 0xA6, 0xB8}},
                           Glint{0xFF, 0xF4, 0xF0};
    constexpr Point Centre{128, 94};
    constexpr float R = 64;
    MlbArt::Canvas c{IconSize, IconSize, zoom, zoom > 2 ? 2 : 4};
    const Point needle[4]{{119, 140}, {137, 140}, {129.5f, 226}, {126.5f, 226}};
    c.Stroke(needle, 22, Ink, true);
    c.Fill(needle, Steel[0], Steel[1]);
    const auto ball = MlbArt::Ellipse(Centre, R, R);
    c.Stroke(ball, 22, Ink, true);
    c.Fill(ball, Ball[0], Ball[1]);
    c.Fill(MlbArt::Ellipse({Centre.x - 26, Centre.y - 28}, 22, 13, -40), Glint, Glint);
    const Point dot[1]{{Centre.x + 6, Centre.y - 44}};
    c.Stroke(dot, 9, Glint);
    return c.Finish();
}

// a magnifying glass: gold rim, light blue glass, wooden handle; `sign` > 0 puts a + in the glass, < 0 a -
Image LensIcon(float zoom, int sign = 0) {
    constexpr MlbArt::Rgba Gold[2]{{0xFF, 0xE6, 0x5C}, {0xE0, 0x8E, 0x22}}, Glass[2]{{0xE6, 0xF8, 0xFF}, {0x86, 0xCC, 0xF2}},
                           Wood{0xB8, 0x5A, 0x2E}, WoodLit{0xE8, 0x8A, 0x52}, Collar{0xF2, 0xB8, 0x3A}, Glint{0xFF, 0xFF, 0xFF},
                           RimGlint{0xFF, 0xFA, 0xD8};
    constexpr Point Centre{106, 106};
    constexpr float Rim = 86, Lens = 64;
    MlbArt::Canvas c{IconSize, IconSize, zoom, zoom > 2 ? 2 : 4};
    const Point handle[2]{{166, 166}, {222, 222}}, lit[2]{{180.5f, 169.5f}, {221.5f, 210.5f}}, collar[2]{{161, 161}, {173, 173}};
    c.Stroke(handle, 60, Ink);
    c.Stroke(handle, 38, Wood);
    c.Stroke(lit, 9, WoodLit);
    c.Stroke(collar, 62, Ink);
    c.Stroke(collar, 46, Collar);
    c.Fill(MlbArt::Ellipse(Centre, Rim + 11, Rim + 11), Ink, Ink);
    c.Fill(MlbArt::Ellipse(Centre, Rim, Rim), Gold[0], Gold[1]);
    const auto glass = MlbArt::Ellipse(Centre, Lens, Lens);
    c.Fill(glass, Glass[0], Glass[1]);
    c.Stroke(glass, 8, Ink, true);
    c.Stroke(MlbArt::Arc(Centre, 44, 188, 246), 12, Glint);
    const Point dot[1]{{Centre.x + 44 * std::cos(262 * 3.14159265f / 180), Centre.y + 44 * std::sin(262 * 3.14159265f / 180)}};
    c.Stroke(dot, 12, Glint);
    c.Stroke(MlbArt::Arc(Centre, 75, 196, 232), 7, RimGlint);
    // white over a dark outline, like the game's "+1"
    if (sign) {
        const Point across[2]{{Centre.x - 28, Centre.y}, {Centre.x + 28, Centre.y}}, down[2]{{Centre.x, Centre.y - 28}, {Centre.x, Centre.y + 28}};
        for (const auto& [width, color] : {std::pair{32.0f, Ink}, std::pair{15.0f, Glint}}) {
            c.Stroke(across, width, color);
            if (sign > 0)
                c.Stroke(down, width, color);
        }
    }
    return c.Finish();
}

// The nautical chart icon: the HUD's green monitor (368x228) made square by repeating a row of its straight sides,
// showing the ship at sea, the hull sunk behind a front wave.
constexpr std::uint32_t ChartW = 368, ChartBaseH = 228, ChartRow = 120, ChartH = 368, ChartShipH = 210;
constexpr int ChartShipY = 66;

Image GrowRows(const Image& src, std::uint32_t at, std::uint32_t extra) {
    Image out = MlbArt::Blank(src.w, src.h + extra);
    const std::size_t stride = static_cast<std::size_t>(src.w) * 4;
    for (std::uint32_t y = 0; y < out.h; ++y) {
        const std::uint32_t from = y <= at ? y : y <= at + extra ? at : y - extra;
        std::memcpy(&out.rgba[y * stride], &src.rgba[from * stride], stride);
    }
    return out;
}

std::vector<Point> ChartTilde(Point at) {
    std::vector<Point> tilde;
    for (int k = 0; k <= 12; ++k)
        tilde.push_back({at.x - 18 + 36.0f * k / 12, at.y - 3.5f * std::sin(2 * 3.14159265f * k / 12)});
    return tilde;
}

// a wider green band over the monitor's own, from inside its green to the new edge of the screen
Image ChartBorder(float zoom) {
    constexpr MlbArt::Rgba Green{0x00, 0x78, 0x0C}, Edge{0x0D, 0xCE, 0xA7};
    constexpr float Outer = 13, Inner = 26, Right = 368, Bottom = 370;
    MlbArt::Canvas c{ChartW, ChartH, zoom, zoom > 2 ? 2 : 4};
    const auto band = MlbArt::RoundRect(Outer, Outer, Right - Outer, Bottom - Outer, 39);
    const auto screen = MlbArt::RoundRect(Inner, Inner, Right - Inner, Bottom - Inner, 26);
    c.Fill(band, Green, Green);
    c.Cut(screen);
    c.Stroke(screen, 3, Edge, true);
    return c.Finish();
}

Image ChartSea(float zoom) {
    constexpr MlbArt::Rgba Water[2]{{0x7C, 0xD6, 0xFC}, {0x3A, 0xA8, 0xF6}};
    MlbArt::Canvas c{ChartW, ChartH, zoom, zoom > 2 ? 2 : 4};
    const float w = ChartW, h = ChartH;
    const Point sheet[4]{{0, 0}, {w, 0}, {w, h}, {0, h}};
    c.Fill(sheet, Water[0], Water[1]);
    for (const Point at : {Point{80, 64}, Point{290, 58}, Point{58, 122}, Point{310, 116}, Point{54, 196}, Point{316, 196}})
        c.Stroke(ChartTilde(at), 6, RippleInk);
    return c.Finish();
}

Image ChartWave(float zoom) {
    constexpr MlbArt::Rgba Water[2]{{0x3C, 0xAE, 0xF8}, {0x1C, 0x74, 0xE0}}, Foam{0xE8, 0xFA, 0xFF}, Ripple{0x6C, 0xC8, 0xFA};
    MlbArt::Canvas c{ChartW, ChartH, zoom, zoom > 2 ? 2 : 4};
    std::vector<Point> knots;
    for (int i = 0; i <= 10; ++i)
        knots.push_back({-22.0f + 41.0f * i, i % 2 ? 256.0f : 268.0f});
    const auto crest = MlbArt::Smooth(knots, false);
    std::vector<Point> water = crest;
    water.push_back({knots.back().x, ChartH + 8.0f});
    water.push_back({knots.front().x, ChartH + 8.0f});
    c.Fill(water, Water[0], Water[1]);
    c.Stroke(crest, 6, Foam);
    for (const Point at : {Point{96, 302}, Point{270, 298}, Point{184, 322}})
        c.Stroke(ChartTilde(at), 6, Ripple);
    return c.Finish();
}

// a steel gear (settings), a tooth at the top, with a hole through the middle
Image GearIcon(float zoom) {
    constexpr MlbArt::Rgba Steel[2]{{0xF0, 0xF4, 0xFA}, {0x8E, 0x9C, 0xB2}}, Glint{0xFF, 0xFF, 0xFF};
    constexpr Point Centre{128, 128};
    constexpr int Teeth = 8;
    constexpr float Tip = 104, Root = 82, TipHalf = 10, RootHalf = 15, Hole = 30, Pi = 3.14159265f;
    const auto at = [&](float r, float degrees) {
        return Point{Centre.x + r * std::cos(degrees * Pi / 180), Centre.y + r * std::sin(degrees * Pi / 180)};
    };
    std::vector<Point> gear;
    for (int i = 0; i < Teeth; ++i) {
        const float a = -90.0f + 360.0f * i / Teeth, next = a + 360.0f / Teeth;
        gear.push_back(at(Root, a - RootHalf));
        gear.push_back(at(Tip, a - TipHalf));
        gear.push_back(at(Tip, a + TipHalf));
        for (const Point& p : MlbArt::Arc(Centre, Root, a + RootHalf, next - RootHalf, 4))
            gear.push_back(p);
    }
    MlbArt::Canvas c{IconSize, IconSize, zoom, zoom > 2 ? 2 : 4};
    c.Stroke(gear, 22, Ink, true);
    c.Fill(gear, Steel[0], Steel[1]);
    c.Stroke(MlbArt::Ellipse(Centre, 56, 56), 7, Ink, true);
    c.Stroke(MlbArt::Arc(Centre, 70, 196, 244), 9, Glint);
    const Point dot[1]{at(70, 258)};
    c.Stroke(dot, 9, Glint);
    const auto hole = MlbArt::Ellipse(Centre, Hole, Hole);
    c.Cut(hole);
    c.Stroke(hole, 22, Ink, true);
    return c.Finish();
}

// The ship's fast travel toggle: the ship (UiTX_Icon_Island_Large's side view with the cannon to the right, mirroring
// the chart's) with a media sign in the bottom right corner: fast forward turned to the left in orange to turn fast
// travel on, play ending on a single bar to the right in green to turn it off
constexpr std::uint32_t FastShipX = 0, FastShipCellY = 280, ShipCellSize = 280, FastShipW = 240;
constexpr int FastShipY = 4;

Image FastSign(float zoom, bool on) {
    constexpr MlbArt::Rgba Orange[2]{{0xFF, 0xC8, 0x4E}, {0xF0, 0x6A, 0x12}}, Green[2]{{0x9A, 0xE6, 0x5E}, {0x2E, 0x9E, 0x34}},
                           Glint{0xFF, 0xFF, 0xFF};
    // laid out pointing right around the badge's middle, mirrored when on
    constexpr Point Middle{188, 197};
    constexpr float Half = 40, Length = 54;
    const auto triangle = [&](float base) { return std::vector<Point>{{base, -Half}, {base + Length, 0}, {base, Half}}; };
    std::vector<std::vector<Point>> shapes, glints;
    const auto glint_on = [&](float base) {
        // along the upper edge, a little inside
        glints.push_back({{base + 5, -24}, {base + 26, -8}});
    };
    if (on) {
        for (const float base : {-50.0f, -4.0f})
            shapes.push_back(triangle(base)), glint_on(base);
    } else {
        shapes.push_back(triangle(-44)), glint_on(-44);
        shapes.push_back({{24, -Half}, {42, -Half}, {42, Half}, {24, Half}});
        glints.push_back({{30, -30}, {30, -12}});
    }
    const float side = on ? -1.0f : 1.0f;
    for (auto* list : {&shapes, &glints})
        for (auto& shape : *list)
            for (Point& p : shape)
                p = {Middle.x + side * p.x, Middle.y + p.y};
    MlbArt::Canvas c{IconSize, IconSize, zoom, zoom > 2 ? 2 : 4};
    for (const auto& shape : shapes)
        c.Stroke(shape, 22, Ink, true);
    for (const auto& shape : shapes)
        c.Fill(shape, (on ? Orange : Green)[0], (on ? Orange : Green)[1]);
    for (const auto& line : glints)
        c.Stroke(line, 7, Glint);
    return c.Finish();
}

// The instant travel between currents: the fast travel ship in front, a pale see-through copy of it left behind
// (to the right) and sparkles where the copy is
constexpr std::uint32_t WarpShipW = 196;
constexpr int WarpGhostX = 58;

Image WarpSparkles(float zoom) {
    constexpr MlbArt::Rgba Star[2]{{0xFF, 0xFF, 0xFF}, {0xFF, 0xE4, 0x6E}};
    constexpr float Pi = 3.14159265f, Stars[][3]{{214, 62, 22}, {240, 118, 15}, {188, 36, 12}};
    MlbArt::Canvas c{IconSize, IconSize, zoom, zoom > 2 ? 2 : 4};
    // four-pointed stars: x, y, reach
    for (const auto& s : Stars) {
        std::vector<Point> star;
        for (int k = 0; k < 8; ++k) {
            const float a = k * Pi / 4 - Pi / 2, r = k % 2 ? s[2] * 0.3f : s[2];
            star.push_back({s[0] + r * std::cos(a), s[1] + r * std::sin(a)});
        }
        c.Stroke(star, 9, Ink, true);
        c.Fill(star, Star[0], Star[1]);
    }
    return c.Finish();
}

} // namespace

std::optional<Image> DrawIcon(std::string_view name, float zoom) {
    if (name == "map")
        return MapIcon(zoom);
    if (name == "pin")
        return PinIcon(zoom);
    if (name == "lens")
        return LensIcon(zoom);
    if (name == "gear")
        return GearIcon(zoom);
    if (name == "zoom_in" || name == "zoom_out")
        return LensIcon(zoom, name == "zoom_in" ? 1 : -1);
    return std::nullopt;
}

const Language* FindLanguage(std::string_view logo) {
    for (const Language& l : Languages)
        if (l.logo == logo)
            return &l;
    return nullptr;
}

int LanguageIndex(std::string_view logo) {
    for (std::size_t i = 0; i < Languages.size(); ++i)
        if (Languages[i].logo == logo)
            return static_cast<int>(i) + 1;
    return 0;
}

std::string_view LanguageAt(int index) {
    return index >= 1 && index <= static_cast<int>(Languages.size()) ? Languages[static_cast<std::size_t>(index) - 1].logo
                                                                      : std::string_view{};
}

Store::Store(const EdenDsmodHostApi& host) {
    // read_romfs and its userdata outlive the instance, so this reader is safe on any thread
    const auto fn = host.read_romfs;
    void* const userdata = host.userdata;
    read = [fn, userdata](const std::string& file, std::uint64_t offset, void* out, std::size_t size) -> std::size_t {
        return fn ? fn(userdata, file.c_str(), offset, out, size) : 0;
    };
}

bool Store::Open() {
    if (!opened && !failed) {
        opened = container.Open(read, Paks) && pak.Open(read, Paks + ".pak");
        failed = !opened;
    }
    return opened;
}

std::optional<Image> Store::Texture(const std::string& path) {
    std::vector<std::uint8_t> pkg, bulk;
    const auto e = container.Find(path);
    if (!e || !container.Read(*e, pkg))
        return std::nullopt;
    if (const auto b = container.Sibling(*e, MlbUe::ChunkType::BulkData); b && !container.Read(*b, bulk))
        return std::nullopt;
    return MlbUe::DecodeTexture(pkg, bulk);
}

std::optional<Image> Store::TextureRegion(const std::string& path, std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h) {
    // an atlas' cells come one after another: the last small atlas read stays for the next one
    if (path != region_path) {
        std::vector<std::uint8_t> pkg, bulk;
        const auto e = container.Find(path);
        if (!e || !container.Read(*e, pkg))
            return std::nullopt;
        if (const auto b = container.Sibling(*e, MlbUe::ChunkType::BulkData); b && !container.Read(*b, bulk))
            return std::nullopt;
        if (pkg.size() + bulk.size() > RegionCacheBytes)
            return MlbUe::DecodeTextureRegion(pkg, bulk, x, y, w, h);
        region_path = path, region_pkg = std::move(pkg), region_bulk = std::move(bulk);
    }
    return MlbUe::DecodeTextureRegion(region_pkg, region_bulk, x, y, w, h);
}

// One ripple: its coverage from how far each pixel went from the sea's colour towards the ripple's.
std::optional<Image> Store::Ripple() {
    auto cut = TextureRegion(Ui + "Loading/Textures/UiTX_LoadingShip.uasset", RippleX, RippleY, RippleW, RippleH);
    if (!cut)
        return std::nullopt;
    for (std::size_t i = 0; i < cut->rgba.size(); i += 4) {
        std::uint8_t* p = &cut->rgba[i];
        const float t = ((p[0] - Sea.r) / float(RippleInk.r - Sea.r) + (p[1] - Sea.g) / float(RippleInk.g - Sea.g)) / 2;
        // the compressed sea drifts a little from its colour: below 15% it is sea
        const float a = std::clamp((t - 0.15f) / 0.85f, 0.0f, 1.0f) * p[3] / 255.0f;
        p[0] = RippleInk.r, p[1] = RippleInk.g, p[2] = RippleInk.b, p[3] = static_cast<std::uint8_t>(a * 255 + 0.5f);
    }
    return MlbArt::Scale(*cut, RippleOutW, RippleOutH);
}

const MlbArt::Font* Store::LoadFont(std::string_view name) {
    if (const auto it = fonts.find(name); it != fonts.end())
        return it->second.get();
    std::vector<std::uint8_t> otf;
    if (!pak.Read("Vermillion/Content/UI/Font/" + std::string{name} + ".ufont", otf))
        return nullptr;
    auto font = std::make_unique<MlbArt::Font>(std::move(otf));
    if (!font->Ok())
        return nullptr;
    return fonts.emplace(std::string{name}, std::move(font)).first->second.get();
}

std::optional<std::string> Store::Text(std::string_view culture, std::string_view key, bool plain) {
    std::vector<std::uint8_t> locres;
    if (!pak.Read("Vermillion/Content/Localization/gametext/" + std::string{culture} + "/gametext.locres", locres))
        return std::nullopt;
    const auto text = MlbUe::LocresLookup(locres, "gametext", key);
    return text ? std::optional{plain ? Plain(*text) : *text} : std::nullopt;
}

std::optional<Image> Store::Chart(float zoom) {
    std::scoped_lock lock{mutex};
    if (!Open())
        return std::nullopt;
    const auto base = Texture(Ui + "Home/Textures/UiTX_Home_Nautical_Base.uasset");
    const auto mask = Texture(Ui + "Home/Textures/UiTX_Home_Nautical_Mask.uasset");
    const auto ship = TextureRegion(Ui + "Common/Textures/UiTX_Icon_Island_Large.uasset", 280, 280, 280, 280);
    if (!base || !mask || !ship || base->w != ChartW || base->h != ChartBaseH || mask->w != ChartW || mask->h != ChartBaseH)
        return std::nullopt;
    const auto w = static_cast<std::uint32_t>(std::lround(ChartW * zoom)), h = static_cast<std::uint32_t>(std::lround(ChartH * zoom));
    Image scene = ChartSea(zoom);
    const Image hull = MlbArt::Trim(*ship);
    const auto ship_h = static_cast<std::uint32_t>(std::lround(ChartShipH * zoom)), ship_w = ship_h * hull.w / hull.h;
    MlbArt::Blit(scene, MlbArt::Scale(hull, ship_w, ship_h), (static_cast<int>(w) - static_cast<int>(ship_w)) / 2,
                 static_cast<int>(std::lround(ChartShipY * zoom)));
    MlbArt::Blit(scene, ChartWave(zoom), 0, 0);
    // the scene takes the monitor's screen, where its mask is white
    Image out = MlbArt::Scale(GrowRows(*base, ChartRow, ChartH - ChartBaseH), w, h);
    const Image screen = MlbArt::Scale(GrowRows(*mask, ChartRow, ChartH - ChartBaseH), w, h);
    for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
        const float m = screen.rgba[i] / 255.0f;
        for (std::size_t c = 0; c < 4; ++c)
            out.rgba[i + c] = static_cast<std::uint8_t>(std::lround(out.rgba[i + c] + (scene.rgba[i + c] - out.rgba[i + c]) * m));
    }
    MlbArt::Blit(out, ChartBorder(zoom), 0, 0);
    return out;
}

std::optional<Image> Store::FastIcon(bool on, float zoom) {
    std::optional<Image> ship;
    {
        std::scoped_lock lock{mutex};
        if (!Open())
            return std::nullopt;
        ship = TextureRegion(Ui + "Common/Textures/UiTX_Icon_Island_Large.uasset", FastShipX, FastShipCellY, ShipCellSize, ShipCellSize);
    }
    if (!ship)
        return std::nullopt;
    const Image hull = MlbArt::Trim(*ship);
    const auto size = static_cast<std::uint32_t>(std::lround(IconSize * zoom));
    const auto w = static_cast<std::uint32_t>(std::lround(FastShipW * zoom)), h = w * hull.h / hull.w;
    Image out = MlbArt::Blank(size, size);
    MlbArt::Blit(out, MlbArt::Scale(hull, w, h), (static_cast<int>(size) - static_cast<int>(w)) / 2,
                 static_cast<int>(std::lround(FastShipY * zoom)));
    MlbArt::Blit(out, FastSign(zoom, on), 0, 0);
    return out;
}

std::optional<Image> Store::WarpIcon(float zoom) {
    constexpr MlbArt::Rgba Pale{0xDC, 0xF0, 0xFF};
    constexpr float PaleMix = 0.55f, GhostAlpha = 0.4f;
    std::optional<Image> ship;
    {
        std::scoped_lock lock{mutex};
        if (!Open())
            return std::nullopt;
        ship = TextureRegion(Ui + "Common/Textures/UiTX_Icon_Island_Large.uasset", FastShipX, FastShipCellY, ShipCellSize, ShipCellSize);
    }
    if (!ship)
        return std::nullopt;
    const Image hull = MlbArt::Trim(*ship);
    const auto size = static_cast<std::uint32_t>(std::lround(IconSize * zoom));
    const auto w = static_cast<std::uint32_t>(std::lround(WarpShipW * zoom)), h = w * hull.h / hull.w;
    const Image front = MlbArt::Scale(hull, w, h);
    Image ghost = front;
    const std::uint8_t pale[3]{Pale.r, Pale.g, Pale.b};
    for (std::size_t i = 0; i < ghost.rgba.size(); i += 4) {
        for (std::size_t k = 0; k < 3; ++k)
            ghost.rgba[i + k] = static_cast<std::uint8_t>(std::lround(ghost.rgba[i + k] + (pale[k] - ghost.rgba[i + k]) * PaleMix));
        ghost.rgba[i + 3] = static_cast<std::uint8_t>(std::lround(ghost.rgba[i + 3] * GhostAlpha));
    }
    Image out = MlbArt::Blank(size, size);
    const int y = (static_cast<int>(size) - static_cast<int>(h)) / 2;
    MlbArt::Blit(out, ghost, static_cast<int>(std::lround(WarpGhostX * zoom)), y);
    MlbArt::Blit(out, front, static_cast<int>(std::lround(2 * zoom)), y);
    MlbArt::Blit(out, WarpSparkles(zoom), 0, 0);
    return out;
}

std::optional<Image> Store::UiTexture(std::string_view path) {
    std::scoped_lock lock{mutex};
    return Open() ? Texture(Ui + std::string{path} + ".uasset") : std::nullopt;
}

std::optional<Image> Store::ResourceTexture(std::string_view path) {
    std::scoped_lock lock{mutex};
    return Open() ? Texture("Vermillion/Content/Resources/" + std::string{path} + ".uasset") : std::nullopt;
}

std::optional<Image> Store::UiRegion(std::string_view path, std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h) {
    std::scoped_lock lock{mutex};
    return Open() ? TextureRegion(Ui + std::string{path} + ".uasset", x, y, w, h) : std::nullopt;
}

std::optional<std::vector<std::uint8_t>> Store::Package(std::string_view path) {
    std::scoped_lock lock{mutex};
    std::vector<std::uint8_t> pkg;
    const auto e = Open() ? container.Find(path) : std::nullopt;
    return e && container.Read(*e, pkg) ? std::optional{std::move(pkg)} : std::nullopt;
}

std::optional<std::string> Store::GameText(std::string_view culture, std::string_view key) {
    std::scoped_lock lock{mutex};
    return Open() ? Text(culture, key) : std::nullopt;
}

std::optional<std::string> Store::GameMarkup(std::string_view culture, std::string_view key) {
    std::scoped_lock lock{mutex};
    return Open() ? Text(culture, key, false) : std::nullopt;
}

std::optional<Image> Store::RichText(std::string_view font, std::string_view markup, float px, MlbArt::Rgba fill,
                                     MlbArt::Rgba outline, float outline_px, int* baseline) {
    // the runs: text outside the spans in `fill`, a span's in its last color attribute
    struct Run {
        std::string text;
        MlbArt::Rgba color;
    };
    std::vector<Run> runs;
    const auto hex = [](std::string_view h) {
        const auto v = std::strtoul(std::string{h.substr(0, 6)}.c_str(), nullptr, 16);
        return MlbArt::Rgba{static_cast<std::uint8_t>(v >> 16), static_cast<std::uint8_t>(v >> 8), static_cast<std::uint8_t>(v)};
    };
    for (std::size_t at = 0; at < markup.size();) {
        const std::size_t open = markup.find("<span", at);
        runs.push_back({Plain(markup.substr(at, open == std::string_view::npos ? std::string_view::npos : open - at)), fill});
        if (open == std::string_view::npos)
            break;
        const std::size_t head = markup.find('>', open), close = markup.find("</Tag>", head);
        if (head == std::string_view::npos)
            break;
        MlbArt::Rgba color = fill;
        for (std::size_t c = markup.find("color=\"#", open); c != std::string_view::npos && c < head; c = markup.find("color=\"#", c + 1))
            color = hex(markup.substr(c + 8));
        runs.push_back({Plain(markup.substr(head + 1, close == std::string_view::npos ? std::string_view::npos : close - head - 1)), color});
        at = close == std::string_view::npos ? markup.size() : close + 6;
    }
    std::scoped_lock lock{mutex};
    const MlbArt::Font* f = Open() ? LoadFont(font) : nullptr;
    if (!f)
        return std::nullopt;
    struct Piece {
        Image img;
        int base, origin;
        float pen;
    };
    std::vector<Piece> pieces;
    float pen = 0;
    int above = 0, below = 0, left = 0, right = 0;
    std::string before;
    for (const auto& run : runs) {
        if (run.text.empty())
            continue;
        // each run starts where the whole line's pen would be (kerning across runs is left out)
        int base = 0, origin = 0;
        Image img = f->Text(run.text, px, run.color, outline, outline_px, &base, &origin);
        Piece p{std::move(img), base, origin, f->Advance(before, px)};
        before += run.text;
        const int x0 = static_cast<int>(std::lround(p.pen)) - p.origin;
        left = pieces.empty() ? x0 : std::min(left, x0), right = std::max(right, x0 + static_cast<int>(p.img.w));
        above = std::max(above, p.base), below = std::max(below, static_cast<int>(p.img.h) - p.base);
        pieces.push_back(std::move(p));
    }
    if (pieces.empty())
        return std::nullopt;
    Image out = MlbArt::Blank(static_cast<std::uint32_t>(right - left), static_cast<std::uint32_t>(above + below));
    for (const auto& p : pieces)
        MlbArt::Blit(out, p.img, static_cast<int>(std::lround(p.pen)) - p.origin - left, above - p.base);
    if (baseline)
        *baseline = above;
    return out;
}

std::shared_ptr<const Store::ChallengeTable> Store::ChallengeData() {
    {
        std::scoped_lock lock{challenges_mutex};
        if (challenges)
            return challenges;
    }
    auto t = std::make_shared<ChallengeTable>();
    const auto table = [&](std::string_view name) { return Package("Vermillion/Content/Database/Table/" + std::string{name} + ".uasset"); };
    if (const auto p = table("Battle/ChallengeDB"))
        t->list = MlbTables::Challenges(*p);
    if (const auto p = table("Item/ItemDataConsumableDB"))
        t->items = MlbTables::Items(*p, true);
    if (const auto p = table("Item/ItemDataEquipmentDB"))
        t->items.merge(MlbTables::Items(*p, false));
    std::scoped_lock lock{challenges_mutex};
    if (!t->list.empty())
        challenges = t;
    return t;
}

std::optional<std::string> Store::MenuText(std::string_view culture, std::string_view key) {
    const auto find = [&]() -> std::optional<std::string> {
        if (menu_culture != culture)
            return std::nullopt;
        const auto it = menu_texts.find(std::string{key});
        return it != menu_texts.end() ? std::optional{it->second} : std::nullopt;
    };
    {
        std::scoped_lock lock{texts_mutex};
        if (menu_culture == culture)
            return find();
    }
    // every challenge's name, description and progress, the lock texts, the rewards' names and caption; every item's name
    // and explanation, the stats' labels; the gear's; the plugs'
    const auto table = ChallengeData();
    std::unordered_set<std::string> keys{"MES_BTL_CHALLENGE_000_DESC_LOCK", "MES_BTL_CHALLENGE_001_DESC_LOCK",
                                         "MES_SYS_UI_MENU_CHALLENGE_ITEMLOCK", "MES_SYS_UI_MENU_PRIZE"};
    for (const auto& c : table->list) {
        keys.insert(c.title), keys.insert(c.explain), keys.insert(c.progress);
        for (const auto& reward : c.rewards)
            if (const auto item = table->items.find(reward.first); item != table->items.end())
                keys.insert(item->second.name);
    }
    for (const auto& item : *ItemData())
        keys.insert(item.row.name), keys.insert(item.row.explain);
    for (const char* stat : {"HP", "BP", "POW", "DEF", "SPEED", "HIGE"})
        keys.insert(std::string{"MES_SYS_UI_MENU_STATUS_"} + stat);
    // every gear's name and explanation, the Gear section's titles and its empty slot's "No Gear"
    for (const auto& gear : *GearData())
        keys.insert(gear.name), keys.insert(gear.explain);
    for (const char* k : {"MES_SYS_UI_MENU_STATUS_EQUIPMENT", "MES_SYS_UI_MENU_STATUS_ACCESSORY", "MES_SYS_UI_EQUIP_NOT"})
        keys.insert(k);
    // every battle plug's name and effect
    for (const auto& plug : *PlugData())
        keys.insert(plug.name), keys.insert(plug.explain);
    // every side quest step's title, outline and hint, the islands they lead to, the Missions page's words
    for (const auto& step : SubQuestData()->rows) {
        for (const std::string* k : {&step.title, &step.outline, &step.explain, &step.clear_explain})
            if (!k->empty())
                keys.insert(*k);
        if (step.island.starts_with("Island_"))
            keys.insert(step.island == "Island_ship" ? "MES_COM_LAND_NAME_001" : "MES_COM_LAND_NAME_" + step.island.substr(7));
    }
    for (const char* k : {"MES_SYS_UI_REQUESTLIST_ALL", "MES_SYS_UI_REQUESTLIST_WORKING", "MES_SYS_UI_REQUESTLIST_COMPLETE", "MES_SYS_UI_REQUESTLIST_NOTHAVE",
                          "MES_SYS_UI_REQUESTLIST_STRATEGY_01", "MES_SYS_UI_REQUESTLIST_STRATEGY_02", "MES_SYS_UI_REQUESTLIST_STRATEGY_03",
                          "MES_SYS_UI_REQUESTLIST_STRATEGY_04"})
        keys.insert(k);
    std::unordered_map<std::string, std::string> texts;
    {
        std::scoped_lock lock{mutex};
        std::vector<std::uint8_t> locres;
        if (Open() && pak.Read("Vermillion/Content/Localization/gametext/" + std::string{culture} + "/gametext.locres", locres))
            texts = MlbUe::LocresLookup(locres, "gametext", keys);
    }
    std::scoped_lock lock{texts_mutex};
    if (!texts.empty())
        menu_culture = culture, menu_texts = std::move(texts);
    return find();
}

std::optional<Image> Store::FontText(std::string_view font, std::string_view text, float px, MlbArt::Rgba fill,
                                     MlbArt::Rgba outline, float outline_px, int* baseline) {
    std::scoped_lock lock{mutex};
    const MlbArt::Font* f = Open() ? LoadFont(font) : nullptr;
    if (!f)
        return std::nullopt;
    return f->Text(text, px, fill, outline, outline_px, baseline);
}

float Store::CapHeight(std::string_view font, float px) {
    std::scoped_lock lock{mutex};
    const MlbArt::Font* f = Open() ? LoadFont(font) : nullptr;
    return f ? f->CapHeight(px) : px * 0.7f;
}

float Store::TextWidth(std::string_view font, std::string_view text, float px) {
    std::scoped_lock lock{mutex};
    const MlbArt::Font* f = Open() ? LoadFont(font) : nullptr;
    return f ? f->Advance(text, px) : 0;
}

std::optional<Image> Store::Heading(std::string_view text, float px, float rim, float drop, std::uint32_t max_w,
                                    std::string_view font) {
    const auto face = FontText(font, text, px, TextFill, HeadingRim, rim);
    const auto shadow = FontText(font, text, px, HeadingRim, HeadingRim, rim);
    if (!face || !shadow)
        return std::nullopt;
    const int d = static_cast<int>(std::lround(drop));
    Image out = MlbArt::Blank(face->w + d, face->h + d);
    MlbArt::Blit(out, *shadow, d, d);
    MlbArt::Blit(out, *face, 0, 0);
    return out.w > max_w ? MlbArt::Scale(out, max_w, out.h) : out;
}

std::optional<Image> Store::Make(std::string_view key) {
    if (auto field = MakeField(key))
        return field;
    if (key.starts_with("chart/"))
        return MakeChart(key);
    if (key.starts_with("chal/"))
        return MakeChallenge(key.substr(5));
    if (key.starts_with("item/"))
        return MakeItem(key.substr(5));
    if (key.starts_with("plug/"))
        return MakePlug(key.substr(5));
    if (key.starts_with("mission/"))
        return MakeMission(key.substr(8));
    if (key.starts_with("set/"))
        return MakeSettings(key.substr(4));
    if (key.starts_with("battle/"))
        return MakeBattle(key.substr(7));
    if (key == "icon/chart")
        return Chart();
    if (key == "icon/fast_on" || key == "icon/fast_off")
        return FastIcon(key == "icon/fast_on");
    if (key == "icon/warp")
        return WarpIcon();
    if (key.starts_with("icon/"))
        return DrawIcon(key.substr(5));
    std::scoped_lock lock{mutex};
    if (!Open())
        return std::nullopt;
    if (key == "sea/back" || key == "sea/front") {
        const auto wave = Texture(Ui + "Loading/Textures/UiTX_Loading_LongWave.uasset");
        if (!wave || wave->w != 1080 || wave->h != 320)
            return std::nullopt;
        Image strip = MlbArt::Crop(*wave, 0, key == "sea/back" ? 0 : 160, 1080, 160);
        if (key == "sea/front") {
            // the ripples ride on the front sea (a whole number of them per strip, so it still tiles)
            const auto ripple = Ripple();
            if (!ripple)
                return std::nullopt;
            for (std::uint32_t k = 0; k < 1080 / RippleStep; ++k)
                MlbArt::Blit(strip, *ripple, static_cast<int>(k * RippleStep + RippleStep / 4) - static_cast<int>(RippleOutW / 2),
                             RippleRows[k % 2] - static_cast<int>(RippleOutH / 2));
        }
        return strip;
    }
    if (key == "bg/menu") {
        const auto bg = Texture(Ui + "MainMenu/Textures/UiTX_SubMenuBG.uasset");
        if (!bg || bg->w != MenuBgW || bg->h != MenuBgH)
            return std::nullopt;
        const std::uint32_t scaled_w = MenuBgW * PageH / MenuBgH;
        Image page = MlbArt::Crop(MlbArt::Scale(*bg, scaled_w, PageH), static_cast<int>(scaled_w - PageW) / 2, 0, PageW, PageH);
        for (std::uint32_t d = 0; d < RimW; ++d) {
            const float f = 1 - static_cast<float>(d) / RimW, a = RimAlpha * f * f;
            for (std::uint32_t y = 0; y < PageH; ++y)
                for (const std::uint32_t x : {d, PageW - 1 - d}) {
                    std::uint8_t* px = &page.rgba[(static_cast<std::size_t>(y) * PageW + x) * 4];
                    px[0] = static_cast<std::uint8_t>(px[0] + (RimInk.r - px[0]) * a + 0.5f);
                    px[1] = static_cast<std::uint8_t>(px[1] + (RimInk.g - px[1]) * a + 0.5f);
                    px[2] = static_cast<std::uint8_t>(px[2] + (RimInk.b - px[2]) * a + 0.5f);
                }
        }
        return page;
    }
    if (key == "island") {
        const auto prop = Texture(Ui + "Loading/Textures/UiTX_Loading_Prop.uasset");
        if (!prop || prop->w != 640 || prop->h != 640)
            return std::nullopt;
        return MlbArt::Scale(MlbArt::Crop(*prop, 3, 24, 314, 270), IslandW, IslandH);
    }
    if (key.starts_with("title/logo/")) {
        const Language* lang = FindLanguage(key.substr(11));
        const auto logo = lang ? Texture(Ui + "Title/Textures/UiTX_TitleLogo_" + std::string{lang->logo} + ".uasset") : std::nullopt;
        if (!logo)
            return std::nullopt;
        // whole, so every language's logo keeps the same box (the ink spans x 42..1277 of 1320)
        return MlbArt::Scale(*logo, LogoW, LogoH);
    }
    if (key.starts_with("title/btn/") && key.size() > 12 && key[key.size() - 2] == '/') {
        // Continue, New Game, and the autosave notice's OK
        constexpr std::array<std::string_view, 3> Labels{"MES_SYS_UI_TITLE_MODESELECT_01", "MES_SYS_UI_TITLE_MODESELECT_02", "MES_SYS_OK"};
        const int index = key.back() - '0';
        const Language* lang = FindLanguage(key.substr(10, key.size() - 12));
        if (!lang || index < 0 || index >= static_cast<int>(Labels.size()))
            return std::nullopt;
        const auto text = Text(lang->culture, Labels[static_cast<std::size_t>(index)]);
        const MlbArt::Font* font = LoadFont(lang->font);
        const auto sheet = Texture(Ui + "Balloon/Textures/UiTX_Balloon_DialogBtn.uasset");
        if (!text || !font || !sheet || sheet->w != 660 || sheet->h != 92)
            return std::nullopt;
        // the dialog button's selected (yellow) half, stretched between its ends
        Image button = MlbArt::SliceH(MlbArt::Scale(MlbArt::Crop(*sheet, 330, 0, 330, 92), 430, ButtonH), 60, 140, ButtonW);
        Image label = font->Text(*text, 66, TextFill, TextOutline, 6);
        if (label.w > ButtonW - 95)
            label = MlbArt::Scale(label, ButtonW - 95, label.h * (ButtonW - 95) / label.w);
        MlbArt::Blit(button, label, (static_cast<int>(ButtonW) - static_cast<int>(label.w)) / 2,
                     (static_cast<int>(ButtonH) - static_cast<int>(label.h)) / 2);
        return button;
    }
    return std::nullopt;
}

} // namespace MlbAssets
