// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Xenoblade Chronicles 3 module: ABI glue.
//   xc3_assets.{h,cpp}  region map pictures and areas from the player's romfs (bf3.arh/ard)
//   xc3_fog.{h,cpp}     the area map's explored-cells fog
//   xc3_layout.h        Ver. 2.2.0 memory layout
//   xc3_locate.{h,cpp}  finds the player, the quest points and the quest menu state in memory
//   xc3_progress.{h,cpp} quest states, the tracked quest, the inventory and the fog, with the
//                       quest, item, card and location texts
//   xc3_probe.{h,cpp}   development probe (XC3_PROBE builds only)
// Supported build: Ver. 2.2.0, main 82D187FE9EF9BE921B8E1B1CDDF7BD28.
// Images: module:xc3:map/<floor>[~<variants>][@<fog hash>] (a floor's map, fogged in fogged
// regions; <variants> is the bit set of the story's changes to it that are drawn),
// module:xc3:hd/<floor>/<cx>_<cz>[@<fog hash>] (a full-resolution detail chunk),
// module:xc3:blank (1 px, clear), module:xc3:mapbg (the unexplored backdrop), module:xc3:arrow,
// module:xc3:goal, module:xc3:tracked, module:xc3:pin (the user marker, its tip at the
// centre), module:xc3:check, module:xc3:mini/<col>_<row> (the
// game's minimap icons), module:xc3:lmicon/<col>_<row> (a minimap icon, no disc or ring),
// module:xc3:face/<member id>, module:xc3:role/<role>, module:xc3:font_atlas,
// module:xc3:panel / module:xc3:shade (panel gradients).
// Data: module:xc3:areas (the map.areas JSON), module:xc3:font (the game font, for decode_font).
// Actions: items_tab (the item category, xc3_progress.h order), items_sort (xc3::ItemSort),
// quick_save (the game's autosave, through the guest helper), helper_ping, quest_tab (QuestTab),
// quest_select (a quest row), quest_track (activate / deactivate the selected quest, through the
// guest helper), cpd_prev / cpd_next (the colony), cpd_pick (a card row), map_filter (MapFilter:
// toggles a map chip), party_pick (a party row) / kit_back, acc_slot (opens the picker for an
// accessory slot), acc_pick (a picker row) / acc_remove (equip or take off, through the guest
// helper), acc_close, mark_arm (arms or disarms Marker) / mark_tap (the map was tapped: while
// armed, places the floor's user marker there, through the guest helper) / mark_remove (the
// marker was tapped: while armed, removes it, through the guest helper), travel_open (opens or
// closes the skip travel list) / travel_pick (a row) / travel_go (travels to the row picked,
// through the guest helper), floors_open (opens or closes the Regions list) / floor_pick (a row:
// shows that floor's map) / view_here (back to the player's floor), world_open (shows or leaves
// the world map) / world_tap (the world map was tapped: a discovered region opens its map).
// Published: xc3.area (floor), xc3.area_title, xc3.px / xc3.py (marker, y = -z), xc3.heading
// (degrees clockwise from north, from the movement), xc3.map_on; xc3.goal_x / _y / _icon / _on
// (the main story's objective), xc3.tracked_x / _y / _icon / _on (the tracked side quest's);
// xc3.fl.<floor> (1 for the floor shown), xc3.base (its fogged map), xc3.hd.<floor>.<cx>_<cz>
// (its detail chunks), xc3.lm.<group>.<i>.x / y / icon (discovered locations, by the game's own
// discovered flags; group is secret, landmark (with the rest spots), colony or location),
// xc3.um_x / _y / _icon / _on (the floor's user marker), xc3.mark.can / armed (the Marker
// button), xc3.tv.can / on / count / sel / go / wait / pick and xc3.tv.<i>.name / kind (the skip
// travel list), xc3.fv.can / on / count / sel / home / away / back and xc3.fv.<i>.name / here
// (the maps list and whether another floor's map is shown), xc3.wm.can / on / base (the world
// map and its picture), xc3.ar.<i> (1 for a discovered area
// name, i = the
// GameText::Landmarks() index), xc3.filt.secret / landmark / colony / location / quest (1 while
// that map chip is on), xc3.um_x / _y / _icon / _on (the floor's user marker, the game's own),
// xc3.mark.can / armed (the Marker button);
// xc3.party_on, xc3.p<0-5>.on / name / role / role_id / role_icon / face / lv / hp / hp_max;
// xc3.kit.on (1 while a party member's class is open), xc3.k.ready / name / class / rank / cp,
// xc3.k.talent (talent art), xc3.k.ac and xc3.k.a.<i> (arts), xc3.k.sc and xc3.k.s.<i> (skills),
// xc3.k.c.<0-2> / .set (the accessory slots); xc3.acc.on / slot / title / worn / sel / can / busy
// / count, xc3.acc.<i>.name / n / who (the accessory picker for a slot: what is held, how many,
// and who wears one);
// xc3.q.on / tab / count / done / sel, xc3.q.<i>.name / lv / icon / tracked / done (the tab's
// quests), xc3.qd.on / name / icon / lv / summary / done / cc / exp / gold / sp / rc / none,
// xc3.qd.c.<j>.text / done (conditions), xc3.qd.r.<j>.name / n (item rewards), xc3.qd.activate /
// deactivate / busy (its Y) for the selected quest; xc3.save.can / state, xc3.notice / notice.on
// (the last save or quest change's outcome), xc3.helper.*; xc3.cd.on / colony / ci / cn / count / sel, xc3.cd.<i>.req / have / need / full (the
// colony's cards), xc3.cdd.on / req / reward / ic, xc3.cdd.i.<j>.name / where / have / need / ok
// (the selected card; where is the region it grows in); xc3.it.on / tab / sort / count /
// c<category>, xc3.it.<i>.name / n (the chosen
// category's items in the chosen order, names in their rarity's colour markup).

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "xc3_assets.h"
#include "xc3_chars.h"
#include "xc3_fog.h"
#include "xc3_helper_mailbox.h"
#include "xc3_items.h"
#include "xc3_layout.h"
#include "xc3_locate.h"
#include "xc3_progress.h"
#if XC3_PROBE
#include "xc3_probe.h"
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <fmt/format.h>

namespace {
using namespace dsmod_sdk::int_types;

constexpr u64 TitleId = UINT64_C(0x010074F013262000);
constexpr u8 BuildId[16]{0x82, 0xD1, 0x87, 0xFE, 0x9E, 0xF9, 0xBE, 0x92,
                         0x1B, 0x8E, 0x1B, 0x1C, 0xDD, 0xF7, 0xBD, 0x28};
constexpr std::string_view ImagePrefix = "module:xc3:map/";
constexpr std::string_view AreasKey = "module:xc3:areas";

EdenDsmodBool SupportsBuild(const char* build_id) {
    if (!build_id || std::strlen(build_id) < 32)
        return EDEN_DSMOD_FALSE;
    for (int i = 0; i < 16; ++i) {
        unsigned v = 0;
        for (int k = 0; k < 2; ++k) {
            const char c = build_id[2 * i + k];
            const int d = c >= '0' && c <= '9'   ? c - '0'
                          : c >= 'A' && c <= 'F' ? c - 'A' + 10
                          : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                                 : -1;
            if (d < 0)
                return EDEN_DSMOD_FALSE;
            v = v << 4 | unsigned(d);
        }
        if (v != BuildId[i])
            return EDEN_DSMOD_FALSE;
    }
    return EDEN_DSMOD_TRUE;
}

constexpr std::string_view ArrowKey = "module:xc3:arrow";
constexpr std::string_view GoalKey = "module:xc3:goal";
constexpr std::string_view TrackedKey = "module:xc3:tracked";
constexpr std::string_view FontKey = "module:xc3:font";
constexpr std::string_view FontAtlasKey = "module:xc3:font_atlas";
constexpr std::string_view FacePrefix = "module:xc3:face/";
constexpr std::string_view RolePrefix = "module:xc3:role/";
constexpr std::string_view PanelKey = "module:xc3:panel";
constexpr std::string_view ShadeKey = "module:xc3:shade";
constexpr std::string_view MiniPrefix = "module:xc3:mini/";
constexpr std::string_view BlankKey = "module:xc3:blank";
constexpr std::string_view MapBgKey = "module:xc3:mapbg";
constexpr std::string_view CheckKey = "module:xc3:check";
constexpr std::string_view RingPrefix = "module:xc3:lmicon/";
// "module:xc3:gmk/<n>": the n-th cell of icon_field, the area map's gimmick icons.
constexpr std::string_view GimmickPrefix = "module:xc3:gmk/";
constexpr u32 FieldCell = 72, FieldCols = 6;
constexpr std::string_view DetailPrefix = "module:xc3:hd/";
constexpr std::string_view PinKey = "module:xc3:pin";
// The world map picture: "module:xc3:world/<discovered regions, hex>_<the player's region>".
constexpr std::string_view WorldPrefix = "module:xc3:world/";
// The game's own menu pictures. "ui/<name>": a /menu/image element, its stretchable pieces put
// together; "~a" after the name turns a picture the game adds onto the screen into one with
// alpha, "@x,y,w,h" cuts a part out. "cell/<sheet>/<w>x<h>/<n>": the n-th cell of an icon sheet,
// counted along its rows. "grad/<AARRGGBB>/<AARRGGBB>[/h]": a top-to-bottom (or left-to-right)
// blend of two colours.
constexpr std::string_view UiPrefix = "module:xc3:ui/";
constexpr std::string_view CellPrefix = "module:xc3:cell/";
constexpr std::string_view GradPrefix = "module:xc3:grad/";
constexpr u32 WorldW = 1200, WorldH = 720;
/// The world map's regions in the game's order (xc3_layout.h MarkerRegion::index): the highlight
/// sprite /menu/image/mnu114_sel_<sprite> and where its top left sits on the world picture
/// (/menu/image/strm_world_thumb01 / 03, WorldW x WorldH). Aetia and Fornis were measured on the
/// game's own screen; the rest by matching each sprite's outline to the picture.
struct WorldRegion {
    const char* sprite;
    u16 x, y;
};
constexpr WorldRegion WorldRegions[]{{"01a", 394, 44},  {"02", 331, 228}, {"03", 72, 126},
                                     {"04", 877, 271},  {"05", 687, 61},  {"06", 1035, 55},
                                     {"07", 788, 50},   {"08", 677, 214}, {"09", 870, 102}};
// Origin: once it is discovered the picture is the late one (Origin risen, the castle on Aetia).
constexpr u32 WorldOrigin = 7;

// icon_map_mini: 48 px cells, ten per row; (0, 0) the player arrow. Row 2: the story's, a hero
// quest's and a side quest's objective, then the same three as the tracked quest.
constexpr u32 MiniCell = 48;
constexpr u32 MiniHero = 1, MiniQuestRow = 2;
// The user marker's pin.
constexpr u32 MiniPinCol = 9, MiniPinRow = 2;
// icon_chara_battle: 80 px cells, six per row; members 1-6 (Noah .. Sena) are row 0.
constexpr u32 FaceCell = 80, FaceCols = 6;
// icon_role: 48 px cells in role order (1 defender, 2 attacker, 3 healer).
constexpr u32 RoleCell = 48;
constexpr u32 RoleCount = 3;

/// A `w` x `h` fill of #0A1424 whose alpha runs from `a0` to `a1`, left to right or top to bottom.
xc3::Image MakeGradient(u32 w, u32 h, bool vertical, u8 a0, u8 a1) {
    xc3::Image img{w, h, std::vector<u8>(size_t(w) * h * 4)};
    const u32 n = vertical ? h : w;
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x) {
            const float t = float(vertical ? y : x) / float(std::max<u32>(1, n - 1));
            const float s = t * t * (3 - 2 * t);
            u8* d = &img.rgba[(size_t(y) * w + x) * 4];
            d[0] = 0x0A;
            d[1] = 0x14;
            d[2] = 0x24;
            d[3] = u8(std::lround(a0 + (float(a1) - a0) * s));
        }
    return img;
}

/// A blend from `from` to `to` (AARRGGBB), top to bottom or left to right.
xc3::Image MakeBlend(u32 from, u32 to, bool vertical) {
    const u32 w = vertical ? 4 : 256, h = vertical ? 256 : 4;
    xc3::Image img{w, h, std::vector<u8>(size_t(w) * h * 4)};
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x) {
            const float t = float(vertical ? y : x) / 255.0f;
            u8* d = &img.rgba[(size_t(y) * w + x) * 4];
            for (u32 c = 0; c < 4; ++c) {
                // AARRGGBB: red is bits 16-23, alpha 24-31.
                const u32 shift = c == 3 ? 24 : 16 - 8 * c;
                const float a = float((from >> shift) & 0xFF), b = float((to >> shift) & 0xFF);
                d[c] = u8(std::lround(a + (b - a) * t));
            }
        }
    return img;
}

/// A picture the game adds onto the screen (black is nothing) as one with alpha: each pixel's
/// brightest channel becomes its alpha.
void AlphaFromLight(xc3::Image& img) {
    for (size_t i = 0; i + 3 < img.rgba.size(); i += 4) {
        u8* d = &img.rgba[i];
        const u32 light = std::max({d[0], d[1], d[2]}) * u32(d[3]) / 255;
        for (u32 c = 0; c < 3 && light; ++c)
            d[c] = u8(std::min<u32>(255, u32(d[c]) * 255 / light));
        d[3] = u8(light);
    }
}

/// The key of a cell of one of the game's icon sheets.
std::string CellKey(std::string_view sheet, u32 w, u32 h, u32 index) {
    return fmt::format("{}{}/{}x{}/{}", CellPrefix, sheet, w, h, index);
}

/// The menu's item icon (40 px cells), skill icon (64 px) and art icon (48 px) sheets, the rarity
/// pips (grey, gold, purple) and the glow under a rare or legendary item's icon.
std::string ItemIconKey(u32 cell) {
    return CellKey("icon_item", 40, 40, cell);
}
/// A gem on the menu's gem sheet (96 px cells: blue, red, green, orange, then their unlit
/// outlines) and its level's numeral (48 px cells).
std::string GemKey(u32 colour, bool lit) {
    return CellKey("icon_gem02", 96, 96, std::min<u32>(colour, 3) + (lit ? 0 : 4));
}
std::string GemLevelKey(u32 level) {
    return level ? CellKey("icon_gemlv", 48, 48, std::min<u32>(level, 10) - 1)
                 : std::string("module:xc3:blank");
}
std::string RarityPipsKey(u32 rarity) {
    return CellKey("icon_rarity02", 72, 32, std::min<u32>(rarity, 2));
}
std::string RarityGlowKey(u32 rarity) {
    // The sheet's cells are 48 x 40 (none, gold, purple), the glow in their top 24 rows.
    return rarity ? fmt::format("{}icon_rarity@{},0,48,24", UiPrefix, 48 * std::min<u32>(rarity, 2))
                  : std::string("module:xc3:blank");
}
const char* RarityWord(u32 rarity) {
    return rarity == 0 ? "Common" : rarity == 1 ? "Rare" : "Legendary";
}

/// The user marker: the game's pin in the top half of a square twice its size, its lowest
/// drawn row on the middle line, so that the picture's centre, which the map puts on the marked
/// spot, is the pin's tip.
xc3::Image MakePin(const xc3::Image& pin) {
    xc3::Image img{pin.w * 2, pin.h * 2, std::vector<u8>(size_t(pin.w) * 2 * pin.h * 2 * 4)};
    u32 rows = pin.h;
    const auto drawn = [&](u32 y) {
        for (u32 x = 0; x < pin.w; ++x)
            if (pin.rgba[(size_t(y) * pin.w + x) * 4 + 3] > 96)
                return true;
        return false;
    };
    while (rows > 1 && !drawn(rows - 1))
        --rows;
    for (u32 y = 0; y < rows; ++y)
        std::copy_n(&pin.rgba[size_t(y) * pin.w * 4], size_t(pin.w) * 4,
                    &img.rgba[(size_t(y + pin.h - rows) * img.w + pin.w / 2) * 4]);
    return img;
}

/// The objective marker: a red hexagon with a white rim and a white "!", like the game's.
xc3::Image MakeGoal() {
    constexpr u32 N = 96, SS = 4;
    xc3::Image img{N, N, std::vector<u8>(N * N * 4)};
    const auto hex_dist = [](float x, float y) {
        // Pointy-top hexagon of circumradius 1: the largest of three slab distances.
        const float ax = std::fabs(x), ay = std::fabs(y);
        return std::max(ax / 0.8660254f, (ax * 0.5f + ay * 0.8660254f) / 0.8660254f);
    };
    const auto bang = [](float x, float y) {
        return (std::fabs(x) < 0.11f && y > -0.52f && y < 0.18f) ||
               (std::fabs(x) < 0.11f && y > 0.32f && y < 0.52f);
    };
    for (u32 y = 0; y < N; ++y)
        for (u32 x = 0; x < N; ++x) {
            float a = 0, r = 0, g = 0, b = 0;
            for (u32 sy = 0; sy < SS; ++sy)
                for (u32 sx = 0; sx < SS; ++sx) {
                    const float fx = ((x + (sx + 0.5f) / SS) / N) * 2 - 1;
                    const float fy = ((y + (sy + 0.5f) / SS) / N) * 2 - 1;
                    const float d = hex_dist(fx, fy);
                    if (d > 0.96f)
                        continue;
                    const bool white = d > 0.8f || bang(fx, fy);
                    a += 1;
                    r += white ? 1.0f : 0.86f;
                    g += white ? 1.0f : 0.16f;
                    b += white ? 1.0f : 0.14f;
                }
            u8* d = &img.rgba[(size_t(y) * N + x) * 4];
            if (a > 0) {
                d[0] = u8(255 * r / a);
                d[1] = u8(255 * g / a);
                d[2] = u8(255 * b / a);
            }
            d[3] = u8(255 * a / (SS * SS));
        }
    return img;
}

/// The player marker: a white arrow with a dark rim, pointing up (north on the map).
xc3::Image MakeArrow() {
    constexpr u32 N = 96, SS = 4;
    xc3::Image img{N, N, std::vector<u8>(N * N * 4)};
    const auto inside = [](float x, float y, float grow) {
        // Arrowhead: tip (0.5, 0.06), wings (0.14, 0.9) / (0.86, 0.9), notch (0.5, 0.68).
        const float ax[4]{0.5f, 0.86f, 0.5f, 0.14f}, ay[4]{0.06f, 0.9f, 0.68f, 0.9f};
        const auto side = [&](int i, int j) {
            const float ex = ax[j] - ax[i], ey = ay[j] - ay[i], len = std::hypot(ex, ey);
            return ((x - ax[i]) * ey - (y - ay[i]) * ex) / len;
        };
        // The outline is the union of the two triangles (tip, right, notch), (tip, notch, left).
        const bool a = side(0, 1) <= grow && side(1, 2) <= grow && side(2, 0) <= grow;
        const bool b = side(0, 2) <= grow && side(2, 3) <= grow && side(3, 0) <= grow;
        return a || b;
    };
    for (u32 y = 0; y < N; ++y)
        for (u32 x = 0; x < N; ++x) {
            u32 fill = 0, rim = 0;
            for (u32 sy = 0; sy < SS; ++sy)
                for (u32 sx = 0; sx < SS; ++sx) {
                    const float fx = (x + (sx + 0.5f) / SS) / N, fy = (y + (sy + 0.5f) / SS) / N;
                    fill += inside(fx, fy, 0.0f);
                    rim += inside(fx, fy, 0.05f);
                }
            const float f = fill / float(SS * SS), r = rim / float(SS * SS);
            u8* d = &img.rgba[(size_t(y) * N + x) * 4];
            const float shade = r > 0 ? f / r : 0;
            d[0] = u8(255 * shade + 0x10 * (1 - shade));
            d[1] = u8(255 * shade + 0x18 * (1 - shade));
            d[2] = u8(255 * shade + 0x24 * (1 - shade));
            d[3] = u8(255 * r);
        }
    return img;
}

/// Coverage of a band [r0, r1] of a disc at distance `d`, antialiased over `aa`.
float Band(float d, float r0, float r1, float aa) {
    const auto step = [aa](float e, float x) { return std::clamp((x - e) / aa + 0.5f, 0.0f, 1.0f); };
    return step(r0, d) * (1.0f - step(r1, d));
}

/// `src` over `dst`, straight alpha.
void Over(float* dst, const float* src) {
    const float a = src[3] + dst[3] * (1 - src[3]);
    for (int c = 0; c < 3; ++c)
        dst[c] = a > 0 ? (src[c] * src[3] + dst[c] * dst[3] * (1 - src[3])) / a : 0;
    dst[3] = a;
}

/// A location icon on its own. The area map draws these on a teal disc inside a bright ring;
/// that circle is left off so the pin is just the icon.
xc3::Image MakeRingIcon(const xc3::Image& icon) {
    constexpr u32 N = 72;
    xc3::Image img{N, N, std::vector<u8>(N * N * 4)};
    if (!icon.w || !icon.h)
        return img;
    const auto sample = [&](float u, float v, int c) {
        const float fx = std::clamp(u * icon.w - 0.5f, 0.0f, icon.w - 1.0f),
                    fy = std::clamp(v * icon.h - 0.5f, 0.0f, icon.h - 1.0f);
        const u32 x0 = u32(fx), y0 = u32(fy), x1 = std::min(x0 + 1, icon.w - 1),
                  y1 = std::min(y0 + 1, icon.h - 1);
        const float tx = fx - x0, ty = fy - y0;
        const auto at = [&](u32 x, u32 y) { return icon.rgba[(size_t(y) * icon.w + x) * 4 + c] / 255.0f; };
        return (at(x0, y0) * (1 - tx) + at(x1, y0) * tx) * (1 - ty) +
               (at(x0, y1) * (1 - tx) + at(x1, y1) * tx) * ty;
    };
    for (u32 y = 0; y < N; ++y)
        for (u32 x = 0; x < N; ++x) {
            const float u = (x + 0.5f) / N, v = (y + 0.5f) / N;
            const float px[4]{sample(u, v, 0), sample(u, v, 1), sample(u, v, 2), sample(u, v, 3)};
            u8* o = &img.rgba[(size_t(y) * N + x) * 4];
            for (int c = 0; c < 4; ++c)
                o[c] = u8(std::lround(std::clamp(px[c], 0.0f, 1.0f) * 255));
        }
    return img;
}

