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
// Images: module:xc3:map/<floor>[@<fog hash>] (a floor's map, fogged in fogged regions),
// module:xc3:hd/<floor>/<cx>_<cz>[@<fog hash>] (a full-resolution detail chunk),
// module:xc3:blank (1 px, clear), module:xc3:mapbg (the unexplored backdrop), module:xc3:arrow,
// module:xc3:goal, module:xc3:tracked, module:xc3:check, module:xc3:mini/<col>_<row> (the
// game's minimap icons), module:xc3:lmicon/<col>_<row> (a minimap icon in the area map's ring),
// module:xc3:face/<member id>, module:xc3:role/<role>, module:xc3:font_atlas,
// module:xc3:panel / module:xc3:shade (panel gradients).
// Data: module:xc3:areas (the map.areas JSON), module:xc3:font (the game font, for decode_font).
// Actions: items_tab (the item category, xc3_progress.h order), items_sort (xc3::ItemSort),
// quick_save (the game's autosave, through the guest helper), helper_ping, quest_tab (QuestTab),
// quest_select (a quest row), quest_track (activate / deactivate the selected quest, through the
// guest helper), cpd_prev / cpd_next (the colony), cpd_pick (a card row).
// Published: xc3.area (floor), xc3.area_title, xc3.px / xc3.py (marker, y = -z), xc3.heading
// (degrees clockwise from north, from the movement), xc3.map_on; xc3.goal_x / _y / _icon / _on
// (the main story's objective), xc3.tracked_x / _y / _icon / _on (the tracked side quest's);
// xc3.fl.<floor> (1 for the floor shown), xc3.base (its fogged map), xc3.hd.<floor>.<cx>_<cz>
// (its detail chunks), xc3.lm.<i>.x / y / icon / on (its discovered locations), xc3.ar.<i> (1 for
// a discovered area name, i = the GameText::Landmarks() index);
// xc3.party_on, xc3.p<0-5>.on / name / role / role_id / role_icon / face / lv / hp / hp_max;
// xc3.q.on / tab / count / done / sel, xc3.q.<i>.name / lv / icon / tracked / done (the tab's
// quests), xc3.qd.on / name / icon / lv / summary / done / cc / exp / gold / sp / rc / none,
// xc3.qd.c.<j>.text / done (conditions), xc3.qd.r.<j>.name / n (item rewards), xc3.qd.activate /
// deactivate / busy (its Y) for the selected quest; xc3.save.can / state, xc3.notice / notice.on
// (the last save or quest change's outcome), xc3.helper.*; xc3.cd.on / colony / ci / cn / count / sel, xc3.cd.<i>.req / have / need / full (the
// colony's cards), xc3.cdd.on / req / reward / ic, xc3.cdd.i.<j>.name / have / need / ok (the
// selected card); xc3.it.on / tab / sort / count / c<category>, xc3.it.<i>.name / n (the chosen
// category's items in the chosen order, names in their rarity's colour markup).

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "xc3_assets.h"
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
#include <atomic>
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
constexpr std::string_view DetailPrefix = "module:xc3:hd/";

// icon_map_mini: 48 px cells, ten per row; (0, 0) the player arrow. Row 2: the story's, a hero
// quest's and a side quest's objective, then the same three as the tracked quest.
constexpr u32 MiniCell = 48;
constexpr u32 MiniStory = 0, MiniHero = 1, MiniSide = 2, MiniTracked = 3, MiniQuestRow = 2;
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

