// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Ocean Map section's pictures and data: chart/lit and chart/dark (the game's chart paper in its explored and
// unexplored looks) and the drift tables.
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "mlb_assets.h"
#include "mlb_chart.h"
#include "mlb_ship_art.h"

namespace MlbAssets {
namespace {

const std::string Drift = "Vermillion/Content/Database/DriftIsland/";
const std::string Field = "Vermillion/Content/Resources/Drift/Field/Textures/";
// half the paper's 4096 x 2880
constexpr std::uint32_t ChartW = 2048, ChartH = 1440;
// the chart icons' atlases: the landmark reefs (128 px cells, 8 across), the islands and the ship (280 px, 4 across)
const std::string ReefArt = "NauticalChart/Textures/UiTX_NauticalChart_Icon_RockReef", IslandArt = "Common/Textures/UiTX_Icon_Island_Large";
constexpr std::uint32_t ReefCell = 128, ReefCells = 8, IslandCell = 280, IslandCells = 4;
// the ship's pictures facing up, right, down, left (NauticalChart3DIslandShipActor's cells by heading)
constexpr std::uint32_t ShipCells[4]{3, 5, 2, 4};
// the world's name board: a square marker as wide as the board (picture px across)
constexpr std::uint32_t WorldSide = 512;
// the reef markers' world size (the biggest reef's): a smaller reef's picture is padded to it
constexpr float ReefBox = 340;
// the section's frame: a green ring around the map's rect (the page's 46..1194 x 46..786), drawn on a picture placed at
// FrameAt
constexpr int FrameAt = 34, FrameW = 1172, FrameH = 764;
constexpr MlbArt::Rgba FrameGreen{0x2A, 0x8C, 0x2E};
// the ship's poses for a speed burst and a warp's jump (squashed or stretched about the waterline, in the water or out of
// it), seen only for a moment so drawn smaller; the water pictures' side (MlbShipArt::WaterSpan ship sizes)
struct ShipPose {
    std::string_view name;
    float sx, sy;
    bool aloft;
};
constexpr ShipPose ShipPoses[]{{"stretch", 1.14f, 0.9f, false}, {"rebound", 0.95f, 1.05f, false}, {"squash", 1.12f, 0.86f, false},
                               {"launch", 0.9f, 1.15f, true}, {"air", 1, 1, true}};
constexpr std::uint32_t PoseSide = 160, WaterSide = 224;
// the toast's dark pill (the box the section lays it in)
constexpr MlbArt::Rgba ToastBack{0x07, 0x12, 0x30, 0xE0};
constexpr std::uint32_t ToastW = 900, ToastH = 72;

int Number(std::string_view s) {
    int v = -1;
    for (const char c : s)
        v = c >= '0' && c <= '9' ? (v < 0 ? 0 : v) * 10 + (c - '0') : v;
    return v;
}

} // namespace

MlbChart::Data Store::ChartData() {
    MlbChart::Data data;
    const auto table = [&](const char* name) { return Package(Drift + name + ".uasset"); };
    if (const auto p = table("DriftLineDb"))
        data.lines = MlbTables::DriftLines(*p);
    if (const auto p = table("DriftConnectDb"))
        data.connects = MlbTables::DriftConnects(*p);
    if (const auto p = table("DriftSeaAreaDb"))
        data.seas = MlbTables::DriftSeas(*p);
    if (const auto p = table("DriftIslandDb"))
        data.islands = MlbTables::DriftIslands(*p);
    if (const auto p = table("DriftUniqueObjectDb"))
        data.uniques = MlbTables::DriftUniques(*p);
    if (const auto p = table("DriftIconDb"))
        data.icons = MlbTables::DriftIcons(*p);
    return data;
}

std::optional<Image> Store::MakeChart(std::string_view key) {
    // the section's pictures: the ship by heading afloat (chart/ship/<0 up..3 left>[/<pose>]) and the water under it
    // (chart/water/<heading>/<still|normal|fast>/<frame>, chart/shadow, chart/splash/<frame>), a reef
    // (chart/reef/<cell>/<world size>), an island (chart/island/<cell>), the lighthouse pin, the world's name
    // (chart/world/<lang>), the frame
    const auto cell = [&](int h) {
        return h >= 0 && h < 4 ? UiRegion(IslandArt, ShipCells[h] % IslandCells * IslandCell, ShipCells[h] / IslandCells * IslandCell, IslandCell, IslandCell)
                               : std::nullopt;
    };
    if (key.starts_with("chart/ship/")) {
        std::string_view rest = key.substr(11);
        const auto slash = rest.find('/');
        const auto pic = cell(Number(rest.substr(0, slash)));
        if (!pic || slash == std::string_view::npos)
            return pic ? std::optional{MlbShipArt::Afloat(*pic)} : std::nullopt;
        const std::string_view pose = rest.substr(slash + 1);
        const auto it = std::find_if(std::begin(ShipPoses), std::end(ShipPoses), [&](const ShipPose& p) { return p.name == pose; });
        if (it == std::end(ShipPoses))
            return std::nullopt;
        return MlbArt::Scale(it->aloft ? MlbShipArt::Aloft(*pic, it->sx, it->sy) : MlbShipArt::Afloat(*pic, it->sx, it->sy), PoseSide, PoseSide);
    }
    if (key.starts_with("chart/water/")) {
        std::string_view rest = key.substr(12);
        const int h = Number(rest.substr(0, rest.find('/')));
        rest = rest.substr(std::min(rest.size(), rest.find('/') + 1));
        const std::string_view sail = rest.substr(0, rest.find('/'));
        const int frame = std::max(0, Number(rest.substr(std::min(rest.size(), rest.find('/') + 1))));
        const auto pic = cell(h);
        if (!pic || (sail != "still" && sail != "normal" && sail != "fast"))
            return std::nullopt;
        return MlbShipArt::Water(*pic, h, sail == "fast" ? MlbShipArt::Sail::Fast : sail == "normal" ? MlbShipArt::Sail::Normal : MlbShipArt::Sail::Still,
                                 frame, WaterSide);
    }
    // a warp flies the ship across, seen from the side
    if (key == "chart/shadow")
        return cell(1) ? std::optional{MlbShipArt::Shadow(*cell(1), WaterSide)} : std::nullopt;
    if (key.starts_with("chart/splash/"))
        return cell(1) ? std::optional{MlbShipArt::Splash(*cell(1), Number(key.substr(13)), WaterSide)} : std::nullopt;
    if (key.starts_with("chart/world/")) {
        const auto board = UiTexture("NauticalChart/Textures/UiTX_NauticalChart_ConnectalLand_" + std::string{key.substr(12)});
        if (!board || !board->w)
            return std::nullopt;
        const auto h = std::max(1u, WorldSide * board->h / board->w);
        Image out = MlbArt::Blank(WorldSide, WorldSide);
        MlbArt::Blit(out, MlbArt::Scale(MlbChart::Tinted(*board, MlbChart::Tint::WorldName), WorldSide, h), 0, static_cast<int>(WorldSide - h) / 2);
        return out;
    }
    if (key.starts_with("chart/reef/")) {
        std::string_view rest = key.substr(11);
        const auto slash = rest.find('/');
        const int cell = Number(rest.substr(0, slash)), size = slash == std::string_view::npos ? -1 : Number(rest.substr(slash + 1));
        const auto pic = cell >= 0 && size > 0 ? UiRegion(ReefArt, cell % ReefCells * ReefCell, cell / ReefCells * ReefCell, ReefCell, ReefCell)
                                               : std::nullopt;
        if (!pic)
            return std::nullopt;
        const auto side = static_cast<std::uint32_t>(std::lround(ReefCell * ReefBox / static_cast<float>(size)));
        Image out = MlbArt::Blank(side, side);
        MlbArt::Blit(out, *pic, static_cast<int>(side - ReefCell) / 2, static_cast<int>(side - ReefCell) / 2);
        return out;
    }
    if (key.starts_with("chart/island/")) {
        const int cell = Number(key.substr(13));
        return cell >= 0 ? UiRegion(IslandArt, cell % IslandCells * IslandCell, cell / IslandCells * IslandCell, IslandCell, IslandCell) : std::nullopt;
    }
    if (key == "chart/pin")
        return UiTexture("NauticalChart/Textures/UiTX_Tmp_MistSurvey");
    if (key.starts_with("chart/toast/")) {
        // chart/toast/<unavailable|pick|again|trip>/<lang>: the game's own "can't go there yet" for a current, the warp's
        // "select a current first", a picked current's "tap it again to confirm" or a second tap's "trip confirmed", in a
        // dark pill
        std::string_view rest = key.substr(12);
        const auto slash = rest.find('/');
        const Language* lang = slash == std::string_view::npos ? nullptr : FindLanguage(rest.substr(slash + 1));
        if (!lang)
            return std::nullopt;
        const std::string_view kind = rest.substr(0, slash);
        const std::optional<std::string> text = kind == "unavailable" ? GameText(lang->culture, "MES_SYS_UI_TOAST_SEA_CHART_01")
                                                : kind == "again"     ? std::optional{std::string{TapAgain(lang->culture)}}
                                                : kind == "trip"      ? std::optional{std::string{TripConfirmed(lang->culture)}}
                                                                      : std::optional{std::string{PickFirst(lang->culture)}};
        const auto line = text ? FontText(BodyFace(lang->culture), *text, 34, MlbArt::Rgba{0xFF, 0xFF, 0xFF}) : std::nullopt;
        if (!line)
            return std::nullopt;
        const float w = std::min<float>(line->w + 56.0f, ToastW), h = static_cast<float>(ToastH);
        MlbArt::Canvas pill(ToastW, ToastH, 1, 2);
        const auto box = MlbArt::RoundRect((ToastW - w) / 2, 0, (ToastW + w) / 2, h, h / 2);
        pill.Fill(box, ToastBack, ToastBack);
        Image out = pill.Finish();
        const Image fitted = line->w > ToastW - 56 ? MlbArt::Scale(*line, ToastW - 56, line->h * (ToastW - 56) / line->w) : *line;
        MlbArt::Blit(out, fitted, static_cast<int>(ToastW - fitted.w) / 2, static_cast<int>(ToastH - fitted.h) / 2);
        return out;
    }
    if (key == "chart/frame") {
        MlbArt::Canvas ring(FrameW, FrameH, 1, 2);
        const auto r = MlbArt::RoundRect(46 - 5.0f - FrameAt, 46 - 5.0f - FrameAt, 1194 + 5.0f - FrameAt, 786 + 5.0f - FrameAt, 16);
        ring.Stroke(r, 12, FrameGreen, true);
        return ring.Finish();
    }
    // chart/lit[/<width>], chart/dark[/<width>]
    const bool lit = key.starts_with("chart/lit");
    if (!lit && !key.starts_with("chart/dark"))
        return std::nullopt;
    std::uint32_t chart_w = ChartW;
    if (const auto slash = key.find('/', 6); slash != std::string_view::npos)
        chart_w = static_cast<std::uint32_t>(std::clamp(std::atoi(std::string{key.substr(slash + 1)}.c_str()), 256, 4096));
    const std::uint32_t chart_h = chart_w * ChartH / ChartW;
    std::optional<Image> paper, waves, edge;
    {
        std::scoped_lock lock{mutex};
        if (!Open() || !(paper = Texture(Field + (lit ? "DrTX_NauticalChart_Paper_01.uasset" : "DrTX_NauticalChart_Paper_02.uasset"))))
            return std::nullopt;
        if (lit)
            waves = Texture(Field + "DrTX_NauticalChart_Ocean_WavePattern.uasset");
        edge = Texture(Field + "DrTX_NauticalChart_Paper_mask.uasset");
    }
    const Image* edge_mask = edge ? &*edge : nullptr;
    return lit ? MlbChart::Lit(*paper, waves ? &*waves : nullptr, edge_mask, chart_w, chart_h) : MlbChart::Dark(*paper, edge_mask, chart_w, chart_h);
}

} // namespace MlbAssets