/// A teal check mark with a dark rim, for completed quests and ready card items.
xc3::Image MakeCheck() {
    constexpr u32 N = 48;
    xc3::Image img{N, N, std::vector<u8>(N * N * 4)};
    const auto seg = [](float px, float py, float ax, float ay, float bx, float by) {
        const float ex = bx - ax, ey = by - ay;
        const float t = std::clamp(((px - ax) * ex + (py - ay) * ey) / (ex * ex + ey * ey), 0.0f, 1.0f);
        return std::hypot(px - ax - t * ex, py - ay - t * ey);
    };
    for (u32 y = 0; y < N; ++y)
        for (u32 x = 0; x < N; ++x) {
            const float fx = (x + 0.5f) / N, fy = (y + 0.5f) / N;
            const float d = std::min(seg(fx, fy, 0.18f, 0.52f, 0.41f, 0.75f),
                                     seg(fx, fy, 0.41f, 0.75f, 0.84f, 0.26f));
            float px[4]{0.04f, 0.10f, 0.12f, Band(d, -1, 0.15f, 1.5f / N) * 0.85f};
            const float mark[4]{0.45f, 0.95f, 0.82f, Band(d, -1, 0.085f, 1.5f / N)};
            Over(px, mark);
            u8* o = &img.rgba[(size_t(y) * N + x) * 4];
            for (int c = 0; c < 4; ++c)
                o[c] = u8(std::lround(px[c] * 255));
        }
    return img;
}

/// The area map's backdrop where nothing is explored: soft blue-violet clouds, darker at the
/// edges.
xc3::Image MakeMapBackdrop() {
    constexpr u32 W = 620, H = 540;
    xc3::Image img{W, H, std::vector<u8>(size_t(W) * H * 4)};
    const auto hash = [](int x, int y) {
        u32 h = u32(x) * 0x8DA6B343u ^ u32(y) * 0xD8163841u;
        h ^= h >> 13;
        h *= 0x85EBCA6Bu;
        h ^= h >> 16;
        return (h & 0xFFFF) / 65535.0f;
    };
    const auto noise = [&](float x, float y) {
        const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
        float tx = x - x0, ty = y - y0;
        tx = tx * tx * (3 - 2 * tx);
        ty = ty * ty * (3 - 2 * ty);
        const float a = hash(x0, y0) + (hash(x0 + 1, y0) - hash(x0, y0)) * tx;
        const float b = hash(x0, y0 + 1) + (hash(x0 + 1, y0 + 1) - hash(x0, y0 + 1)) * tx;
        return a + (b - a) * ty;
    };
    for (u32 y = 0; y < H; ++y)
        for (u32 x = 0; x < W; ++x) {
            float n = 0, amp = 0.5f, f = 1.0f / 90;
            for (int o = 0; o < 4; ++o, amp *= 0.5f, f *= 2)
                n += amp * noise(x * f, y * f);
            const float dx = (x - W * 0.5f) / W, dy = (y - H * 0.5f) / H;
            const float v = std::clamp(n * 1.1f - 0.1f, 0.0f, 1.0f) *
                            std::clamp(1.15f - 1.6f * std::hypot(dx, dy), 0.25f, 1.0f);
            u8* o = &img.rgba[(size_t(y) * W + x) * 4];
            o[0] = u8(18 + 58 * v);
            o[1] = u8(16 + 52 * v);
            o[2] = u8(58 + 150 * v);
            o[3] = 255;
        }
    return img;
}

/// The marker heading, degrees clockwise from north (-z), from the position's movement.
struct Heading {
    float last_x = 0, last_z = 0, degrees = 0;
    bool have_last = false;
    void Update(float x, float z) {
        if (have_last) {
            const float dx = x - last_x, dz = z - last_z;
            if (dx * dx + dz * dz > 0.02f * 0.02f && dx * dx + dz * dz < 25.0f)
                degrees = std::atan2(dx, -dz) * 57.29578f;
        }
        last_x = x;
        last_z = z;
        have_last = true;
    }
};

struct QuestRow {
    u32 id = 0;
    std::string name, icon;
    u32 level = 0;
    bool tracked = false, done = false;
};

struct Condition {
    std::string text;
    bool done = false;
};

struct QuestDetail {
    std::string name, icon, summary;
    u32 level = 0, exp = 0, gold = 0, sp = 0, id = 0;
    bool done = false;
    bool tracked = false;
    bool switchable = false; ///< the quest menu's Y applies: in progress, not the main story
    std::vector<Condition> conditions;
    std::vector<std::pair<std::string, u32>> rewards; ///< item name, count
};

struct CardRow {
    std::string request;
    u32 have = 0, need = 0; ///< collectibles held (up to the number needed) / needed
};

/// A row of the accessory picker.
struct AccessoryRow {
    std::string name;
    u16 index = 0;    ///< its place in the accessory inventory
    u32 amount = 0;
    std::string who;  ///< the shown members wearing one, "" when none
    u16 id = 0;
    u8 rarity = 0;
};

struct CardItemRow {
    std::string name, where;
    u32 have = 0, need = 0;
};

using xc3::ItemRow;

/// The quest page's tabs: the quest categories, the completed quests, and (as in the game's
/// quest menu) the Collectopaedia cards, which replace the quest list and window.
enum QuestTab : u32 { TabAll, TabStory, TabHero, TabSide, TabCompleted, TabCards, QuestTabs };

/// The map page's chips, in chip order. Each gates one marker group (quests gate both quest
/// markers). Landmark category 1-4 is the same order, one earlier.
enum MapFilter : u32 {
    FiltSecret, FiltLandmark, FiltColony, FiltLocation, FiltQuest, FiltContainer, FiltEther,
    FiltTraversal, FiltOther, MapFilters
};
constexpr const char* FilterPoint[]{"xc3.filt.secret",    "xc3.filt.landmark", "xc3.filt.colony",
                                    "xc3.filt.location",  "xc3.filt.quest",    "xc3.filt.container",
                                    "xc3.filt.ether",     "xc3.filt.traversal", "xc3.filt.other"};
static_assert(std::size(FilterPoint) == MapFilters);
constexpr const char* MarkGroup[]{"secret",    "landmark", "colony",    "location",
                                  "container", "ether",    "traversal", "other"};
enum : u8 { GroupContainer = 5, GroupEther, GroupTraversal, GroupOther };
constexpr size_t MaxPerGroup = 120;
// Rows the skip-travel and maps panels show at once. gen_manifest.py: (TV_BOTTOM - TV_TOP) / TV_ROW.
constexpr s64 PanelRows = 10;

/// The map page's extras for the floor shown and the fog they were made with.
struct FloorExtras {
    std::string floor;
    u64 fog_stamp = ~u64(0), found_stamp = ~u64(0), opened_stamp = ~u64(0);
    bool with_text = false;
    u32 variants = 0; ///< the floor's map variants drawn (bit i = xc3::Floor::variants[i])
    std::string base; ///< xc3.base; "" for an unfogged floor without variants
    std::vector<std::pair<std::string, std::string>> detail; ///< xc3.hd.* point, image key
    struct Mark {
        float x, y;
        std::string icon;
        u8 category = 0; ///< its MarkGroup + 1: 1 secret, 2 landmark or rest spot, 3 colony,
                         ///< 4 location, 5 container, 6 ether channel, 7 traversal, 8 other
    };
    std::vector<Mark> marks;
    std::vector<std::string> labels; ///< the xc3.ar.* points that are on
};

/// The fog the published map keys were made with, shared with the image loader's thread.
class FogSnapshot {
public:
    std::shared_ptr<const xc3::Fog> Get() {
        std::scoped_lock lock(mutex_);
        return fog_;
    }
    void Set(std::shared_ptr<const xc3::Fog> fog) {
        std::scoped_lock lock(mutex_);
        fog_ = std::move(fog);
    }

private:
    std::mutex mutex_;
    std::shared_ptr<const xc3::Fog> fog_;
};

/// The last unfogged map of a fogged floor, so that a new fog only has to be applied again.
struct BaseCache {
    std::mutex mutex;
    std::string floor;
    std::shared_ptr<const xc3::Image> image;
};

// The host's mailbox primitives, copied out of configure()'s extension table.
struct HelperIo {
    void* userdata = nullptr;
    EdenDsmodBool (*load_u32)(void*, u32, u32*) = nullptr;
    EdenDsmodBool (*load_u64)(void*, u32, u64*) = nullptr;
    EdenDsmodBool (*store_u32)(void*, u32, u32) = nullptr;
    EdenDsmodBool (*store_u64)(void*, u32, u64) = nullptr;
};
struct HelperLoad32 {
    HelperIo io;
    bool operator()(u32 o, u32* v) const { return io.load_u32(io.userdata, o, v) == EDEN_DSMOD_TRUE; }
};
struct HelperLoad64 {
    HelperIo io;
    bool operator()(u32 o, u64* v) const { return io.load_u64(io.userdata, o, v) == EDEN_DSMOD_TRUE; }
};
struct HelperStore32 {
    HelperIo io;
    bool operator()(u32 o, u32 v) const { return io.store_u32(io.userdata, o, v) == EDEN_DSMOD_TRUE; }
};
struct HelperStore64 {
    HelperIo io;
    bool operator()(u32 o, u64 v) const { return io.store_u64(io.userdata, o, v) == EDEN_DSMOD_TRUE; }
};
using HelperClient = xc3::helper::Client<HelperLoad32, HelperLoad64, HelperStore32, HelperStore64>;

/// The guest helper's state as the module sees it. Requests are answered on the game's next frame.
struct Helper {
    using Clock = std::chrono::steady_clock;
    std::optional<HelperClient> client;
    bool dead = false;       ///< retired for the session: the helper ticked but never answered
    bool cancelled = false;  ///< the in-flight request's epoch was bumped, so the guest refuses it
    xc3::helper::Op op = xc3::helper::Op::None;
    xc3::helper::Result result = xc3::helper::Result::NotConfigured; ///< the last answer's code
    u64 value = 0;                                                   ///< and its value
    u32 beat = 0, staged_beat = 0, oks = 0, answers = 0;
    Clock::time_point beat_at{}, alive_at{}, staged_at{};
    std::string last = "absent";

    bool Ready(Clock::time_point now) const {
        return client && !dead && now - alive_at < std::chrono::milliseconds(500);
    }
    bool Stage(const xc3::helper::Request& q, Clock::time_point now) {
        if (!Ready(now) || op != xc3::helper::Op::None || !client->TryStage(q))
            return false;
        op = q.op;
        staged_beat = beat;
        staged_at = now;
        cancelled = false;
        last = "pending";
        return true;
    }
    void Upkeep(Clock::time_point now) {
        if (!client || dead)
            return;
        if (now - beat_at >= std::chrono::milliseconds(100)) {
            beat_at = now;
            if (const u32 b = client->Heartbeat(); b != beat) {
                beat = b;
                alive_at = now;
            }
        }
        if (op == xc3::helper::Op::None)
            return;
        const auto out = client->Poll();
        if (out.answered) {
            op = xc3::helper::Op::None;
            result = out.code;
            value = out.value;
            ++answers;
            last = cancelled && out.code == xc3::helper::Result::StaleEpoch
                       ? "cancelled"
                       : xc3::helper::ResultName(out.code);
            oks += out.code == xc3::helper::Result::Ok;
        } else if (beat - staged_beat > 90) {
            client->Abandon();
            op = xc3::helper::Op::None;
            dead = true;
            last = "no_answer";
            result = xc3::helper::Result::NotConfigured;
            ++answers;
        } else if (!cancelled && now - staged_at > std::chrono::seconds(1)) {
            // The game stopped ticking (paused or loading): never let the request land late.
            cancelled = client->Cancel();
        }
    }
};

struct Module {
    xc3::Assets assets;
    Heading heading;
    xc3::Locator locator;
    xc3::GameText text;
    xc3::Progress progress;
    // Rebuilt when progress, the text or a page's choice changes; published every sample.
    u64 built_generation = ~u64(0);
    bool built_with_text = false, dirty = true;
    std::vector<QuestRow> quests;
    QuestDetail quest_detail;
    bool has_detail = false;
    u32 quests_done = 0, tracked_kind = 0;
    u32 quest_tab = TabAll, selected_quest = 0;
    s64 selected_row = -1;
    std::vector<u32> colonies;     ///< colony ids that have cards, ascending
    u32 colony = 0, card = 0;      ///< indices into colonies / cards
    std::vector<u32> colony_cards; ///< the colony's indices into GameText::Cards()
    std::vector<CardRow> cards;
    std::vector<CardItemRow> card_items;
    std::string card_request, card_reward;
    u32 item_tab = 0;
    xc3::ItemSort item_sort = xc3::ItemSort::Recent;
    u32 item_sel = 0; ///< the selected row of the items page
    u32 map_filter = (1u << MapFilters) - 1; ///< a set bit shows that chip's markers
    u32 kit = 0; ///< 0 the party list, 1..6 which shown member's class is open
    u32 kit_id = 0; ///< that member's character id, 0 while unknown
    // The accessory picker: the open member's slot being changed (-1 closed) and its rows,
    // rebuilt a few times a second while it is open.
    s32 acc_slot = -1;
    std::vector<AccessoryRow> acc_rows;
    std::chrono::steady_clock::time_point acc_built_at{};
    // The open member's record as of this sample, and what else can take the arts column's
    // place: the gem picker (its slot, -1 closed, and the cell picked, -1 none), a skill's or
    // an art's description (info: 0 none, 1 + the skill slot, 101 for the talent art, 102 + the
    // arts row), the class list, the Ouroboros form.
    std::optional<xc3::Kit> kit_now;
    s32 gem_slot = -1, gem_sel = -1;
    u32 info = 0;
    bool classes_open = false, interlink_open = false;
    // What the open member's record and form say this sample, for the pickers below: the class
    // list's rows, the member's Ouroboros form and whether the game lists it under Interlink.
    std::vector<xc3::ClassEntry> class_rows;
    std::optional<xc3::Ouroboros> form;
    bool form_on = false;
    // The class list's pick (a class id, 0 none): a second tap on it changes the class.
    u32 class_sel = 0;
    // What the open art or master skill slot can take (picks_on: it is a slot that can be
    // changed here), and the one picked (-1 none): a second tap on it sets it.
    std::vector<xc3::Choice> picks;
    bool picks_on = false;
    s32 pick_sel = -1;
    // The Soul Tree in place of the Interlink panel: its rows (node ids) and the node picked
    // (0 none): a second tap on an open one acquires it.
    bool tree_open = false;
    std::vector<u32> tree_rows;
    u32 tree_sel = 0;
    size_t mark_shown[std::size(MarkGroup)]{}; ///< slots last given an icon, per MarkGroup
    std::vector<ItemRow> items;
    u32 last_tracked = 0;
    // The map fog, snapshotted at most every FogMinInterval while it keeps changing.
    FogSnapshot fog;
    u64 fog_generation = ~u64(0), fog_stamp = 0;
    std::chrono::steady_clock::time_point fog_at{};
    FloorExtras extras;
    BaseCache base_cache;
    Helper helper;
    // Save button: Requested until the helper answers, Saving while the autosave manager works.
    enum class Save : u8 { Idle, Requested, Saving, Saved, Refused } save = Save::Idle;
    u32 save_answers = 0;
    float save_since = 0; ///< the autosave manager's seconds-since-save, and when it last moved
    Helper::Clock::time_point save_ticked_at{};
    std::string save_message;
    Helper::Clock::time_point save_at{};
    // Activate / Deactivate: Requested until the quest state shows the change or the game refuses.
    enum class Track : u8 { Idle, Requested, Refused } track = Track::Idle;
    u32 track_answers = 0, track_id = 0;
    bool track_on = false;
    std::string track_message;
    Helper::Clock::time_point track_at{};
    // The user marker. Marker is armed by its button; the next map tap then places it. A tap's
    // position is in the snapshot of the sample after its action, told by @map_tap_seq.
    std::string area; ///< the floor the map shows
    bool mark_armed = false, mark_tap = false, mark_removing = false;
    s64 tap_seq = 0;
    enum class Mark : u8 { Idle, Requested, Refused } mark = Mark::Idle;
    u32 mark_answers = 0;
    std::string mark_message;
    Helper::Clock::time_point mark_at{};
    // Another floor's map: the floor shown in place of the player's ("" = the player's), the
    // player's own floor, and the floors with a discovery, listed while Regions is open.
    std::string view_area, here;
    bool floors_open = false;
    std::vector<std::string> floor_all, floor_rows; ///< every discovered floor; the ones listed
    std::string floors_region;
    // The world map, shown in place of a floor: the regions with a discovery (bit = region
    // index), the player's region, and each region sprite's alpha, kept when the picture is
    // composed so that a tap finds its region.
    bool world_open = false, world_tap = false;
    std::atomic<bool> world_ok{false};
    u32 world_found = 0;
    s32 world_here = -1;
    struct WorldMask {
        u32 w = 0, h = 0;
        std::vector<u8> alpha;
    };
    std::mutex world_mutex;
    std::array<WorldMask, std::size(WorldRegions)> world_masks;
    u64 floors_stamp = ~u64(0);
    size_t floors_places = 0;
    std::string floors_here;
    // The game's discovered flags for location row ids 1..LocationIdMax (empty until read),
    // and a stamp that moves when they change.
    std::vector<u8> found;
    u64 found_stamp = 0;
    // The container opened flags (2-bit, value 2 = taken), one snapshot of the words that hold
    // ContainerFlagBase .. ContainerFlagBase + ContainerSeqMax. Empty until the first read.
    std::vector<u8> opened;
    u64 opened_stamp = 0;
    std::string variants_floor; ///< the floor `variants` is of
    u32 variants = 0;           ///< its map variants whose conditions hold
    // Skip travel: the list of the region's discovered travel points while it is open, the
    // row picked, and the request (Requested until the helper answers).
    bool travel_open = false;
    std::vector<u32> travel_rows; ///< indices into GameText::Landmarks()
    std::string travel_region;
    u64 travel_stamp = ~u64(0);
    size_t travel_places = 0; ///< how many locations the text had when the list was made
    s32 travel_sel = -1;
    enum class Travel : u8 { Idle, Requested, Refused } travel = Travel::Idle;
    u32 travel_answers = 0;
    std::string travel_message;
    Helper::Clock::time_point travel_at{};
    // An accessory change: Requested until the helper answers.
    enum class Equip : u8 { Idle, Requested, Refused } equip = Equip::Idle;
    u32 equip_answers = 0;
    std::string equip_message;
    Helper::Clock::time_point equip_at{};
#if XC3_PROBE
    xc3::Probe probe{"/storage/emulated/0/Android/data/dev.igawa6.edenduo/files/xc3probe"};
#endif
    // Last, so that it is joined before the members it uses go away.
    std::thread text_loader;

    ~Module() {
        if (text_loader.joinable())
            text_loader.join();
    }
};

/// Closes whatever has taken the arts column's place on the member page.
void CloseSide(Module& m) {
    m.acc_slot = m.gem_slot = m.gem_sel = -1;
    m.info = 0;
    m.classes_open = m.interlink_open = m.tree_open = false;
    m.class_sel = m.tree_sel = 0;
    m.pick_sel = -1;
}

/// The gem picker's grid, like the gem menu's: a column per colour (defender, attacker, healer,
/// the rest), a colour's five kinds down it. Cells run row by row.
constexpr u32 GemColumns = 4, GemRows = 5;
constexpr u32 GemColumnBase[GemColumns]{10, 5, 15, 0};
u32 GemCellKind(u32 cell) {
    return GemColumnBase[cell % GemColumns] + cell / GemColumns;
}
u32 GemKindCell(u32 kind) {
    for (u32 c = 0; c < GemColumns; ++c)
        if (kind >= GemColumnBase[c] && kind < GemColumnBase[c] + GemRows)
            return (kind - GemColumnBase[c]) * GemColumns + c;
    return 0;
}

void* Create(const EdenDsmodHostApi* host, const char*) {
    try {
        if (!dsmod_sdk::HostAbiMatches(host) || host->title_id != TitleId || !host->is_mapped ||
            !host->read_memory || !host->read_romfs || !host->get_read_pointer ||
            std::memcmp(host->build_id, BuildId, sizeof BuildId) != 0)
            return nullptr;
        return new Module{};
    } catch (...) {
        return nullptr;
    }
}
void Destroy(void* p) {
    try {
        delete static_cast<Module*>(p);
    } catch (...) {
    }
}

std::string MiniKey(u32 col, u32 row) {
    return std::string(MiniPrefix) + std::to_string(col) + "_" + std::to_string(row);
}

std::string Hex(u64 v) {
    char s[17];
    std::snprintf(s, sizeof s, "%016llx", static_cast<unsigned long long>(v));
    return s;
}

// The minimap icon of each location category (xc3::Landmark): 0 rest spot (campfire), 1 secret
// area (swirl), 2 landmark (tower), 3 colony (ferronis), 4 location (peaks).
constexpr std::pair<u32, u32> LandmarkIcons[]{{6, 0}, {8, 0}, {2, 0}, {7, 0}, {3, 0}};

/// The marker group (MarkGroup + 1) a map gimmick's kind is drawn in.
u8 GimmickGroup(u8 kind) {
    using K = xc3::GimmickKind;
    switch (K(kind)) {
    case K::Container:
        return GroupContainer;
    case K::EtherChannel:
        return GroupEther;
    case K::Ladder:
    case K::ClimbableWall:
    case K::Grapple:
        return GroupTraversal;
    }
    return GroupOther;
}
// How near an explored cell must be for a location (or an area's name) to count as discovered:
// the game discovers a landmark from a distance, so its own cell is often unexplored.
constexpr float DiscoverRadius = 60.0f, LabelRadius = 120.0f;
constexpr auto FogMinInterval = std::chrono::seconds(5);

bool IsAreaName(u8 category) {
    return category == 5 || category == 6;
}

/// Takes a new fog snapshot when the fog changed, at most every FogMinInterval for the same floor.
void UpdateFog(Module& m) {
    if (m.progress.fog_generation() == m.fog_generation)
        return;
    const auto now = std::chrono::steady_clock::now();
    const auto& grid = m.progress.fog_grid();
    const auto old = m.fog.Get();
    if (old && grid && old->floor() == grid->floor && now - m.fog_at < FogMinInterval)
        return;
    m.fog_generation = m.progress.fog_generation();
    m.fog_at = now;
    m.fog.Set(grid ? xc3::Fog::Build(*grid, m.progress.fog()) : nullptr);
    ++m.fog_stamp;
}