/// A location icon as the area map draws it: the icon on a dark teal disc in a bright teal ring
/// with a soft glow.
xc3::Image MakeRingIcon(const xc3::Image& icon) {
    constexpr u32 N = 72;
    constexpr float Aa = 2.0f / N, IconSide = 0.66f; // of the diameter
    xc3::Image img{N, N, std::vector<u8>(N * N * 4)};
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
            const float fx = (x + 0.5f) / N * 2 - 1, fy = (y + 0.5f) / N * 2 - 1;
            const float d = std::hypot(fx, fy);
            float px[4]{0.37f, 0.90f, 0.78f, std::max(0.0f, 1 - (d - 0.84f) / 0.16f) * 0.45f *
                                                     (d > 0.84f)};
            const float disc[4]{0.07f, 0.23f, 0.21f, 0.92f * Band(d, -1, 0.76f, Aa)};
            const float ring[4]{0.45f, 0.95f, 0.82f, Band(d, 0.72f, 0.86f, Aa)};
            Over(px, disc);
            Over(px, ring);
            const float u = (fx / IconSide + 1) / 2, v = (fy / IconSide + 1) / 2;
            if (icon.w && u >= 0 && u <= 1 && v >= 0 && v <= 1) {
                const float pic[4]{sample(u, v, 0), sample(u, v, 1), sample(u, v, 2), sample(u, v, 3)};
                Over(px, pic);
            }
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

struct CardItemRow {
    std::string name;
    u32 have = 0, need = 0;
};

using xc3::ItemRow;

/// The quest page's category tabs, in tab order.
enum QuestTab : u32 { TabAll, TabStory, TabHero, TabSide, TabCompleted, QuestTabs };

/// The map page's extras for the floor shown and the fog they were made with.
struct FloorExtras {
    std::string floor;
    u64 fog_stamp = ~u64(0);
    bool with_text = false;
    std::string base; ///< xc3.base; "" for an unfogged floor
    std::vector<std::pair<std::string, std::string>> detail; ///< xc3.hd.* point, image key
    struct Mark {
        float x, y;
        std::string icon;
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

// The minimap icon of each location category (xc3::Landmark): 1 secret area (swirl), 2 landmark
// (tower), 3 colony (handshake), 4 location (peaks).
constexpr std::pair<u32, u32> LandmarkIcons[]{{0, 0}, {8, 0}, {2, 0}, {4, 0}, {3, 0}};
constexpr size_t MaxLandmarks = 128;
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

/// Rebuilds the map extras when the floor, the fog snapshot or the text changed.
void BuildExtras(Module& m, const std::string& area) {
    FloorExtras& e = m.extras;
    const bool with_text = m.text.ready();
    if (e.floor == area && e.fog_stamp == m.fog_stamp && e.with_text == with_text)
        return;
    const xc3::Floor* f = m.assets.FindFloor(area);
    e = FloorExtras{};
    if (!f)
        return;
    e.floor = area;
    e.fog_stamp = m.fog_stamp;
    e.with_text = with_text;
    const bool fogged = xc3::Fog::Grid(*f).has_value();
    const auto fog = FloorFog(m, *f);
    if (fogged)
        e.base = std::string(ImagePrefix) + f->name +
                 (fog ? "@" + Hex(fog->Hash(f->min_x, f->min_z, f->max_x, f->max_z)) : "");
    if (f->level && f->base_cols) {
        const u32 n = xc3::DetailTiles(*f);
        const float side = float(n) * xc3::BaseTileUnits;
        for (u32 cz = 0; cz < (f->base_rows + n - 1) / n; ++cz)
            for (u32 cx = 0; cx < (f->base_cols + n - 1) / n; ++cx) {
                const std::string id = std::to_string(cx) + "_" + std::to_string(cz);
                std::string key = std::string(DetailPrefix) + f->name + "/" + id;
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
        if (fogged && (!fog || !fog->Near(l.x, l.z, name ? LabelRadius : DiscoverRadius)))
            continue;
        if (name) {
            e.labels.push_back("xc3.ar." + std::to_string(i));
        } else if (l.category && l.category < std::size(LandmarkIcons) &&
                   e.marks.size() < MaxLandmarks) {
            const auto [col, row] = LandmarkIcons[l.category];
            e.marks.push_back({l.x, -l.z,
                               std::string(RingPrefix) + std::to_string(col) + "_" +
                                   std::to_string(row)});
        }
    }
}

void PublishExtras(const Module& m, const EdenDsmodHostApi& host, const std::string& area) {
    const FloorExtras& e = m.extras;
    host.publish_i64(host.userdata, ("xc3.fl." + area).c_str(), 1);
    if (e.floor != area)
        return;
    if (!e.base.empty())
        host.publish_text(host.userdata, "xc3.base", e.base.c_str());
    for (const auto& [point, key] : e.detail)
        host.publish_text(host.userdata, point.c_str(), key.c_str());
    char key[40];
    for (size_t i = 0; i < e.marks.size(); ++i) {
        std::snprintf(key, sizeof key, "xc3.lm.%zu.x", i);
        host.publish_f64(host.userdata, key, e.marks[i].x);
        std::snprintf(key, sizeof key, "xc3.lm.%zu.y", i);
        host.publish_f64(host.userdata, key, e.marks[i].y);
        std::snprintf(key, sizeof key, "xc3.lm.%zu.icon", i);
        host.publish_text(host.userdata, key, e.marks[i].icon.c_str());
    }
    for (const std::string& point : e.labels)
        host.publish_i64(host.userdata, point.c_str(), 1);
}

/// The map.areas JSON members a floor gets beyond its picture: the location, objective and
/// tracked quest markers, and the names of its areas.
std::string AreaExtras(const Module& m, const xc3::Floor& f) {
    std::string out = fmt::format(
        R"(,"dynamic_markers":[{{"group":"places","count":{},"x":"xc3.lm.{{i}}.x",)"
        R"("y":"xc3.lm.{{i}}.y","icon_src_bind":"xc3.lm.{{i}}.icon","size":60}},)"
        R"({{"group":"goal","count":1,"x":"xc3.goal_x","y":"xc3.goal_y",)"
        R"("icon_src_bind":"xc3.goal_icon","size":72,"show_bind":"xc3.goal_on"}},)"
        R"({{"group":"tracked","count":1,"x":"xc3.tracked_x","y":"xc3.tracked_y",)"
        R"("icon_src_bind":"xc3.tracked_icon","size":72,"show_bind":"xc3.tracked_on"}}])",
        MaxLandmarks);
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
    std::string area(m.assets.FloorAt(m.locator.region(), pos[0], pos[1], pos[2]));
    if (!forced_area.empty())
        area = forced_area;
    if (area.empty())
        return;
    const xc3::Floor* floor = m.assets.FindFloor(area);
    m.progress.SetFogGrid(floor ? xc3::Fog::Grid(*floor) : std::nullopt);
    m.heading.Update(pos[0], pos[2]);
    host.publish_text(host.userdata, "xc3.area", area.c_str());
    const std::string title(m.assets.FloorTitle(area));
    host.publish_text(host.userdata, "xc3.area_title", title.empty() ? area.c_str() : title.c_str());
    host.publish_f64(host.userdata, "xc3.px", pos[0]);
    host.publish_f64(host.userdata, "xc3.py", -pos[2]);
    host.publish_f64(host.userdata, "xc3.heading", std::round(m.heading.degrees));
    host.publish_i64(host.userdata, "xc3.map_on", 1);
    PublishQuestPoint(host, goal_at, "goal", GoalKey);
    PublishQuestPoint(host, tracked_at, "tracked", tracked_icon);
    BuildExtras(m, area);
    PublishExtras(m, host, area);
}

/// The minimap icon column of a quest kind (qst.bdat's).
u32 QuestIconColumn(u32 kind) {
    return kind == 0 ? MiniStory : kind == 2 ? MiniHero : MiniSide;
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
                          QuestRow{id, q->name,
                                   MiniKey(QuestIconColumn(q->kind) + (tracked ? MiniTracked : 0),
                                           MiniQuestRow),
                                   q->level, tracked, done});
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
        m.card_items.push_back({ItemNameOr(m.text, id), held(id), need});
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
    for (ItemRow& row : m.items)
        row.name = xc3::RarityLabel(row.name, row.rarity);
}

constexpr size_t MaxQuestRows = 300, MaxItemRows = 400, MaxCardRows = 40;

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

    const size_t quests = std::min(m.quests.size(), MaxQuestRows);
    num("xc3.q.on", 1);
    num("xc3.q.tab", m.quest_tab);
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
    if (m.has_detail) {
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

    if (!m.colonies.empty()) {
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
    for (size_t i = 0; i < items; ++i) {
        str(put("it", i, "name"), m.items[i].name);
        num(put("it", i, "n"), m.items[i].amount);
    }
}

constexpr const char* MemberNames[]{"Noah", "Mio", "Eunie", "Taion", "Lanz", "Sena"};
constexpr const char* RoleNames[]{"Defender", "Attacker", "Healer"};
constexpr u32 ShownMembers = 6;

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
    const std::string& notice = m.track_message.empty() ? m.save_message : m.track_message;
    host.publish_i64(host.userdata, "xc3.notice.on", !notice.empty());
    host.publish_text(host.userdata, "xc3.notice", notice.c_str());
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
        ++shown;
    }
    if (shown)
        host.publish_i64(host.userdata, "xc3.party_on", 1);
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
        m->locator.Tick(*host);
        UpdateSave(*m, *host, Helper::Clock::now());
        UpdateTrack(*m, Helper::Clock::now());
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
        PublishMap(*m, *host, player, goal_at, tracked_at, tracked_icon, forced_area);
        PublishParty(*m, *host);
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
        if (k == MapBgKey)
            return send(MakeMapBackdrop());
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
        // The fog hash after '@' only names the version; the current snapshot is applied.
        const auto unhashed = [](std::string_view s) { return s.substr(0, s.find('@')); };
        Module& m = *static_cast<Module*>(p);
        if (k.starts_with(DetailPrefix)) {
            const auto s = unhashed(k.substr(DetailPrefix.size()));
            const size_t slash = s.find('/'), sep = s.find('_', slash);
            u32 cx = 0, cz = 0;
            if (slash == std::string_view::npos || sep == std::string_view::npos ||
                std::from_chars(s.data() + slash + 1, s.data() + sep, cx).ec != std::errc{} ||
                std::from_chars(s.data() + sep + 1, s.data() + s.size(), cz).ec != std::errc{})
                return EDEN_DSMOD_FALSE;
            const std::string_view floor = s.substr(0, slash);
            const xc3::Floor* f = assets.FindFloor(floor);
            if (!f)
                return EDEN_DSMOD_FALSE;
            const bool fogged = xc3::Fog::Grid(*f).has_value();
            const auto fog = fogged ? FloorFog(m, *f) : nullptr;
            if (fogged && !fog)
                return send(xc3::Image{1, 1, std::vector<u8>(4)});
            auto img = assets.DetailImage(*host, floor, cx, cz);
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
        const std::string floor(unhashed(k.substr(ImagePrefix.size())));
        const xc3::Floor* f = assets.FindFloor(floor);
        if (!f || !xc3::Fog::Grid(*f)) {
            const auto img = assets.FloorImage(*host, floor);
            return img ? send(*img) : EDEN_DSMOD_FALSE;
        }
        const auto fog = FloorFog(m, *f);
        if (!fog)
            return send(xc3::Image{1, 1, std::vector<u8>(4)});
        std::shared_ptr<const xc3::Image> clear;
        {
            std::scoped_lock lock(m.base_cache.mutex);
            if (m.base_cache.floor == floor)
                clear = m.base_cache.image;
        }
        if (!clear) {
            auto img = assets.FloorImage(*host, floor);
            if (!img)
                return EDEN_DSMOD_FALSE;
            clear = std::make_shared<const xc3::Image>(std::move(*img));
            std::scoped_lock lock(m.base_cache.mutex);
            m.base_cache.floor = floor;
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
        const std::string json = assets.AreasJson(*host, image, extra);
        if (json.size() <= 2)
            return EDEN_DSMOD_FALSE;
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