/// The fog snapshot if it is the floor's; null for a floor the game keeps no fog for, or while
/// the floor's bitmap has not been read.
std::shared_ptr<const xc3::Fog> FloorFog(Module& m, const xc3::Floor& f) {
    auto fog = m.fog.Get();
    return fog && fog->floor() == f.name ? fog : nullptr;
}

/// Reads the game's discovered flags for every location row id; keeps the last ones while the
/// game data is out of reach.
void UpdateFound(Module& m, const EdenDsmodHostApi& host) {
    using namespace xc3::layout;
    constexpr u32 first = LocationFlagBase >> 5, last = (LocationFlagBase + LocationIdMax) >> 5;
    std::vector<u8> now((last - first + 1) * 4);
    const u64 block = m.progress.block();
    if (!block || !dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
                      host, block + GameFlags1 + u64(first) * 4, now.data(), now.size()))
        return;
    if (now != m.found) {
        m.found = std::move(now);
        ++m.found_stamp;
    }
}

/// The game's own answer to "has this location been discovered"; false before the flags are read.
bool Found(const Module& m, u32 id) {
    using namespace xc3::layout;
    if (id < 1 || id > LocationIdMax)
        return false;
    const u32 bit = LocationFlagBase + id - ((LocationFlagBase >> 5) << 5);
    return bit / 8 < m.found.size() && (m.found[bit / 8] >> (bit % 8) & 1);
}

/// Reads the opened flags for every container sequential id; keeps the last ones while the
/// game data is out of reach.
void UpdateOpened(Module& m, const EdenDsmodHostApi& host) {
    using namespace xc3::layout;
    constexpr u32 first = ContainerFlagBase >> 4;
    constexpr u32 last = (ContainerFlagBase + ContainerSeqMax) >> 4;
    std::vector<u8> now((last - first + 1) * 4);
    const u64 block = m.progress.block();
    if (!block || !dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
                      host, block + GameFlags2 + u64(first) * 4, now.data(), now.size()))
        return;
    if (now != m.opened) {
        m.opened = std::move(now);
        ++m.opened_stamp;
    }
}

/// The game's own answer to "has this container been opened" (its 2-bit flag is 2). False
/// before the flags are read, and for a box with no sequential id, so nothing is hidden on a guess.
bool Opened(const Module& m, u16 seq) {
    using namespace xc3::layout;
    if (!seq || seq > ContainerSeqMax || m.opened.empty())
        return false;
    constexpr u32 first = ContainerFlagBase >> 4;
    const u32 index = ContainerFlagBase + seq;
    const u32 word = (index >> 4) - first;
    if (word * 4 + 3 >= m.opened.size())
        return false;
    const u32 value = u32(m.opened[word * 4]) | u32(m.opened[word * 4 + 1]) << 8 |
                      u32(m.opened[word * 4 + 2]) << 16 | u32(m.opened[word * 4 + 3]) << 24;
    return ((value >> ((index & 15) * 2)) & 3) == 2;
}

/// Works out which of a floor's map variants the game shows now (a colony's layout once the
/// story has put it there). A flag that cannot be read leaves the floor's last answer.
void UpdateVariants(Module& m, const EdenDsmodHostApi& host, const xc3::Floor& f) {
    u32 mask = 0;
    for (size_t i = 0; i < f.variants.size() && i < 32; ++i) {
        const xc3::Condition* c = m.text.MapCondition(f.variants[i].condition);
        if (!c || c->empty())
            continue;
        const auto holds = m.progress.Holds(host, *c);
        if (!holds) {
            if (m.variants_floor == f.name)
                return;
            mask = 0;
            break;
        }
        mask |= u32(*holds) << i;
    }
    m.variants_floor = f.name;
    m.variants = mask;
}

/// Rebuilds the map extras when the floor, its variants, the fog snapshot, the discoveries or
/// the text changed.
void BuildExtras(Module& m, const std::string& area) {
    FloorExtras& e = m.extras;
    const bool with_text = m.text.ready();
    const u32 variants = m.variants_floor == area ? m.variants : 0;
    if (e.floor == area && e.fog_stamp == m.fog_stamp && e.found_stamp == m.found_stamp &&
        e.opened_stamp == m.opened_stamp && e.with_text == with_text && e.variants == variants)
        return;
    const xc3::Floor* f = m.assets.FindFloor(area);
    e = FloorExtras{};
    if (!f)
        return;
    e.floor = area;
    e.fog_stamp = m.fog_stamp;
    e.found_stamp = m.found_stamp;
    e.opened_stamp = m.opened_stamp;
    e.with_text = with_text;
    e.variants = variants;
    const bool fogged = xc3::Fog::Grid(*f).has_value();
    const auto fog = FloorFog(m, *f);
    const std::string shown = f->name + (variants ? "~" + std::to_string(variants) : "");
    if (fogged || variants)
        e.base = std::string(ImagePrefix) + shown +
                 (fog ? "@" + Hex(fog->Hash(f->min_x, f->min_z, f->max_x, f->max_z)) : "");
    if (f->level && f->base_cols) {
        const u32 n = xc3::DetailTiles(*f);
        const float side = float(n) * xc3::BaseTileUnits;
        for (u32 cz = 0; cz < (f->base_rows + n - 1) / n; ++cz)
            for (u32 cx = 0; cx < (f->base_cols + n - 1) / n; ++cx) {
                const std::string id = std::to_string(cx) + "_" + std::to_string(cz);
                std::string key = std::string(DetailPrefix) + shown + "/" + id;
                if (fog) {
                    const float x0 = f->min_x + float(cx) * side, z0 = f->min_z + float(cz) * side;
                    key += "@" + Hex(fog->Hash(x0, z0, x0 + side, z0 + side));
                }
                e.detail.emplace_back("xc3.hd." + f->name + "." + id, std::move(key));
            }
    }
    if (!with_text)
        return;
    const auto& places = m.text.Landmarks();
    for (size_t i = 0; i < places.size(); ++i) {
        const xc3::Landmark& l = places[i];
        if (l.region != f->region || m.assets.FloorAt(l.region, l.x, l.y, l.z) != f->name)
            continue;
        const bool name = IsAreaName(l.category);
        // The game's discovered flag decides; until it has been read, the fog stands in.
        if (!m.found.empty() ? !Found(m, l.id)
                             : fogged && (!fog || !fog->Near(l.x, l.z,
                                                             name ? LabelRadius : DiscoverRadius)))
            continue;
        if (name) {
            e.labels.push_back("xc3.ar." + std::to_string(i));
        } else if (l.category < std::size(LandmarkIcons)) {
            const auto [col, row] = LandmarkIcons[l.category];
            // A rest spot (category 0) shares the landmarks' group and filter.
            e.marks.push_back({l.x, -l.z,
                               std::string(RingPrefix) + std::to_string(col) + "_" +
                                   std::to_string(row),
                               u8(l.category ? l.category : 2)});
        }
    }
    // Gimmicks on ground the player has opened up, except the containers already taken. A floor
    // without fog shows all of its own.
    for (const xc3::Gimmick& c : m.text.Gimmicks()) {
        if (c.region != f->region || m.assets.FloorAt(c.region, c.x, c.y, c.z) != f->name)
            continue;
        const u8 group = GimmickGroup(c.kind);
        if (group == GroupContainer && Opened(m, c.index))
            continue;
        if (fogged && (!fog || !fog->Near(c.x, c.z, DiscoverRadius)))
            continue;
        e.marks.push_back({c.x, -c.z, std::string(GimmickPrefix) + std::to_string(c.icon), group});
    }
}

void PublishExtras(Module& m, const EdenDsmodHostApi& host, const std::string& area) {
    const FloorExtras& e = m.extras;
    host.publish_i64(host.userdata, ("xc3.fl." + area).c_str(), 1);
    if (e.floor != area)
        return;
    if (!e.base.empty())
        host.publish_text(host.userdata, "xc3.base", e.base.c_str());
    for (const auto& [point, key] : e.detail)
        host.publish_text(host.userdata, point.c_str(), key.c_str());
    size_t used[std::size(MarkGroup)]{};
    char key[48];
    for (const FloorExtras::Mark& mark : e.marks) {
        if (mark.category < 1 || mark.category > std::size(MarkGroup))
            continue;
        const size_t g = mark.category - 1, i = used[g]++;
        if (i >= MaxPerGroup) {
            --used[g];
            continue;
        }
        std::snprintf(key, sizeof key, "xc3.lm.%s.%zu.x", MarkGroup[g], i);
        host.publish_f64(host.userdata, key, mark.x);
        std::snprintf(key, sizeof key, "xc3.lm.%s.%zu.y", MarkGroup[g], i);
        host.publish_f64(host.userdata, key, mark.y);
        std::snprintf(key, sizeof key, "xc3.lm.%s.%zu.icon", MarkGroup[g], i);
        host.publish_text(host.userdata, key, mark.icon.c_str());
    }
    // A slot that lost its location keeps its old position; an empty icon draws nothing.
    for (size_t g = 0; g < std::size(MarkGroup); ++g)
        for (size_t i = used[g]; i < m.mark_shown[g]; ++i) {
            std::snprintf(key, sizeof key, "xc3.lm.%s.%zu.icon", MarkGroup[g], i);
            host.publish_text(host.userdata, key, "");
        }
    std::copy(std::begin(used), std::end(used), std::begin(m.mark_shown));
    for (const std::string& point : e.labels)
        host.publish_i64(host.userdata, point.c_str(), 1);
}

/// The map.areas JSON members a floor gets beyond its picture: the location, objective and
/// tracked quest markers, and the names of its areas.
std::string AreaExtras(const Module& m, const xc3::Floor& f) {
    std::string markers;
    const auto group = [&](const char* name, size_t count, int size) {
        markers += fmt::format(
            R"({}{{"group":"{}","count":{},"x":"xc3.lm.{}.{{i}}.x","y":"xc3.lm.{}.{{i}}.y",)"
            R"("icon_src_bind":"xc3.lm.{}.{{i}}.icon","size":{}}})",
            markers.empty() ? "" : ",", name, count, name, name, name, size);
    };
    for (const char* name : MarkGroup)
        group(name, MaxPerGroup, 60);
    markers +=
        R"(,{"group":"goal","count":1,"x":"xc3.goal_x","y":"xc3.goal_y",)"
        R"("icon_src_bind":"xc3.goal_icon","size":72,"show_bind":"xc3.goal_on"})"
        R"(,{"group":"tracked","count":1,"x":"xc3.tracked_x","y":"xc3.tracked_y",)"
        R"("icon_src_bind":"xc3.tracked_icon","size":72,"show_bind":"xc3.tracked_on"})"
        R"(,{"group":"user","count":1,"x":"xc3.um_x","y":"xc3.um_y",)"
        R"("icon_src_bind":"xc3.um_icon","size":144,"show_bind":"xc3.um_on"})";
    std::string out = R"(,"dynamic_markers":[)" + markers + "]";
    std::string labels;
    const auto& places = m.text.Landmarks();
    for (size_t i = 0; i < places.size(); ++i) {
        const xc3::Landmark& l = places[i];
        if (!IsAreaName(l.category) || l.region != f.region ||
            m.assets.FloorAt(l.region, l.x, l.y, l.z) != f.name)
            continue;
        std::string name;
        for (const char c : l.name)
            if (c != '"' && c != '\\' && static_cast<unsigned char>(c) >= 0x20)
                name += c;
        labels += fmt::format(R"({}{{"text":"{}","x":{},"y":{},"show_bind":"xc3.ar.{}",)"
                              R"("text_scale":4,"color":"#FFF4E9D2"}})",
                              labels.empty() ? "" : ",", name, l.x, -l.z, i);
    }
    if (!labels.empty())
        out += R"(,"labels":[)" + labels + "]";
    return out;
}

/// Publishes xc3.<prefix>_x / _y / _icon / _on for the quest point position at `at`.
void PublishQuestPoint(const EdenDsmodHostApi& host, u64 at, const char* prefix,
                       std::string_view icon) {
    float pos[3]{};
    if (!at ||
        !dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, at, pos, sizeof pos) ||
        !std::isfinite(pos[0]) || !std::isfinite(pos[2]))
        return;
    const std::string p = std::string("xc3.") + prefix;
    host.publish_f64(host.userdata, (p + "_x").c_str(), pos[0]);
    host.publish_f64(host.userdata, (p + "_y").c_str(), -pos[2]);
    host.publish_text(host.userdata, (p + "_icon").c_str(), std::string(icon).c_str());
    host.publish_i64(host.userdata, (p + "_on").c_str(), 1);
}

void PublishMap(Module& m, const EdenDsmodHostApi& host, u64 player, u64 goal_at, u64 tracked_at,
                std::string_view tracked_icon, const std::string& forced_area) {
    float pos[4]{};
    if (!player ||
        !dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
            host, player + xc3::layout::MoverPosition, pos, sizeof pos) ||
        !std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2]))
        return;
    m.here = m.assets.FloorAt(m.locator.region(), pos[0], pos[1], pos[2], m.here);
    if (m.world_open) {
        m.area.clear();
        host.publish_text(host.userdata, "xc3.area_title", "World Map");
        host.publish_i64(host.userdata, "xc3.map_on", 1);
        return;
    }
    std::string area = m.here;
    if (!forced_area.empty())
        area = forced_area;
    if (area.empty())
        return;
    // Another floor's map has no player arrow; another region's has no quest points either.
    const bool home = area == m.here;
    const bool same_region = area.substr(0, area.find('_')) == m.here.substr(0, m.here.find('_'));
    const xc3::Floor* floor = m.assets.FindFloor(area);
    m.progress.SetFogGrid(floor ? xc3::Fog::Grid(*floor) : std::nullopt);
    if (floor)
        UpdateVariants(m, host, *floor);
    m.heading.Update(pos[0], pos[2]);
    host.publish_text(host.userdata, "xc3.area", area.c_str());
    m.area = area;
    const std::string title(m.assets.FloorTitle(area));
    host.publish_text(host.userdata, "xc3.area_title", title.empty() ? area.c_str() : title.c_str());
    if (home) {
        host.publish_f64(host.userdata, "xc3.px", pos[0]);
        host.publish_f64(host.userdata, "xc3.py", -pos[2]);
        host.publish_f64(host.userdata, "xc3.heading", std::round(m.heading.degrees));
    }
    host.publish_i64(host.userdata, "xc3.map_on", 1);
    if (same_region) {
        PublishQuestPoint(host, goal_at, "goal", GoalKey);
        PublishQuestPoint(host, tracked_at, "tracked", tracked_icon);
    }
    BuildExtras(m, area);
    PublishExtras(m, host, area);
}

/// The quest menu's sign for a quest: story, hero or side; being followed; done.
std::string QuestSignKey(u32 kind, bool tracked, bool done) {
    const u32 col = kind == 0 ? 0 : kind == 2 ? 1 : 2;
    constexpr u32 Plain[]{0, 3, 4}, Followed[]{0, 1, 2}, Done[]{7, 8, 9};
    return CellKey("icon_quest_sign", 192, 192, done ? Done[col] : tracked ? Followed[col] : Plain[col]);
}

constexpr size_t MaxConditions = 4;

/// The quest page's conditions: the steps done and the one in progress (else the first not
/// started), a repeated text once, the last MaxConditions of them.
std::vector<Condition> Conditions(const xc3::QuestInfo& q, const xc3::Progress& progress,
                                  bool done) {
    std::vector<Condition> out;
    bool current = false;
    for (const auto& step : q.steps) {
        const u32 state = progress.State(step.flag);
        if (step.objective.empty() || (!done && state == 0))
            continue;
        current |= state == 1;
        Condition c{step.objective, done || state == 2};
        if (!out.empty() && out.back().text == c.text)
            out.back() = std::move(c);
        else
            out.push_back(std::move(c));
    }
    if (!done && !current)
        for (const auto& step : q.steps)
            if (!step.objective.empty() && progress.State(step.flag) == 0) {
                if (out.empty() || out.back().text != step.objective)
                    out.push_back({step.objective, false});
                break;
            }
    if (out.size() > MaxConditions)
        out.erase(out.begin(), out.end() - MaxConditions);
    return out;
}

std::string ItemNameOr(const xc3::GameText& text, u32 id) {
    const std::string_view name = text.AnyItemName(id);
    return name.empty() ? "Item " + std::to_string(id) : std::string(name);
}

void RebuildQuests(Module& m) {
    std::vector<std::pair<u64, QuestRow>> rows;
    for (u32 id = 1; id <= m.text.QuestCount(); ++id) {
        const xc3::QuestInfo* q = m.text.Quest(id);
        const u32 state = q ? m.progress.State(q->flag) : 0;
        if (state == 0 || q->name.empty() || q->hidden)
            continue;
        const bool done = state == 2, tracked = !done && id == m.progress.tracked();
        m.quests_done += done;
        if (tracked)
            m.tracked_kind = q->kind;
        const u32 tab = q->kind == 0 ? TabStory : q->kind == 2 ? TabHero : TabSide;
        if (m.quest_tab == TabCompleted ? !done
                                        : m.quest_tab != TabAll ? done || m.quest_tab != tab
                                                                : done && tab == TabStory)
            continue;
        // The game's "All" order: active quest, in-progress by tab, then done by level.
        const u64 group = tracked ? 0 : done ? 2 : 1;
        rows.emplace_back((group << 40) | (u64(tab) << 32) | (done ? q->level : 0),
                          QuestRow{id, q->name, QuestSignKey(q->kind, tracked, done), q->level,
                                   tracked, done});
    }
    std::stable_sort(rows.begin(), rows.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });
    for (auto& [order, row] : rows)
        m.quests.push_back(std::move(row));
    for (size_t i = 0; i < m.quests.size(); ++i)
        if (m.quests[i].id == m.selected_quest)
            m.selected_row = s64(i);
    if (m.selected_row < 0 && !m.quests.empty()) {
        m.selected_row = 0;
        m.selected_quest = m.quests[0].id;
    }
    if (m.selected_row < 0)
        return;
    const QuestRow& row = m.quests[size_t(m.selected_row)];
    const xc3::QuestInfo& q = *m.text.Quest(row.id);
    QuestDetail& d = m.quest_detail;
    d = QuestDetail{q.name, row.icon,
                    row.done && !q.done_summary.empty() ? q.done_summary : q.summary, q.level};
    d.id = row.id;
    d.done = row.done;
    d.tracked = row.tracked;
    d.switchable = !row.done && q.kind != 0;
    d.conditions = Conditions(q, m.progress, row.done);
    if (const xc3::QuestReward* r = m.text.Reward(q.reward)) {
        d.exp = r->exp;
        d.gold = r->gold;
        d.sp = r->sp;
        for (const auto& [id, n] : r->items)
            d.rewards.emplace_back(ItemNameOr(m.text, id), n);
    }
    m.has_detail = true;
}

/// A card's collectibles in card order, each once, with the number needed.
std::vector<std::pair<u32, u32>> CardNeeds(const xc3::CardInfo& card) {
    std::vector<std::pair<u32, u32>> out;
    for (const u32 id : card.items) {
        const auto it = std::find_if(out.begin(), out.end(), [id](const auto& p) { return p.first == id; });
        if (it == out.end())
            out.emplace_back(id, 1);
        else
            ++it->second;
    }
    return out;
}

void RebuildCards(Module& m) {
    const auto& all = m.text.Cards();
    if (m.colonies.empty())
        for (const xc3::CardInfo& c : all)
            if (c.colony && std::find(m.colonies.begin(), m.colonies.end(), c.colony) == m.colonies.end())
                m.colonies.push_back(c.colony);
    std::sort(m.colonies.begin(), m.colonies.end());
    if (m.colonies.empty())
        return;
    m.colony = std::min<u32>(m.colony, u32(m.colonies.size() - 1));
    for (u32 i = 0; i < all.size(); ++i)
        if (all[i].colony == m.colonies[m.colony])
            m.colony_cards.push_back(i);
    const auto held = [&](u32 id) { return m.progress.Amount(xc3::ItemCategory::Collectibles, id); };
    for (const u32 i : m.colony_cards) {
        CardRow row{all[i].request, 0, u32(all[i].items.size())};
        for (const auto& [id, need] : CardNeeds(all[i]))
            row.have += std::min(need, held(id));
        m.cards.push_back(std::move(row));
    }
    if (m.cards.empty())
        return;
    m.card = std::min<u32>(m.card, u32(m.cards.size() - 1));
    const xc3::CardInfo& card = all[m.colony_cards[m.card]];
    m.card_request = card.request;
    m.card_reward = card.reward ? ItemNameOr(m.text, card.reward) : "";
    for (const auto& [id, need] : CardNeeds(card))
        m.card_items.push_back({ItemNameOr(m.text, id), std::string(m.text.CollectWhere(id)), held(id),
                                need});
}

/// Rebuilds the quest, card and item rows after the game data, the text or a choice changed.
void Rebuild(Module& m) {
    const bool text_ready = m.text.ready();
    if (!m.dirty && m.built_generation == m.progress.generation() && m.built_with_text == text_ready)
        return;
    m.dirty = false;
    m.built_generation = m.progress.generation();
    m.built_with_text = text_ready;
    m.quests.clear();
    m.has_detail = false;
    m.selected_row = -1;
    m.quests_done = 0;
    m.tracked_kind = 3;
    m.colony_cards.clear();
    m.cards.clear();
    m.card_items.clear();
    m.card_request.clear();
    m.card_reward.clear();
    m.items.clear();
    if (!text_ready || !m.progress.valid())
        return;
    RebuildQuests(m);
    RebuildCards(m);
    const auto category = xc3::ItemCategory(std::min<u32>(m.item_tab, xc3::ItemCategories - 1));
    for (const xc3::ItemStack& s : m.progress.Items(category)) {
        const u32 type = xc3::ItemType(category);
        const std::string_view name = m.text.ItemName(type, s.id);
        m.items.push_back({name.empty() ? "Item " + std::to_string(s.id) : std::string(name), s.id,
                           u8(m.text.ItemRarity(type, s.id)), s.amount, s.serial});
    }
    xc3::SortItems(m.items, m.item_sort);
}

constexpr size_t MaxQuestRows = 300, MaxItemRows = 400, MaxCardRows = 40;
constexpr u32 ShownMembers = 6;
std::array<u32, ShownMembers> ShownIds(const Module& m, const EdenDsmodHostApi& host);
std::optional<xc3::Kit> ReadKitOf(const Module& m, const EdenDsmodHostApi& host, u32 id);
std::string MemberName(u32 id);

void PublishProgress(const Module& m, const EdenDsmodHostApi& host) {
    if (!m.text.ready() || !m.progress.valid())
        return;
    char key[48];
    const auto put = [&](const char* group, size_t i, const char* field) {
        std::snprintf(key, sizeof key, "xc3.%s.%zu.%s", group, i, field);
        return key;
    };
    const auto num = [&](const char* name, s64 v) { host.publish_i64(host.userdata, name, v); };
    const auto str = [&](const char* name, const std::string& v) {
        host.publish_text(host.userdata, name, v.c_str());
    };

    const bool cards_tab = m.quest_tab == TabCards;
    const size_t quests = cards_tab ? 0 : std::min(m.quests.size(), MaxQuestRows);
    num("xc3.q.on", 1);
    num("xc3.q.tab", m.quest_tab);
    if (!cards_tab)
        num("xc3.q.list", 1);
    num("xc3.q.count", s64(quests));
    num("xc3.q.done", m.quests_done);
    num("xc3.q.sel", m.selected_row);
    for (size_t i = 0; i < quests; ++i) {
        const QuestRow& q = m.quests[i];
        str(put("q", i, "name"), q.name);
        str(put("q", i, "icon"), q.icon);
        num(put("q", i, "lv"), q.level);
        num(put("q", i, "tracked"), q.tracked);
        num(put("q", i, "done"), q.done);
    }
    if (m.has_detail && !cards_tab) {
        const QuestDetail& d = m.quest_detail;
        num("xc3.qd.on", 1);
        str("xc3.qd.name", d.name);
        str("xc3.qd.icon", d.icon);
        num("xc3.qd.lv", d.level);
        str("xc3.qd.summary", d.summary);
        num("xc3.qd.done", d.done);
        num("xc3.qd.cc", s64(d.conditions.size()));
        for (size_t j = 0; j < d.conditions.size(); ++j) {
            str(put("qd.c", j, "text"), d.conditions[j].text);
            num(put("qd.c", j, "done"), d.conditions[j].done);
        }
        num("xc3.qd.exp", d.exp);
        num("xc3.qd.gold", d.gold);
        num("xc3.qd.sp", d.sp);
        num("xc3.qd.rc", s64(d.rewards.size()));
        num("xc3.qd.none", d.rewards.empty());
        for (size_t j = 0; j < d.rewards.size(); ++j) {
            str(put("qd.r", j, "name"), d.rewards[j].first);
            num(put("qd.r", j, "n"), d.rewards[j].second);
        }
    }

    if (cards_tab && !m.colonies.empty()) {
        const size_t cards = std::min(m.cards.size(), MaxCardRows);
        num("xc3.cd.on", 1);
        const std::string_view colony = m.text.ColonyName(m.colonies[m.colony]);
        str("xc3.cd.colony", colony.empty() ? "Colony " + std::to_string(m.colonies[m.colony])
                                            : std::string(colony));
        num("xc3.cd.ci", m.colony + 1);
        num("xc3.cd.cn", s64(m.colonies.size()));
        num("xc3.cd.count", s64(cards));
        num("xc3.cd.sel", m.cards.empty() ? -1 : s64(m.card));
        for (size_t i = 0; i < cards; ++i) {
            str(put("cd", i, "req"), m.cards[i].request);
            num(put("cd", i, "have"), m.cards[i].have);
            num(put("cd", i, "need"), m.cards[i].need);
            num(put("cd", i, "full"), m.cards[i].have >= m.cards[i].need);
        }
        if (!m.cards.empty()) {
            num("xc3.cdd.on", 1);
            str("xc3.cdd.req", m.card_request);
            if (!m.card_reward.empty())
                str("xc3.cdd.reward", m.card_reward);
            num("xc3.cdd.ic", s64(m.card_items.size()));
            for (size_t j = 0; j < m.card_items.size(); ++j) {
                str(put("cdd.i", j, "name"), m.card_items[j].name);
                str(put("cdd.i", j, "where"), m.card_items[j].where);
                num(put("cdd.i", j, "have"), m.card_items[j].have);
                num(put("cdd.i", j, "need"), m.card_items[j].need);
                num(put("cdd.i", j, "ok"), m.card_items[j].have >= m.card_items[j].need);
            }
        }
    }

    const size_t items = std::min(m.items.size(), MaxItemRows);
    num("xc3.it.on", 1);
    num("xc3.it.tab", m.item_tab);
    num("xc3.it.sort", s64(m.item_sort));
    num("xc3.it.count", s64(items));
    for (size_t c = 0; c < xc3::ItemCategories; ++c) {
        std::snprintf(key, sizeof key, "xc3.it.c%zu", c);
        num(key, s64(m.progress.Items(xc3::ItemCategory(c)).size()));
    }
    const auto category = xc3::ItemCategory(std::min<u32>(m.item_tab, xc3::ItemCategories - 1));
    const u32 type = xc3::ItemType(category);
    // Only collectibles and accessories have a worth in the game's list.
    const bool valued = category == xc3::ItemCategory::Collectibles ||
                        category == xc3::ItemCategory::Accessories;
    num("xc3.it.valued", valued);
    // A gem's row shows the gem itself, in its kind's colour.
    const bool gems = category == xc3::ItemCategory::Gems;
    const auto gem_kind = [](u32 id) { return (id - xc3::layout::GemItemBase) / xc3::layout::GemLevels; };
    const auto icon_of = [&](u32 id) {
        return gems && id >= xc3::layout::GemItemBase ? GemKey(m.text.GemColour(gem_kind(id)), true)
                                                      : ItemIconKey(m.text.ItemIcon(type, id));
    };
    for (size_t i = 0; i < items; ++i) {
        const ItemRow& row = m.items[i];
        str(put("it", i, "name"), row.name);
        num(put("it", i, "n"), row.amount);
        str(put("it", i, "icon"), icon_of(row.id));
        str(put("it", i, "glow"), RarityGlowKey(row.rarity));
        str(put("it", i, "pips"), RarityPipsKey(row.rarity));
        if (valued)
            num(put("it", i, "value"), m.text.ItemValue(type, row.id));
    }
    const s64 sel = items ? s64(std::min<size_t>(m.item_sel, items - 1)) : -1;
    num("xc3.it.sel", sel);
    if (sel < 0)
        return;
    const ItemRow& row = m.items[size_t(sel)];
    constexpr const char* Kinds[]{"Collectible", "Accessory", "Key Item", "Cylinder", "Gem"};
    static_assert(std::size(Kinds) == xc3::ItemCategories);
    num("xc3.itd.on", 1);
    str("xc3.itd.kind", Kinds[size_t(category)]);
    str("xc3.itd.name", row.name);
    str("xc3.itd.icon", icon_of(row.id));
    // What an accessory or a gem does, as the item menu's window says under the name.
    const std::string_view effect =
        category == xc3::ItemCategory::Accessories ? m.text.AccessoryText(row.id)
        : gems && row.id >= xc3::layout::GemItemBase
            ? m.text.GemText(gem_kind(row.id),
                             (row.id - xc3::layout::GemItemBase) % xc3::layout::GemLevels + 1)
            : std::string_view{};
    num("xc3.itd.text.on", !effect.empty());
    str("xc3.itd.text", std::string(effect));
    str("xc3.itd.glow", RarityGlowKey(row.rarity));
    str("xc3.itd.pips", RarityPipsKey(row.rarity));
    str("xc3.itd.rarity", RarityWord(row.rarity));
    num("xc3.itd.valued", valued);
    num("xc3.itd.value", m.text.ItemValue(type, row.id));
    num("xc3.itd.n", row.amount);
    const std::string_view where =
        category == xc3::ItemCategory::Collectibles ? m.text.CollectWhere(row.id) : std::string_view{};
    num("xc3.itd.where.on", !where.empty());
    str("xc3.itd.where", std::string(where));
    // An accessory: the shown members wearing one, like the item menu's "Equipped".
    std::string who;
    if (category == xc3::ItemCategory::Accessories)
        for (const u32 id : ShownIds(m, host)) {
            const auto kit = id ? ReadKitOf(m, host, id) : std::nullopt;
            if (kit && std::any_of(kit->accessories.begin(), kit->accessories.end(),
                                   [&](const xc3::Kit::Accessory& a) { return a.id == row.id; }))
                who += (who.empty() ? "" : ", ") + MemberName(id);
        }
    num("xc3.itd.who.on", !who.empty());
    str("xc3.itd.who", who);
}

constexpr const char* MemberNames[]{"Noah", "Mio", "Eunie", "Taion", "Lanz", "Sena"};
constexpr const char* RoleNames[]{"Defender", "Attacker", "Healer"};

bool CanSave(const Module& m, Helper::Clock::time_point now) {
    return m.helper.Ready(now) && m.helper.op == xc3::helper::Op::None && m.locator.autosave() &&
           m.locator.player() && m.save != Module::Save::Requested && m.save != Module::Save::Saving;
}

const char* SaveRefusal(xc3::helper::Result r) {
    switch (r) {
    case xc3::helper::Result::GameRefused: return "Can't save right now";
    case xc3::helper::Result::StaleEpoch: return "Save cancelled";
    case xc3::helper::Result::NullContext:
    case xc3::helper::Result::NotInField: return "Can't save here";
    default: return "Saving is unavailable";
    }
}

/// Follows a save from the request to the autosave manager going idle again. The manager's
/// +0x10 timer counts seconds since its last save, so a fresh one tells a written save from a
/// request the game dropped at its second can-save check.
void UpdateSave(Module& m, const EdenDsmodHostApi& host, Helper::Clock::time_point now) {
    using S = Module::Save;
    if (m.helper.client)
        m.helper.client->SetContext(xc3::helper::ContextAutosave, m.locator.autosave());
    const auto finish = [&](S state, const char* message) {
        m.save = state;
        m.save_message = message;
        m.save_at = now;
    };
    switch (m.save) {
    case S::Idle:
        break;
    case S::Requested:
        if (m.helper.answers == m.save_answers)
            break;
        if (m.helper.result == xc3::helper::Result::Ok) {
            finish(S::Saving, "Saving...");
            m.save_ticked_at = now;
        } else
            finish(S::Refused, SaveRefusal(m.helper.result));
        break;
    case S::Saving: {
        const u64 at = m.locator.autosave();
        u32 state = 1;
        float since = 1e30f;
        const bool read =
            at && dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
                      host, at + xc3::layout::AutosaveState, &state, 4) &&
            dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
                host, at + xc3::layout::AutosaveSinceSave, &since, 4);
        if (read && since != m.save_since) {
            m.save_since = since;
            m.save_ticked_at = now;
        }
        if (!read) {
            finish(S::Refused, "Saving is unavailable");
        } else if (state == 0) {
            finish(since < 30.0f ? S::Saved : S::Refused, since < 30.0f ? "Saved" : "Can't save right now");
        } else if (now - m.save_ticked_at > std::chrono::milliseconds(300)) {
            // The field is paused (a menu or an event): the game keeps the request and saves on
            // the way back, so only running time counts towards the timeout.
            m.save_message = "Saves when play resumes";
            m.save_at = now;
        } else if (now - m.save_at > std::chrono::seconds(30)) {
            finish(S::Refused, "Saving is taking too long");
        } else {
            m.save_message = "Saving...";
        }
        break;
    }
    case S::Saved:
    case S::Refused:
        if (now - m.save_at > std::chrono::seconds(4)) {
            m.save = S::Idle;
            m.save_message.clear();
        }
        break;
    }
}

bool CanTrack(const Module& m, Helper::Clock::time_point now) {
    return m.has_detail && m.quest_detail.switchable && m.helper.Ready(now) &&
           m.helper.op == xc3::helper::Op::None && m.locator.quest_state() &&
           m.track != Module::Track::Requested;
}

/// Follows an Activate / Deactivate until the quest state shows it. The routine quietly does
/// nothing for a quest it won't change, so an answer without the change counts as a refusal.
void UpdateTrack(Module& m, Helper::Clock::time_point now) {
    using T = Module::Track;
    const auto finish = [&](T state, const char* message) {
        m.track = state;
        m.track_message = message;
        m.track_at = now;
    };
    switch (m.track) {
    case T::Idle:
        break;
    case T::Requested:
        if ((m.progress.tracked() == m.track_id) == m.track_on) {
            finish(T::Idle, "");
        } else if (m.helper.answers != m.track_answers &&
                   m.helper.result != xc3::helper::Result::Ok) {
            finish(T::Refused, m.helper.result == xc3::helper::Result::StaleEpoch
                                   ? "Cancelled"
                               : m.helper.result == xc3::helper::Result::NotInField
                                   ? "Can't change quests right now"
                                   : "The game didn't accept that");
        } else if (now - m.track_at > std::chrono::seconds(3)) {
            finish(T::Refused, m.track_on ? "Can't activate this quest now"
                                          : "Can't deactivate this quest now");
        }
        break;
    case T::Refused:
        if (now - m.track_at > std::chrono::seconds(4)) {
            m.track = T::Idle;
            m.track_message.clear();
        }
        break;
    }
}

void PublishHelper(const Module& m, const EdenDsmodHostApi& host) {
    const auto& h = m.helper;
    host.publish_i64(host.userdata, "xc3.helper.ready", h.Ready(Helper::Clock::now()));
    host.publish_i64(host.userdata, "xc3.helper.busy", h.op != xc3::helper::Op::None);
    host.publish_i64(host.userdata, "xc3.helper.oks", h.oks);
    host.publish_i64(host.userdata, "xc3.helper.beat", h.beat);
    host.publish_text(host.userdata, "xc3.helper.last", h.last.c_str());
    host.publish_i64(host.userdata, "xc3.save.can", CanSave(m, Helper::Clock::now()));
    host.publish_i64(host.userdata, "xc3.save.state", s64(m.save));
    host.publish_text(host.userdata, "xc3.save.msg", m.save_message.c_str());
    const bool tracked = m.has_detail && m.quest_detail.tracked;
    const bool can = CanTrack(m, Helper::Clock::now());
    host.publish_i64(host.userdata, "xc3.qd.activate", can && !tracked);
    host.publish_i64(host.userdata, "xc3.qd.deactivate", can && tracked);
    host.publish_i64(host.userdata, "xc3.qd.busy", m.track == Module::Track::Requested);
    const std::string& notice = !m.travel_message.empty()  ? m.travel_message
                                : !m.mark_message.empty()  ? m.mark_message
                                : !m.equip_message.empty() ? m.equip_message
                                : m.track_message.empty()  ? m.save_message
                                                           : m.track_message;
    host.publish_i64(host.userdata, "xc3.notice.on", !notice.empty());
    host.publish_text(host.userdata, "xc3.notice", notice.c_str());
    for (u32 i = 0; i < MapFilters; ++i)
        host.publish_i64(host.userdata, FilterPoint[i], (m.map_filter >> i) & 1);
}

/// The character ids of the party list's rows, in the order PublishParty shows them; 0 past
/// the last.
std::array<u32, ShownMembers> ShownIds(const Module& m, const EdenDsmodHostApi& host) {
    std::array<u32, ShownMembers> ids{};
    const u64 party = m.locator.party();
    u32 shown = 0;
    for (u32 i = 0; party && i < xc3::layout::PartyMax && shown < ShownMembers; ++i) {
        u32 who = 0;
        const u64 rec = party + xc3::layout::PartyFirst + i * xc3::layout::PartyStride;
        if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
                host, rec + xc3::layout::MemberId, &who, sizeof who) ||
            who == 0)
            break;
        u32 level = 0;
        if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
                host, rec + xc3::layout::MemberLevel, &level, sizeof level) ||
            level == 0 || level > 99)
            continue;
        ids[shown++] = who;
    }
    return ids;
}

/// A class's weapon mark on the menu's class icon sheet (128 px cells, six a row, in class order).
std::string ClassIconKey(u32 klass) {
    return klass ? CellKey("icon_job_2", 128, 128, klass - 1) : std::string("module:xc3:blank");
}

std::string MemberName(u32 id) {
    return id >= 1 && id <= std::size(MemberNames) ? MemberNames[id - 1]
           : id                                    ? "Hero " + std::to_string(id)
                                                   : "";
}

/// A character's record in the game-data block; empty when it can't be read.
std::vector<u8> ReadRecordOf(const Module& m, const EdenDsmodHostApi& host, u32 id) {
    const u64 block = m.progress.block();
    std::vector<u8> rec;
    if (id < 1 || id > xc3::layout::CharacterCount || !block)
        return rec;
    rec.resize(xc3::layout::CharacterStride);
    if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
            host,
            block + xc3::layout::GameCharacters + u64(id - 1) * xc3::layout::CharacterStride,
            rec.data(), rec.size()))
        rec.clear();
    return rec;
}

/// What a character has on their current class, from their record in the game-data block.
std::optional<xc3::Kit> ReadKitOf(const Module& m, const EdenDsmodHostApi& host, u32 id) {
    return xc3::ReadKit(ReadRecordOf(m, host, id),
                        host.main_base + xc3::layout::CharacterStatsVtable);
}

/// A party member's Ouroboros form (the first six characters have one each).
std::optional<xc3::Ouroboros> ReadOuroborosOf(const Module& m, const EdenDsmodHostApi& host, u32 id) {
    const u64 block = m.progress.block();
    if (id < 1 || id > xc3::layout::OuroborosCount || !block)
        return std::nullopt;
    std::vector<u8> rec(xc3::layout::OuroborosStride);
    if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
            host, block + xc3::layout::GameOuroboros + u64(id - 1) * xc3::layout::OuroborosStride,
            rec.data(), rec.size()))
        return std::nullopt;
    return xc3::ReadOuroboros(rec, id);
}

/// Whether the game lists a party member's Ouroboros form under Interlink (its in-use flag).
bool FormInUse(const Module& m, const EdenDsmodHostApi& host, u32 form) {
    if (form < 1 || form > xc3::layout::OuroborosCount)
        return false;
    const u32 flag = form == 1 ? xc3::layout::OuroborosFlagFirst
                               : xc3::layout::OuroborosFlagRest + form - 2;
    xc3::ConditionRow row;
    row.terms.push_back({1, flag, 1, 1, false});
    return m.progress.Holds(host, xc3::Condition{row}).value_or(false);
}

/// The art slot behind a row of the member page's arts column: rows 0-2 the class arts, rows
/// 3-5 the master arts. Slots 1-3 are the right-hand buttons, the menu's circles, which take
/// Kevesi arts; slots 4-6 the left-hand ones, its diamonds, which take Agnian arts. The class's
/// own arts are in its nation's group and the master arts in the other. The nation is the
/// class's: a talent art can be a character's own (Noah's Infinity Blade) whatever the class,
/// so it only stands in for a class the table does not place.
constexpr u32 ArtsPerGroup = (xc3::layout::ArtCount - 1) / 2;
u32 ArtSlotOfRow(const xc3::GameText& text, const xc3::Kit& kit, u32 row) {
    const u32 nation = text.ClassNation(kit.klass);
    const bool agnian = nation ? nation == 2 : kit.arts[0] && text.ArtIsAgnian(kit.arts[0]);
    const bool left = (row < ArtsPerGroup) == agnian;
    return (left ? ArtsPerGroup + 1 : 1) + row % ArtsPerGroup;
}

/// The slot whose description is open, when it is one that can be changed from here: a class
/// or master art slot or a master skill slot of a party member, unlocked. The talent art and
/// the class's own skills come with the class; a hero's kit is fixed.
struct OpenSlot {
    bool art = false, master = false;
    u32 slot = 0; ///< the art slot (1..6) or the skill slot (4..6)
    u16 holds = 0;
};
std::optional<OpenSlot> OpenSlotOf(const Module& m) {
    constexpr u32 Own = xc3::layout::ClassSkillsOwn;
    if (!m.kit_now || m.kit_id < 1 || m.kit_id > std::size(MemberNames))
        return std::nullopt;
    const xc3::Kit& kit = *m.kit_now;
    if (m.info >= 102 && m.info < 102 + 2 * ArtsPerGroup) {
        const u32 row = m.info - 102, slot = ArtSlotOfRow(m.text, kit, row);
        if (!kit.art_locked[slot])
            return OpenSlot{true, row >= ArtsPerGroup, slot, kit.arts[slot]};
    } else if (m.info > Own && m.info <= xc3::layout::ClassSkillsShown && !kit.skill_locked[m.info - 1]) {
        return OpenSlot{false, true, m.info - 1, kit.skills[m.info - 1]};
    }
    return std::nullopt;
}

/// What the open slot can take, by the game's tables and in its menus' order: a class art slot
/// the class's arts, a master art slot the master arts of the member's other classes of the
/// other nation, a master skill slot their master skills. A party member started in the class
/// that has the member's id.
void RebuildPicks(Module& m) {
    m.picks.clear();
    const auto open = OpenSlotOf(m);
    m.picks_on = open.has_value();
    if (open) {
        const u32 klass = m.kit_now->klass;
        const xc3::GrowthOf growth = [&m](u32 k) { return m.text.Growth(k, m.kit_id); };
        if (!open->art)
            m.picks = xc3::MasterSkillChoices(m.class_rows, klass, m.kit_id, growth);
        else if (open->master)
            m.picks = xc3::MasterArtChoices(m.class_rows, klass, m.kit_id, growth);
        else if (const xc3::ClassGrowth* own = growth(klass))
            m.picks = xc3::ClassArtChoices(*own, klass, m.kit_now->rank);
    }
    if (m.pick_sel >= s32(m.picks.size()))
        m.pick_sel = -1;
}

/// The Soul Tree list's rows: the nodes that can be acquired now, cheapest first, then the
/// ones still closed, then the acquired ones.
void RebuildTree(Module& m) {
    m.tree_rows.clear();
    const auto tree = m.text.Tree(m.kit_id);
    if (!m.tree_open || !m.form || tree.empty()) {
        m.tree_sel = 0;
        return;
    }
    std::vector<u32> open, closed, got;
    for (u32 n = 1; n <= tree.size() && n <= 64; ++n)
        (m.form->tree >> (n - 1) & 1                         ? got
         : xc3::TreeNodeOpen(tree, m.form->tree, n) ? open
                                                    : closed)
            .push_back(n);
    std::stable_sort(open.begin(), open.end(),
                     [&](u32 a, u32 b) { return tree[a - 1].cost < tree[b - 1].cost; });
    for (const auto* rows : {&open, &closed, &got})
        m.tree_rows.insert(m.tree_rows.end(), rows->begin(), rows->end());
}

/// What a locked slot says, like the menu: the level that opens it, or "Lv ???" while the slot
/// before it is locked as well. `slot` counts from the group's first (always open) one.
std::string LockLabel(const xc3::GameText& text, bool accessory, u32 slot, bool previous_locked) {
    const u32 level = slot >= 1 && slot <= 2 ? text.SlotLevel(accessory, slot - 1) : 0;
    return level && !previous_locked ? "Lv " + std::to_string(level) : std::string("Lv ???");
}

bool CanEquip(const Module& m, Helper::Clock::time_point now) {
    return m.kit_id && m.helper.Ready(now) && m.helper.op == xc3::helper::Op::None &&
           m.locator.autosave() && m.equip != Module::Equip::Requested;
}

/// The picker's rows: every accessory held, newest first as the game's menu lists them, with
/// the shown members wearing one.
void RebuildAccessories(Module& m, const EdenDsmodHostApi& host, Helper::Clock::time_point now) {
    if (m.acc_slot < 0 || !m.kit_id) {
        m.acc_slot = -1;
        m.acc_rows.clear();
        return;
    }
    if (!m.acc_rows.empty() && now - m.acc_built_at < std::chrono::milliseconds(250))
        return;
    m.acc_built_at = now;
    std::map<u32, std::string> worn; // inventory index -> names
    for (const u32 id : ShownIds(m, host)) {
        const auto kit = id ? ReadKitOf(m, host, id) : std::nullopt;
        if (!kit)
            continue;
        for (const xc3::Kit::Accessory& a : kit->accessories)
            if (a.id) {
                std::string& names = worn[a.index];
                names += (names.empty() ? "" : ", ") + MemberName(id);
            }
    }
    std::vector<xc3::ItemStack> held = m.progress.Items(xc3::ItemCategory::Accessories);
    std::stable_sort(held.begin(), held.end(), [](const xc3::ItemStack& a, const xc3::ItemStack& b) {
        return a.serial > b.serial;
    });
    const u32 type = xc3::ItemType(xc3::ItemCategory::Accessories);
    m.acc_rows.clear();
    for (const xc3::ItemStack& s : held) {
        const std::string_view name = m.text.ItemName(type, s.id);
        AccessoryRow row{name.empty() ? "Accessory " + std::to_string(s.id) : std::string(name),
                         s.index, s.amount, {}, s.id, u8(m.text.ItemRarity(type, s.id))};
        if (const auto at = worn.find(s.index); at != worn.end())
            row.who = at->second;
        m.acc_rows.push_back(std::move(row));
    }
}

/// Follows a change on the member page -- an accessory, a gem, the class, an art, a skill, a
/// Soul Tree node -- to the helper's answer. The page shows the change by itself, since it
/// reads the character's record every sample.
void UpdateEquip(Module& m, Helper::Clock::time_point now) {
    using E = Module::Equip;
    using R = xc3::helper::Result;
    switch (m.equip) {
    case E::Idle:
        break;
    case E::Requested:
        if (m.helper.answers == m.equip_answers)
            break;
        if (m.helper.result == R::Ok) {
            m.equip = E::Idle;
            m.equip_message.clear();
            m.acc_slot = m.gem_slot = m.gem_sel = m.pick_sel = -1;
            m.class_sel = m.tree_sel = 0;
            break;
        }
        m.equip = E::Refused;
        m.equip_at = now;
        m.equip_message = m.helper.result == R::GameRefused
                              ? xc3::helper::EquipRefusalText(m.helper.value)
                          : m.helper.result == R::NotInField || m.helper.result == R::NullContext
                              ? "Can't change that right now"
                          : m.helper.result == R::StaleEpoch ? "Cancelled"
                                                             : "The game didn't accept that";
        break;
    case E::Refused:
        if (now - m.equip_at > std::chrono::seconds(4)) {
            m.equip = E::Idle;
            m.equip_message.clear();
        }
        break;
    }
}

constexpr size_t MaxAccessoryRows = 300;
constexpr size_t MaxClassRows = 27, MaxFormSkills = 16, MaxPickRows = 40, MaxTreeRows = 64;

/// The open party member like the game's Characters screen -- class, experience, stats, skills,
/// arts, gems, accessories -- and whatever has taken the arts column's place: the accessory or
/// gem picker, a skill's or an art's description, the class list, the Ouroboros form.
void PublishKit(const Module& m, const EdenDsmodHostApi& host) {
    const auto num = [&](const char* name, s64 v) { host.publish_i64(host.userdata, name, v); };
    const auto str = [&](const char* name, const std::string& v) {
        host.publish_text(host.userdata, name, v.c_str());
    };
    char key[48];
    const auto at = [&](const char* format, u32 i) {
        std::snprintf(key, sizeof key, format, i);
        return key;
    };
    const bool open = m.kit >= 1 && m.kit <= ShownMembers;
    const std::optional<xc3::Kit>& kit = m.kit_now;
    const bool ready = open && kit.has_value();
    const u32 side = !ready             ? 0
                     : m.acc_slot >= 0  ? 1
                     : m.gem_slot >= 0  ? 2
                     : m.info           ? 3
                     : m.classes_open   ? 4
                     : m.interlink_open ? (m.tree_open ? 6 : 5)
                                        : 0;
    num("xc3.kit.on", open);
    num("xc3.k.ready", ready);
    num("xc3.side", side);
    num("xc3.acc.on", side == 1);
    num("xc3.acc.count", side == 1 ? s64(std::min(m.acc_rows.size(), MaxAccessoryRows)) : 0);
    num("xc3.gem.on", side == 2);
    num("xc3.info.on", side == 3);
    num("xc3.cl.on", side == 4);
    num("xc3.ou.on", side == 5);
    num("xc3.tr.on", side == 6);
    num("xc3.pick.on", side == 3 && m.picks_on);
    num("xc3.pick.slot", side == 3 ? m.info : 0);
    if (side != 4)
        num("xc3.cl.count", 0);
    if (side != 3)
        num("xc3.pick.count", 0);
    if (side != 6)
        num("xc3.tr.count", 0);
    if (!open)
        return;
    str("xc3.k.name", MemberName(m.kit_id));
    if (!kit)
        return;
    const auto label = [&](std::string_view s, u32 ident, const char* kind) {
        return s.empty() ? kind + std::string(" ") + std::to_string(ident) : std::string(s);
    };
    str("xc3.k.class", label(m.text.ClassName(kit->klass), kit->klass, "Class"));
    str("xc3.k.class.icon", ClassIconKey(kit->klass));
    num("xc3.k.rank", kit->rank);
    num("xc3.k.cp", kit->cp);
    // Experience into the level over what the level takes, like "EXP to next level".
    const u32 start = m.text.LevelStart(kit->level), needs = m.text.LevelNeeds(kit->level);
    const bool exp_on = needs && kit->experience >= start;
    num("xc3.k.exp.on", exp_on);
    num("xc3.k.exp", exp_on ? std::min(kit->experience - start, needs) : 0);
    num("xc3.k.exp.need", needs);
    // The menu's stats list: HP, attack, healing power, dexterity, agility, critical rate, block
    // rate, physical and ether defence.
    const std::pair<u32, bool> stats[]{
        {kit->hp, false},       {kit->stats[0], false}, {kit->stats[1], false},
        {kit->stats[2], false}, {kit->stats[3], false}, {kit->stats[6], true},
        {kit->stats[7], true},  {kit->stats[4], true},  {kit->stats[5], true}};
    for (u32 i = 0; i < std::size(stats); ++i)
        str(at("xc3.k.st.%u", i), std::to_string(stats[i].first) + (stats[i].second ? "%" : ""));

    const auto art_name = [&](u32 slot) {
        const u16 ident = kit->arts[slot];
        return ident ? label(m.text.ArtName(ident), ident, "Art") : std::string{};
    };
    const auto art_icon = [&](u32 slot) {
        return kit->arts[slot] ? CellKey("icon_arts", 48, 48, m.text.ArtIcon(kit->arts[slot]))
                               : std::string("module:xc3:blank");
    };
    // Slot 0 is the talent art; rows 0-2 the class arts, rows 3-5 the master arts.
    constexpr u32 PerGroup = ArtsPerGroup;
    const auto art_slot = [&](u32 row) { return ArtSlotOfRow(m.text, *kit, row); };
    // A slot the second screen can change: a party member's, once the level has opened it.
    const bool member = m.kit_id >= 1 && m.kit_id <= std::size(MemberNames);
    str("xc3.k.talent", art_name(0));
    num("xc3.k.talent.on", kit->arts[0] != 0);
    str("xc3.k.talent.icon", art_icon(0));
    for (u32 row = 0; row < 2 * PerGroup; ++row) {
        const u32 slot = art_slot(row), place = row % PerGroup;
        const bool set = kit->arts[slot] != 0, locked = kit->art_locked[slot], diamond = slot > PerGroup;
        num(at("xc3.k.a.%u.on", row), set);
        num(at("xc3.k.a.%u.lock", row), locked);
        num(at("xc3.k.a.%u.tap", row), set || (member && !locked));
        str(at("xc3.k.a.%u", row),
            set      ? art_name(slot)
            : locked ? LockLabel(m.text, false, place, place > 0 && kit->art_locked[slot - 1])
                     : std::string{});
        str(at("xc3.k.a.%u.icon", row), art_icon(slot));
        // An empty diamond's picture has no margin for a glow as the other three have, so it
        // goes to a smaller box (.open) to come out the same size.
        const bool bare = !set && diamond;
        const std::string blank = "module:xc3:blank";
        str(at("xc3.k.a.%u.frame", row),
            bare ? blank : fmt::format("{}mnu104_button_{}", UiPrefix, set ? (diamond ? "s2" : "c2") : "c_release"));
        str(at("xc3.k.a.%u.open", row), bare ? fmt::format("{}mnu104_button_s_release", UiPrefix) : blank);
    }
    // The class's four skills, then the three master skills.
    constexpr u32 Own = xc3::layout::ClassSkillsOwn;
    for (u32 i = 0; i < xc3::layout::ClassSkillsShown; ++i) {
        const u16 ident = kit->skills[i];
        const bool locked = kit->skill_locked[i];
        num(at("xc3.k.s.%u.on", i), ident != 0);
        num(at("xc3.k.s.%u.lock", i), locked);
        num(at("xc3.k.s.%u.tap", i), ident != 0 || (member && i >= Own && !locked));
        str(at("xc3.k.s.%u.icon", i), ident ? CellKey("icon_skill3", 64, 64, m.text.SkillIcon(ident))
                                            : std::string("module:xc3:blank"));
        str(at("xc3.k.s.%u.lv", i),
            locked && i >= Own ? LockLabel(m.text, false, i - Own, i > Own && kit->skill_locked[i - 1])
                               : std::string{});
    }
    // The gem slots: state 0 locked, 1 empty, 2 a gem.
    for (u32 i = 0; i < xc3::layout::GemCount; ++i) {
        const bool locked = i >= kit->gem_slots, set = !locked && kit->gems[i] < xc3::layout::GemKinds;
        const u32 kind = set ? kit->gems[i] : 0, level = set ? m.progress.GemLevel(kind) : 0;
        num(at("xc3.k.g.%u.state", i), locked ? 0 : set ? 2 : 1);
        str(at("xc3.k.g.%u.img", i),
            set ? GemKey(m.text.GemColour(kind), true) : std::string("module:xc3:blank"));
        str(at("xc3.k.g.%u.lv", i), GemLevelKey(level));
        str(at("xc3.k.g.%u", i),
            set      ? label(m.text.GemName(kind, std::max<u32>(level, 1)), kind + 1, "Gem")
            : locked ? LockLabel(m.text, false, i, i > kit->gem_slots)
                     : std::string{});
    }
    // The accessory slots: the second and third open with the character's level.
    bool previous_locked = false;
    for (u32 i = 0; i < xc3::layout::AccessoryCount; ++i) {
        const xc3::Kit::Accessory a = kit->accessories[i];
        const u32 opens = i ? m.text.SlotLevel(true, i - 1) : 0;
        const bool locked = !a.id && opens && kit->level < opens;
        std::string name;
        if (a.id) {
            const std::string_view s = m.text.ItemName(a.type, a.id);
            name = label(s.empty() ? m.text.AnyItemName(a.id) : s, a.id, "Accessory");
        } else if (locked) {
            name = LockLabel(m.text, true, i, previous_locked);
        }
        previous_locked = locked;
        str(at("xc3.k.c.%u", i), name);
        str(at("xc3.k.c.%u.icon", i), ItemIconKey(m.text.ItemIcon(a.type, a.id)));
        str(at("xc3.k.c.%u.glow", i), RarityGlowKey(a.id ? m.text.ItemRarity(a.type, a.id) : 0));
        num(at("xc3.k.c.%u.set", i), a.id != 0);
        num(at("xc3.k.c.%u.lock", i), locked);
        num(at("xc3.k.c.%u.open", i), !a.id && !locked);
    }
    num("xc3.acc.can", CanEquip(m, Helper::Clock::now()));
    num("xc3.acc.busy", m.equip == Module::Equip::Requested);
    num("xc3.acc.slot", side == 1 ? m.acc_slot : -1);
    num("xc3.gem.slot", side == 2 ? m.gem_slot : -1);
    num("xc3.info.skill", side == 3 && m.info < 100 ? s64(m.info) - 1 : -1);
    num("xc3.info.art", side == 3 && m.info > 100 ? s64(m.info) - 101 : -1);

    if (side == 1) {
        const xc3::Kit::Accessory worn = kit->accessories[size_t(m.acc_slot)];
        str("xc3.acc.title", "Accessory slot " + std::to_string(m.acc_slot + 1));
        num("xc3.acc.worn", worn.id != 0);
        s64 selected = -1;
        const u32 type = xc3::ItemType(xc3::ItemCategory::Accessories);
        for (u32 i = 0; i < std::min(m.acc_rows.size(), MaxAccessoryRows); ++i) {
            const AccessoryRow& row = m.acc_rows[i];
            if (worn.id && row.index == worn.index)
                selected = s64(i);
            str(at("xc3.acc.%u.name", i), row.name);
            num(at("xc3.acc.%u.n", i), row.amount);
            str(at("xc3.acc.%u.who", i), row.who);
            str(at("xc3.acc.%u.text", i), std::string(m.text.AccessoryText(row.id)));
            str(at("xc3.acc.%u.icon", i), ItemIconKey(m.text.ItemIcon(type, row.id)));
            str(at("xc3.acc.%u.glow", i), RarityGlowKey(row.rarity));
            str(at("xc3.acc.%u.pips", i), RarityPipsKey(row.rarity));
        }
        num("xc3.acc.sel", selected);
    } else if (side == 2) {
        // Every kind in the menu's grid: lit with its level once crafted, an outline before.
        const u8 worn = kit->gems[size_t(m.gem_slot)];
        str("xc3.gem.title", "Gem slot " + std::to_string(m.gem_slot + 1));
        num("xc3.gem.worn", worn < xc3::layout::GemKinds);
        for (u32 cell = 0; cell < xc3::layout::GemKinds; ++cell) {
            const u32 kind = GemCellKind(cell), level = m.progress.GemLevel(kind);
            str(at("xc3.gem.%u.img", cell), GemKey(m.text.GemColour(kind), level != 0));
            str(at("xc3.gem.%u.lv", cell), GemLevelKey(level));
            num(at("xc3.gem.%u.worn", cell),
                std::find(kit->gems.begin(), kit->gems.end(), u8(kind)) != kit->gems.end());
        }
        // The picked cell, or the slot's gem until one is picked.
        const s64 shown = m.gem_sel >= 0                 ? s64(m.gem_sel)
                          : worn < xc3::layout::GemKinds ? s64(GemKindCell(worn))
                                                         : -1;
        num("xc3.gem.sel", shown);
        num("xc3.gem.shown", shown >= 0);
        if (shown >= 0) {
            const u32 kind = GemCellKind(u32(shown)), level = m.progress.GemLevel(kind);
            str("xc3.gem.name", label(m.text.GemName(kind, std::max<u32>(level, 1)), kind + 1, "Gem"));
            str("xc3.gem.text", std::string(m.text.GemText(kind, std::max<u32>(level, 1))));
            str("xc3.gem.hint", !level          ? "Not crafted yet"
                                : kind == worn  ? "In this slot"
                                : m.gem_sel < 0 ? ""
                                                : "Tap it again to set it");
        }
    } else if (side == 3) {
        // A skill's or an art's own words.
        std::string name, kind, text, icon = "module:xc3:blank";
        u32 level = 0;
        if (m.info > 100) {
            const u32 pick = m.info - 101; // 0 the talent art, then the arts rows
            const u32 slot = pick ? art_slot(pick - 1) : 0;
            kind = !pick ? "Talent Art" : pick <= PerGroup ? "Class Art" : "Master Art";
            if (const u16 ident = kit->arts[slot]) {
                name = art_name(slot);
                text = std::string(m.text.ArtText(ident));
                icon = art_icon(slot);
                level = kit->art_levels[slot];
            }
        } else if (const u32 i = m.info - 1; i < xc3::layout::SkillCount) {
            kind = i < Own ? "Class Skill" : "Master Skill";
            if (const u16 ident = kit->skills[i]) {
                level = kit->skill_levels[i];
                name = label(m.text.SkillName(ident), ident, "Skill");
                text = std::string(m.text.SkillText(ident, level));
                icon = CellKey("icon_skill3", 64, 64, m.text.SkillIcon(ident));
            }
        }
        // What the slot can take, and the one picked in place of the slot's own words.
        const auto open = OpenSlotOf(m);
        const u32 rows = open ? u32(std::min(m.picks.size(), MaxPickRows)) : 0;
        const s64 picked = m.pick_sel >= 0 && u32(m.pick_sel) < rows ? s64(m.pick_sel) : -1;
        const auto pick_name = [&](const xc3::Choice& c) {
            return open->art ? label(m.text.ArtName(c.id), c.id, "Art")
                             : label(m.text.SkillName(c.id), c.id, "Skill");
        };
        const auto pick_icon = [&](const xc3::Choice& c) {
            return open->art ? CellKey("icon_arts", 48, 48, m.text.ArtIcon(c.id))
                             : CellKey("icon_skill3", 64, 64, m.text.SkillIcon(c.id));
        };
        // Where a choice sits now: 1 in this slot, 2 in another of the group's slots.
        const auto pick_place = [&](const xc3::Choice& c) {
            if (c.id == open->holds)
                return 1;
            if (open->art)
                return std::find(kit->arts.begin() + 1, kit->arts.end(), c.id) != kit->arts.end() ? 2 : 0;
            return std::find(kit->skills.begin() + Own, kit->skills.end(), c.id) != kit->skills.end() ? 2
                                                                                                      : 0;
        };
        if (picked >= 0) {
            const xc3::Choice& c = m.picks[size_t(picked)];
            name = pick_name(c);
            icon = pick_icon(c);
            level = c.level;
            text = std::string(open->art ? m.text.ArtText(c.id) : m.text.SkillText(c.id, c.level));
        }
        str("xc3.info.kind", kind + (level ? "   Lv " + std::to_string(level) : ""));
        str("xc3.info.name", name.empty() ? "Nothing set" : name);
        str("xc3.info.text", text);
        str("xc3.info.icon", icon);
        num("xc3.pick.count", rows);
        num("xc3.pick.sel", picked);
        num("xc3.pick.none", open && !rows);
        num("xc3.pick.remove", open && open->master && open->holds != 0);
        str("xc3.pick.head", !open ? "" : open->art ? "Arts to set" : "Skills to set");
        str("xc3.pick.hint", picked < 0                                    ? ""
                             : pick_place(m.picks[size_t(picked)]) == 1 ? "In this slot"
                             : pick_place(m.picks[size_t(picked)]) == 2 ? "Tap it again to move it here"
                                                                        : "Tap it again to set it");
        for (u32 i = 0; i < rows; ++i) {
            const xc3::Choice& c = m.picks[i];
            const int place = pick_place(c);
            str(at("xc3.pick.%u.name", i), pick_name(c));
            str(at("xc3.pick.%u.icon", i), pick_icon(c));
            str(at("xc3.pick.%u.lv", i), "Lv " + std::to_string(c.level));
            str(at("xc3.pick.%u.from", i),
                open->master ? std::string(m.text.ClassName(c.klass)) : std::string{});
            str(at("xc3.pick.%u.note", i), place == 1 ? "Set" : place == 2 ? "In use" : "");
        }
    } else if (side == 4) {
        // The character's classes: the ones unlocked with their rank, the ones on the way with
        // the points still to go.
        // The cursor is on the class picked for a change, else on the current one.
        const u32 rows = u32(std::min(m.class_rows.size(), MaxClassRows));
        const u32 marked = m.class_sel ? m.class_sel : kit->klass;
        for (u32 i = 0; i < rows; ++i) {
            const xc3::ClassEntry& c = m.class_rows[i];
            str(at("xc3.cl.%u.name", i), std::string(m.text.ClassName(c.klass)));
            str(at("xc3.cl.%u.icon", i), ClassIconKey(c.klass));
            num(at("xc3.cl.%u.on", i), c.rank != 0);
            num(at("xc3.cl.%u.cur", i), c.klass == marked);
            num(at("xc3.cl.%u.rank", i), c.rank);
            str(at("xc3.cl.%u.note", i),
                !c.rank                 ? std::to_string(c.points_left) + " to unlock"
                : c.klass == m.class_sel ? "Tap again to change to this class"
                : c.klass == kit->klass  ? "Current class   CP " + std::to_string(c.cp)
                                         : "CP " + std::to_string(c.cp));
        }
        num("xc3.cl.count", rows);
    } else if (side == 5) {
        // The member's Ouroboros form: its arts, the skills its Soul Tree has given, the SP
        // left and how much of the tree is done.
        const std::optional<xc3::Ouroboros>& form = m.form;
        num("xc3.ou.ready", form.has_value());
        num("xc3.ou.sc", 0);
        num("xc3.ou.tree.can", form && m.form_on && m.text.TreeNodes(m.kit_id) != 0);
        if (form) {
            const auto art = [&](const char* point, const xc3::Ouroboros::Entry& e) {
                std::snprintf(key, sizeof key, "xc3.ou.%s", point);
                str(key, e.id ? label(m.text.ArtName(e.id), e.id, "Art") : std::string{});
                std::snprintf(key, sizeof key, "xc3.ou.%s.on", point);
                num(key, e.id != 0);
                std::snprintf(key, sizeof key, "xc3.ou.%s.text", point);
                str(key, std::string(m.text.ArtText(e.id)));
                std::snprintf(key, sizeof key, "xc3.ou.%s.icon", point);
                str(key, e.id ? CellKey("icon_arts", 48, 48, m.text.ArtIcon(e.id)) : "module:xc3:blank");
            };
            art("t.0", form->arts[0]);
            art("t.1", form->arts[4]);
            art("a.0", form->arts[1]);
            art("a.1", form->arts[2]);
            art("a.2", form->arts[3]);
            const u32 skills = std::min<u32>(form->skill_count, MaxFormSkills);
            for (u32 i = 0; i < skills; ++i) {
                const u16 ident = form->skills[i].id;
                str(at("xc3.ou.s.%u", i), label(m.text.SkillName(ident), ident, "Skill"));
                str(at("xc3.ou.s.%u.icon", i), CellKey("icon_skill3", 64, 64, m.text.SkillIcon(ident)));
            }
            num("xc3.ou.sc", skills);
            num("xc3.ou.sp", form->sp);
            const u32 nodes = m.text.TreeNodes(m.kit_id);
            num("xc3.ou.tree.on", nodes != 0);
            num("xc3.ou.tree", nodes ? std::popcount(form->tree) * 100 / nodes : 0);
        }
    } else if (side == 6) {
        // The form's Soul Tree as a list: what each node gives, its cost, and whether it is
        // acquired (state 2), can be acquired now (1) or is still closed (0).
        const auto tree = m.text.Tree(m.kit_id);
        const u32 rows = m.form ? u32(std::min(m.tree_rows.size(), MaxTreeRows)) : 0;
        const u32 sp = m.form ? m.form->sp : 0;
        const auto state = [&](u32 node) {
            return m.form->tree >> (node - 1) & 1                   ? 2
                   : xc3::TreeNodeOpen(tree, m.form->tree, node) ? 1
                                                                 : 0;
        };
        // A skill node's words at the level it brings: the form's level of the skill plus one
        // for an upgrade.
        const auto skill_level = [&](const xc3::TreeNode& n) {
            u32 level = 0;
            for (u32 i = 0; i < m.form->skill_count; ++i)
                if (m.form->skills[i].id == n.id)
                    level = m.form->skills[i].level;
            return n.kind == 4 ? level + 1 : std::max<u32>(level, 1);
        };
        const auto node_name = [&](const xc3::TreeNode& n) {
            return n.kind % 2 ? label(m.text.ArtName(n.id), n.id, "Art")
                              : label(m.text.SkillName(n.id), n.id, "Skill");
        };
        constexpr const char* Kinds[]{"", "New art", "New skill", "Art upgrade", "Skill upgrade"};
        num("xc3.tr.sp", sp);
        num("xc3.tr.count", rows);
        s64 selected = -1;
        for (u32 i = 0; i < rows; ++i) {
            const u32 node = m.tree_rows[i];
            const xc3::TreeNode& n = tree[node - 1];
            if (node == m.tree_sel)
                selected = s64(i);
            str(at("xc3.tr.%u.name", i), node_name(n));
            str(at("xc3.tr.%u.kind", i), n.kind < std::size(Kinds) ? Kinds[n.kind] : "");
            str(at("xc3.tr.%u.icon", i),
                n.kind % 2 ? CellKey("icon_arts", 48, 48, m.text.ArtIcon(n.id))
                           : CellKey("icon_skill3", 64, 64, m.text.SkillIcon(n.id)));
            num(at("xc3.tr.%u.cost", i), n.cost);
            num(at("xc3.tr.%u.state", i), state(node));
            num(at("xc3.tr.%u.short", i), state(node) == 1 && sp < n.cost);
        }
        num("xc3.tr.sel", selected);
        num("xc3.tr.shown", selected >= 0);
        if (selected >= 0) {
            const xc3::TreeNode& n = tree[m.tree_sel - 1];
            const int st = state(m.tree_sel);
            str("xc3.tr.name", node_name(n));
            str("xc3.tr.text", std::string(n.kind % 2 ? m.text.ArtText(n.id)
                                                      : m.text.SkillText(n.id, skill_level(n))));
            str("xc3.tr.hint", st == 2          ? "Acquired"
                               : st == 0        ? "Acquire a node next to it first"
                               : sp < n.cost    ? "Needs " + std::to_string(n.cost) + " SP"
                               : !m.form_on     ? "This form isn't in use yet"
                                                : "Tap it again to acquire it for " +
                                                      std::to_string(n.cost) + " SP");
        }
    }
}

/// The main menu's top line: the meal in effect with its time left, the Nopon coins and the
/// ether cylinders.
void PublishStatus(const Module& m, const EdenDsmodHostApi& host) {
    if (!m.progress.valid())
        return;
    const auto& meal = m.progress.meal();
    const xc3::GameText::Meal* info = meal.kind ? m.text.MealOf(meal.kind, meal.id) : nullptr;
    host.publish_i64(host.userdata, "xc3.meal.on", info != nullptr);
    if (info) {
        std::string effects;
        for (const std::string& e : info->effects)
            effects += (effects.empty() ? "" : "    ") + e;
        const u32 left = u32(meal.left);
        host.publish_text(host.userdata, "xc3.meal.name", info->name.c_str());
        host.publish_text(host.userdata, "xc3.meal.fx", effects.c_str());
        host.publish_text(host.userdata, "xc3.meal.time",
                          fmt::format("{}:{:02}", left / 60, left % 60).c_str());
        host.publish_i64(host.userdata, "xc3.meal.left", left);
        host.publish_i64(host.userdata, "xc3.meal.lasts", s64(meal.lasts));
    }
    using C = xc3::ItemCategory;
    host.publish_i64(host.userdata, "xc3.coin.gold", m.progress.Amount(C::KeyItems, xc3::layout::GoldCoinItem));
    host.publish_i64(host.userdata, "xc3.coin.silver",
                     m.progress.Amount(C::KeyItems, xc3::layout::SilverCoinItem));
    host.publish_i64(host.userdata, "xc3.cyl", m.progress.Amount(C::Cylinders, xc3::layout::EtherCylinderItem));
    host.publish_i64(host.userdata, "xc3.status.on", 1);
}

/// Publishes xc3.p<i>.on / name / role / lv / hp / hp_max for the first six party members, and
/// xc3.party_on.
void PublishParty(const Module& m, const EdenDsmodHostApi& host) {
    const u64 party = m.locator.party();
    if (!party)
        return;
    u32 shown = 0;
    for (u32 i = 0; i < xc3::layout::PartyMax && shown < ShownMembers; ++i) {
        static_assert(xc3::layout::MemberLevel == xc3::layout::MemberRole + 4 &&
                      xc3::layout::MemberHp == xc3::layout::MemberRole + 8 &&
                      xc3::layout::MemberHpMax == xc3::layout::MemberRole + 12);
        struct {
            u32 role, level, hp, hp_max;
        } v{};
        u32 id = 0;
        const u64 rec = party + xc3::layout::PartyFirst + i * xc3::layout::PartyStride;
        if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, rec + xc3::layout::MemberId,
                                                                      &id, sizeof id) ||
            id == 0)
            break;
        if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
                host, rec + xc3::layout::MemberRole, &v, sizeof v) ||
            v.level == 0 || v.level > 99 || v.hp_max == 0 || v.hp_max > 999999)
            continue;
        char key[32];
        const auto put = [&](const char* field) {
            std::snprintf(key, sizeof key, "xc3.p%u.%s", shown, field);
            return key;
        };
        const std::string name =
            id <= std::size(MemberNames) ? MemberNames[id - 1] : "Hero " + std::to_string(id);
        host.publish_i64(host.userdata, put("on"), 1);
        host.publish_text(host.userdata, put("name"), name.c_str());
        if (id <= std::size(MemberNames))
            host.publish_text(host.userdata, put("face"),
                              (std::string(FacePrefix) + std::to_string(id)).c_str());
        if (v.role >= 1 && v.role <= std::size(RoleNames)) {
            host.publish_text(host.userdata, put("role"), RoleNames[v.role - 1]);
            host.publish_i64(host.userdata, put("role_id"), v.role);
            host.publish_text(host.userdata, put("role_icon"),
                              (std::string(RolePrefix) + std::to_string(v.role)).c_str());
        }
        host.publish_i64(host.userdata, put("lv"), v.level);
        host.publish_i64(host.userdata, put("hp"), std::min(v.hp, v.hp_max));
        host.publish_i64(host.userdata, put("hp_max"), v.hp_max);
        if (const auto kit = ReadKitOf(m, host, id)) {
            const std::string_view klass = m.text.ClassName(kit->klass);
            host.publish_i64(host.userdata, put("class.on"), 1);
            host.publish_text(host.userdata, put("class"), std::string(klass).c_str());
            host.publish_text(host.userdata, put("class.icon"), ClassIconKey(kit->klass).c_str());
            host.publish_i64(host.userdata, put("rank"), kit->rank);
        }
        ++shown;
        if (shown == m.kit) {
            host.publish_i64(host.userdata, "xc3.k.lv", v.level);
            host.publish_i64(host.userdata, "xc3.k.hp", v.hp_max);
            if (id <= std::size(MemberNames))
                host.publish_text(host.userdata, "xc3.k.face",
                                  (std::string(FacePrefix) + std::to_string(id)).c_str());
            if (v.role >= 1 && v.role <= std::size(RoleNames)) {
                host.publish_text(host.userdata, "xc3.k.role", RoleNames[v.role - 1]);
                host.publish_text(host.userdata, "xc3.k.role.icon",
                                  (std::string(RolePrefix) + std::to_string(v.role)).c_str());
            }
        }
    }
    if (shown)
        host.publish_i64(host.userdata, "xc3.party_on", 1);
}

/// Where the game keeps a floor's user marker: its slot, and the region's entry. Nothing for
/// a floor the area map does not list.
struct MarkerPlace {
    u32 slot;
    const xc3::layout::MarkerRegion* region;
};
std::optional<MarkerPlace> MarkerPlaceOf(std::string_view floor) {
    const size_t sep = floor.rfind('_');
    if (sep == std::string_view::npos)
        return std::nullopt;
    u32 number = 0;
    const auto digits = floor.substr(sep + 1);
    const auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), number);
    if (ec != std::errc{} || end != digits.data() + digits.size())
        return std::nullopt;
    for (const xc3::layout::MarkerRegion& r : xc3::layout::MarkerRegions)
        if (floor.substr(0, sep) == r.region)
            return number >= 1 && number <= r.floors
                       ? std::optional(MarkerPlace{r.index * xc3::layout::MarkersPerRegion +
                                                       number - 1,
                                                   &r})
                       : std::nullopt;
    return std::nullopt;
}

bool CanMark(const Module& m, Helper::Clock::time_point now) {
    return MarkerPlaceOf(m.area) && m.progress.block() && m.helper.Ready(now) &&
           m.helper.op == xc3::helper::Op::None && m.locator.autosave() &&
           m.mark != Module::Mark::Requested;
}

/// The user marker of the floor shown: draws the game's, and places one where the map was
/// tapped while Marker is armed (a tap on the marker itself removes it: the mark_remove action).
void UpdateMarker(Module& m, const EdenDsmodHostApi& host, Helper::Clock::time_point now) {
    using K = Module::Mark;
    using R = xc3::helper::Result;
    const auto place = MarkerPlaceOf(m.area);
    const auto refuse = [&](const char* message) {
        m.mark = K::Refused;
        m.mark_message = message;
        m.mark_at = now;
    };
    const s64 seq = host.get_i64 ? host.get_i64(host.userdata, "@map_tap_seq", 0) : 0;
    if (m.mark_tap && seq != m.tap_seq) {
        m.mark_tap = false;
        const double x = host.get_f64 ? host.get_f64(host.userdata, "@map_tap_x", NAN) : NAN;
        const double y = host.get_f64 ? host.get_f64(host.userdata, "@map_tap_y", NAN) : NAN;
        // The map's y is -z. The game keeps whole world units.
        if (m.mark_armed && place && std::isfinite(x) && std::isfinite(y) &&
            std::fabs(x) < 32000 && std::fabs(y) < 32000 && CanMark(m, now) &&
            m.helper.Stage({xc3::helper::Op::PlaceMarker,
                            {place->region->index, place->slot % xc3::layout::MarkersPerRegion,
                             u64(std::llround(x)), u64(std::llround(-y))}},
                           now)) {
            m.mark = K::Requested;
            m.mark_removing = false;
            m.mark_answers = m.helper.answers;
            m.mark_message.clear();
            m.mark_at = now;
        } else if (m.mark_armed) {
            refuse("Can't place a marker right now");
        }
    }
    m.tap_seq = seq;
    switch (m.mark) {
    case K::Idle:
        break;
    case K::Requested:
        if (m.helper.answers == m.mark_answers)
            break;
        if (m.helper.result == R::Ok) {
            m.mark = K::Idle;
            m.mark_armed = false;
        } else {
            refuse(m.helper.result == R::StaleEpoch ? "Cancelled"
                   : m.mark_removing                ? "Can't remove the marker right now"
                                                    : "Can't place a marker right now");
        }
        break;
    case K::Refused:
        if (now - m.mark_at > std::chrono::seconds(4)) {
            m.mark = K::Idle;
            m.mark_message.clear();
        }
        break;
    }
    if (m.mark_armed && !MarkerPlaceOf(m.area))
        m.mark_armed = false;
    host.publish_i64(host.userdata, "xc3.mark.can", CanMark(m, now) || m.mark_armed);
    host.publish_i64(host.userdata, "xc3.mark.armed", m.mark_armed);
    struct Slot {
        std::int16_t x, z;
        u8 map, floor, kind, pad;
    } slot{};
    static_assert(sizeof(Slot) == xc3::layout::MarkerSize);
    const u64 block = m.progress.block();
    if (!place || !block ||
        !dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
            host, block + xc3::layout::GameMarkers + u64(place->slot) * xc3::layout::MarkerSize,
            &slot, sizeof slot) ||
        slot.map != place->region->map_id)
        return;
    host.publish_f64(host.userdata, "xc3.um_x", slot.x);
    host.publish_f64(host.userdata, "xc3.um_y", -double(slot.z));
    host.publish_text(host.userdata, "xc3.um_icon", std::string(PinKey).c_str());
    host.publish_i64(host.userdata, "xc3.um_on", 1);
}

constexpr size_t MaxFloorRows = 40;

/// A floor's region index on the world map (xc3_layout.h MarkerRegion::index), -1 for none.
s32 RegionIndexOf(std::string_view floor) {
    const std::string_view region = floor.substr(0, floor.find('_'));
    for (const xc3::layout::MarkerRegion& r : xc3::layout::MarkerRegions)
        if (region == r.region)
            return r.index < std::size(WorldRegions) ? s32(r.index) : -1;
    return -1;
}

/// The discovered region whose sprite covers the world picture's pixel, -1 for none. Before the
/// picture has been composed the sprites' boxes stand in.
s32 WorldRegionAt(Module& m, double px, double py) {
    std::scoped_lock lock(m.world_mutex);
    s32 best = -1;
    u32 best_alpha = 0, best_size = ~u32(0);
    for (size_t r = 0; r < std::size(WorldRegions); ++r) {
        const Module::WorldMask& mask = m.world_masks[r];
        if (!(m.world_found >> r & 1) || !mask.w)
            continue;
        const double x = px - WorldRegions[r].x, y = py - WorldRegions[r].y;
        if (x < 0 || y < 0 || x >= mask.w || y >= mask.h)
            continue;
        const u32 alpha = mask.alpha[size_t(y) * mask.w + size_t(x)], size = mask.w * mask.h;
        if (alpha >= 48 && (alpha > best_alpha + 32 || (alpha + 32 >= best_alpha && size < best_size))) {
            best = s32(r);
            best_alpha = alpha;
            best_size = size;
        }
    }
    return best;
}

/// The world map and the maps list. The world map shows the regions with a discovery; a tap on
/// one shows its map (the player's own floor for the player's region). The list holds the
/// discovered floors of the region shown, like the list beside the game's world map - or every
/// discovered floor when the game's world picture cannot be read.
void UpdateFloors(Module& m, const EdenDsmodHostApi& host) {
    const auto& places = m.text.Landmarks();
    if (m.floors_stamp != m.found_stamp || m.floors_places != places.size() ||
        m.floors_here != m.here) {
        m.floors_stamp = m.found_stamp;
        m.floors_places = places.size();
        m.floors_here = m.here;
        m.floor_all.clear();
        m.floors_region = "?"; // rebuild the list below
        std::vector<std::string_view> found;
        for (const xc3::Landmark& l : places)
            if (Found(m, l.id))
                if (const auto floor = m.assets.FloorAt(l.region, l.x, l.y, l.z);
                    std::find(found.begin(), found.end(), floor) == found.end())
                    found.push_back(floor);
        char name[16];
        u32 regions = 0;
        for (const xc3::layout::MarkerRegion& r : xc3::layout::MarkerRegions)
            for (u32 n = 1; n <= r.floors && m.floor_all.size() < MaxFloorRows; ++n) {
                std::snprintf(name, sizeof name, "%s_%02u", r.region, n);
                if (m.assets.FindFloor(name) &&
                    (m.here == name || std::find(found.begin(), found.end(), name) != found.end())) {
                    m.floor_all.emplace_back(name);
                    if (r.index < std::size(WorldRegions))
                        regions |= 1u << r.index;
                }
            }
        std::scoped_lock lock(m.world_mutex);
        m.world_found = regions;
        m.world_here = RegionIndexOf(m.here);
    }
    const s64 seq = host.get_i64 ? host.get_i64(host.userdata, "@map_tap_seq", 0) : 0;
    if (m.world_tap && seq != m.tap_seq) {
        m.world_tap = false;
        const double x = host.get_f64 ? host.get_f64(host.userdata, "@map_tap_x", NAN) : NAN;
        const double y = host.get_f64 ? host.get_f64(host.userdata, "@map_tap_y", NAN) : NAN;
        // The world area's y is minus the picture's row.
        const s32 region =
            m.world_open && std::isfinite(x) && std::isfinite(y) ? WorldRegionAt(m, x, -y) : -1;
        if (region >= 0) {
            size_t floors = 0;
            std::string first;
            for (const std::string& floor : m.floor_all)
                if (RegionIndexOf(floor) == region && !floors++)
                    first = floor;
            if (region == m.world_here)
                m.view_area.clear();
            else if (RegionIndexOf(m.view_area) != region)
                m.view_area = first;
            m.world_open = false;
            m.floors_open = floors > 1;
        }
    }
    // A floor that is no longer listed (another save) falls back to the player's.
    if (!m.view_area.empty() &&
        (m.view_area == m.here ||
         std::find(m.floor_all.begin(), m.floor_all.end(), m.view_area) == m.floor_all.end()))
        m.view_area.clear();
    const bool away = !m.view_area.empty();
    const bool world_ok = m.world_ok.load(std::memory_order_relaxed);
    if (!world_ok)
        m.world_open = false;
    if (m.world_open)
        m.floors_open = false;
    const std::string& shown = away ? m.view_area : m.here;
    const std::string region = world_ok ? shown.substr(0, shown.find('_')) : std::string();
    if (region != m.floors_region) {
        m.floors_region = region;
        m.floor_rows.clear();
        for (const std::string& floor : m.floor_all)
            if (region.empty() || floor.substr(0, floor.find('_')) == region)
                m.floor_rows.push_back(floor);
    }
    host.publish_i64(host.userdata, "xc3.fv.home", !away && !m.world_open);
    host.publish_i64(host.userdata, "xc3.fv.away", away && !m.world_open);
    host.publish_i64(host.userdata, "xc3.fv.back", away || m.world_open);
    host.publish_i64(host.userdata, "xc3.wm.can", world_ok);
    host.publish_i64(host.userdata, "xc3.wm.on", m.world_open);
    if (m.world_open) {
        char key[48];
        std::snprintf(key, sizeof key, "%s%x_%d", std::string(WorldPrefix).c_str(), m.world_found,
                      m.world_here);
        host.publish_text(host.userdata, "xc3.wm.base", key);
    }
    host.publish_i64(host.userdata, "xc3.fv.can",
                     !m.world_open && (m.floor_rows.size() > 1 || m.floors_open));
    host.publish_i64(host.userdata, "xc3.fv.on", m.floors_open);
    host.publish_i64(host.userdata, "xc3.fv.count", m.floors_open ? s64(m.floor_rows.size()) : 0);
    // While every row fits, the list blocks the map under it. Past that, the block lifts so a
    // drag scrolls (PanelRows is the manifest's (TV_BOTTOM - TV_TOP) / TV_ROW).
    host.publish_i64(host.userdata, "xc3.fv.fit",
                     m.floors_open && s64(m.floor_rows.size()) <= PanelRows);
    if (!m.floors_open)
        return;
    char key[40];
    s64 sel = -1;
    for (size_t i = 0; i < m.floor_rows.size(); ++i) {
        const std::string& floor = m.floor_rows[i];
        const std::string_view title = m.assets.FloorTitle(floor);
        std::snprintf(key, sizeof key, "xc3.fv.%zu.name", i);
        host.publish_text(host.userdata, key, title.empty() ? floor.c_str() : std::string(title).c_str());
        std::snprintf(key, sizeof key, "xc3.fv.%zu.here", i);
        host.publish_i64(host.userdata, key, floor == m.here);
        if (floor == shown)
            sel = s64(i);
    }
    host.publish_i64(host.userdata, "xc3.fv.sel", sel);
}

/// The world map picture: the game's painting under its cloud, clear over each discovered
/// region, with the player's region lit and pinned. Keeps the regions' sprite alpha for taps.
std::optional<xc3::Image> MakeWorld(Module& m, const EdenDsmodHostApi& host, u32 found, s32 here) {
    const bool late = found >> WorldOrigin & 1;
    auto picture = m.assets.UiImage(host, late ? "strm_world_thumb03" : "strm_world_thumb01");
    if (!picture || picture->w != WorldW || picture->h != WorldH)
        return std::nullopt;
    xc3::Image out = *picture;
    // The cloud tile, three times its size, 90% over the painting.
    constexpr u32 CloudScale = 3;
    const auto cloud = m.assets.UiImage(host, "mnu114_cloud");
    for (u32 y = 0; y < WorldH; ++y)
        for (u32 x = 0; x < WorldW; ++x) {
            u8* d = &out.rgba[(size_t(y) * WorldW + x) * 4];
            u32 c[3]{0x8A, 0x9C, 0xD0};
            if (cloud && cloud->w && cloud->h) {
                const u32 x0 = x / CloudScale % cloud->w, y0 = y / CloudScale % cloud->h;
                const u32 x1 = (x0 + 1) % cloud->w, y1 = (y0 + 1) % cloud->h;
                const u32 fx = x % CloudScale, fy = y % CloudScale, n = CloudScale;
                const auto at = [&](u32 cx, u32 cy, u32 i) {
                    return u32(cloud->rgba[(size_t(cy) * cloud->w + cx) * 4 + i]);
                };
                for (u32 i = 0; i < 3; ++i)
                    c[i] = ((at(x0, y0, i) * (n - fx) + at(x1, y0, i) * fx) * (n - fy) +
                            (at(x0, y1, i) * (n - fx) + at(x1, y1, i) * fx) * fy) /
                           (n * n);
            }
            for (u32 i = 0; i < 3; ++i)
                d[i] = u8((c[i] * 9 + d[i]) / 10);
            d[3] = 255;
        }
    std::array<Module::WorldMask, std::size(WorldRegions)> masks;
    const auto over = [&](const xc3::Image& sprite, s32 left, s32 top, const auto& blend) {
        for (u32 y = 0; y < sprite.h; ++y)
            for (u32 x = 0; x < sprite.w; ++x) {
                const s32 px = left + s32(x), py = top + s32(y);
                if (px < 0 || py < 0 || px >= s32(WorldW) || py >= s32(WorldH))
                    continue;
                const size_t at = (size_t(py) * WorldW + size_t(px)) * 4;
                blend(&out.rgba[at], &picture->rgba[at], &sprite.rgba[(size_t(y) * sprite.w + x) * 4]);
            }
    };
    for (size_t r = 0; r < std::size(WorldRegions); ++r) {
        if (!(found >> r & 1))
            continue;
        const auto sprite = m.assets.UiImage(
            host, std::string("mnu114_sel_") + (r == 0 && late ? "01b" : WorldRegions[r].sprite));
        if (!sprite)
            continue;
        masks[r].w = sprite->w;
        masks[r].h = sprite->h;
        masks[r].alpha.resize(size_t(sprite->w) * sprite->h);
        for (size_t i = 0; i < masks[r].alpha.size(); ++i)
            masks[r].alpha[i] = sprite->rgba[i * 4 + 3];
        // The painting shows through the sprite's shape and, fading, its glow.
        over(*sprite, WorldRegions[r].x, WorldRegions[r].y, [](u8* d, const u8* p, const u8* sp) {
            const u32 a = std::min<u32>(255, sp[3] * 8 / 5);
            for (u32 i = 0; i < 3; ++i)
                d[i] = u8((d[i] * (255 - a) + p[i] * a) / 255);
        });
        if (s32(r) != here)
            continue;
        over(*sprite, WorldRegions[r].x, WorldRegions[r].y, [](u8* d, const u8*, const u8* sp) {
            const u32 a = sp[3] * 7 / 10;
            for (u32 i = 0; i < 3; ++i)
                d[i] = u8((d[i] * (255 - a) + sp[i] * a) / 255);
        });
        // The game's pin, its tip on the middle of the region's shape.
        u64 sum = 0, sum_x = 0, sum_y = 0;
        for (u32 y = 0; y < sprite->h; ++y)
            for (u32 x = 0; x < sprite->w; ++x) {
                const u32 a = masks[r].alpha[size_t(y) * sprite->w + x];
                sum += a;
                sum_x += u64(a) * x;
                sum_y += u64(a) * y;
            }
        const auto pin = m.assets.UiImage(host, "mnu114_pin");
        if (pin && sum)
            over(*pin, WorldRegions[r].x + s32(sum_x / sum) - s32(pin->w / 2),
                 WorldRegions[r].y + s32(sum_y / sum) - s32(pin->h) + 4,
                 [](u8* d, const u8*, const u8* sp) {
                     for (u32 i = 0; i < 3; ++i)
                         d[i] = u8((d[i] * (255 - sp[3]) + sp[i] * sp[3]) / 255);
                 });
    }
    std::scoped_lock lock(m.world_mutex);
    m.world_masks = std::move(masks);
    return out;
}

constexpr size_t MaxTravelRows = 80;

bool CanTravel(const Module& m, Helper::Clock::time_point now) {
    return m.progress.block() && m.helper.Ready(now) && m.helper.op == xc3::helper::Op::None &&
           m.locator.autosave() && m.travel != Module::Travel::Requested;
}

/// What the game's own list calls a travel point's kind.
const char* TravelKind(u8 category) {
    return category == 0 ? "Rest Spot" : category == 1 ? "Secret Area" : category == 2 ? "Landmark" : "";
}

/// Skip travel: the discovered travel points of the region shown, as the game's area map lists
/// them (landmarks, then rest spots, then secret areas), and the request's outcome.
void UpdateTravel(Module& m, const EdenDsmodHostApi& host, Helper::Clock::time_point now) {
    using K = Module::Travel;
    using R = xc3::helper::Result;
    const std::string region = m.area.substr(0, m.area.find('_'));
    const auto& places = m.text.Landmarks();
    if (region != m.travel_region || m.travel_stamp != m.found_stamp ||
        m.travel_places != places.size()) {
        const u32 picked = m.travel_sel >= 0 && size_t(m.travel_sel) < m.travel_rows.size()
                               ? m.travel_rows[size_t(m.travel_sel)]
                               : ~u32(0);
        m.travel_region = region;
        m.travel_stamp = m.found_stamp;
        m.travel_places = places.size();
        m.travel_rows.clear();
        m.travel_sel = -1;
        for (const u8 category : {u8(2), u8(0), u8(1)})
            for (u32 i = 0; i < places.size() && m.travel_rows.size() < MaxTravelRows; ++i)
                if (const xc3::Landmark& l = places[i];
                    l.category == category && l.jump && l.region == region && Found(m, l.id)) {
                    if (i == picked)
                        m.travel_sel = s32(m.travel_rows.size());
                    m.travel_rows.push_back(i);
                }
    }
    switch (m.travel) {
    case K::Idle:
        break;
    case K::Requested:
        if (m.helper.answers == m.travel_answers)
            break;
        if (m.helper.result == R::Ok) {
            m.travel = K::Idle;
            m.travel_open = false;
            m.travel_sel = -1;
            m.view_area.clear(); // follow the player to where they land
            m.world_open = false;
        } else {
            m.travel = K::Refused;
            m.travel_at = now;
            m.travel_message = m.helper.result == R::StaleEpoch    ? "Cancelled"
                               : m.helper.result == R::GameRefused ? "Can't travel there right now"
                                                                   : "Can't travel right now";
        }
        break;
    case K::Refused:
        if (now - m.travel_at > std::chrono::seconds(4)) {
            m.travel = K::Idle;
            m.travel_message.clear();
        }
        break;
    }
    const bool can = CanTravel(m, now);
    host.publish_i64(host.userdata, "xc3.tv.can", (can && !m.travel_rows.empty()) || m.travel_open);
    host.publish_i64(host.userdata, "xc3.tv.on", m.travel_open);
    host.publish_i64(host.userdata, "xc3.tv.count", m.travel_open ? s64(m.travel_rows.size()) : 0);
    host.publish_i64(host.userdata, "xc3.tv.sel", m.travel_open ? m.travel_sel : -1);
    host.publish_i64(host.userdata, "xc3.tv.fit",
                     m.travel_open && s64(m.travel_rows.size()) <= PanelRows);
    if (!m.travel_open)
        return;
    char key[40];
    for (size_t i = 0; i < m.travel_rows.size(); ++i) {
        const xc3::Landmark& l = places[m.travel_rows[i]];
        std::snprintf(key, sizeof key, "xc3.tv.%zu.name", i);
        host.publish_text(host.userdata, key, l.name.c_str());
        std::snprintf(key, sizeof key, "xc3.tv.%zu.kind", i);
        host.publish_text(host.userdata, key, TravelKind(l.category));
    }
    const bool picked = m.travel_sel >= 0 && size_t(m.travel_sel) < m.travel_rows.size();
    host.publish_i64(host.userdata, "xc3.tv.go", picked && can);
    host.publish_i64(host.userdata, "xc3.tv.wait", picked && !can);
    if (picked)
        host.publish_text(host.userdata, "xc3.tv.pick",
                          places[m.travel_rows[size_t(m.travel_sel)]].name.c_str());
}

void SampleCallback(void* p, const EdenDsmodHostApi* host) {
    static std::atomic_flag reported = ATOMIC_FLAG_INIT;
    try {
        if (!p || !host)
            return;
        auto* m = static_cast<Module*>(p);
        if (!m->text_loader.joinable())
            m->text_loader = std::thread([m, host] {
                try {
                    m->text.Load(m->assets, *host);
                } catch (...) {
                }
            });
        m->progress.Tick(*host, m->locator.quest_state());
        if (m->progress.valid() && m->progress.tracked() != m->last_tracked) {
            m->last_tracked = m->progress.tracked();
            m->locator.Refresh();
            // The quest page follows the game's quest menu: a newly tracked quest is selected.
            if (m->last_tracked) {
                m->selected_quest = m->last_tracked;
                if (m->quest_tab == TabCompleted)
                    m->quest_tab = TabAll;
                m->dirty = true;
            }
        }
        m->helper.Upkeep(Helper::Clock::now());
        Rebuild(*m);
        UpdateFog(*m);
        UpdateFound(*m, *host);
        UpdateOpened(*m, *host);
        m->locator.Tick(*host);
        UpdateSave(*m, *host, Helper::Clock::now());
        UpdateTrack(*m, Helper::Clock::now());
        m->kit_id = m->kit >= 1 && m->kit <= ShownMembers ? ShownIds(*m, *host)[m->kit - 1] : 0;
        {
            // The open member's record, read once: the kit, the class list's rows (the classes
            // with a name, unlocked or on the way) and, behind Interlink, the form.
            const std::vector<u8> record = m->kit_id ? ReadRecordOf(*m, *host, m->kit_id) : std::vector<u8>{};
            m->kit_now = xc3::ReadKit(record, host->main_base + xc3::layout::CharacterStatsVtable);
            m->class_rows.clear();
            if (m->kit_now)
                for (const xc3::ClassEntry& c : xc3::ReadClasses(record, m->text.PlayableClasses()))
                    if (!m->text.ClassName(c.klass).empty())
                        m->class_rows.push_back(c);
            const bool form = m->kit_now && m->interlink_open;
            m->form = form ? ReadOuroborosOf(*m, *host, m->kit_id) : std::nullopt;
            m->form_on = m->form && FormInUse(*m, *host, m->kit_id);
            RebuildPicks(*m);
            RebuildTree(*m);
        }
        UpdateEquip(*m, Helper::Clock::now());
        RebuildAccessories(*m, *host, Helper::Clock::now());
        u64 player = m->locator.player();
        u64 goal_at = m->locator.objective() ? m->locator.objective() + xc3::layout::PointPosition : 0;
        // No tracked marker while the quest menu tracks nothing.
        const u64 tracked_at = m->locator.tracked() && (!m->progress.valid() || m->last_tracked)
                                   ? m->locator.tracked() + xc3::layout::PointPosition
                                   : 0;
        const std::string tracked_icon =
            m->tracked_kind == 2 ? MiniKey(MiniHero, MiniQuestRow) : std::string(TrackedKey);
        std::string forced_area;
#if XC3_PROBE
        if (!m->probe.read_file)
            m->probe.read_file = [m, host](const std::string& path) {
                return m->assets.ReadFile(*host, path);
            };
        m->probe.Tick(*host);
        player = m->probe.picked() ? m->probe.picked() : player;
        goal_at = m->probe.goal() ? m->probe.goal() : goal_at;
        forced_area = m->probe.area();
#endif
        if (forced_area.empty())
            forced_area = m->view_area;
        PublishMap(*m, *host, player, goal_at, tracked_at, tracked_icon, forced_area);
        UpdateFloors(*m, *host);
        UpdateMarker(*m, *host, Helper::Clock::now());
        UpdateTravel(*m, *host, Helper::Clock::now());
        PublishParty(*m, *host);
        PublishKit(*m, *host);
        PublishStatus(*m, *host);
        PublishProgress(*m, *host);
        PublishHelper(*m, *host);
    } catch (...) {
        if (!reported.test_and_set() && host && host->log)
            host->log(host->userdata, EDEN_DSMOD_LOG_ERROR, "XC3 DSMod sample callback failed");
    }
}
void TickCallback(void*, const EdenDsmodHostApi*) {}
void ConfigureCallback(void* p, const EdenDsmodHostExtensions* ext) {
    if (!p)
        return;
    auto& h = static_cast<Module*>(p)->helper;
    h = Helper{};
    // The host offers a mailbox only when the package's load plan matched this build and its
    // helper code is installed.
    if (!ext || ext->version != EDEN_DSMOD_EXT_VERSION || ext->struct_size != sizeof(*ext) ||
        ext->abi_hash != EDEN_DSMOD_EXT_HASH || !ext->mailbox_address ||
        ext->mailbox_size < xc3::helper::MailboxSize || !ext->load_u32 || !ext->load_u64 ||
        !ext->store_u32 || !ext->store_u64)
        return;
    const HelperIo io{ext->userdata, ext->load_u32, ext->load_u64, ext->store_u32, ext->store_u64};
    h.client.emplace(HelperLoad32{io}, HelperLoad64{io}, HelperStore32{io}, HelperStore64{io});
    if (h.client->Initialize())
        h.last = "configured";
    else
        h.client.reset();
}
EdenDsmodBool ActionCallback(void* p, const char* action, std::int64_t argument) {
    if (!p || !action)
        return EDEN_DSMOD_FALSE;
    auto& m = *static_cast<Module*>(p);
    const std::string_view a(action);
    const auto in = [argument](size_t n) { return argument >= 0 && u64(argument) < n; };
    if (a == "items_tab" && in(xc3::ItemCategories)) {
        m.item_tab = u32(argument);
        m.item_sel = 0;
    } else if (a == "items_select" && in(m.items.size())) {
        m.item_sel = u32(argument);
        return EDEN_DSMOD_TRUE;
    } else if (a == "quick_save") {
        const auto now = Helper::Clock::now();
        if (!CanSave(m, now) || !m.helper.Stage({xc3::helper::Op::Save, {}}, now))
            return EDEN_DSMOD_FALSE;
        m.save = Module::Save::Requested;
        m.save_answers = m.helper.answers;
        m.save_message = "Saving...";
        m.save_at = now;
        return EDEN_DSMOD_TRUE;
    } else if (a == "quest_track") {
        const auto now = Helper::Clock::now();
        const bool on = !m.quest_detail.tracked;
        if (!CanTrack(m, now) ||
            !m.helper.Stage({xc3::helper::Op::SetTracked, {m.quest_detail.id, on}}, now))
            return EDEN_DSMOD_FALSE;
        m.track = Module::Track::Requested;
        m.track_answers = m.helper.answers;
        m.track_id = m.quest_detail.id;
        m.track_on = on;
        m.track_message.clear();
        m.track_at = now;
        return EDEN_DSMOD_TRUE;
    } else if (a == "helper_ping") {
        return m.helper.Stage({xc3::helper::Op::Ping, {}}, Helper::Clock::now()) ? EDEN_DSMOD_TRUE
                                                                                 : EDEN_DSMOD_FALSE;
    } else if (a == "items_sort" && in(xc3::ItemSorts)) {
        m.item_sort = xc3::ItemSort(argument);
        m.item_sel = 0;
    } else if (a == "items_sort_next") {
        // The game's sort button: each press moves to the next order.
        m.item_sort = xc3::ItemSort((u32(m.item_sort) + 1) % xc3::ItemSorts);
        m.item_sel = 0;
    } else if (a == "quest_tab" && in(QuestTabs)) {
        m.quest_tab = u32(argument);
    } else if (a == "quest_select" && in(m.quests.size())) {
        m.selected_quest = m.quests[size_t(argument)].id;
    } else if ((a == "cpd_prev" || a == "cpd_next") && !m.colonies.empty()) {
        const u32 n = u32(m.colonies.size());
        m.colony = (m.colony + (a == "cpd_next" ? 1 : n - 1)) % n;
        m.card = 0;
    } else if (a == "cpd_pick" && in(m.cards.size())) {
        m.card = u32(argument);
    } else if (a == "party_pick" && in(ShownMembers)) {
        m.kit = u32(argument) + 1;
        CloseSide(m);
        return EDEN_DSMOD_TRUE;
    } else if (a == "kit_back") {
        m.kit = 0;
        CloseSide(m);
        return EDEN_DSMOD_TRUE;
    } else if (a == "acc_slot" && in(xc3::layout::AccessoryCount)) {
        // A second tap on the open slot closes the picker.
        const s32 next = m.kit_id && m.acc_slot != s32(argument) ? s32(argument) : -1;
        CloseSide(m);
        m.acc_slot = next;
        m.acc_rows.clear();
        return EDEN_DSMOD_TRUE;
    } else if (a == "acc_close" || a == "side_close") {
        CloseSide(m);
        return EDEN_DSMOD_TRUE;
    } else if (a == "gem_slot" && in(xc3::layout::GemCount)) {
        // Only a slot the character's level has opened; a second tap closes the picker.
        const bool open = m.kit_now && u32(argument) < m.kit_now->gem_slots &&
                          m.gem_slot != s32(argument);
        CloseSide(m);
        m.gem_slot = open ? s32(argument) : -1;
        return EDEN_DSMOD_TRUE;
    } else if ((a == "gem_pick" && in(xc3::layout::GemKinds)) || a == "gem_remove") {
        // The first tap on a gem shows what it does, the second sets it.
        if (m.gem_slot < 0)
            return EDEN_DSMOD_FALSE;
        const bool remove = a == "gem_remove";
        if (!remove && m.gem_sel != s32(argument)) {
            m.gem_sel = s32(argument);
            return EDEN_DSMOD_TRUE;
        }
        const auto now = Helper::Clock::now();
        const u64 kind = remove ? xc3::helper::NoGem : u64(GemCellKind(u32(argument)));
        if ((!remove && !m.progress.GemLevel(u32(kind))) || !CanEquip(m, now) ||
            !m.helper.Stage({xc3::helper::Op::EquipGem, {m.kit_id, u64(m.gem_slot), kind}}, now))
            return EDEN_DSMOD_FALSE;
        m.equip = Module::Equip::Requested;
        m.equip_answers = m.helper.answers;
        m.equip_message.clear();
        m.equip_at = now;
        return EDEN_DSMOD_TRUE;
    } else if ((a == "skill_info" && in(xc3::layout::ClassSkillsShown)) ||
               (a == "art_info" && in(xc3::layout::ArtCount))) {
        const u32 next = (a == "art_info" ? 101 : 1) + u32(argument);
        const bool same = m.info == next;
        CloseSide(m);
        m.info = same || !m.kit_id ? 0 : next;
        return EDEN_DSMOD_TRUE;
    } else if ((a == "pick" && in(m.picks.size())) || a == "pick_remove") {
        // The first tap on a choice shows what it does, the second sets it in the open slot.
        const auto open = OpenSlotOf(m);
        const bool remove = a == "pick_remove";
        if (!open || (remove && (!open->master || !open->holds)))
            return EDEN_DSMOD_FALSE;
        if (!remove && m.pick_sel != s32(argument)) {
            m.pick_sel = s32(argument);
            return EDEN_DSMOD_TRUE;
        }
        const xc3::Choice c = remove ? xc3::Choice{} : m.picks[size_t(argument)];
        if (c.id == open->holds)
            return EDEN_DSMOD_TRUE;
        const auto now = Helper::Clock::now();
        const xc3::helper::Op op = open->art ? xc3::helper::Op::SetArt : xc3::helper::Op::SetSkill;
        if (!CanEquip(m, now) || !m.helper.Stage({op, {m.kit_id, open->slot, c.id, c.level}}, now))
            return EDEN_DSMOD_FALSE;
        m.equip = Module::Equip::Requested;
        m.equip_answers = m.helper.answers;
        m.equip_message.clear();
        m.equip_at = now;
        return EDEN_DSMOD_TRUE;
    } else if (a == "class_pick" && in(m.class_rows.size())) {
        // The first tap on an unlocked class marks it, the second changes to it.
        const xc3::ClassEntry c = m.class_rows[size_t(argument)];
        if (!m.classes_open || !m.kit_now || m.kit_id > std::size(MemberNames) || !c.rank ||
            c.klass == m.kit_now->klass) {
            m.class_sel = 0;
            return EDEN_DSMOD_TRUE;
        }
        if (m.class_sel != c.klass) {
            m.class_sel = c.klass;
            return EDEN_DSMOD_TRUE;
        }
        const auto now = Helper::Clock::now();
        if (!CanEquip(m, now) ||
            !m.helper.Stage({xc3::helper::Op::ChangeClass, {m.kit_id, c.klass}}, now))
            return EDEN_DSMOD_FALSE;
        m.equip = Module::Equip::Requested;
        m.equip_answers = m.helper.answers;
        m.equip_message.clear();
        m.equip_at = now;
        return EDEN_DSMOD_TRUE;
    } else if (a == "tree_open") {
        if (!m.interlink_open || (!m.tree_open && !m.form_on))
            return EDEN_DSMOD_FALSE;
        m.tree_open = !m.tree_open;
        m.tree_sel = 0;
        return EDEN_DSMOD_TRUE;
    } else if (a == "tree_pick" && in(m.tree_rows.size())) {
        // The first tap on a node shows what it gives, the second acquires an open one.
        const u32 node = m.tree_rows[size_t(argument)];
        if (m.tree_sel != node) {
            m.tree_sel = node;
            return EDEN_DSMOD_TRUE;
        }
        const auto tree = m.text.Tree(m.kit_id);
        const auto now = Helper::Clock::now();
        if (!m.tree_open || !m.form || !m.form_on || !xc3::TreeNodeOpen(tree, m.form->tree, node) ||
            m.form->sp < tree[node - 1].cost || !CanEquip(m, now) ||
            !m.helper.Stage({xc3::helper::Op::TreeAcquire, {m.kit_id, node, tree[node - 1].cost}}, now))
            return EDEN_DSMOD_FALSE;
        m.equip = Module::Equip::Requested;
        m.equip_answers = m.helper.answers;
        m.equip_message.clear();
        m.equip_at = now;
        return EDEN_DSMOD_TRUE;
    } else if (a == "classes_open" || a == "interlink_open") {
        const bool classes = a == "classes_open";
        const bool open = m.kit_id && !(classes ? m.classes_open : m.interlink_open);
        CloseSide(m);
        (classes ? m.classes_open : m.interlink_open) = open;
        return EDEN_DSMOD_TRUE;
    } else if ((a == "acc_pick" && in(m.acc_rows.size())) || a == "acc_remove") {
        const auto now = Helper::Clock::now();
        const u64 item = a == "acc_remove" ? xc3::helper::NoAccessory
                                           : u64(m.acc_rows[size_t(argument)].index);
        if (m.acc_slot < 0 || !CanEquip(m, now) ||
            !m.helper.Stage({xc3::helper::Op::EquipAccessory, {m.kit_id, u64(m.acc_slot), item}},
                            now))
            return EDEN_DSMOD_FALSE;
        m.equip = Module::Equip::Requested;
        m.equip_answers = m.helper.answers;
        m.equip_message.clear();
        m.equip_at = now;
        return EDEN_DSMOD_TRUE;
    } else if (a == "mark_arm") {
        if (!m.mark_armed && !CanMark(m, Helper::Clock::now()))
            return EDEN_DSMOD_FALSE;
        m.mark_armed = !m.mark_armed;
        m.mark_tap = false;
        m.travel_open = m.floors_open = false;
        return EDEN_DSMOD_TRUE;
    } else if (a == "travel_open") {
        if (!m.travel_open && (!CanTravel(m, Helper::Clock::now()) || m.travel_rows.empty()))
            return EDEN_DSMOD_FALSE;
        m.travel_open = !m.travel_open;
        m.travel_sel = -1;
        m.mark_armed = m.mark_tap = m.floors_open = false;
        return EDEN_DSMOD_TRUE;
    } else if (a == "floors_open") {
        m.floors_open = !m.floors_open;
        m.mark_armed = m.mark_tap = m.travel_open = false;
        return EDEN_DSMOD_TRUE;
    } else if (a == "world_open") {
        if (!m.world_open && !m.world_ok.load(std::memory_order_relaxed))
            return EDEN_DSMOD_FALSE;
        m.world_open = !m.world_open;
        m.mark_armed = m.mark_tap = m.travel_open = m.floors_open = m.world_tap = false;
        return EDEN_DSMOD_TRUE;
    } else if (a == "world_tap") {
        m.world_tap = m.world_open;
        return EDEN_DSMOD_TRUE;
    } else if (a == "floor_pick") {
        if (!m.floors_open || argument < 0 || size_t(argument) >= m.floor_rows.size())
            return EDEN_DSMOD_FALSE;
        const std::string& floor = m.floor_rows[size_t(argument)];
        m.view_area = floor == m.here ? std::string() : floor;
        m.floors_open = false;
        return EDEN_DSMOD_TRUE;
    } else if (a == "view_here") {
        m.view_area.clear();
        m.floors_open = m.world_open = false;
        return EDEN_DSMOD_TRUE;
    } else if (a == "travel_pick") {
        if (!m.travel_open || argument < 0 || size_t(argument) >= m.travel_rows.size())
            return EDEN_DSMOD_FALSE;
        m.travel_sel = m.travel_sel == s32(argument) ? -1 : s32(argument);
        return EDEN_DSMOD_TRUE;
    } else if (a == "travel_go") {
        const auto now = Helper::Clock::now();
        if (!m.travel_open || m.travel_sel < 0 || size_t(m.travel_sel) >= m.travel_rows.size())
            return EDEN_DSMOD_FALSE;
        const xc3::Landmark& l = m.text.Landmarks()[m.travel_rows[size_t(m.travel_sel)]];
        m.travel_at = now;
        if (!CanTravel(m, now) ||
            !m.helper.Stage({xc3::helper::Op::SkipTravel, {l.id, l.jump_map, l.jump, l.condition}},
                            now)) {
            m.travel = Module::Travel::Refused;
            m.travel_message = "Can't travel right now";
            return EDEN_DSMOD_FALSE;
        }
        m.travel = Module::Travel::Requested;
        m.travel_answers = m.helper.answers;
        m.travel_message.clear();
        return EDEN_DSMOD_TRUE;
    } else if (a == "mark_tap") {
        if (!m.mark_armed)
            return EDEN_DSMOD_FALSE;
        m.mark_tap = true;
        return EDEN_DSMOD_TRUE;
    } else if (a == "mark_remove") {
        // The marker itself was tapped while Marker is armed.
        const auto now = Helper::Clock::now();
        const auto place = MarkerPlaceOf(m.area);
        if (!m.mark_armed || !place)
            return EDEN_DSMOD_FALSE;
        m.mark_removing = true;
        m.mark_at = now;
        if (!CanMark(m, now) ||
            !m.helper.Stage({xc3::helper::Op::RemoveMarker,
                             {place->region->index, place->slot % xc3::layout::MarkersPerRegion}},
                            now)) {
            m.mark = Module::Mark::Refused;
            m.mark_message = "Can't remove the marker right now";
            return EDEN_DSMOD_FALSE;
        }
        m.mark = Module::Mark::Requested;
        m.mark_answers = m.helper.answers;
        m.mark_message.clear();
        return EDEN_DSMOD_TRUE;
    } else if (a == "map_filter" && in(MapFilters)) {
        m.map_filter ^= 1u << u32(argument);
        return EDEN_DSMOD_TRUE;
    } else {
        return EDEN_DSMOD_FALSE;
    }
    m.dirty = true;
    return EDEN_DSMOD_TRUE;
}
EdenDsmodBool LoadImageCallback(void* p, const EdenDsmodHostApi* host, const char* key,
                                void* receiver, EdenDsmodImageSink sink) {
    try {
        if (!p || !host || !key || !sink)
            return EDEN_DSMOD_FALSE;
        const std::string_view k(key);
        auto& assets = static_cast<Module*>(p)->assets;
        const auto send = [&](const xc3::Image& img) {
            sink(receiver, img.w, img.h, img.rgba.data(), img.rgba.size());
            return EDEN_DSMOD_TRUE;
        };
        const auto number = [&](std::string_view prefix) -> u32 {
            u32 n = 0;
            const auto s = k.substr(prefix.size());
            const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), n);
            return ec == std::errc{} && end == s.data() + s.size() ? n : 0;
        };
        const auto cell = [&](std::string_view sheet, u32 size, u32 col, u32 row) {
            const auto img = assets.UiImage(*host, sheet);
            return img && (col + 1) * size <= img->w && (row + 1) * size <= img->h
                       ? std::optional(xc3::Crop(*img, col * size, row * size, size, size))
                       : std::nullopt;
        };
        if (k == ArrowKey) {
            const auto icon = cell("icon_map_mini", MiniCell, 0, 0);
            return send(icon ? *icon : MakeArrow());
        }
        if (k == GoalKey) {
            const auto icon = cell("icon_map_mini", MiniCell, 0, 2);
            return send(icon ? *icon : MakeGoal());
        }
        if (k == TrackedKey) {
            const auto icon = cell("icon_map_mini", MiniCell, 2, 2);
            return icon ? send(*icon) : EDEN_DSMOD_FALSE;
        }
        if (k.starts_with(MiniPrefix)) {
            const auto parse = [](std::string_view t, u32& out) {
                const auto [end, ec] = std::from_chars(t.data(), t.data() + t.size(), out);
                return !t.empty() && ec == std::errc{} && end == t.data() + t.size();
            };
            const auto s = k.substr(MiniPrefix.size());
            const size_t sep = s.find('_');
            u32 col = 0, row = 0;
            const auto icon = sep != std::string_view::npos && parse(s.substr(0, sep), col) &&
                                      parse(s.substr(sep + 1), row)
                                  ? cell("icon_map_mini", MiniCell, col, row)
                                  : std::nullopt;
            return icon ? send(*icon) : EDEN_DSMOD_FALSE;
        }
        if (k == PinKey) {
            const auto icon = cell("icon_map_mini", MiniCell, MiniPinCol, MiniPinRow);
            return icon ? send(MakePin(*icon)) : EDEN_DSMOD_FALSE;
        }
        if (k == PanelKey)
            return send(MakeGradient(256, 4, false, 0xE6, 0x48));
        if (k == ShadeKey)
            return send(MakeGradient(4, 128, true, 0xF0, 0x00));
        if (k == FontAtlasKey) {
            const auto wifnt = assets.ReadFile(*host, xc3::FontPath);
            const auto atlas = wifnt ? xc3::FontAtlas(*wifnt) : std::nullopt;
            return atlas ? send(*atlas) : EDEN_DSMOD_FALSE;
        }
        if (k.starts_with(FacePrefix)) {
            const u32 id = number(FacePrefix);
            const auto face = id ? cell("icon_chara_battle", FaceCell, (id - 1) % FaceCols,
                                        (id - 1) / FaceCols)
                                 : std::nullopt;
            return face ? send(*face) : EDEN_DSMOD_FALSE;
        }
        if (k.starts_with(RolePrefix)) {
            const u32 role = number(RolePrefix);
            const auto icon = role >= 1 && role <= RoleCount
                                  ? cell("icon_role", RoleCell, role - 1, 0)
                                  : std::nullopt;
            return icon ? send(*icon) : EDEN_DSMOD_FALSE;
        }
        if (k == BlankKey)
            return send(xc3::Image{1, 1, std::vector<u8>(4)});
        if (k.starts_with(UiPrefix)) {
            std::string_view name = k.substr(UiPrefix.size());
            std::array<u32, 4> cut{};
            const size_t at = name.find('@');
            const bool cropped = at != std::string_view::npos;
            if (cropped) {
                std::string_view rest = name.substr(at + 1);
                for (u32& v : cut) {
                    const auto [end, ec] = std::from_chars(rest.data(), rest.data() + rest.size(), v);
                    if (ec != std::errc{})
                        return EDEN_DSMOD_FALSE;
                    rest.remove_prefix(size_t(end - rest.data()));
                    if (!rest.empty())
                        rest.remove_prefix(1);
                }
                name = name.substr(0, at);
            }
            const bool light = name.ends_with("~a");
            if (light)
                name.remove_suffix(2);
            auto img = assets.UiSet(*host, name);
            if (!img)
                return EDEN_DSMOD_FALSE;
            if (cropped) {
                if (!cut[2] || !cut[3] || cut[0] + cut[2] > img->w || cut[1] + cut[3] > img->h)
                    return EDEN_DSMOD_FALSE;
                img = xc3::Crop(*img, cut[0], cut[1], cut[2], cut[3]);
            }
            if (light)
                AlphaFromLight(*img);
            return send(*img);
        }
        if (k.starts_with(CellPrefix)) {
            // <sheet>/<w>x<h>/<n>
            const std::string_view s = k.substr(CellPrefix.size());
            const size_t a = s.find('/'), x = s.find('x', a), b = s.find('/', x);
            u32 cw = 0, ch = 0, n = 0;
            if (a == std::string_view::npos || x == std::string_view::npos ||
                b == std::string_view::npos ||
                std::from_chars(s.data() + a + 1, s.data() + x, cw).ec != std::errc{} ||
                std::from_chars(s.data() + x + 1, s.data() + b, ch).ec != std::errc{} ||
                std::from_chars(s.data() + b + 1, s.data() + s.size(), n).ec != std::errc{} || !cw ||
                !ch)
                return EDEN_DSMOD_FALSE;
            const auto sheet = assets.UiImage(*host, s.substr(0, a));
            const u32 cols = sheet ? sheet->w / cw : 0;
            if (!cols || (n / cols + 1) * ch > sheet->h)
                return EDEN_DSMOD_FALSE;
            return send(xc3::Crop(*sheet, n % cols * cw, n / cols * ch, cw, ch));
        }
        if (k.starts_with(GradPrefix)) {
            const std::string_view s = k.substr(GradPrefix.size());
            u32 from = 0, to = 0;
            if (s.size() < 17 || s[8] != '/' ||
                std::from_chars(s.data(), s.data() + 8, from, 16).ec != std::errc{} ||
                std::from_chars(s.data() + 9, s.data() + 17, to, 16).ec != std::errc{})
                return EDEN_DSMOD_FALSE;
            return send(MakeBlend(from, to, !s.ends_with("/h")));
        }
        if (k == MapBgKey)
            return send(MakeMapBackdrop());
        if (k.starts_with(WorldPrefix)) {
            const auto s = k.substr(WorldPrefix.size());
            const size_t sep = s.find('_');
            u32 found = 0;
            s32 here = -1;
            if (sep == std::string_view::npos ||
                std::from_chars(s.data(), s.data() + sep, found, 16).ec != std::errc{} ||
                std::from_chars(s.data() + sep + 1, s.data() + s.size(), here).ec != std::errc{})
                return EDEN_DSMOD_FALSE;
            const auto img = MakeWorld(*static_cast<Module*>(p), *host, found, here);
            return img ? send(*img) : EDEN_DSMOD_FALSE;
        }
        if (k == CheckKey)
            return send(MakeCheck());
        if (k.starts_with(RingPrefix)) {
            const auto s = k.substr(RingPrefix.size());
            const size_t sep = s.find('_');
            u32 col = 0, row = 0;
            const auto parse = [](std::string_view t, u32& out) {
                const auto [end, ec] = std::from_chars(t.data(), t.data() + t.size(), out);
                return !t.empty() && ec == std::errc{} && end == t.data() + t.size();
            };
            const auto icon = sep != std::string_view::npos && parse(s.substr(0, sep), col) &&
                                      parse(s.substr(sep + 1), row)
                                  ? cell("icon_map_mini", MiniCell, col, row)
                                  : std::nullopt;
            return icon ? send(MakeRingIcon(*icon)) : EDEN_DSMOD_FALSE;
        }
        if (k.starts_with(GimmickPrefix)) {
            const auto s = k.substr(GimmickPrefix.size());
            u32 n = 0;
            const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), n);
            const auto icon = !s.empty() && ec == std::errc{} && end == s.data() + s.size()
                                  ? cell("icon_field", FieldCell, n % FieldCols, n / FieldCols)
                                  : std::nullopt;
            return icon ? send(*icon) : EDEN_DSMOD_FALSE;
        }
        // The fog hash after '@' only names the version; the current snapshot is applied.
        const auto unhashed = [](std::string_view s) { return s.substr(0, s.find('@')); };
        // "<floor>~<variants>": the floor, and the bit set of its variants to draw.
        const auto split = [](std::string_view s, u32& variants) {
            const size_t at = s.find('~');
            variants = 0;
            if (at != std::string_view::npos)
                std::from_chars(s.data() + at + 1, s.data() + s.size(), variants);
            return s.substr(0, at);
        };
        Module& m = *static_cast<Module*>(p);
        if (k.starts_with(DetailPrefix)) {
            const auto s = unhashed(k.substr(DetailPrefix.size()));
            const size_t slash = s.find('/'), sep = s.find('_', slash);
            u32 cx = 0, cz = 0;
            if (slash == std::string_view::npos || sep == std::string_view::npos ||
                std::from_chars(s.data() + slash + 1, s.data() + sep, cx).ec != std::errc{} ||
                std::from_chars(s.data() + sep + 1, s.data() + s.size(), cz).ec != std::errc{})
                return EDEN_DSMOD_FALSE;
            u32 variants = 0;
            const std::string_view floor = split(s.substr(0, slash), variants);
            const xc3::Floor* f = assets.FindFloor(floor);
            if (!f)
                return EDEN_DSMOD_FALSE;
            const bool fogged = xc3::Fog::Grid(*f).has_value();
            const auto fog = fogged ? FloorFog(m, *f) : nullptr;
            if (fogged && !fog)
                return send(xc3::Image{1, 1, std::vector<u8>(4)});
            auto img = assets.DetailImage(*host, floor, cx, cz, variants);
            if (!img)
                return EDEN_DSMOD_FALSE;
            if (fog) {
                const float side = float(xc3::DetailTiles(*f)) * xc3::BaseTileUnits;
                const float x0 = f->min_x + float(cx) * side, z0 = f->min_z + float(cz) * side;
                fog->Apply(*img, x0, z0, x0 + side, z0 + side);
            }
            return send(*img);
        }
        if (!k.starts_with(ImagePrefix))
            return EDEN_DSMOD_FALSE;
        // `shown` names the picture (the floor with its variants), `floor` the floor alone.
        const std::string shown(unhashed(k.substr(ImagePrefix.size())));
        u32 variants = 0;
        const std::string floor(split(shown, variants));
        const xc3::Floor* f = assets.FindFloor(floor);
        if (!f || !xc3::Fog::Grid(*f)) {
            const auto img = assets.FloorImage(*host, floor, variants);
            return img ? send(*img) : EDEN_DSMOD_FALSE;
        }
        const auto fog = FloorFog(m, *f);
        if (!fog)
            return send(xc3::Image{1, 1, std::vector<u8>(4)});
        std::shared_ptr<const xc3::Image> clear;
        {
            std::scoped_lock lock(m.base_cache.mutex);
            if (m.base_cache.floor == shown)
                clear = m.base_cache.image;
        }
        if (!clear) {
            auto img = assets.FloorImage(*host, floor, variants);
            if (!img)
                return EDEN_DSMOD_FALSE;
            clear = std::make_shared<const xc3::Image>(std::move(*img));
            std::scoped_lock lock(m.base_cache.mutex);
            m.base_cache.floor = shown;
            m.base_cache.image = clear;
        }
        xc3::Image img = *clear;
        fog->Apply(img, f->min_x, f->min_z, f->max_x, f->max_z);
        return send(img);
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}
constexpr int AreasTextWaitMs = 20000;

EdenDsmodBool LoadDataCallback(void* p, const EdenDsmodHostApi* host, const char* key,
                               void* receiver, EdenDsmodDataSink sink) {
    try {
        if (!p || !host || !key || !sink)
            return EDEN_DSMOD_FALSE;
        auto& assets = static_cast<Module*>(p)->assets;
        if (std::string_view(key) == FontKey) {
            const auto wifnt = assets.ReadFile(*host, xc3::FontPath);
            if (!wifnt || !xc3::ParseFont(wifnt->data(), wifnt->size()))
                return EDEN_DSMOD_FALSE;
            sink(receiver, wifnt->data(), wifnt->size());
            return EDEN_DSMOD_TRUE;
        }
        if (std::string_view(key) != AreasKey)
            return EDEN_DSMOD_FALSE;
        // The area names come from the text, which the first samples start loading.
        const Module& m = *static_cast<Module*>(p);
        for (int waited = 0; !m.text.ready() && waited < AreasTextWaitMs; waited += 100)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const auto image = [](const xc3::Floor& f) {
            return xc3::Fog::Grid(f) ? std::string(BlankKey) : std::string(ImagePrefix) + f.name;
        };
        const auto extra = [&m](const xc3::Floor& f) { return AreaExtras(m, f); };
        std::string json = assets.AreasJson(*host, image, extra);
        if (json.size() <= 2)
            return EDEN_DSMOD_FALSE;
        // The world map: the game's world picture, its rows downwards from y = 0.
        if (assets.ReadFile(*host, "/menu/image/strm_world_thumb01.wilay")) {
            json.insert(json.size() - 1,
                        fmt::format(R"(,"world":{{"image":"{}","min":[0,-{}],"max":[{},0]}})",
                                    BlankKey, WorldH, WorldW));
            static_cast<Module*>(p)->world_ok.store(true, std::memory_order_relaxed);
        }
        sink(receiver, reinterpret_cast<const u8*>(json.data()), json.size());
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}
EdenDsmodBool DecodeFontCallback(void*, const std::uint8_t* bytes, std::size_t size, void* receiver,
                                 EdenDsmodFontSink sink) {
    try {
        const auto font = sink ? xc3::ParseFont(bytes, size) : std::nullopt;
        if (!font)
            return EDEN_DSMOD_FALSE;
        sink(receiver, font->line_height, font->first, font->glyphs.data(),
             static_cast<std::uint32_t>(font->glyphs.size()));
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

const EdenDsmodModuleApi ModuleApi{EDEN_DSMOD_MODULE_ABI_VERSION,
                                   sizeof(EdenDsmodModuleApi),
                                   0,
                                   EDEN_DSMOD_MODULE_ABI_HASH,
                                   TitleId,
                                   "Xenoblade Chronicles 3 DSMod",
                                   EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ,
                                   &SupportsBuild,
                                   &Create,
                                   &Destroy,
                                   &SampleCallback,
                                   &TickCallback};
const EdenDsmodModuleExtensions ModuleExtensions{
    EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH,
    &ConfigureCallback,     &ActionCallback,                   &LoadImageCallback};
const EdenDsmodModuleDataExtensions DataExtensions{EDEN_DSMOD_DATA_EXT_VERSION,
                                                   sizeof(EdenDsmodModuleDataExtensions),
                                                   EDEN_DSMOD_DATA_EXT_HASH, &LoadDataCallback};
const EdenDsmodFontExtensions FontExtensions{EDEN_DSMOD_FONT_EXT_VERSION,
                                             sizeof(EdenDsmodFontExtensions),
                                             EDEN_DSMOD_FONT_EXT_HASH, &DecodeFontCallback};
} // namespace

DSMOD_SDK_EXPORT_MODULE(ModuleApi)
DSMOD_SDK_EXPORT_EXTENSIONS(ModuleExtensions)
DSMOD_SDK_EXPORT_DATA_EXTENSIONS(DataExtensions)
DSMOD_SDK_EXPORT_FONT_EXTENSIONS(FontExtensions)
