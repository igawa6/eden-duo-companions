// SPDX-FileCopyrightText: Copyright 2026 Daniel Vergara
// SPDX-License-Identifier: GPL-3.0-or-later
// FINAL FANTASY RESONANCE (0100606026F12000) companion module, update 1.0.1.
// Party, equipment, items, the live map (towns, dungeons and the world map, with pinch zoom) and the battle, drawn in the
// game's own look from the player's game files (fonts, icons, portraits, map captures, English text). Nothing from the game
// is shipped. It never writes the game's memory: in a battle, a tap on the command window presses the same buttons the
// player would (the package's enforce rules), step by step, checking the game's own cursor after every press.
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>

#include "ffr_assets.h"
#include "ffr_collectibles.h"
#include "ffr_draw.h"
#include "ffr_helper_mailbox.h"
#include "ffr_map_search.h"
#include "ffr_minimap.h"
#include "ffr_pages.h"
#include "ffr_reader.h"
#include "ffr_rich.h"


namespace {

constexpr uint64_t kTitle = 0x0100606026F12000ull;
const char* kPrefix = "module:ffr:page:";
const char* kKeys = "module:ffr:";  // every picture the package asks the module for

uint64_t NowMs() {
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

// The map widgets' coordinates (the manifest's areas): a town or dungeon in a 4096 square, the world in a 16384 square, y up.
constexpr double kTownN = 4096, kWorldN = 4096;
// The world's scale: its widest island's capture is at most this wide in the square (map units)
constexpr double kIslandMax = 1024;
// The town picture's margin left and right of the capture's square (map units; the manifest's TOWN_PAD): the menu background
// there, so a view as wide as the widget stays on the picture.
constexpr int kTownPad = 904;
constexpr int kMaxIcons = 64, kMaxGoals = 16;  // (the manifest's MAX_GOALS)
constexpr int kMaxMarks = 128;  // the world map's places (the manifest's MAX_MARKS): the game's own, then the catalog's (spoilers)
// What the player asked the map to show beyond what the game has shown them (ffr_pages.h kSpoilerRows: a persisted flag each)
constexpr unsigned kRevealPlaces = 1u << 0;  // the places the game does not show yet (Landmark::known false)
constexpr unsigned kRevealTreasure = 1u << 1;  // the pickups: chests, items on the ground, equipment, radar treasures, Magic Pots
constexpr unsigned kRevealShards = 1u << 2;    // the Tablet Shards
constexpr unsigned kRevealCrystals = 1u << 3;  // the Vision Crystals
constexpr unsigned kRevealCollected = 1u << 4;  // the pickups collected already (greyed), whatever the other switches say
// The pickups' pins (the manifest's MAX_LOOT), in the "lm" group's slots after the places' (kMaxMarks and up), so a tap on the map
// tells the two apart. The world map holds 107 of them; a town or dungeon at most 25.
constexpr int kMaxLoot = 128;
// The Inside list: a place's contents over the map, above its card and its Inside row (the manifest's INSIDE_*), its rows in the
// host's scroll region under its header, a picture each (a section's heading, or a pickup)
constexpr int kInsideX = ffr::kMapX + 440, kInsideY = ffr::kMapY + 114, kInsideW = 620;
constexpr int kInsideBarH = 84;  // the row over the card that opens it, the whole of it a button
constexpr int kInsideH = ffr::kMapY + ffr::kMapH - 16 - 124 - kInsideBarH - 8 - kInsideY;
constexpr int kInsideHeadH = 76, kInsideRowH = 80, kInsideMaxRows = 48, kInsideListH = kInsideH - kInsideHeadH - 2;
constexpr int kInsideFitRows = kInsideListH / kInsideRowH;
// A floor's preview in the Inside list's panel (a row tapped): Back to the list and the previous and next of its pickups in the
// header, the pickup's row, then its floor's picture with it (and the others the map shows there) in its box. Relative to the panel.
struct PanelRect {
    int x, y, w, h;
    constexpr bool Hit(int px, int py) const { return x <= px && px < x + w && y <= py && py < y + h; }
};
constexpr PanelRect kPreviewBack{6, 6, 142, 64}, kPreviewPrev{414, 6, 96, 64}, kPreviewNext{518, 6, 96, 64};
constexpr PanelRect kPreviewBox{12, kInsideHeadH + kInsideRowH + 6, kInsideW - 24, kInsideH - kInsideHeadH - kInsideRowH - 18};  // (the most a list that fits holds: the manifest's in_fit<rows> blocks)
constexpr int kLootSnap = 1000000;  // the cursor on a pickup (Instance::snap, pin): this plus its index (a place's: its map id)
constexpr int kMaxSpoilNames = 40;  // their name tags at once (those in view nearest its centre: see the marks' publishing)
constexpr int kMaxDots = 256;  // a town's people to talk to (the manifest's MAX_DOTS; the host draws up to 4096 of a group)
constexpr int kMaxDwellings = 24;  // the world map's spots: dwellings, marked points, doors, the airship (the manifest's MAX_DWELLINGS)
constexpr double kAreaSizes[] = {1024, 512, 256};  // the area circles' world sizes (the manifest's AREA_SIZES)
constexpr int kAreaClasses = 3, kAreasPerClass = 6, kAreaPx = 512;
constexpr int kPulsePx = 256;  // the encounter sensor's ring picture
// The world map's land: the host draws its pictures nearest-neighbour, so an island's own capture turns blocky magnified and
// shimmers shrunk. The module draws the islands itself instead at every zoom, smoothed, in square tiles of kTilePx pixels; the tile's
// world size halves per level (level L: kWorldN / 2^L), and the level is the one whose tiles show close to their own size (0.8-1.6
// times), changed only once the zoom is kTileStick of a level past the middle, so a zoom held between two does not swap them back and
// forth. Only tiles in view that touch an island are made. (A whole capture per island was past the host's 64 MiB of module
// pictures zoomed out, with the pins and names: it dropped and reloaded them over and over, the flicker.)
constexpr int kTilePx = 512, kTileLv0 = 0, kTileLevels = 9, kTilesPerLv = 20, kTileSettle = 10;
constexpr double kTileBias = 0.2, kTileStick = 0.12;
// A place's name tag: a square picture centred on its pin, small for a short name (the manifest's tag and lmn groups)
constexpr int kTagSmall = 224, kTagLarge = 320;
constexpr size_t kTagShort = 14;
constexpr double kSnapPx = 72;  // the world map's cursor snaps onto a place this close to it (canvas px), lets go at 1.5 times that
// The map's own zoom (the +/- buttons; the map always follows the player at it; 1 = a town's whole picture, the world's usual window), kept
// per kind of map for the next visit
constexpr double kZoomStep = 1.25, kZoomMin[2] = {0.5, 0.2}, kZoomMax[2] = {40.0, 40.0};
const char* kMapWidget[2] = {"ffr_town_map", "ffr_world_map"};
const char* kMapArea[2] = {"ffr_town", "ffr_world"};
struct MapFrame {
    int mode = 0;  // 0 none, 1 an area's capture, 2 the world
    double ox = 0, oy = 0, k = 1, n = kTownN;  // map = (land - origin) * k, y flipped
    std::string base;                         // mode 1: the capture picture's key ("caps:<hash>", its layers in caps)
    // mode 1: the areas the game's minimap draws, in picture units (0..1 of the frame's square, y down), in its order;
    // cap_px: the picture's side for the square
    struct Cap { std::string tex; double x0 = 0, y0 = 0, w = 0, h = 0; float shade = 1, alpha = 1; };
    std::vector<Cap> caps;
    int cap_px = 1024;
    double v[4] = {};                         // the default view: x0 y0 x1 y1
    struct Pin { double x, y; std::string src; int cls = 0; bool main = true; double z = 0; };
    std::vector<Pin> icons, dots, goal;  // dots: the people to talk to, their own group under the icons
    std::vector<Pin> dwellings;  // the world map's spots the game marks: dwellings, marked points, doors, the airship
    std::vector<Pin> areas;      // the circles around some of them (cls: the size class, kAreaSizes)
    struct Isl { double cx, cy, side; std::string tex; };  // every island's capture square in map units, those the game shows (the tiles)
    std::vector<Isl> isl_boxes;
    uint64_t isl_sig = 0;
    std::vector<Pin> marks;     // the world map's places (the reader's landmarks), their picture chosen when published
    std::vector<int> mark_ids;  // each one's map id
    // A place's visible pickups (got: 1 collected, 0 not, -1 unknown). A ghost has no name and appears only for its pickups.
    struct Inside { const ffr::FloorCollectible* fc; int got; };
    std::vector<std::vector<Inside>> mark_inside;
    std::vector<char> mark_ghost;
    // All pickup slots stay stable across filter changes. LootShown filters pins and search when published.
    struct Loot { double x, y; const ffr::Collectible* item; const ffr::FloorCollectible* floor = nullptr; };
    std::vector<Loot> loot;
    double X(double lx) const { return (lx - ox) * k; }
    double Y(double ly) const { return n - (ly - oy) * k; }
};

// The world map's coordinates from its islands: every island's capture covers a square of side max(bw, bh) around its location. The
// square holds all of them, so that it does not move as the story brings one; only those the game shows are drawn. False when there
// is none.
bool WorldInto(MapFrame& f, const std::vector<ffr::Island>& isl) {
    double x0 = 1e18, y0 = 1e18, x1 = -1e18, y1 = -1e18, smax = 0;
    for (auto& is : isl) {
        const double sd = std::max(is.bw, is.bh);
        x0 = std::min(x0, is.wx - sd / 2), x1 = std::max(x1, is.wx + sd / 2);
        y0 = std::min(y0, is.wy - sd / 2), y1 = std::max(y1, is.wy + sd / 2);
        smax = std::max(smax, sd);
    }
    if (smax <= 0) return false;
    const double span = std::max(x1 - x0, y1 - y0);
    f.mode = 2, f.n = kWorldN;
    f.k = std::min(kWorldN * 0.92 / span, kIslandMax / smax);
    f.ox = (x0 + x1) / 2 - kWorldN / 2 / f.k, f.oy = (y0 + y1) / 2 - kWorldN / 2 / f.k;
    for (auto& is : isl) {
        if (!is.shown) continue;
        const double sz = std::max(is.bw, is.bh) * f.k;
        f.isl_boxes.push_back({f.X(is.wx), f.Y(is.wy), sz, is.texture});
        for (char ch : is.texture) f.isl_sig = f.isl_sig * 131 + uint8_t(ch);
        f.isl_sig = f.isl_sig * 1000003 + uint64_t(std::llround(f.X(is.wx) * 8)) * 7 + uint64_t(std::llround(f.Y(is.wy) * 8)) + uint64_t(sz);
    }
    return true;
}

void GoalsInto(MapFrame& f, const std::vector<ffr::MapState::Goal>& goals) {  // the objectives, gold over blue
    for (auto& g : goals) {
        const double x = f.X(g.x), y = f.Y(g.y);
        if (x < 0 || y < 0 || x > f.n || y > f.n || int(f.goal.size()) >= kMaxGoals) continue;
        // (cls: 0 the story only, 1 a side quest, 2 the tracked side quest; the picture is the game's own quest icon for it)
        // 3 a side quest to take (its giver: the game's NoOrderStory icon, never an edge arrow)
        const int cls = g.side ? (g.tracked && !g.main ? 2 : 1) : g.main ? 0 : 3;
        if (cls == 3 && !g.avail) continue;
        f.goal.push_back({x, y, std::string(kKeys) + (g.main && g.side ? "goal:both" : g.main ? "goal" : cls == 2 ? "goal:pref" : cls == 3 ? "goal:avail" : "goal:side"), cls, g.main, g.z});
    }
}

// Collected controls confirmed pickups independently. Unknown status follows the item's category.
unsigned LootFilter(const ffr::Collectible& c, bool collected) {
    if (collected) return kRevealCollected;
    if (c.kind == ffr::kTabletShards) return kRevealShards;
    if (c.kind == ffr::kVisionCrystals) return kRevealCrystals;
    return kRevealTreasure;
}

// What a place holds inside: the pickups of every map that is this place (each once: a story variant of a map holds the same),
// each collected or not as the save says. A Tablet Shard: its own floor's save. A Vision Crystal: its Sanctum leads to its named map
// (10200 + 20) once its Vision is taken, so a Sanctum the game shows says. A chest or an item: unknown.
// A town's or dungeon's own pickup, collected or not as the save says: a Tablet Shard (its own floor's save), a chest of the game's
// treasure table (its box). Identical chests kept on the same save map (the same item and amount: which is which the data cannot
// tell) count as collected once all of them are open. -1: unknown (an item on a floor, a chest the table does not hold).
int FloorGot(const ffr::WorldCollection& c, const ffr::FloorCollectible& f) {
    if (f.shard_index >= 0) return size_t(f.shard_index) < c.tablet_shards.size() && c.tablet_shards[size_t(f.shard_index)];
    if (f.chest.id < 0) return -1;
    for (const ffr::FloorCollectible& o : ffr::kFloorCollectibles)
        if (o.chest.id >= 0 && o.chest.map == f.chest.map && o.item.amount == f.item.amount && o.item.item == f.item.item && o.item.gil == f.item.gil &&
            !c.ChestOpen(o.chest.map, o.chest.id))
            return 0;
    return 1;
}

// The Visions the player has come from the save (none read: the crystals' state is the Sanctum's)
std::vector<MapFrame::Inside> InsideOf(const ffr::Landmark& l, const ffr::WorldCollection* got) {
    std::vector<MapFrame::Inside> out;
    std::vector<int> ids = l.ids;
    if (std::find(ids.begin(), ids.end(), l.map_id) == ids.end()) ids.push_back(l.map_id);
    for (int id : ids) {
        const auto lo = std::lower_bound(std::begin(ffr::kFloorCollectibles), std::end(ffr::kFloorCollectibles), id,
                                         [](const ffr::FloorCollectible& r, int v) { return r.map_id < v; });
        for (auto it = lo; it != std::end(ffr::kFloorCollectibles) && it->map_id == id; ++it) {
            const ffr::Collectible& c = it->item;
            const bool twin = std::any_of(out.begin(), out.end(), [&](const MapFrame::Inside& o) {
                const ffr::Collectible& d = o.fc->item;
                if (it->shard_index >= 0) return o.fc->shard_index == it->shard_index;
                if (it->chest.id >= 0 && o.fc->chest.id >= 0) return o.fc->chest.map == it->chest.map && o.fc->chest.id == it->chest.id;
                return d.kind == c.kind && d.x == c.x && d.y == c.y && d.amount == c.amount && d.item == c.item && d.gil == c.gil;
            });
            if (twin) continue;
            int g = -1;
            if (it->shard_index >= 0 || it->chest.id >= 0) g = got ? FloorGot(*got, *it) : it->shard_index >= 0 ? 0 : -1;
            else if (c.kind == ffr::kVisionCrystals && got && !got->visions.empty()) g = std::find(got->visions.begin(), got->visions.end(), c.item) != got->visions.end();
            else if (c.kind == ffr::kVisionCrystals && l.known) g = l.map_id >= 10220 && l.map_id <= 10236;  // (the save's not read yet)
            out.push_back({&*it, g});
        }
    }
    return out;
}

// Undiscovered places with visible pickups appear without names until Places is on.
void MarksInto(MapFrame& f, const ffr::MapState& m, unsigned reveal, const ffr::WorldCollection* got) {
    for (auto& l : m.landmarks) {
        std::vector<MapFrame::Inside> inside;
        if (reveal & (kRevealTreasure | kRevealShards | kRevealCrystals | kRevealCollected)) {
            inside = InsideOf(l, got);
            std::erase_if(inside, [&](const MapFrame::Inside& in) {
                return !(reveal & LootFilter(in.fc->item, in.got == 1));
            });
        }
        const bool ghost = !l.known && !(reveal & kRevealPlaces);
        if (ghost && inside.empty()) continue;
        const double x = f.X(l.x), y = f.Y(l.y);
        if (x < 0 || y < 0 || x > f.n || y > f.n || int(f.marks.size()) >= kMaxMarks) continue;
        f.marks.push_back({x, y, ""});
        f.mark_ids.push_back(l.map_id);
        f.mark_inside.push_back(std::move(inside));
        f.mark_ghost.push_back(ghost);
    }
}

// The pickups in this frame: on the world map its own (what lies inside a place is its place's: MarksInto); in a town or
// dungeon those on each of its captures (a capture's square: side max(bw, bh) around its location, the item at its fraction)
void LootInto(MapFrame& f, const ffr::MapState& m) {
    if (f.mode == 2) {
        static_assert(std::size(ffr::kWorldCollectibles) <= size_t(kMaxLoot));
        for (const auto& item : ffr::kWorldCollectibles) f.loot.push_back({f.X(item.x), f.Y(item.y), &item});
        return;
    }
    if (f.mode != 1) return;
    std::vector<ffr::MapState::Layer> layers = m.layers;
    if (layers.empty()) layers.push_back({m.texture, m.wx, m.wy, m.bw, m.bh, 1.f, 1.f, true});
    const auto end = std::end(ffr::kFloorCollectibles);
    const auto first = std::lower_bound(std::begin(ffr::kFloorCollectibles), end, m.map_id,
                                        [](const ffr::FloorCollectible& row, int id) { return row.map_id < id; });
    for (const auto& layer : layers) {
        std::string_view capture = layer.texture;  // (its file's stem: a path, maybe with the .uasset)
        capture.remove_prefix(capture.rfind('/') == std::string_view::npos ? 0 : capture.rfind('/') + 1);
        if (capture.size() > 7 && capture.substr(capture.size() - 7) == ".uasset") capture.remove_suffix(7);
        if (const size_t dot = capture.find('.'); dot != std::string_view::npos) capture = capture.substr(0, dot);
        const double side = std::max(layer.bw, layer.bh);
        if (!(side > 0 && side < 1e8)) continue;
        const double x0 = layer.wx - side / 2, y0 = layer.wy - side / 2;  // (the picture runs down land y)
        for (auto it = first; it != end && it->map_id == m.map_id && int(f.loot.size()) < kMaxLoot; ++it)
            if (capture == it->capture) f.loot.push_back({f.X(x0 + it->item.x * side), f.Y(y0 + it->item.y * side), &it->item, &*it});
    }
}

// Each kind of pickup's pin: its key in the picture's name, its name on the card, its ring's colour
struct LootStyle { unsigned kinds; char key; const char* label; uint32_t argb; };
constexpr LootStyle kLootStyles[] = {
    {ffr::kGroundItems | ffr::kWorldGroundItems, 'I', "Item", 0xFF76DF9F},
    {ffr::kEquipmentPickups, 'E', "Equipment", 0xFF43D7DB},
    {ffr::kTreasureChests, 'C', "Treasure chest", 0xFFF1B56C},
    {ffr::kTabletShards, 'S', "Tablet Shard", 0xFFFFDD78},
    {ffr::kRadarTreasure, 'R', "Radar treasure", 0xFFE5AFF3},
    {ffr::kVisionCrystals, 'V', "Vision Crystal", 0xFF91BAFF},
    {ffr::kMagicPots, 'P', "Magic Pot", 0xFFF2A6B6},
    {ffr::kRewards, 'W', "Reward", 0xFFC9D6E3},
};
const LootStyle& LootStyleOf(unsigned kind) {
    for (const LootStyle& st : kLootStyles)
        if (st.kinds & kind) return st;
    return kLootStyles[0];
}
const LootStyle* LootStyleOf(char key) {
    for (const LootStyle& st : kLootStyles)
        if (st.key == key) return &st;
    return nullptr;
}

// Collected already, as the save says: a world pickup (its actor's id), a radar treasure (its flag), a town's or dungeon's pickup
// as FloorGot says (unknown: false).
bool LootCollected(const ffr::WorldCollection& c, const MapFrame::Loot& l) {
    const ffr::Collectible& it = *l.item;
    if (l.floor) return FloorGot(c, *l.floor) == 1;
    if (it.kind == ffr::kRadarTreasure) {
        const unsigned i = unsigned(it.save_id) - ffr::kFirstRadarTreasureFlag;
        return it.save_id >= ffr::kFirstRadarTreasureFlag && i < c.radar_treasures.size() && c.radar_treasures[i];
    }
    return it.save_id > 0 && it.save_id < c.pickups.size() && c.pickups[it.save_id];
}

bool LootShown(unsigned reveal, const ffr::WorldCollection& c, const MapFrame::Loot& l) {
    if (!(reveal & (kRevealCollected | LootFilter(*l.item, false)))) return false;
    return (reveal & LootFilter(*l.item, LootCollected(c, l))) != 0;
}

void DwellingsInto(MapFrame& f, const ffr::MapState& m) {  // the world map's spots, each in the game's own icon
    for (auto& d : m.dwellings) {
        const double x = f.X(d.x), y = f.Y(d.y);
        if (x < 0 || y < 0 || x > f.n || y > f.n || int(f.dwellings.size()) >= kMaxDwellings) continue;
        f.dwellings.push_back({x, y, std::string(kKeys) + "ui:Icon/MAP/" + d.icon});
    }
}

// The areas the game circles on its world map, as markers of a few world sizes like the islands: each circle drawn at its fraction
// of its class's square ("area:<fraction>")
void AreasInto(MapFrame& f, const ffr::MapState& m) {
    int per[kAreaClasses] = {};
    for (auto& a : m.areas) {
        const double x = f.X(a.x), y = f.Y(a.y), sz = a.d * f.k;
        if (x < 0 || y < 0 || x > f.n || y > f.n || sz <= 0) continue;
        int c = 0;
        while (c + 1 < kAreaClasses && kAreaSizes[c + 1] >= sz) ++c;
        if (per[c] >= kAreasPerClass) continue;
        ++per[c];
        char key[32];
        std::snprintf(key, sizeof key, "area:%.3f", std::min(1.0, sz / kAreaSizes[c]));
        f.areas.push_back({x, y, std::string(kKeys) + key, c});
    }
}

MapFrame Frame(const ffr::MapState& m, unsigned reveal = 0, const ffr::WorldCollection* got = nullptr) {
    MapFrame f;
    if (!m.valid) return f;
    if (m.world) {
        if (!WorldInto(f, m.islands)) return f;
        MarksInto(f, m, reveal, got);
        DwellingsInto(f, m);
        AreasInto(f, m);
        LootInto(f, m);
        // The default view follows the player (Sample), about as close as the game's own map opens
    } else if (!m.texture.empty() && m.bw > 0 && m.bh > 0) {
        // The square holds every area the game's minimap draws here (a dungeon's other floors and rooms, faint), each capture
        // covering a square of side max(bw, bh) around its location; the view's zoom stays the current area's (f.v)
        std::vector<ffr::MapState::Layer> ls = m.layers;
        if (ls.empty()) ls.push_back({m.texture, m.wx, m.wy, m.bw, m.bh, 1.f, 1.f, true});
        const double cur = std::max(m.bw, m.bh);
        double x0 = m.wx - cur / 2, x1 = m.wx + cur / 2, y0 = m.wy - cur / 2, y1 = m.wy + cur / 2;
        for (auto& l : ls) {
            const double sd = std::max(l.bw, l.bh);
            if (!(sd > 0 && sd < 1e8)) continue;
            x0 = std::min(x0, l.wx - sd / 2), x1 = std::max(x1, l.wx + sd / 2);
            y0 = std::min(y0, l.wy - sd / 2), y1 = std::max(y1, l.wy + sd / 2);
        }
        const double side = std::max(x1 - x0, y1 - y0);
        f.mode = 1, f.n = kTownN, f.k = kTownN / side;
        f.ox = (x0 + x1) / 2 - side / 2, f.oy = (y0 + y1) / 2 - side / 2;
        // more pixels when the others widen the square, so the current area keeps its detail (within the host's picture memory)
        f.cap_px = std::clamp(int(std::lround(1024 * side / cur / 128)) * 128, 1024, 1536);
        uint64_t h = 1469598103934665603ull;
        auto mix = [&](const void* d, size_t n) { for (size_t i = 0; i < n; ++i) h = (h ^ static_cast<const uint8_t*>(d)[i]) * 1099511628211ull; };
        for (auto& l : ls) {
            const double sd = std::max(l.bw, l.bh);
            if (!(sd > 0 && sd < 1e8)) continue;
            MapFrame::Cap c;
            c.tex = l.texture, c.shade = l.shade, c.alpha = l.alpha;
            c.x0 = (l.wx - sd / 2 - f.ox) / side, c.y0 = (l.wy - sd / 2 - f.oy) / side, c.w = c.h = sd / side;  // (land y runs down the picture)
            mix(c.tex.data(), c.tex.size());
            const int q[5] = {int(std::lround(c.x0 * 1e5)), int(std::lround(c.y0 * 1e5)), int(std::lround(c.w * 1e5)), int(std::lround(c.shade * 100)), int(std::lround(c.alpha * 100))};
            mix(q, sizeof q);
            f.caps.push_back(std::move(c));
        }
        mix(&f.cap_px, sizeof f.cap_px);
        char key[40];
        std::snprintf(key, sizeof key, "caps:%016llx", static_cast<unsigned long long>(h));
        f.base = std::string(kKeys) + key;
        f.v[0] = f.X(m.wx - m.bw / 2), f.v[2] = f.X(m.wx + m.bw / 2), f.v[1] = f.Y(m.wy + m.bh / 2), f.v[3] = f.Y(m.wy - m.bh / 2);
        LootInto(f, m);
    } else {
        return f;
    }
    GoalsInto(f, m.goals);  // the objectives in this map
    // A town's or dungeon's marker more than 600 above or below the player gets the game's arrow up or down on it, as on its
    // minimap (DA_MiniMapRelativeAltitude: SameRange -600..600, UI.Map.Icon.Altitude.Above / .Below: Icon_quest_up / _down)
    auto alt = [&](double z, const std::string& key) {
        if (f.mode != 1 || !m.valid) return key;
        const double dz = z - m.pz;
        return dz > 600 ? std::string(kKeys) + "alt:u:" + key.substr(std::strlen(kKeys))
             : dz < -600 ? std::string(kKeys) + "alt:d:" + key.substr(std::strlen(kKeys)) : key;
    };
    for (auto& g : f.goal) g.src = alt(g.z, g.src);
    // (the reader leaves the world map's empty). People's dots have their own group, drawn under the icons.
    for (auto& ic : m.icons) {
        const double x = f.X(ic.x), y = f.Y(ic.y);
        if (x < 0 || y < 0 || x > f.n || y > f.n) continue;
        if (ic.icon == ffr::kDotIcon) {
            if (int(f.dots.size()) < kMaxDots) f.dots.push_back({x, y, std::string(kKeys) + "dot"});
            continue;
        }
        if (int(f.icons.size()) >= kMaxIcons) continue;
        const std::string src = alt(ic.z, std::string(kKeys) + "ui:Icon/MAP/" + ic.icon);
        const bool duplicate = std::any_of(f.icons.begin(), f.icons.end(), [&](const MapFrame::Pin& p) {
            return p.x == x && p.y == y && p.src == src;
        });
        if (!duplicate) f.icons.push_back({x, y, src});
    }
    return f;
}

// The world map seen from a town or dungeon (the scope switch): its islands and places, read in any map. On the world map, the
// frame itself.
MapFrame WorldFrame(const ffr::MapState& m, unsigned reveal = 0, const ffr::WorldCollection* got = nullptr) {
    if (m.world) return Frame(m, reveal, got);
    MapFrame f;
    if (!m.valid || !WorldInto(f, m.world_islands)) return MapFrame{};
    MarksInto(f, m, reveal, got);
    DwellingsInto(f, m);
    LootInto(f, m);
    GoalsInto(f, m.world_goals);  // the quests' places out in the world, the tracked one's among them
    return f;
}

// Taps on the command window become the presses a player would make. One press at a time; the next only once the game's
// cursor has had time to move, and A only when the cursor (or the target) is the one tapped.
enum Btn { kBtnNone = -1, kBtnA, kBtnB, kBtnUp, kBtnDown, kBtnLeft, kBtnRight, kBtnMinus, kBtnZL, kBtnR, kBtnRS, kBtnCount };
const char* kBtnPoints[kBtnCount] = {"ffr.drv.a", "ffr.drv.b", "ffr.drv.up", "ffr.drv.down", "ffr.drv.left", "ffr.drv.right",
                                     "ffr.drv.minus", "ffr.drv.zl", "ffr.drv.r", "ffr.drv.rs"};
struct Drive {
    int kind = 0;       // 0 idle, 1 choose an entry, 2 choose a target, 3 back, 4 a resonance (want: its EUINavigation direction)
    int want = -1;      // the entry index
    uint64_t unit = 0;  // kind 2: the CPP_BtlUnit to target
    ffr::ActionRef key;  // the entry tapped (it must still be there)
    uint64_t start = 0, next = 0;
    int presses = 0, dir = 0, dir_presses = 0;
};

// A fast travel, through the game's own world map as a player would make it: Minus opens the map, ZL its destination list, R
// moves to the list's category that holds the place, the d-pad to it, A asks the game to travel. The game's own dialog then
// asks (or says why not) on the game screen; once it closes without travelling, B closes the list and the map. Each step waits
// for the game to show the last one (the reader's WorldMenu).
// With the package's guest helper installed (kDirect) none of that: the helper runs the game's own travel on the game thread,
// the code the dialog's Yes runs, after the game's own rules for it (native/helper/ffr_guest_helper.S).
struct Travel {
    enum Phase { kIdle, kDirect, kOpenMap, kOpenList, kWaitList, kCategory, kEntry, kWaitDialog, kDialog, kCloseList, kCloseMap };
    int phase = kIdle;
    int landing = -1;                // the place's landing point (the helper's travel), -1 not known
    bool sent = false, answered = false;  // kDirect: the request is in the mailbox; the helper answered it
    int target = -1, from_map = -1;  // the place's map id; the map the player was in (a change: the travel happened)
    std::vector<int> ids;            // every id the game's list may name the place by
    int list_id = -1;                // the one it does
    bool cancel = false;             // Cancel on the card: close the game's dialog
    int confirm = 0;                 // the game's "travel?" dialog: 1 Up pressed (to Yes), 2 A pressed
    char refused = 0;                // the game said no: E a story event, L a locked map, M not from here (the map type), ? other
    uint64_t start = 0, phase_t = 0, next = 0;
    int presses = 0, tries = 0;
    bool Busy() const { return phase != kIdle; }
};

struct Assets {
    std::mutex mu;
    bool tried = false, ok = false;
    std::atomic<bool> ready{false};  // loaded: loc and text_keys are read without the lock from here on (they no longer change)
    std::string why;
    std::string markup;  // the tags in the game's English texts, with counts (logged once)
    bool markup_logged = false;
    ffr::IoStore io;
    ffr::Pak pak;
    std::unordered_map<std::string, std::string> loc;
    std::unordered_map<std::string, std::string> text_keys;  // "<namespace>\x1f<Japanese text>" -> key (ja locres)
    ffr::Font regular, bold, title;
    std::map<std::string, std::unique_ptr<ffr::Image>> images;  // nullptr value = failed
    EdenDsmodHostApi host{};                                    // the worker's host copy for romfs reads

    bool Ensure(const EdenDsmodHostApi* h) {
        host = *h;
        if (tried) return ok;
        tried = true;
        ffr::RomRead rd = [this](const char* p, uint64_t off, void* out, size_t n) -> size_t {
            return host.read_romfs ? host.read_romfs(host.userdata, p, off, out, n) : 0;
        };
        std::string err;
        if (!io.Open(rd, "romfs:/FFRS/Content/Paks/FFRS-Switch.utoc", "romfs:/FFRS/Content/Paks/FFRS-Switch.ucas", err)) { why = "container: " + err; return false; }
        if (!pak.Open(rd, "romfs:/FFRS/Content/Paks/FFRS-Switch.pak", err)) { why = "pak: " + err; return false; }
        std::vector<uint8_t> b, t;
        if (pak.Read("FFRS/Content/Localization/Game/en/Game.locres", b)) ffr::ParseLocres(b, loc);
        {  // the markup the game's texts use (ffr_rich.h draws italic, bold, colour and line breaks; any other tag only drops out)
            std::map<std::string, int> tags;
            for (auto& [k, text] : loc) ffr::CollectTags(text, tags);
            for (auto& [t, n] : tags) markup += (markup.empty() ? "" : ", ") + ("<" + t + "> x" + std::to_string(n));
        }
        // A text the game has not looked up yet (a quest's name, a place's) comes as its Japanese source text
        // (Reader::StringTableSource): the game's ja locres gives its key, and en its English
        std::unordered_map<std::string, std::string> ja;
        if (pak.Read("FFRS/Content/Localization/Game/ja/Game.locres", b) && ffr::ParseLocres(b, ja))
            for (auto& [k, text] : ja) {
                const size_t sep = k.find('\x1f');
                if (sep != std::string::npos) text_keys.emplace(k.substr(0, sep + 1) + text, k.substr(sep + 1));
            }
        auto font = [&](const char* f, ffr::Font& out) {
            if (pak.Read(std::string("FFRS/Content/UI/Font/FontFace/SE/") + f, b) && ffr::UnwrapFontFace(b, t)) out.Load(t);
        };
        font("SE-VOGEN.ufont", regular);
        font("SE-VOGEB___.ufont", bold);
        font("SE-GARRITHR.ufont", title);
        ok = regular.ok() && bold.ok() && title.ok();
        if (!ok) why = "fonts";
        ready = ok;
        return ok;
    }
    // The English of a text by its string table and Japanese source text ("" while not loaded or not found)
    std::string English(const std::string& ns, const std::string& src) const {
        if (!ready || src.empty()) return {};
        const auto k = text_keys.find(ns + '\x1f' + src);
        if (k == text_keys.end()) return {};
        const auto t = loc.find(ns + '\x1f' + k->second);
        return t == loc.end() ? std::string() : t->second;
    }
    const ffr::Image* Image(const std::string& path) {
        auto it = images.find(path);
        if (it != images.end()) return it->second.get();
        if (images.size() > 400) images.clear();
        auto im = std::make_unique<ffr::Image>();
        std::vector<uint8_t> b;
        if (!io.Read(path, b) || !ffr::DecodeTexture(b, *im)) {
            im.reset();
            std::lock_guard<std::mutex> lk(failed_mu);
            failed.insert(path);
        }
        return (images[path] = std::move(im)).get();
    }
    // A town's or dungeon's capture (one floor's picture) by its name, as ffr_collectibles.h names it (the texture's file name):
    // its path in the container, from the MapCapture folder listed once; empty if there is none
    std::unordered_map<std::string, std::string> capture_paths;
    bool captures_listed = false;
    std::string CapturePath(const std::string& capture) {
        if (!captures_listed) {
            captures_listed = true;
            for (const std::string& p : io.List("FFRS/Content/UI/Textures/MapCapture/")) {
                std::string stem = p.substr(p.rfind('/') + 1);
                if (stem.size() > 7 && stem.compare(stem.size() - 7, 7, ".uasset") == 0) capture_paths.emplace(stem.substr(0, stem.size() - 7), p);
            }
        }
        const auto it = capture_paths.find(capture);
        return it == capture_paths.end() ? std::string() : it->second;
    }
    // Pictures that could not be read or decoded, for the tick thread (MapAvailable) without taking mu
    std::mutex failed_mu;
    std::unordered_set<std::string> failed;
    bool Failed(const std::string& path) {
        std::lock_guard<std::mutex> lk(failed_mu);
        return failed.count(path) != 0;
    }
};

// What the map's search can find (BuildSearch): a place, a pickup out in the world, one inside a place, or one on the town or
// dungeon map the player is in; its name and where it is, as its row says
struct SearchHit {
    enum What { kPlace, kWorld, kInside, kHere } what = kPlace;
    int place = -1;                              // kPlace, kInside: its place's map id
    const ffr::Collectible* item = nullptr;       // the pickup
    const ffr::FloorCollectible* fc = nullptr;    // kInside: its entry
    int got = -1;                                // 1 collected, 0 not, -1 the save does not say
    std::string name, where;
    char icon = 't';                             // kPlace: its map icon (lm:)
    bool known = true;                           // kPlace: the game shows it (else a spoiler's)
};

struct Instance {
    EdenDsmodHostApi host{};
    ffr::Reader reader;
    bool reader_ok = false;
    bool build_ok = false;          // the game version is the supported one: a reader that is not ready yet is tried again
    std::string reader_why;
    uint64_t reader_since_ms = 0;   // the first try
    bool reader_warned = false;
    Assets assets;
    std::mutex state_mu;
    ffr::GameState state;  // latest, read on the tick thread
    ffr::BattleChanges battle_changes;
    ffr::View view;
    int before_tab = ffr::kTabMap, before_member = -1;  // what was open when the battle took over the screen
    bool map_fallback = false;  // Map was open but this place has no map: Party is shown, and Map comes back with one
    MapFrame frame;             // the map widgets' coordinates for the current place (full read)
    std::mutex caps_mu;         // the town and dungeon pictures' layers by key ("caps:<hash>"), for the picture thread
    std::map<std::string, std::pair<int, std::vector<MapFrame::Cap>>> caps;
    ffr::MapState live;         // the player, read 30 times a second
    bool have_live = false;
    Drive drive;
    int press = kBtnNone;       // the button to press this tick
    MapFrame wframe;            // the world map for the scope switch (in a town or dungeon), the frame itself on the world map
    bool world_view = false;    // World chosen on the scope switch in a town or dungeon
    int card = -1;              // the place whose card shows at the foot of the world map (map id), -1 none
    unsigned reveal = 0;        // the spoilers the player turned on (kReveal*: the persisted flags of ffr_pages.h kSpoilerRows)
    bool spoil_open = false;    // the Spoilers panel is open
    const ffr::Collectible* loot = nullptr;  // the pickup tapped on the map: its card (in place of a place's), nullptr none
    bool inside_open = false;   // the Inside list of the place whose card shows (inside_for), open
    // The search panel over the map: its query, what it can find (made when it opens and as it is typed), the matches, the page
    bool search_open = false;
    std::string search_query;
    std::vector<SearchHit> search_all;
    std::vector<size_t> search_hits;
    int search_page = 0, search_serial = 0;
    bool search_digits = false;  // 123: the digits in the letters' first row
    int pop_row = -1, pop_column = 0;  // the key typed last, shown large until pop_until
    uint64_t pop_until = 0;
    // The finger on one of the manifest's touch pads (kTouchPads), as the host last had it, in canvas px. The host makes no tap of a
    // finger that rolled more than 12 px (under a millimetre): the module takes that one itself as it lifts (StepTouch).
    struct Touch {
        int pad = -1;          // -1: no finger on one
        int x = 0, y = 0, x0 = 0, y0 = 0;
        double far = 0;        // how far it went from where it landed
        bool taken = false;    // the host's tap came: nothing left to do
    } touch;
    std::string search_sig;  // what its picture shows (RunSearch): a new picture only when that changes
    // A search result chosen: the map's view centred there (focus_kind: 0 the town or dungeon, 1 the world; -1 none) until Home
    int focus_kind = -1;
    double focus_x = 0, focus_y = 0;
    int inside_for = -1, inside_reset = 0;
    const ffr::FloorCollectible* inside_pick = nullptr;  // a search result in the Inside list: first, and lit in its place
    // The Inside list's rows as published (nullptr: a heading), for a row's tap; its pickups once each in its order (the
    // preview's previous and next); the pickup whose floor the panel shows in place of the list, nullptr none
    std::vector<const ffr::FloorCollectible*> inside_rows, inside_order;
    const ffr::FloorCollectible* preview = nullptr;
    bool focus_side = false;    // the search result's list is open over the map's middle: it shows left of it
    // The world map's cursor: in the middle of the map while the player looks around (drags or pinches), it snaps onto the
    // nearest place within kSnapPx, as the game's own world-map cursor does, and opens that place's card (snap_card: the card is
    // the cursor's, so it closes again when the cursor moves off). snap_t / snap_dx, snap_dy: when it snapped and from where (px
    // from the place), so it glides onto the place instead of jumping.
    int snap = -1;
    bool snap_card = false;
    const ffr::Collectible* snap_loot = nullptr;  // the pickup the cursor snapped onto (its card the cursor's, as snap_card)
    uint64_t snap_t = 0;
    double snap_dx = 0, snap_dy = 0;
    // A place tapped on the world map takes the cursor (pin) until the view moves again (pin_cx, pin_cy: the view's centre then);
    // cur_x, cur_y: where the cursor was last drawn (map units), so a new place is glided to from there
    int pin = -1;
    double pin_cx = NAN, pin_cy = NAN, cur_x = NAN, cur_y = NAN;
    uint64_t pin_settle = 0;    // a search result's pin: held while the view eases there (until it arrives, or this time)
    std::vector<std::array<std::string, 3>> cur_keys;
    std::set<int> spoil_tags;   // the spoilers' places whose names show (map ids)
    // The detail tiles (kTilePx): the islands they are drawn from, for LoadImage (its own mutex; gen in every key, so a new
    // island set is new keys), which tiles have been made, and on the sampling side the wanted set and the last complete one
    struct Tiles {
        std::mutex mu;
        uint64_t gen = 0, sig = 0;
        std::vector<MapFrame::Isl> isl;
        std::set<std::string> made;
        std::map<std::string, int> misses;  // a tile asked for while a capture of its could not be read yet, how many times
        std::map<std::string, std::vector<ffr::Image>> mips;  // a capture halved 1, 2, .. times (LoadImage, assets.mu held)
    } tiles;
    int tile_lv = -1;                                          // the level shown (-1 none yet)
    std::map<std::string, int> tile_ticks;                     // the tiles wanted: for how many ticks on end, made (the host has them)
    std::vector<std::pair<int, MapFrame::Pin>> tiles_prev;    // the last complete set (level, pin): kept while a new one loads
    std::vector<std::array<std::string, 3>> tile_keys[kTileLevels];
    Travel travel;
    ffr_helper::Client helper;    // the guest helper's mailbox (bound when the package's load plan was installed)
    // A request of the Items tab to the helper (one at a time, never while a fast travel uses the mailbox)
    struct Job {
        enum Kind { kNone, kUse, kEquip, kUnequip, kWearable, kTrack } kind = kNone;
        bool tracked = false;      // kTrack: the quest was the tracked one (the game's Track then untracks it)
        int unit = -1, item = -1, slot = -1;  // slot: the page's (0 weapon, 1 armor, 2 and 3 the accessories)
        int index = 0;             // kEquip: the slot index the game takes (accessories: the place in the member's list)
        std::vector<int> ids;      // kWearable: the pieces asked about
        uint64_t start = 0;
        int hp = 0, mp = 0;        // kUse: the target's before (the change shows on its card)
        std::vector<std::array<int, 3>> before;  // kUse on the party: every member's id, HP, MP
    } job;
    struct Pending {               // a used item: its effect, once the next read shows it
        int unit = -1;
        std::vector<std::array<int, 3>> before;
        uint64_t until = 0;
        int kind = 0;
    } pending;
    std::vector<std::pair<ffr::View::Fx, uint64_t>> fx;  // what just happened, and until when it shows
    // the game's answer for which pieces a member can wear: (unit, the ids asked) -> the ones it can
    int quest_shown = -1;          // the quest shown on the Quests tab (its id: it keeps its place as the list moves)
    // The chosen quest's detail picture (ffr::QuestDoc), made while the page is composed (the fonts are at hand there) and served
    // in strips to the manifest's scroll region; the host scrolls it itself. Its own mutex: LoadImage reads it without state_mu.
    struct QuestDocPic {
        std::mutex mu;
        uint64_t sig = 0;     // what it shows (the quest and its texts); 0 none
        int quest = -1;       // the quest's id
        int serial = 0;       // in the strips' keys: a new picture is new keys
        int text_h = 0, w = 0, h = 0;
        std::vector<uint8_t> px;
    } qdoc, vdoc;  // (vdoc: the chosen vision's abilities, ffr::VisionDoc; quest: the vision and who it is shown for, see VisionDocId)
    // The Logs window's picture, laid out with the page (ffr::DialogDoc) and drawn a strip at a time for the manifest's region; Latest
    // and the opening of the tab start it again at its foot (dialog_reset, then the follow of its last pixel). Its own mutex likewise.
    struct DialogDocPic {
        std::mutex mu;
        uint64_t sig = 0;  // what it shows (the window's lines and their place in the log); 0 none
        int serial = 0;    // in the strips' keys
        std::shared_ptr<const ffr::DialogLayout> d;
    } ddoc;
    int dialog_reset = 0;
    std::vector<std::string> dlog_names;
    int wear_unit = -1;
    std::vector<int> wear_ids, wear_ok;
    bool wear_known = false;
    uint32_t helper_beat = 0;     // its heartbeat as last read, and when it last moved
    uint64_t helper_beat_ms = 0;
    bool helper_logged = false;
    bool HelperAlive(uint64_t now) const { return helper.Bound() && helper_beat_ms && now - helper_beat_ms < 1000; }
    ffr::MinimapSwitch hud;
    bool hud_loaded = false;  // the saved choice (the flag ffr.hide_minimap) was read
    // The minimap's encounter sensor, read 10 times a second while the map is up: the pulse around the player on our map
    ffr::EncounterSensor sensor;
    // The game starts the count over the moment a random battle triggers, a second or so before the battle shows: a fall from
    // near the top (sensor_prev, the last progress read) hides the pulse until that battle is over (or a few seconds, if none
    // comes), so it never flashes green on the way into the battle
    float sensor_prev = 0;
    uint64_t pulse_hold_until = 0;
    std::vector<uint32_t> snd_ids;  // the game's UI sound tags (FNames, kSndNames), looked up once the helper runs
    bool snd_done = false;
    uint64_t snd_retry_ms = 0;
    uint64_t travel_failed = 0; // until when the card says the game's map did not open
    char travel_refused = 0;    // and why the game refused the last one (Travel::refused), shown until the card closes
    ffr::WorldMenu wm;
    ffr::UiState ui;              // who has the game's controls (read while a card shows or a travel runs)
    uint64_t ui_ms = 0;
    std::vector<std::array<std::string, 3>> icon_keys, dot_keys, goal_keys, arrow_keys, mark_keys, name_keys, loot_keys, name_small_keys, dwelling_keys, area_keys[kAreaClasses];
    double zoom[2] = {1.0, 1.0};  // the following zoom: town, world
    int reset = -1;               // Home: the map view the host is to send home on this sample (enforce), -1 none
    uint64_t serial = 0, last_key = 0, map_serial = 0;
    std::time_t wall_minute = -1;
    int local_minute = -1;
    uint32_t ticks = 0;
    std::string page_key;
    // The conversation log: the game's backlog merged into a log of the whole conversation (the backlog keeps only its newest
    // lines), each line with the bust its speaker showed while it was on screen
    struct Talk : ffr::TalkLog {        // the log itself: seen, window (ffr_reader.h)
        bool on = false;                // scene latch, including brief cuts between shots
        bool automatic = false, seed_pending = false, loading = false;
        uint64_t save_object = 0;
        uint64_t off_ms = 0;            // when the game's talk window went away (the page stays a moment: windows close between shots)
        int before_tab = ffr::kTabMap, before_member = -1;
    } talk;
    ffr::BestiaryLog dex;               // the enemies met in this game (cleared with the dialog log when another game is loaded)
    ffr::BattleStats stats;             // the battle's own record (the victory's Report)
    // The Bestiary's list, scrolled by the host: its rows' keys (made again with a new page), a jump (a reset of the region, then
    // its follow target, held a moment so that it lands, then let go: -1, the finger's again)
    std::vector<std::string> dex_keys, dex_names, rail_keys, rail_names;
    std::string dex_keys_page;
    int dex_reset = 0, dex_follow = -1;
    uint64_t dex_follow_until = 0;
    // The Items tab's open list, scrolled by the host too: its rows' keys (made again with a new page), the region's reset (a new
    // category, member or slot), and the state its pictures are drawn from, kept with the keys for the picture thread
    std::vector<std::string> item_keys, item_names;
    std::string item_keys_page;
    int item_reset = 0;
    // the drawers' rows: the monsters' ids as last published (a row tapped opens the one it showed), and their lists' reset
    // (another map shown, or a drawer opened: from the top)
    std::vector<int> drawer_ids;
    int drawer_map = -1, drawer_reset = 0;
    std::mutex rows_mu;
    std::shared_ptr<const ffr::GameState> rows_state;
    bool field_seen = false;            // the last full read was out of a battle: the next battle's start is seen

};

void Log(const EdenDsmodHostApi* h, uint32_t lvl, const std::string& s) {
    if (h && h->log) h->log(h->userdata, lvl, ("ffr: " + s).c_str());
}


// The full NSO build id of update 1.0.1 (16 bytes); the host's 32-byte id is this plus zero padding.
constexpr char kBuildHex[] = "84E182F72EE1DA4F477804BD05B54C15";

bool BuildIdMatches(const char* b) {
    if (!b) return false;
    constexpr size_t kLen = sizeof(kBuildHex) - 1;
    const size_t n = std::strlen(b);
    if (n < kLen || n > 64) return false;
    for (size_t i = 0; i < n; ++i) {
        const char want = i < kLen ? kBuildHex[i] : '0';
        const char c = (b[i] >= 'a' && b[i] <= 'f') ? char(b[i] - 'a' + 'A') : b[i];
        if (c != want) return false;
    }
    return true;
}

EdenDsmodBool SupportsBuild(const char* b) {
    return BuildIdMatches(b) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}

// Eden Duo creates the module before the game's first instruction, when the engine's name pool and object array are still empty
// (Peanuts Native, at the first presented frame). So the start-up check is made again with each full read until the engine is up.
constexpr uint64_t kReaderWarnMs = 60000;
void StartReader(Instance* in, const EdenDsmodHostApi* host) {
    if (in->reader_ok || !in->build_ok) return;
    const uint64_t now = NowMs();
    if (!in->reader_since_ms) in->reader_since_ms = now;
    in->reader_ok = in->reader.Init(host, kBuildHex, in->reader_why);  // (the reader's table is keyed by the first 16 digits)
    if (in->reader_ok) {
        Log(host, EDEN_DSMOD_LOG_INFO, "reader ready");
    } else if (!in->reader_warned && now - in->reader_since_ms >= kReaderWarnMs) {
        in->reader_warned = true;
        Log(host, EDEN_DSMOD_LOG_WARNING, "reader: " + in->reader_why + " (still trying)");
    }
}

void* Create(const EdenDsmodHostApi* host, const char*) {
    auto* in = new Instance();
    in->host = *host;
    char full[65] = {};
    for (int i = 0; i < 32; ++i) std::snprintf(full + 2 * i, 3, "%02X", host->build_id[i]);
    in->build_ok = BuildIdMatches(full);
    if (in->build_ok) {
        StartReader(in, host);
        if (!in->reader_ok) Log(host, EDEN_DSMOD_LOG_INFO, "reader: waiting for the game to start");
    } else {
        in->reader_why = "unsupported build";
        Log(host, EDEN_DSMOD_LOG_WARNING, "reader: " + in->reader_why);
    }
    return in;
}

void Destroy(void* p) {
    auto* in = static_cast<Instance*>(p);
    delete in;
}

bool MapAvailable(Instance* in, const ffr::GameState& s) {  // the Map tab has a picture to show
    const ffr::MapState& m = s.map;
    if (!m.valid) return false;
    if (m.world) return !m.islands.empty();
    return !m.texture.empty() && m.bw > 0 && m.bh > 0 && !in->assets.Failed(m.texture);
}

// The world from a town or dungeon (the scope switch) shows instead of the place's own map
bool ShowWorld(const Instance* in) { return in->world_view && in->frame.mode == 1 && in->wframe.mode == 2; }

// The map the Map tab shows: the one the player is in (the world map too: its battles keep its id), or the world seen from a town
int ShownMap(const Instance* in) { return ShowWorld(in) ? ffr::kWorldMapId : in->state.map.map_id; }

// One step of a tap's drive; called every tick while one runs (state_mu held)
void StepDrive(Instance* in) {
    Drive& d = in->drive;
    in->press = kBtnNone;
    if (!d.kind) return;
    const uint64_t now = NowMs();
    const ffr::BattleMenu& mn = in->state.menu;
    auto finish = [&](int b) { in->press = b; d = Drive{}; };
    if (now - d.start > 5000 || !in->state.in_battle) { d = Drive{}; return; }  // gave up: the game went elsewhere
    if (now < d.next) return;
    if (!mn.valid) { if (now - d.start > 1500) d = Drive{}; return; }
    auto press = [&](int b) { in->press = b; d.next = now + 140; ++d.presses; };
    switch (d.kind) {
    case 1:  // an entry of the open list
        if (mn.state != 0 || d.want >= int(mn.entries.size()) || !(mn.entries[size_t(d.want)] == d.key) || d.presses > int(mn.entries.size()) + 6) { d = Drive{}; return; }
        if (mn.cursor == d.want) finish(kBtnA);
        else press(mn.cursor < d.want ? kBtnDown : kBtnUp);
        break;
    case 2: {  // a target: when the game's cursor is on it, confirm; otherwise look for it along each direction in turn
        if (mn.state != 1) { d = Drive{}; return; }
        if (std::find(mn.targets.begin(), mn.targets.end(), d.unit) != mn.targets.end()) { finish(kBtnA); return; }
        static const int kDirs[4] = {kBtnDown, kBtnRight, kBtnUp, kBtnLeft};
        const int n = int(in->state.battle.size()) + 1;
        if (d.dir_presses >= n) ++d.dir, d.dir_presses = 0;
        if (d.dir >= 4) { d = Drive{}; return; }
        ++d.dir_presses;
        press(kDirs[d.dir]);
        break;
    }
    case 4: {  // a resonance: its direction, then A if the wheel is still up (the direction may only move the game's pointer)
        static const int kNav[4] = {kBtnLeft, kBtnRight, kBtnUp, kBtnDown};
        if (d.presses == 0) { press(kNav[d.want & 3]); d.next = now + 260; }
        else if (mn.state == 2) finish(kBtnA);
        else d = Drive{};
        break;
    }
    default:  // back
        finish(kBtnB);
        break;
    }
}

// A place's name: the game's own text, else (a place the player is not in, whose name the game has not looked up) its
// English from the game's localization files
std::string PlaceName(const Instance* in, const ffr::Landmark& l) {
    return !l.name.empty() ? l.name : in->assets.English(l.name_ns, l.name_src);
}

ffr::Art Words(Instance* in);

// A pickup's name, in the game's text ("" while it is not read): its item's, its unit's (a Magic Pot, an esper), or its gil
std::string LootName(Instance* in, const ffr::Collectible& c) {
    const std::string gil = c.gil ? std::to_string(c.gil) + " gil" : std::string();
    if (c.item == 0) return gil;
    const ffr::Art a = Words(in);
    std::string name = c.item > 0 ? ffr::GameItemName(a, c.item) : ffr::PlainText(a.text("ST_UnitName", "UnitName" + std::to_string(-c.item)));
    if (!name.empty() && c.gil) name += " or " + gil;
    return name;
}

// What a place is, for its card: by the game's map type, where the monsters' caves and the Sanctums share the shrines' type (4),
// told apart by their names
const char* PlaceKind(const ffr::Landmark& l, const std::string& name) {
    if (l.type == 4 && name.find("Cave") != std::string::npos) return "Cave";
    if (l.type == 4 && name.rfind("Sanctum", 0) == 0) return "Sanctum";
    return l.type == 0 ? "Town" : l.type == 1 ? "Dungeon" : l.type == 4 ? "Shrine" : l.type == 2 ? "Field" : "Place";
}

// What the search can find now: what the map shows, no more (state_mu held). On the world map (seen from a town or dungeon too,
// through the scope switch): the places it shows by name (a place there only for what it holds is never found by its name), the
// pickups out in the world, and what each place holds; in a town or dungeon, its own pickups, in place of its place's list. A
// pickup follows the same filter as its pin. Interactive off hides them all.
void BuildSearch(Instance* in) {
    std::vector<SearchHit>& out = in->search_all;
    out.clear();
    if (in->view.hide_interactive) return;
    const ffr::MapState& ms = in->state.map;
    const MapFrame* wf = in->frame.mode == 2 ? &in->frame : in->wframe.mode == 2 ? &in->wframe : nullptr;
    const bool town = in->frame.mode == 1;
    const std::string here_name = ms.name.empty() ? std::string("Here") : ms.name;
    // the town's or dungeon's own pickups, found there (where the player is), not in its place's list too
    std::vector<const ffr::FloorCollectible*> own;
    if (town)
        for (size_t i = 0; i < in->frame.loot.size() && int(i) < kMaxLoot; ++i) {
            const MapFrame::Loot& l = in->frame.loot[i];
            if (!LootShown(in->reveal, in->state.collected, l)) continue;
            if (l.floor) own.push_back(l.floor);
            SearchHit h;
            h.what = SearchHit::kHere, h.item = l.item, h.fc = l.floor, h.name = LootName(in, *l.item);
            h.where = here_name + "  \xC2\xB7  this map";
            h.got = l.floor ? FloorGot(in->state.collected, *l.floor) : int(LootCollected(in->state.collected, l));
            out.push_back(std::move(h));
        }
    if (!wf) return;
    for (size_t i = 0; i < wf->mark_ids.size() && int(i) < kMaxMarks; ++i) {
        const ffr::Landmark* l = nullptr;
        for (auto& x : ms.landmarks) if (x.map_id == wf->mark_ids[i]) l = &x;
        if (!l) continue;
        const bool ghost = i < wf->mark_ghost.size() && wf->mark_ghost[i];
        const std::string name = ghost ? std::string() : PlaceName(in, *l);
        if (!name.empty()) {
            SearchHit h;
            h.what = SearchHit::kPlace, h.place = l->map_id, h.name = name, h.known = l->known;
            h.where = PlaceKind(*l, name);
            const bool colosseum = std::find(l->ids.begin(), l->ids.end(), 2016) != l->ids.end();
            const bool cave = l->type == 1 || h.where == "Cave";
            h.icon = colosseum ? 'o' : cave ? 'c' : l->type == 4 ? 's' : 't';
            out.push_back(std::move(h));
        }
        if (i >= wf->mark_inside.size()) continue;
        // its areas numbered as its Inside list numbers them (its captures in their sorted order), when there is more than one
        std::vector<const char*> caps;
        for (const MapFrame::Inside& x : wf->mark_inside[i])
            if (*x.fc->capture && std::none_of(caps.begin(), caps.end(), [&](const char* c) { return std::strcmp(c, x.fc->capture) == 0; })) caps.push_back(x.fc->capture);
        std::sort(caps.begin(), caps.end(), [](const char* p, const char* q) { return std::strcmp(p, q) < 0; });
        for (const MapFrame::Inside& x : wf->mark_inside[i]) {
            if (std::find(own.begin(), own.end(), x.fc) != own.end()) continue;
            SearchHit h;
            h.what = SearchHit::kInside, h.place = l->map_id, h.item = &x.fc->item, h.fc = x.fc, h.got = x.got;
            h.name = LootName(in, x.fc->item);
            h.where = name.empty() ? std::string("Unknown place") : name;
            if (caps.size() > 1 && *x.fc->capture) {
                const auto at = std::find_if(caps.begin(), caps.end(), [&](const char* c) { return std::strcmp(c, x.fc->capture) == 0; });
                h.where += "  \xC2\xB7  Area " + std::to_string(at - caps.begin() + 1);
            }
            out.push_back(std::move(h));
        }
    }
    for (size_t i = 0; i < wf->loot.size() && int(i) < kMaxLoot; ++i) {
        const MapFrame::Loot& l = wf->loot[i];
        if (!LootShown(in->reveal, in->state.collected, l)) continue;
        SearchHit h;
        h.what = SearchHit::kWorld, h.item = l.item, h.name = LootName(in, *l.item), h.where = "World map";
        h.got = LootCollected(in->state.collected, l);
        out.push_back(std::move(h));
    }
}

// The words a hit answers to besides its name: where it is, and what kind it is
std::string SearchWords(const SearchHit& h) {
    if (h.what == SearchHit::kPlace) return h.where + " place";
    const char* kind = "item";
    switch (LootStyleOf(h.item->kind).key) {
    case 'C': kind = "chest treasure"; break;
    case 'S': kind = "tablet shard"; break;
    case 'V': kind = "vision crystal sanctum"; break;
    case 'P': kind = "magic pot"; break;
    case 'E': kind = "equipment gear"; break;
    case 'R': kind = "radar buried treasure"; break;
    case 'W': return h.where + " reward " + (h.fc && h.fc->how ? h.fc->how : "");  // (how it is won: a boss, a trial, ..)
    default: break;
    }
    return h.where + " " + kind;
}

// The search again from what the map shows now (state_mu held): on its query's every change (page 0), and as the map changes
// under an open panel (a new place, the save's collected state) on the page it was at, as far as there still is one
void RunSearch(Instance* in, bool keep_page = false) {
    BuildSearch(in);
    std::vector<ffr::SearchEntry> e;
    e.reserve(in->search_all.size());
    for (const SearchHit& h : in->search_all) e.push_back({h.name, SearchWords(h)});
    in->search_hits = ffr::SearchMatches(e, in->search_query);
    const int pages = std::max(1, int((in->search_hits.size() + ffr::kSearchRows - 1) / ffr::kSearchRows));
    const int page = keep_page ? std::min(in->search_page, pages - 1) : 0;
    // what the panel draws: its query, how many, and its page's rows
    std::string sig = (in->view.hide_interactive ? "h" : "") + in->search_query + "\n" + std::to_string(in->search_all.size()) + ":" + std::to_string(in->search_hits.size()) + ":" + std::to_string(page) + (in->search_digits ? "#" : "");
    for (size_t r = size_t(page) * ffr::kSearchRows; r < in->search_hits.size() && r < size_t(page + 1) * ffr::kSearchRows; ++r) {
        const SearchHit& h = in->search_all[in->search_hits[r]];
        sig += "\n" + h.name + "|" + h.where + "|" + std::to_string(h.got) + std::string(1, h.icon) + (h.known ? "k" : "u");
    }
    if (!keep_page || page != in->search_page || sig != in->search_sig) ++in->search_serial;
    in->search_page = page, in->search_sig = std::move(sig);
}

// A search result chosen (state_mu held): the panel closes, and the map shows it, centred there until Home: a place or what it
// holds on the world map (from a town or dungeon too) with its card (and its Inside list open), a pickup with its card. The
// cursor sits on it once the view gets there (pin_settle).
bool SearchFocus(Instance* in, const SearchHit& h) {
    const MapFrame* wf = in->frame.mode == 2 ? &in->frame : in->wframe.mode == 2 ? &in->wframe : nullptr;
    double x = NAN, y = NAN;
    int pin = -1;
    if (h.what == SearchHit::kHere) {
        if (in->frame.mode != 1) return false;
        for (const MapFrame::Loot& l : in->frame.loot)
            if (l.item == h.item) x = l.x, y = l.y;
        if (!std::isfinite(x)) return false;
        in->world_view = false;
        in->card = -1, in->loot = h.item;
        in->focus_kind = 0;
    } else {
        if (!wf) return false;
        if (h.what == SearchHit::kWorld) {
            for (size_t i = 0; i < wf->loot.size(); ++i)
                if (wf->loot[i].item == h.item) x = wf->loot[i].x, y = wf->loot[i].y, pin = kLootSnap + int(i);
        } else {
            for (size_t i = 0; i < wf->mark_ids.size() && i < wf->marks.size(); ++i)
                if (wf->mark_ids[i] == h.place) x = wf->marks[i].x, y = wf->marks[i].y, pin = h.place;
        }
        if (!std::isfinite(x)) return false;
        if (in->frame.mode == 1) in->world_view = true;
        if (h.what == SearchHit::kWorld) {
            in->card = -1, in->loot = h.item;
        } else {
            in->card = h.place, in->loot = nullptr;
            in->preview = nullptr;
            if (h.what == SearchHit::kInside) in->inside_for = h.place, in->inside_open = true, in->inside_pick = h.fc, ++in->inside_reset;
            else in->inside_open = false, in->inside_pick = nullptr;
        }
        in->focus_kind = 1;
    }
    in->focus_x = x, in->focus_y = y, in->focus_side = h.what == SearchHit::kInside;
    in->snap_card = false, in->travel_refused = 0;
    in->pin = pin, in->pin_cx = in->focus_x, in->pin_cy = in->focus_y, in->pin_settle = NowMs() + 1500;
    in->reset = in->focus_kind;
    in->search_open = false;
    in->spoil_open = false, in->view.drawer_monsters = in->view.drawer_loot = false;
    ++in->map_serial;
    return true;
}

// One step of a fast travel (state_mu held); every tick while one runs, after the battle drive (never both: no travel in a battle).
void StepTravel(Instance* in, const EdenDsmodHostApi* host) {
    Travel& t = in->travel;
    if (!t.Busy() || in->press != kBtnNone) return;
    const uint64_t now = NowMs();
    auto go = [&](int ph) { t.phase = ph, t.phase_t = now, t.presses = 0, ++in->map_serial; };  // (a new page: the card's status)
    auto press = [&](int b, int wait) { in->press = b, t.next = now + uint64_t(wait), ++t.presses; };
    auto stop = [&](bool failed) {
        t = Travel{};
        if (failed) in->travel_failed = now + 3500;
        ++in->map_serial;
    };
    if (in->state.in_battle) { stop(false); return; }
    // The travel happened: the player is in another map
    const int map_now = in->reader.PlayerMapId(host);
    if (t.from_map > 0 && map_now > 0 && map_now != t.from_map) {
        stop(false);
        in->world_view = false, in->card = -1;
        return;
    }
    if (now < t.next) return;
    if (t.phase < Travel::kDialog && now - t.start > 30000) { stop(true); return; }
    if (t.phase == Travel::kDirect) {
        auto fallback = [&](const char* why) {  // the game's map, as a player would (the helper could not take it)
            Log(host, EDEN_DSMOD_LOG_INFO, std::string("travel: the helper did not take it (") + why + "), through the game's map");
            go(Travel::kOpenMap);
        };
        if (!t.sent) {
            uint64_t da = 0, cls = 0;
            if (!in->reader.TravelAsset(host, da, cls)) { fallback("no DA_WldMapParameter"); return; }
            if (!in->helper.Stage(ffr_helper::Op::Travel, da, cls, t.target, t.landing)) { fallback("mailbox"); return; }
            t.sent = true, t.phase_t = now;
            return;
        }
        if (!t.answered) {
            const ffr_helper::Outcome o = in->helper.Poll();
            if (!o.answered) {
                if (now - t.phase_t > 1500) { in->helper.Abandon(); fallback("no answer"); }
                return;
            }
            t.answered = true, t.phase_t = now;
            if (o.code == ffr_helper::Result::Ok) {  // the game travels: its fade, then the new map (the check at the top)
                Log(host, EDEN_DSMOD_LOG_INFO, "travel: the game travels to " + std::to_string(t.target));
                return;
            }
            if (o.code == ffr_helper::Result::Refused) {  // the game's own rule: the card says why, as its dialog would
                const std::string d = in->reader.Name(o.tag);
                t.refused = d.find("CanNot.Event") != std::string::npos ? 'E' : d.find("CanNot.LockMap") != std::string::npos ? 'L'
                          : d.find("CanNot.MapType") != std::string::npos ? 'M' : '?';
                in->travel_refused = t.refused;
                Log(host, EDEN_DSMOD_LOG_INFO, "travel: the game refuses " + std::to_string(t.target) + " (" + d + ")");
                t.next = now + 2200;
                ++in->map_serial;
                return;
            }
            fallback(o.code == ffr_helper::Result::NotReady ? "not ready" : o.code == ffr_helper::Result::StaleEpoch ? "stale" : "refused");
            return;
        }
        if (t.refused || now - t.phase_t > 20000) stop(!t.refused);  // (refused: the card keeps the reason until it closes)
        return;
    }
    ffr::WorldMenu& w = in->wm;
    in->reader.ReadWorldMenu(host, w, true);
    ffr::UiState& ui = in->ui;
    in->reader.ReadUi(host, ui);
    // Something else took the controls (a conversation, a story scene, the save screen): stop pressing
    if (t.phase > Travel::kOpenMap && (ui.event || ui.save)) { stop(true); return; }
    auto has = [&](int) {  // the place is in the list (by any of its ids): remember which
        for (int id : t.ids)
            if (std::find(w.list.begin(), w.list.end(), id) != w.list.end()) { t.list_id = id; return true; }
        return false;
    };
    switch (t.phase) {
    case Travel::kOpenMap:  // only from the field: nothing else has the controls
        if (!ui.Free() || w.dialog) { stop(true); return; }
        press(kBtnMinus, 250);
        go(Travel::kOpenList);
        break;
    case Travel::kOpenList:  // the map is open once the System layer has the controls (and no conversation or scene took them)
        if (ui.event || ui.save) { stop(true); return; }
        if (ui.input != "UI.Layer.System") {
            if (now - t.phase_t > 2000) stop(true);
            break;
        }
        press(kBtnZL, 350);
        go(Travel::kWaitList);
        break;
    case Travel::kWaitList:  // ZL again until the list is up (the map may take a moment to open), then give up
        if (w.found && w.list_open && !w.list.empty()) { go(Travel::kCategory); break; }
        if (now - t.phase_t > 650) {
            if (t.tries++ < 2 && ui.input == "UI.Layer.System") { press(kBtnZL, 350); t.phase_t = now; }
            else stop(true);  // the map did not open (another menu, a story scene): nothing more is pressed
        }
        break;
    case Travel::kCategory:  // the list's categories in turn (Town, Dungeon, Shrine) until one holds the place
        if (!w.list_open) { stop(true); return; }
        if (has(t.target)) { go(Travel::kEntry); break; }
        if (t.presses >= 4) { go(Travel::kCloseList); break; }  // in none of them: close the map again
        press(kBtnR, 300);
        break;
    case Travel::kEntry: {  // down the list until the game's focus is the place (the list starts on its first entry)
        if (!w.list_open || !has(t.target)) { go(Travel::kCloseList); break; }
        if (w.focus == t.list_id) { press(kBtnA, 250); go(Travel::kWaitDialog); break; }
        if (t.presses > int(w.list.size()) + 2) { go(Travel::kCloseList); break; }
        const auto at = std::find(w.list.begin(), w.list.end(), w.focus), want = std::find(w.list.begin(), w.list.end(), t.list_id);
        press(at != w.list.end() && at > want ? kBtnUp : kBtnDown, 230);
        break;
    }
    case Travel::kWaitDialog:
        if (w.dialog) { go(Travel::kDialog); break; }
        if (now - t.phase_t > 2500) go(Travel::kCloseList);
        break;
    case Travel::kDialog: {  // the game's dialog for the place
        if (!w.dialog) {  // closed: the travel starts (the map changes; after Yes, give its fade time) or not
            const bool yes = t.confirm == 3;
            go(Travel::kCloseList);
            t.next = now + (yes ? 5000 : 1200);
            break;
        }
        if (t.cancel) { t.cancel = false; press(kBtnB, 500); break; }
        const bool travel = w.can_travel && w.travel_dialog == "UI.Dialog.Box.Map.FastTravel";
        if (travel) {  // "Travel there?": the tap on Fast Travel was the player's yes. Up to Yes (it opens on No), then A.
            if (t.confirm == 0) { t.confirm = 1; t.next = now + 250; break; }  // (its opening animation)
            if (t.confirm == 1) { t.confirm = 2; press(kBtnUp, 250); break; }
            if (t.confirm == 2) { t.confirm = 3; press(kBtnA, 600); break; }
            break;  // (A pressed: the dialog closes as the travel starts)
        }
        // The game refuses (a story event, a locked map, not from here): the card says why; the message closes after a moment
        if (!t.refused) {
            const std::string& d = w.travel_dialog;
            t.refused = d.find("CanNot.Event") != std::string::npos ? 'E' : d.find("CanNot.LockMap") != std::string::npos ? 'L'
                      : d.find("CanNot.MapType") != std::string::npos ? 'M' : '?';
            in->travel_refused = t.refused;
            t.next = now + 2200;
            ++in->map_serial;
            break;
        }
        press(kBtnB, 500);
        break;
    }
    case Travel::kCloseList:
        if (w.dialog) { go(Travel::kDialog); break; }
        if (w.list_open) {
            if (t.presses >= 3) { stop(false); return; }
            press(kBtnB, 550);
            break;
        }
        go(Travel::kCloseMap);
        break;
    case Travel::kCloseMap:  // the map is open while its list keeps a category (None once it closes)
        if (w.category && t.presses < 2) { press(kBtnB, 650); break; }
        stop(false);
        break;
    default:
        stop(false);
    }
}

void AddFx(Instance* in, int unit, int slot, std::string text, bool good, uint64_t ms = 1600) {
    ffr::View::Fx f;
    f.unit = unit, f.slot = slot, f.text = std::move(text), f.good = good;
    in->fx.erase(std::remove_if(in->fx.begin(), in->fx.end(), [&](auto& e) { return e.first.unit == unit && e.first.slot == slot; }), in->fx.end());
    in->fx.push_back({f, NowMs() + ms});
    ++in->map_serial;
}

// The game's own menu sounds, by gameplay tag (CPP_BFL_Sound::PlaySound2DByTag through the helper's sound channel)
enum Snd { kSndCursor, kSndCancel, kSndEquip, kSndUnequip, kSndHeal, kSndError, kSndTrackOn, kSndTrackOff, kSndCount };
const std::vector<std::string> kSndNames = {
    "Sound.UI.Cursor", "Sound.UI.Cancel", "Sound.UI.Item.Equip", "Sound.UI.Item.Unequip", "Sound.UI.Status.Heal", "Sound.UI.Error",
    "Sound.UI.MainMenu.Map.Target.On", "Sound.UI.MainMenu.Map.Target.Off"};

void Play(Instance* in, Snd s) {
    if (size_t(s) < in->snd_ids.size() && in->snd_ids[size_t(s)] && in->HelperAlive(NowMs())) in->helper.Sound(in->snd_ids[size_t(s)]);
}

// The Items tab's requests to the helper (state_mu held): one in flight; its answer becomes the card's or slot's feedback
void StepJobs(Instance* in, const EdenDsmodHostApi* host) {
    using J = Instance::Job;
    J& j = in->job;
    const uint64_t now = NowMs();
    // what a used item did, once the read shows it
    if (in->pending.unit >= 0 || !in->pending.before.empty()) {
        bool shown = false;
        for (auto& [id, hp, mp] : in->pending.before)
            for (auto& u : in->state.units)
                if (u.id == id && (u.hp != hp || u.mp != mp)) {
                    std::string t = u.hp != hp ? (hp <= 0 && u.hp > 0 ? "Revived!" : "+" + std::to_string(u.hp - hp) + " HP")
                                               : "+" + std::to_string(u.mp - mp) + " MP";
                    AddFx(in, id, -1, t, true);
                    shown = true;
                }
        if (shown || now > in->pending.until) {
            if (!shown) AddFx(in, in->pending.unit, -1, "Used", true);
            in->pending = Instance::Pending{};
        }
    }
    if (j.kind == J::kNone) return;
    if (!in->helper.Busy() && j.start == 0) {  // stage it
        // The game can switch to a shop between queuing a job and writing to the mailbox.
        in->reader.ReadUi(host, in->ui);
        in->ui_ms = now;
        const bool allowed = j.kind == J::kTrack ? in->ui.Free() : in->ui.Quiet();
        if (!allowed || in->state.in_battle) {
            j = J{};
            return;
        }

        ffr_helper::Request r;
        r.a = j.unit;
        if (j.kind == J::kUse) {
            uint64_t act = 0, act_cls = 0, tgt = 0, tgt_cls = 0;
            if (!in->reader.ItemAssets(host, act, act_cls, tgt, tgt_cls)) { AddFx(in, j.unit, -1, "Not now", false); j = J{}; return; }
            r.op = ffr_helper::Op::Item, r.obj = act, r.obj_class = act_cls, r.obj2 = tgt, r.obj2_class = tgt_cls, r.a = j.item, r.b = j.unit;
        } else if (j.kind == J::kTrack) {
            uint64_t sub = 0, cls = 0;
            if (!in->reader.QuestSystem(host, sub, cls)) { AddFx(in, -2, j.item, "Not now", false); j = J{}; return; }
            r.op = ffr_helper::Op::Track, r.obj = sub, r.obj_class = cls, r.a = j.item;
        } else if (j.kind == J::kEquip) {
            r.op = ffr_helper::Op::Equip, r.b = j.item, r.c = j.index;
        } else if (j.kind == J::kUnequip) {
            r.op = ffr_helper::Op::Unequip, r.b = j.item;
        } else {
            r.op = ffr_helper::Op::Equippable, r.b = int(j.ids.size()), r.ids = &j.ids;
        }
        if (!in->helper.Stage(r)) { j = J{}; return; }
        j.start = now;
        ++in->map_serial;
        return;
    }
    if (j.start == 0) return;  // (the mailbox is in use: next tick)
    const ffr_helper::Outcome o = in->helper.Poll();
    if (!o.answered) {
        if (now - j.start > 1500) {
            in->helper.Abandon();
            if (j.kind == J::kTrack) AddFx(in, -2, j.item, "No answer", false);
            else if (j.kind != J::kWearable) AddFx(in, j.unit, j.kind == J::kUse ? -1 : j.slot, "No answer", false);
            Log(host, EDEN_DSMOD_LOG_WARNING, "items: the helper did not answer");
            j = J{};
            ++in->map_serial;
        }
        return;
    }
    const bool ok = o.code == ffr_helper::Result::Ok;
    switch (j.kind) {
    case J::kUse:
        Log(host, EDEN_DSMOD_LOG_INFO, "items: item " + std::to_string(j.item) + " on " + std::to_string(j.unit) + (ok ? ": used" : ": the game refused (" + std::to_string(int(o.code)) + ")"));
        Play(in, ok ? kSndHeal : kSndError);
        if (ok) in->pending.unit = j.unit, in->pending.before = j.before, in->pending.until = now + 1200;
        else AddFx(in, j.unit, -1, o.code == ffr_helper::Result::Refused ? "Can't use it now" : "Not now", false);
        break;
    case J::kEquip:
    case J::kUnequip:
        Log(host, EDEN_DSMOD_LOG_INFO, "items: " + std::string(j.kind == J::kEquip ? "equip " : "remove ") + std::to_string(j.item) + " on " + std::to_string(j.unit) + (ok ? ": done" : ": refused"));
        AddFx(in, j.unit, j.slot, ok ? (j.kind == J::kEquip ? "Equipped" : "Removed") : "Can't wear that", ok);
        Play(in, !ok ? kSndError : j.kind == J::kEquip ? kSndEquip : kSndUnequip);
        in->wear_known = false;  // (who wears what changed: ask again)
        break;
    case J::kTrack:
        Log(host, EDEN_DSMOD_LOG_INFO, "quests: track " + std::to_string(j.item) + (ok ? ": done" : ": refused"));
        Play(in, !ok ? kSndError : j.tracked ? kSndTrackOff : kSndTrackOn);
        AddFx(in, -2, j.item, !ok ? "The game won't track this quest now" : j.tracked ? "No longer tracked" : "Now tracked: the map shows where to go", ok, 2400);
        break;
    default:
        if (ok) {
            in->wear_ok.clear();
            for (size_t i = 0; i < j.ids.size(); ++i) if (in->helper.Bit(i)) in->wear_ok.push_back(j.ids[i]);
            in->wear_unit = j.unit, in->wear_ids = j.ids, in->wear_known = true;
        }
        break;
    }
    j = J{};
    ++in->map_serial;
}

// The game's minimap on the top screen (state_mu held, every tick): whether the game's own switch (RS, the right stick's click, in the field) has it hidden,
// read 5 times a second (WBP_MiniMap's Visibility: Collapsed while hidden). The Map tab's switch shows that and, tapped, presses RS
// for the player, only in the field with nothing else on (no menu, talk, battle, fast travel or battle drive), so the two never
// disagree. A minimap the player hid stays hidden: when the game shows it again by itself, RS is pressed for them (ffr_minimap.h).
constexpr uint8_t kCollapsed = 1;
void StepMinimap(Instance* in, const EdenDsmodHostApi* host) {
    auto& h = in->hud;
    const uint64_t now = NowMs();
    if (!in->reader_ok || now - h.check_ms < 200) return;
    h.check_ms = now;
    ffr::Minimap mm;
    ffr::UiState ui;
    const bool ok = in->reader.ReadMinimap(host, mm, &ui) && mm.inner && mm.inner_vis;
    const bool field = ok && ui.Free() && !in->state.in_battle && !in->travel.Busy() && !in->drive.kind;
    const auto& map = in->state.map;
    const int zone = !in->state.in_battle && map.valid ? map.map_id : -1;
    const bool old_known = h.known, old_hidden = h.hidden, old_field = h.field;
    if (!in->hud_loaded && field && host->get_i64) {  // the choice of the last session
        in->hud_loaded = true;
        h.want_hidden = host->get_i64(host->userdata, "@flag:ffr.hide_minimap", 0) != 0;
    }
    if (h.Observe(zone, map.valid ? map.area_id : -1, ok ? mm.inner : 0, ok && mm.inner_vis == kCollapsed, field, in->press == kBtnNone, now)) {
        in->press = kBtnRS;
        if (h.tapped) Play(in, kSndCursor);
    }
    if (old_known != h.known || old_hidden != h.hidden || old_field != h.field)
        ++in->map_serial;
}

// What the Items tab shows of the game and the helper (state_mu held, every tick)
void ItemsView(Instance* in, const EdenDsmodHostApi* host) {
    ffr::View& v = in->view;
    const uint64_t now = NowMs();
    if ((v.tab == ffr::kTabItems || v.tab == ffr::kTabQuests) && !in->state.in_battle && now - in->ui_ms > 150) {  // who has the game's controls
        in->ui_ms = now;
        in->reader.ReadUi(host, in->ui);
    }
    const int act = in->state.in_battle ? ffr::View::kActBattle : !in->HelperAlive(now) ? ffr::View::kActNoHelper
                  : !in->ui.Quiet() ? ffr::View::kActBusy : ffr::View::kActNow;
    const int quest_act = act == ffr::View::kActNow && !in->ui.Free() ? ffr::View::kActBusy : act;
    if (act != v.act || quest_act != v.quest_act) v.act = act, v.quest_act = quest_act, ++in->map_serial;
    // the feedback that is still showing
    const size_t before = in->fx.size();
    in->fx.erase(std::remove_if(in->fx.begin(), in->fx.end(), [&](auto& e) { return e.second < now; }), in->fx.end());
    if (in->fx.size() != before) ++in->map_serial;
    v.fx.clear();
    for (auto& e : in->fx) v.fx.push_back(e.first);
    const auto& j = in->job;
    v.busy_unit = j.kind == Instance::Job::kTrack ? -2 : j.kind == Instance::Job::kUse || j.kind == Instance::Job::kEquip || j.kind == Instance::Job::kUnequip ? j.unit : -1;
    v.busy_slot = j.kind == Instance::Job::kUse ? -1 : j.slot;
    // Equipment: the game's answer for this member and slot, asked again whenever the pieces or the member change
    const auto roster = ffr::Roster(in->state);
    v.eq_member = roster.empty() ? 0 : std::clamp(v.eq_member, 0, int(roster.size()) - 1);
    v.wearable_known = false;
    v.wearable.clear();
    if (v.tab == ffr::kTabItems && v.item_cat == 1 && !roster.empty()) {
        const int unit = roster[size_t(v.eq_member)]->id;
        const auto ids = ffr::EquipChoices(in->state, v);
        if (in->wear_known && in->wear_unit != unit) in->wear_known = false;  // another member: ask the game for them
        if (in->wear_known) {
            for (int id : ids) if (std::find(in->wear_ok.begin(), in->wear_ok.end(), id) != in->wear_ok.end()) v.wearable.push_back(id);
            // every piece asked about must be among those known (a new piece picked up: ask again)
            bool all = true;
            for (int id : ids) all = all && std::find(in->wear_ids.begin(), in->wear_ids.end(), id) != in->wear_ids.end();
            if (all) v.wearable_known = true;
            else in->wear_known = false;
        }
        if (!in->wear_known && act == ffr::View::kActNow && in->job.kind == Instance::Job::kNone && !in->travel.Busy()) {
            // ask for every piece the player has (all slot types at once: one answer covers the member's slots)
            ffr::View all = v;
            std::vector<int> every;
            for (int sl = 0; sl < 3; ++sl) { all.eq_slot = sl; auto x = ffr::EquipChoices(in->state, all); every.insert(every.end(), x.begin(), x.end()); }
            if (every.size() > ffr_helper::kMaxIds) every.resize(ffr_helper::kMaxIds);
            in->job = Instance::Job{};
            in->job.kind = Instance::Job::kWearable, in->job.unit = unit, in->job.ids = every;
        }
    }
    // Quests: the shown quest stays the same one as the list changes order (tracking moves it to the top)
    const auto quests = ffr::QuestsOf(in->state, v.quest_cat);
    if (in->quest_shown > 0) {
        int at = -1;
        for (size_t i = 0; i < quests.size(); ++i) if (quests[i]->id == in->quest_shown) at = int(i);
        v.quest_sel = at;
    }
    if (v.quest_sel >= int(quests.size())) v.quest_sel = -1;
    // Bestiary: the shown enemy is kept by its id; the scroll stays inside the list
    {
        const auto& dex = in->state.bestiary;  // (the enemies met and the save's monsters)
        if (std::none_of(dex.begin(), dex.end(), [&](const ffr::BestiaryEntry& e) { return e.id == v.dex_sel; })) v.dex_sel = -1;
    }
    v.quest_scroll = std::max(0, std::min(v.quest_scroll, int(quests.size()) - ffr::kQuestRows));
}

// The game's texts (no pictures, no fonts): what the module needs to sort by name; "" while the game files are not read
ffr::Art Words(Instance* in) {
    ffr::Art a;
    a.text = [in](const std::string& ns, const std::string& k) {
        if (!in->assets.ready) return std::string();
        auto it = in->assets.loc.find(ns + '\x1f' + k);
        return it == in->assets.loc.end() ? std::string() : it->second;
    };

    return a;
}

// What the module's pictures draw with: the game's texts, pictures and fonts (assets.mu held, the game files read)
ffr::Art PageArt(Instance* in) {
    ffr::Art a = Words(in);
    a.image = [in](const std::string& path) { return in->assets.Image(path); };
    a.regular = &in->assets.regular;
    a.bold = &in->assets.bold;
    a.title = &in->assets.title;
    a.source_text = [in](const std::string& ns, const std::string& src) { return in->assets.English(ns, src); };

    return a;
}

// Which vision's abilities the Visions show, whose mastery and under which tab (-1 none): the region goes back to its top with another
int VisionDocId(const ffr::GameState& s, const ffr::View& v) {
    const ffr::UnitState* u = v.tab == ffr::kTabItems && v.item_cat == ffr::kVisionsCat && !v.vis_all ? ffr::EquipMember(s, v) : nullptr;
    const int id = u && s.vision_table ? ffr::VisionShown(s, v) : -1;

    return id > 0 ? ((id % 10000) * 10000 + u->id % 10000) * 2 + v.vis_tab : -1;
}

uint64_t ViewKey(const ffr::View& v) {
    uint64_t k = uint64_t(v.map_ok) << 60 | uint64_t(v.tab) | uint64_t(v.member + 1) << 4 | uint64_t(v.item_cat) << 12 | uint64_t(v.item_sel + 1) << 32;
    auto mix = [&](uint64_t x) { k = (k ^ x) * 1099511628211ull; };
    mix(uint64_t(v.eq_member)), mix(uint64_t(v.eq_slot)), mix(uint64_t(v.vis_sel + 1)), mix(uint64_t(v.vis_all) + 24), mix(uint64_t(v.vis_tab) + 28), mix(uint64_t(v.act)), mix(uint64_t(v.quest_act)), mix(uint64_t(v.wearable_known));
    mix(uint64_t(v.busy_unit + 1)), mix(uint64_t(v.busy_slot + 1)), mix(uint64_t(v.quest_cat)), mix(uint64_t(v.quest_scroll)), mix(uint64_t(v.quest_sel + 1));
    mix(uint64_t(v.party_page)), mix(uint64_t(v.battle_view)), mix(uint64_t(v.victory_view)), mix(uint64_t(v.drawer_monsters)), mix(uint64_t(v.drawer_loot) + 2), mix(uint64_t(v.hide_quests) + 4), mix(uint64_t(v.hide_interactive) + 6), mix(uint64_t(v.dialog_first + 1)), mix(uint64_t(v.dex_sel + 1)), mix(uint64_t(v.dex_sort)), mix(uint64_t(v.dex_reverse) + 20), mix(uint64_t(v.dex_filters) + 8), mix(uint64_t(v.dex_races) + 12), mix(uint64_t(v.dex_rail + 1) + 16);
    for (int race : v.dex_folded) mix(uint64_t(race) + 32);
    for (int id : v.wearable) mix(uint64_t(id));
    for (auto& f : v.fx) { mix(uint64_t(f.unit)), mix(uint64_t(f.slot + 1)); for (char ch : f.text) mix(uint64_t(uint8_t(ch))); }
    return k;
}

// ---- The conversation log ----
// The game's backlog holds the newest lines (30); the log keeps all of this game's (ffr::MergeTalk), also those read in a battle
// (the page only opens outside one). The page gets a window over it (ffr::TalkWindow), never the whole log.

// state_mu held. The page's window: the newest lines, or those from the view's first after Earlier
void FillDialog(Instance* in, ffr::GameState& s) {
    s.dialog_total = int(in->talk.seen.size());
    s.dialog_first = 0;
    if (in->view.tab == ffr::kTabDialog) s.dialog_first = ffr::TalkWindow(in->talk, in->view.dialog_first, s.dialog);
    else s.dialog.clear();
}

// state_mu held. The Logs window back to the newest lines, at the picture's foot
void DialogLatest(Instance* in) {
    in->view.dialog_first = -1;
    ++in->dialog_reset;
}

// state_mu held. t: this read's conversation; s: the state being made (its dialog and in_dialog are filled here)
void StepTalk(Instance* in, const ffr::TalkState& t, ffr::GameState& s) {
    Instance::Talk& k = in->talk;
    ffr::View& v = in->view;
    const uint64_t now = NowMs();
    // A failed read also occurs at zone boundaries. Only compare valid saves.
    const bool valid = s.in_game && s.save_ok;
    if (t.load_menu) k.loading = true;
    const bool replaced = k.save_object && s.save_object && k.save_object != s.save_object;
    const bool fresh = valid && ffr::NewGame(k, k.loading && replaced, s.play_time);
    if (valid) {
        if (s.save_object) k.save_object = s.save_object;
        if (!t.load_menu) k.loading = false;
    }
    if (fresh) {
        in->hud = {};
        k.seed_pending = true;
        k.on = k.automatic = false;
        k.off_ms = 0;
        const ffr::View kept = v;  // (the Bestiary's sort and filters hold for the launch)
        v = ffr::View{};
        v.dex_sort = kept.dex_sort, v.dex_reverse = kept.dex_reverse, v.dex_filters = kept.dex_filters, v.dex_folded = kept.dex_folded, v.dex_races = kept.dex_races;
        in->dex = {};
        in->battle_changes = {};
    }
    bool ok = valid && t.valid;
    for (auto& line : t.backlog) ok = ok && !line.text.empty();
    if (ok && k.seed_pending) {
        ffr::SeedTalk(k, t.backlog);
        k.seed_pending = false;
    } else if (ok) {
        ffr::MergeTalk(k, t.backlog);
    }
    const bool talking = t.active && !s.in_battle && s.in_game && s.save_ok;
    if (talking) k.off_ms = 0;
    if (talking && !k.on) {  // a conversation starts: the Dialog page takes the screen, at the newest line
        k.on = true;
        k.automatic = v.tab != ffr::kTabDialog;
        if (k.automatic) {
            k.before_tab = v.tab;
            k.before_member = v.member;
            v.tab = ffr::kTabDialog;
            v.member = -1;
            DialogLatest(in);
        }
    }
    if (k.on && !talking) {
        if (!k.off_ms) k.off_ms = now;
        if (s.in_battle || now - k.off_ms > 900) {  // over (the window also closes for a moment between shots)
            k.on = false;
            if (k.automatic && v.tab == ffr::kTabDialog) v.tab = k.before_tab, v.member = k.before_member;
            k.automatic = false;
        }
    }
    s.in_dialog = k.on;
    FillDialog(in, s);
}

// state_mu held. s: the new read. Each victory opens on its Rewards (the results showing again after a battle).
void StepResults(Instance* in, const ffr::GameState& s) {
    if (s.result.showing && !in->state.result.showing) in->view.victory_view = 0;
}

void NewPageIfChanged(Instance* in) {  // state_mu held
    const uint64_t key = (in->state.Hash() * 31 + ViewKey(in->view)) * 31 + in->map_serial;
    if (key != in->last_key || in->page_key.empty()) {
        in->last_key = key;
        in->page_key = kPrefix + std::to_string(++in->serial);
    }
}

void UpdateHeader(Instance* in, const EdenDsmodHostApi* host, std::time_t now, ffr::GameState& s) {
    if (now >= 0 && in->wall_minute != now / 60) {
        std::tm local{};
#ifdef _WIN32
        const bool ok = localtime_s(&local, &now) == 0;
#else
        const bool ok = localtime_r(&now, &local) != nullptr;
#endif
        in->local_minute = ok ? 60 * local.tm_hour + local.tm_min : -1;
        in->wall_minute = now / 60;
    }
    s.clock_minute = in->local_minute;
    s.battery_pct = -1;
    s.charging = false;
    if (host->get_i64 && host->get_i64(host->userdata, "@device.battery_present", 0) == 1) {
        const auto pct = host->get_i64(host->userdata, "@device.battery_pct", -1);
        if (pct >= 0 && pct <= 100) s.battery_pct = int(pct);
        s.charging = host->get_i64(host->userdata, "@device.charging", 0) == 1;
    }
}

// The areas whose taps the module places itself (the manifest's ffr_touch_<name>, each under its tap area): the action, and where the
// area starts. The host says where a finger on one is from the moment it lands (runtime 25).
struct TouchPad { const char *name, *action; int x, y; };
constexpr int InsideRowsY(int rows) { return kInsideY + kInsideH - std::min(kInsideH, kInsideHeadH + rows * kInsideRowH + 8) + kInsideHeadH; }
constexpr TouchPad kTouchPads[] = {
    {"stap", "stap", ffr::kMapX + 16, ffr::kMapY + 8}, {"btap", "btap", 0, ffr::kBattleY}, {"itap", "itap", 0, ffr::kItemListY},
    {"qtap", "qtap", 0, ffr::kQuestCatY - ffr::kTapPad}, {"qtapc", "qtapc", ffr::kQuestTextX, ffr::kQuestCatY - ffr::kTapPad},
    {"qtapd", "qtapd", ffr::kQuestTextX, ffr::kQuestTrackY - ffr::kTapPad}, {"inview", "inview", kInsideX, kInsideY},
    {"intap1", "intap", kInsideX, InsideRowsY(1)}, {"intap2", "intap", kInsideX, InsideRowsY(2)}, {"intap3", "intap", kInsideX, InsideRowsY(3)},
    {"intap4", "intap", kInsideX, InsideRowsY(4)}, {"intap5", "intap", kInsideX, InsideRowsY(5)}};
static_assert(kInsideFitRows == 5);
constexpr double kRoll = 72;  // a finger that went no further than this (5 mm) meant the place, not a swipe

EdenDsmodBool OnAction(void* p, const char* action, int64_t arg);

// A finger on a pad: followed, and on lifting without the host's tap, tapped where it lifted (the search's keys: whichever it slid to,
// as shown large over it), or a swipe: the search's rows and the quests' list turn a page
void StepTouch(Instance* in, const EdenDsmodHostApi* host) {
    if (!host->get_i64 || !host->get_f64) return;
    static const auto kNames = [] {
        std::vector<std::array<std::string, 3>> v;
        for (const TouchPad& t : kTouchPads) {
            const std::string id = std::string(":ffr_touch_") + t.name;
            v.push_back({"@view_touch_down" + id, "@view_touch_x" + id, "@view_touch_y" + id});
        }
        return v;
    }();
    std::string action;
    int64_t arg = 0;
    {
        std::lock_guard<std::mutex> lk(in->state_mu);
        Instance::Touch& t = in->touch;
        int pad = -1;
        for (size_t i = 0; i < kNames.size() && pad < 0; ++i)
            if (host->get_i64(host->userdata, kNames[i][0].c_str(), 0) != 0) pad = int(i);
        if (pad >= 0) {
            const double x = host->get_f64(host->userdata, kNames[size_t(pad)][1].c_str(), NAN), y = host->get_f64(host->userdata, kNames[size_t(pad)][2].c_str(), NAN);
            if (!std::isfinite(x) || !std::isfinite(y)) return;
            if (pad != t.pad) t = Instance::Touch{pad, int(x), int(y), int(x), int(y), 0, false};
            t.x = int(x), t.y = int(y), t.far = std::max(t.far, std::hypot(x - t.x0, y - t.y0));
            return;
        }
        if (t.pad < 0) return;
        const TouchPad& at = kTouchPads[t.pad];
        const Instance::Touch was = t;
        t = Instance::Touch{};
        if (was.taken) return;
        const int dy = was.y - was.y0;
        const std::string name = at.name;
        const bool rows = name == "stap" && ffr::SearchAt(was.x0 - at.x, was.y0 - at.y).kind == ffr::SearchTap::kRow;
        const bool keys = name == "stap" && !rows && was.y0 - at.y >= ffr::kSearchKeyY - 4;
        if (rows && std::abs(dy) >= 60) {
            action = "spage", arg = dy < 0 ? 1 : -1;
        } else if (name == "qtap" && std::abs(dy) >= 60) {
            action = "scroll", arg = dy < 0 ? 1 : -1;
        } else if (keys || was.far <= kRoll) {
            action = at.action;
            arg = int64_t(uint64_t(uint32_t(was.x - at.x)) << 32 | uint32_t(was.y - at.y));
        }
    }
    if (!action.empty()) OnAction(in, action.c_str(), arg);
}

void Sample(void* p, const EdenDsmodHostApi* host) {
    auto* in = static_cast<Instance*>(p);
    in->host.userdata = host->userdata;
    StepTouch(in, host);
    ++in->ticks;
    if (in->ticks % 6 == 1) {  // a full read ~10 times a second
        ffr::GameState s;
        StartReader(in, host);
        if (in->reader_ok) in->reader.Update(host, s);
        else s.status = in->build_ok ? "waiting for the game" : "Unsupported game version";
        if (s.save_ok) UpdateHeader(in, host, std::time(nullptr), s);  // (the header's device block, in a battle too)
        ffr::TalkState talk;
        if (in->reader_ok && s.in_game) in->reader.ReadTalk(host, talk, !s.in_battle);  // (also in a battle, without the object rescan: the log keeps its lines)
        std::lock_guard<std::mutex> lk(in->state_mu);
        ffr::View& v = in->view;
        if (s.in_battle && !in->state.in_battle) {  // battle starts: follow it, and remember what was open
            in->before_tab = v.tab, in->before_member = v.member;
            if (v.tab == ffr::kTabDialog && in->talk.automatic) in->before_tab = in->talk.before_tab, in->before_member = in->talk.before_member;
            v.tab = ffr::kTabBattle;
            v.member = -1;
        }
        if (!s.in_battle && in->state.in_battle && v.tab == ffr::kTabBattle) {  // battle over: back to that page
            v.tab = in->before_tab;
            v.member = in->before_member;
        }
        // keep the selection valid as the data changes
        auto roster = ffr::Roster(s);
        if (s.save_ok && v.member >= int(roster.size())) v.member = -1;
        if (s.save_ok && !roster.empty())
            v.party_page = std::min(v.party_page, (int(roster.size()) - 1) / ffr::kPartyCards);
        const int n = int(ffr::ItemsOf(s, v.item_cat).size());  // (none on the Visions: their own choice, vis_sel)
        if (v.item_sel >= n) v.item_sel = -1;
        // No map picture for this place: the Map tab is dimmed and closed, and an open Map tab moves to Party until there is one
        v.map_ok = MapAvailable(in, s);
        if (!v.map_ok && v.tab == ffr::kTabMap) v.tab = ffr::kTabParty, v.member = -1, in->map_fallback = true;
        if (v.map_ok && in->map_fallback && v.tab == ffr::kTabParty && v.member < 0) v.tab = ffr::kTabMap, in->map_fallback = false;
        in->frame = Frame(s.map, in->reveal, &s.collected);
        in->wframe = WorldFrame(s.map, in->reveal, &s.collected);
        if (in->frame.mode == 1) {
            std::lock_guard<std::mutex> lk(in->caps_mu);
            const std::string k = in->frame.base.substr(std::strlen(kKeys));
            if (!in->caps.count(k)) {
                if (in->caps.size() >= 8) in->caps.clear();  // (a few places' worth; a key no longer known just reloads)
                in->caps[k] = {in->frame.cap_px, in->frame.caps};
            }
        }
        if (s.map.map_id != in->state.map.map_id) {  // a new place: its own map first
            in->world_view = false, in->card = -1, in->loot = nullptr, in->focus_kind = -1;
        }
        if (in->wframe.mode != 2 || in->frame.mode == 2) in->world_view = false;
        StepTalk(in, talk, s);
        ffr::NoteEnemies(in->dex, s.battle, s.in_battle, s.map);
        s.bestiary = ffr::DexOrder(ffr::MergeBestiary(in->dex.entries, s), in->view, Words(in));
        ffr::NoteBattleChanges(in->battle_changes, s);
        ffr::NoteBattleStats(in->stats, s, NowMs(), in->field_seen);
        in->field_seen = s.in_game && s.save_ok && !s.in_battle;
        s.stats = in->stats;
        StepResults(in, s);
        in->state = std::move(s);
        if (in->search_open) RunSearch(in, true);  // (what the map shows may have changed under it: a new picture only if so)
    } else if (in->ticks % 2 == 1 && in->reader_ok) {  // in a battle, HP, MP and the command cursor in between: ~30 times a second
        std::lock_guard<std::mutex> lk(in->state_mu);
        if (in->state.in_battle) {
            if (in->reader.RefreshBattle(host, in->state)) {
                in->reader.RefreshMenu(host, in->state);
                ffr::NoteBattleChanges(in->battle_changes, in->state);
                ffr::NoteBattleStats(in->stats, in->state, NowMs(), in->field_seen);
                in->state.stats = in->stats;
            } else {
                in->battle_changes.previous.clear();
            }
        }
    }
    // (the page key is computed once, below, before ffr.page is published)
    std::lock_guard<std::mutex> lk(in->state_mu);
    {  // the battle view the player chose (a persisted flag the header's switch sets): kept for every battle and session
        const int64_t fv = host->get_i64 ? host->get_i64(host->userdata, "@flag:ffr.turn_view", 0) : 0;
        const int tv = fv == 1 || fv == 2 ? int(fv) : 0;
        if (tv != in->view.battle_view) {
            if (in->state.in_battle) Play(in, kSndCursor);
            in->view.battle_view = tv;
        }
        // the map's two switches (persisted flags too, off unless turned on)
        in->view.hide_quests = host->get_i64 && host->get_i64(host->userdata, "@flag:ffr.hide_quests", 0) != 0;
        in->view.hide_interactive = host->get_i64 && host->get_i64(host->userdata, "@flag:ffr.hide_interactive", 0) != 0;
        // the spoilers the player turned on (persisted flags too, all off unless turned on); a change rebuilds the map at once
        unsigned reveal = 0;
        for (const ffr::SpoilerRow& r : ffr::kSpoilerRows)
            if (host->get_i64 && host->get_i64(host->userdata, (std::string("@flag:") + r.flag).c_str(), 0) != 0) reveal |= r.bit;
        if (reveal != in->reveal) {
            in->reveal = reveal;
            in->frame = Frame(in->state.map, reveal, &in->state.collected);
            in->wframe = WorldFrame(in->state.map, reveal, &in->state.collected);
            if (in->search_open) RunSearch(in, true);
            ++in->map_serial;
        }
    }
    StepDrive(in);
    if (in->helper.Bound()) {  // the guest helper ticks with the game: its heartbeat says it runs
        const uint64_t now = NowMs();
        const uint32_t beat = in->helper.Heartbeat();
        if (beat != in->helper_beat) {
            in->helper_beat = beat, in->helper_beat_ms = now;
            if (!in->helper_logged) { in->helper_logged = true; Log(host, EDEN_DSMOD_LOG_INFO, "helper: running (fast travel through the game's own code)"); }
        }
        if (in->snd_done && now > in->snd_retry_ms &&
            std::find(in->snd_ids.begin(), in->snd_ids.end(), 0u) != in->snd_ids.end())
            in->snd_done = false, in->snd_ids.clear();  // (one was not in the pool yet: look again)
        if (!in->snd_done && in->HelperAlive(now) && in->reader.FindNames(host, kSndNames, in->snd_ids)) {
            in->snd_done = true, in->snd_retry_ms = now + 60000;
            const auto found = std::count_if(in->snd_ids.begin(), in->snd_ids.end(), [](uint32_t i) { return i != 0; });
            Log(host, EDEN_DSMOD_LOG_INFO, "helper: " + std::to_string(found) + " of " + std::to_string(kSndNames.size()) + " menu sounds found");
        }
    }
    StepTravel(in, host);
    StepJobs(in, host);
    StepMinimap(in, host);
    ItemsView(in, host);
    NewPageIfChanged(in);
    for (int b = 0; b < kBtnCount; ++b) host->publish_i64(host->userdata, kBtnPoints[b], in->press == b);
    // Home: the host sends that map view home on this sample (its enforce rule, gated like the presses)
    host->publish_i64(host->userdata, "ffr.map.town_reset", in->reset == 0);
    host->publish_i64(host->userdata, "ffr.map.world_reset", in->reset == 1);
    // The minimap choice, saved when it changed (the host sets its persisted flag, through the same gate)
    const bool keep = in->hud_loaded && (host->get_i64(host->userdata, "@flag:ffr.hide_minimap", 0) != 0) != in->hud.want_hidden;
    host->publish_i64(host->userdata, "ffr.map.hud_keep_hidden", keep && in->hud.want_hidden);
    host->publish_i64(host->userdata, "ffr.map.hud_keep_shown", keep && !in->hud.want_hidden);
    host->publish_i64(host->userdata, "ffr.drv.pending", in->press != kBtnNone || in->reset >= 0 || keep);
    in->reset = -1;
    host->publish_i64(host->userdata, "ffr.battle_menu", in->view.tab == ffr::kTabBattle && in->state.in_battle && !in->state.result.showing && in->view.battle_view == 0);
    // The live map: the frame's statics and the player, every tick (the host keeps nothing between samples)
    // In a town or dungeon the scope switch may show the world instead (its own frame, the player at the place they are in)
    const bool show_world = ShowWorld(in);
    const MapFrame& f = show_world ? in->wframe : in->frame;
    const ffr::MapState& ms = in->state.map;
    const ffr::Landmark* here = ms.here >= 0 && ms.here < int(ms.landmarks.size()) ? &ms.landmarks[size_t(ms.here)] : nullptr;
    const bool on_map = in->view.tab == ffr::kTabMap && in->view.map_ok && in->state.in_game && in->state.save_ok && f.mode;
    host->publish_i64(host->userdata, "ffr.map.town", on_map && f.mode == 1);
    host->publish_i64(host->userdata, "ffr.map.world", on_map && f.mode == 2);
    {  // the minimap switch under the zoom buttons: the game's own minimap switch, as it stands (dimmed while it can't be pressed)
        const auto& h = in->hud;
        host->publish_i64(host->userdata, "ffr.map.hud", on_map);
        host->publish_i64(host->userdata, "ffr.map.hud_tap", on_map && h.known && h.field && !h.pending && !h.Restoring());
        if (on_map) host->publish_text(host->userdata, "ffr.map.hud_src", (std::string(kKeys) + h.Icon() + (h.known && !h.field ? ":dim" : "")).c_str());
    }
    if (on_map) {
        // The player 30 times a second; the last position is published on every tick, as the host keeps nothing between samples
        if (in->ticks % 2 == 0 && in->reader_ok && in->reader.ReadPlayer(host, in->live)) in->have_live = true;
        if (show_world) {  // the player at their town on the world map (off the map when it is not known)
            host->publish_f64(host->userdata, "ffr.map.px", here ? f.X(here->x) : -1e7);
            host->publish_f64(host->userdata, "ffr.map.py", here ? f.Y(here->y) : -1e7);
            host->publish_f64(host->userdata, "ffr.map.yaw", 0.0);
        } else if (in->have_live) {
            host->publish_f64(host->userdata, "ffr.map.px", f.X(in->live.px));
            host->publish_f64(host->userdata, "ffr.map.py", f.Y(in->live.py));
            host->publish_f64(host->userdata, "ffr.map.yaw", in->live.yaw);
        }
        // The encounter sensor's pulse, as on the game's minimap: a ring that grows out of the player and fades, in the level's
        // colour (green, yellow, red as a battle comes closer). The host animates it on its own clock (the manifest's pulse
        // groups, one per level with the game's blink speed and size), so the ring moves smoothly from one still picture; only
        // the shown level's group is open, and with none the map is a still picture again.
        if (in->ticks % 3 == 0 && in->reader_ok) {
            if (!in->reader.ReadSensor(host, in->sensor)) in->sensor = ffr::EncounterSensor{};
            const ffr::EncounterSensor& e = in->sensor;
            if (e.level >= 0) {
                if (in->sensor_prev >= 0.7f && e.progress < in->sensor_prev - 0.5f) in->pulse_hold_until = NowMs() + 5000;
                in->sensor_prev = e.progress;
            }
        }
        if (in->pulse_hold_until && in->state.in_battle) in->pulse_hold_until = NowMs() + 300;  // (the battle came: until it ends)
        if (in->pulse_hold_until && NowMs() >= in->pulse_hold_until) in->pulse_hold_until = 0;
        {
            const ffr::EncounterSensor& e = in->sensor;
            const int lv = !show_world && in->have_live && e.level >= 0 && !in->pulse_hold_until ? std::min(e.level, 2) : -1;
            static const char* kGate[3] = {"ffr.map.pulse_g", "ffr.map.pulse_y", "ffr.map.pulse_r"};
            for (int i = 0; i < 3; ++i) host->publish_i64(host->userdata, kGate[i], lv == i);
            if (lv >= 0) {
                auto byte = [](float v) { return std::clamp(int(std::lround(v * 255)), 0, 255); };
                char key[64];
                std::snprintf(key, sizeof key, "%spulse:%02x%02x%02x", kKeys, byte(e.r), byte(e.g), byte(e.b));
                const std::string b = std::string("ffr.map.pulse_") + "gyr"[lv] + "0";
                host->publish_f64(host->userdata, (b + ".x").c_str(), f.X(in->live.px));
                host->publish_f64(host->userdata, (b + ".y").c_str(), f.Y(in->live.py));
                host->publish_text(host->userdata, (b + ".src").c_str(), key);
            }
        }
        if (f.mode == 1) host->publish_text(host->userdata, "ffr.map.base", f.base.c_str());
        // The window the map shows: around the player at the map's own zoom (+/-, Home), centred on them. The host holds a
        // dragged or pinched view where it was left; Home sends it back here.
        const int kind = f.mode == 2 ? 1 : 0;
        const double z = in->zoom[kind], aspect = double(ffr::kMapW) / ffr::kMapH;
        double hw;  // half the window's width
        if (f.mode == 2) {
            hw = 13000 * f.k / z;  // about as close as the game's own map opens at zoom 1
        } else {  // a town: as wide as the whole picture fitted into the widget at zoom 1, closer in above it
            const double tw = f.v[2] - f.v[0], th = f.v[3] - f.v[1];
            hw = (tw / th > aspect ? tw : th * aspect) / 2 / z;
        }
        const double hh = hw / aspect;
        // centred on the player, always, even at the picture's edge (the map moves under the marker)
        double cx = (f.v[0] + f.v[2]) / 2, cy = (f.v[1] + f.v[3]) / 2;
        if (show_world) {
            cx = here ? f.X(here->x) : f.n / 2, cy = here ? f.Y(here->y) : f.n / 2;
        } else if (in->have_live) {
            cx = f.X(in->live.px), cy = f.Y(in->live.py);
        }
        if (in->focus_kind == kind) {  // a search result, until Home: in the middle of the map, or of its strip left of the open list
            cx = in->focus_x, cy = in->focus_y;
            if (in->focus_side && in->inside_open) cx += (ffr::kMapW / 2.0 - (kInsideX - ffr::kMapX) / 2.0) * (2 * hw / ffr::kMapW);
            if (in->pin_settle) in->pin_cx = cx, in->pin_cy = cy;  // (the cursor's: where the view goes)
        }
        const double v[4] = {cx - hw, cy - hh, cx + hw, cy + hh};
        static const char* kView[4] = {"ffr.map.vx0", "ffr.map.vy0", "ffr.map.vx1", "ffr.map.vy1"};
        if (f.mode == 1 || in->have_live || show_world)
            for (int i = 0; i < 4; ++i) host->publish_f64(host->userdata, kView[i], v[i]);
        // Has the player moved the view (the host's own test, view_custom)? Then +/- zoom that view, not the following one.
        bool look = false;
        {
            const std::string w = kMapWidget[kind];
            const double vz = host->get_f64 ? host->get_f64(host->userdata, ("@view_zoom:" + w).c_str(), 1.0) : 1.0;
            const double vpx = host->get_f64 ? host->get_f64(host->userdata, ("@view_pan_x:" + w).c_str(), 0.0) : 0.0;
            const double vpy = host->get_f64 ? host->get_f64(host->userdata, ("@view_pan_y:" + w).c_str(), 0.0) : 0.0;
            look = std::fabs(vz - 1.0) > 0.001 || std::fabs(vpx) > 0.5 || std::fabs(vpy) > 0.5;
            host->publish_i64(host->userdata, kind ? "ffr.map.world_follow" : "ffr.map.town_follow", !look);
            host->publish_i64(host->userdata, kind ? "ffr.map.world_look" : "ffr.map.town_look", look);
        }
        // An arrow at the edge of the map for each objective out of view, in its colour, pointing the way. The view as the host
        // last drew it (one tick behind): its centre and px per map unit.
        std::vector<MapFrame::Pin> arrows;
        const std::string a = kMapArea[kind];
        const double mcx = host->get_f64 ? host->get_f64(host->userdata, ("@map_view_cx:" + a).c_str(), NAN) : NAN;
        const double mcy = host->get_f64 ? host->get_f64(host->userdata, ("@map_view_cy:" + a).c_str(), NAN) : NAN;
        const double ppw = host->get_f64 ? host->get_f64(host->userdata, ("@map_view_ppw:" + a).c_str(), NAN) : NAN;
        if (std::isfinite(mcx) && std::isfinite(mcy) && std::isfinite(ppw) && ppw > 0) {
            const double halfw = ffr::kMapW / 2.0, halfh = ffr::kMapH / 2.0;
            for (auto& g : f.goal) {
                if (g.cls == 3) continue;  // (a quest giver: the game marks it on its minimap only, so no arrow)
                const double dx = (g.x - mcx) * ppw, dy = (mcy - g.y) * ppw;  // px from the centre on screen (the map's y is up)
                if (std::fabs(dx) < halfw - 12 && std::fabs(dy) < halfh - 12) continue;  // in view: its own marker shows it
                // on the edge, inset by the arrow's size (and on the right, clear of the zoom buttons)
                const double ex = dx > 0 ? halfw - 52 - 104 : halfw - 52, ey = halfh - 52;
                const double t = std::min(ex / std::max(std::fabs(dx), 1e-6), ey / std::max(std::fabs(dy), 1e-6));
                const double deg = std::atan2(dy, dx) * 180 / M_PI;  // 0 = right, clockwise on screen
                const int bucket = (int(std::lround(deg / 15)) % 24 + 24) % 24;
                arrows.push_back({mcx + dx * t / ppw, mcy - dy * t / ppw,
                                  std::string(kKeys) + "arrow:" + (g.main && g.cls ? "b" : g.main ? "m" : g.cls == 2 ? "p" : "s") + ":" + std::to_string(bucket), 0, g.main});
            }
            // the gold ones drawn last, over the others
            std::stable_sort(arrows.begin(), arrows.end(), [](const MapFrame::Pin& p, const MapFrame::Pin& q) { return p.main < q.main; });
        }
        auto pins = [&](const std::vector<MapFrame::Pin>& v, std::vector<std::array<std::string, 3>>& keys, const char* stem, int max, int first = 0) {
            if (keys.empty())
                for (int i = first; i < first + max; ++i) {
                    const std::string b = std::string("ffr.map.") + stem + std::to_string(i);
                    keys.push_back({b + ".x", b + ".y", b + ".src"});
                }
            for (size_t i = 0; i < v.size() && i < keys.size(); ++i) {
                host->publish_f64(host->userdata, keys[i][0].c_str(), v[i].x);
                host->publish_f64(host->userdata, keys[i][1].c_str(), v[i].y);
                host->publish_text(host->userdata, keys[i][2].c_str(), v[i].src.c_str());
            }
        };
        // the markers but those a switch hides (nothing published: the host keeps none between samples). Quests: the objectives and
        // the edge arrows; Interactive: the rest
        const bool quests = !in->view.hide_quests, markers = !in->view.hide_interactive;
        if (!show_world && markers) pins(f.dots, in->dot_keys, "dot", kMaxDots);  // (a town's own icons are in its coordinates)
        if (!show_world && markers) pins(f.icons, in->icon_keys, "icon", kMaxIcons);
        // the objectives: the town's own, or, in the world view from it, the world's (each frame holds its own)
        std::vector<MapFrame::Pin> goals(f.goal.rbegin(), f.goal.rend());  // the gold ones (first) drawn last
        if (quests) pins(goals, in->goal_keys, "goal", kMaxGoals), pins(arrows, in->arrow_keys, "arrow", kMaxGoals);
        if (f.mode == 2 && markers) pins(f.dwellings, in->dwelling_keys, "esp", kMaxDwellings);  // (drawn under the places' pins)
        if (f.mode == 2 && markers) {  // the places: where the player is (gold), where they can travel (bright), the others (dim)
            std::vector<MapFrame::Pin> marks = f.marks;
            for (size_t i = 0; i < marks.size(); ++i) {
                const int id = f.mark_ids[i];
                const ffr::Landmark* l = nullptr;
                for (auto& x : ms.landmarks) if (x.map_id == id) l = &x;
                // (u: a place the game does not show yet, shown as a spoiler)
                const char st = l && here && l->map_id == here->map_id ? 'h' : l && l->CanTravel() ? 't' : l && !l->known ? 'u' : 'd';
                // the game's icon (DA_MapIconBinding): by map id first (the colosseum, 2016; the castles and the five towns
                // with their own tags all use the town's picture), then by map type (1 cave, 4 shrine, else town)
                const bool colosseum = l && std::find(l->ids.begin(), l->ids.end(), 2016) != l->ids.end();
                const bool cave = l && (l->type == 1 || std::strcmp(PlaceKind(*l, PlaceName(in, *l)), "Cave") == 0);
                const char ic = colosseum ? 'o' : cave ? 'c' : l && l->type == 4 ? 's' : 't';
                // (never drawn as selected: the cursor's ring marks it. A picture of its own would leave the pin blank while it loads,
                // each time the cursor moves onto a place)
                marks[i].src = std::string(kKeys) + "lm:" + st + "0" + ic;
                // what it holds that the map shows: a bubble, how many are left (collected or not unknown), a check once all are
                if (i < f.mark_inside.size() && !f.mark_inside[i].empty()) {
                    const auto& inside = f.mark_inside[i];
                    const auto left = std::count_if(inside.begin(), inside.end(), [](const MapFrame::Inside& x) { return x.got != 1; });
                    marks[i].src += ":" + (left ? std::to_string(left) : std::string("c"));
                }
            }
            // each place's name in a tag under its pin, coloured like the pin (an unnamed place gets none): those in view or near it.
            // Of the spoilers' only the kMaxSpoilNames nearest the view's centre, one shown already kept over one a little nearer (the
            // host holds 64 MiB of pictures: past that it drops some in use, and the map flickers)
            std::vector<MapFrame::Pin> names = f.marks, small = f.marks;
            std::vector<std::pair<double, size_t>> spoil_names;  // (distance from the view's centre, mark)
            const bool view_known = std::isfinite(mcx) && std::isfinite(mcy) && std::isfinite(ppw) && ppw > 0;
            std::vector<std::string> tag(names.size());
            for (size_t i = 0; i < names.size(); ++i) {
                names[i].src.clear(), small[i].src.clear();
                const ffr::Landmark* l = nullptr;
                for (auto& x : ms.landmarks) if (x.map_id == f.mark_ids[i]) l = &x;
                const char st = marks[i].src[std::strlen(kKeys) + 3];
                const bool ghost = i < f.mark_ghost.size() && f.mark_ghost[i];  // (a place not found, shown for what it holds: no name)
                const std::string nm = l && !ghost ? PlaceName(in, *l) : std::string();
                if (nm.empty()) continue;
                const double dx = (names[i].x - mcx) * ppw, dy = (names[i].y - mcy) * ppw;
                if (view_known && (std::fabs(dx) > ffr::kMapW / 2.0 + 300 || std::fabs(dy) > ffr::kMapH / 2.0 + 200)) continue;
                tag[i] = std::string(1, st) + ":" + nm;
                if (st != 'u') continue;
                const double d = std::hypot(dx, dy) * (in->spoil_tags.count(f.mark_ids[i]) ? 0.8 : 1.0);
                if (view_known) spoil_names.push_back({d, i});
                else tag[i].clear();
            }
            std::sort(spoil_names.begin(), spoil_names.end());
            in->spoil_tags.clear();
            for (size_t j = 0; j < spoil_names.size(); ++j) {
                const size_t i = spoil_names[j].second;
                if (j < size_t(kMaxSpoilNames)) in->spoil_tags.insert(f.mark_ids[i]);
                else tag[i].clear();
            }
            for (size_t i = 0; i < names.size(); ++i)
                if (!tag[i].empty())  // (tag: <state>:<name>)
                    (tag[i].size() - 2 <= kTagShort ? small[i] : names[i]).src = std::string(kKeys) + (tag[i].size() - 2 <= kTagShort ? "lms:" : "lmn:") + tag[i];
            pins(names, in->name_keys, "lmn", kMaxMarks);
            pins(small, in->name_small_keys, "tag", kMaxMarks);
            pins(marks, in->mark_keys, "lm", kMaxMarks);
        }
        // Visible pickups follow the places in the same group. Collected pins use the grey icon.
        if (markers && !f.loot.empty()) {
            pins({}, in->loot_keys, "lm", kMaxLoot, kMaxMarks);  // (the slots' keys; each pickup keeps its own slot, a tap names it)
            for (size_t i = 0; i < f.loot.size() && i < in->loot_keys.size(); ++i) {
                const MapFrame::Loot& l = f.loot[i];
                if (!LootShown(in->reveal, in->state.collected, l)) continue;  // (nothing published: no pin)
                const bool got = LootCollected(in->state.collected, l);
                char key[48];
                std::snprintf(key, sizeof key, "pickup:%c%d:%d", LootStyleOf(l.item->kind).key, int(f.mode != 2 && l.item == in->loot) + 2 * int(got), int(l.item->icon));
                host->publish_f64(host->userdata, in->loot_keys[i][0].c_str(), l.x);
                host->publish_f64(host->userdata, in->loot_keys[i][1].c_str(), l.y);
                host->publish_text(host->userdata, in->loot_keys[i][2].c_str(), (std::string(kKeys) + key).c_str());
            }
        }
        // The land in tiles (see kTilePx): the wanted set, over the last complete one until every tile of it has been wanted and made
        // for kTileSettle ticks on end (the host drops a picture not asked for, so one made long ago may have to load again)
        if (f.mode == 2 && std::isfinite(mcx) && std::isfinite(mcy) && std::isfinite(ppw) && ppw > 0) {
            if (f.isl_sig != in->tiles.sig) {
                std::lock_guard<std::mutex> tk(in->tiles.mu);
                in->tiles.sig = f.isl_sig, in->tiles.isl = f.isl_boxes, ++in->tiles.gen, in->tiles.made.clear(), in->tiles.misses.clear();
                in->tiles_prev.clear(), in->tile_ticks.clear();
            }
            const double at = std::log2(ppw * kWorldN / kTilePx) - kTileBias;
            if (in->tile_lv < 0 || std::fabs(at - in->tile_lv) > 0.5 + kTileStick) in->tile_lv = int(std::lround(std::clamp(at, 0.0, 30.0)));
            const int lv = in->tile_lv = std::clamp(in->tile_lv, kTileLv0, kTileLv0 + kTileLevels - 1);
            const double size = kWorldN / double(1 << lv);
            const double hw = ffr::kMapW / 2.0 / ppw + size * 0.15, hh = ffr::kMapH / 2.0 / ppw + size * 0.15;
            const int n = 1 << lv;
            const int tx0 = std::max(0, int(std::floor((mcx - hw) / size))), tx1 = std::min(n - 1, int(std::floor((mcx + hw) / size)));
            const int ty0 = std::max(0, int(std::floor((mcy - hh) / size))), ty1 = std::min(n - 1, int(std::floor((mcy + hh) / size)));
            std::vector<MapFrame::Pin> want;
            std::map<std::string, int> ticks;
            bool ready = true;
            {
                std::lock_guard<std::mutex> tk(in->tiles.mu);
                for (int ty = ty0; ty <= ty1; ++ty)
                    for (int tx = tx0; tx <= tx1 && int(want.size()) < kTilesPerLv; ++tx) {
                        const double x0 = tx * size, y0 = ty * size;
                        bool land = false;  // (open sea: no tile, the ocean behind the map shows)
                        for (auto& b : f.isl_boxes)
                            if (b.cx + b.side / 2 > x0 && b.cx - b.side / 2 < x0 + size && b.cy + b.side / 2 > y0 && b.cy - b.side / 2 < y0 + size) { land = true; break; }
                        if (!land) continue;
                        char key[96];
                        std::snprintf(key, sizeof key, "wt:%llu:%d:%d:%d", (unsigned long long)in->tiles.gen, lv, tx, ty);
                        const auto was = in->tile_ticks.find(key);
                        const int held = in->tiles.made.count(key) ? (was == in->tile_ticks.end() ? 0 : was->second) + 1 : 0;
                        ticks[key] = held;
                        if (held < kTileSettle) ready = false;
                        want.push_back({x0 + size / 2, y0 + size / 2, std::string(kKeys) + key, lv});
                    }
            }
            in->tile_ticks = std::move(ticks);
            if (ready) {
                in->tiles_prev.clear();
                for (auto& p : want) in->tiles_prev.push_back({lv, p});
            }
            // the last complete set under the wanted one (its gaps fill as the new tiles come), each level in its own group, what is
            // still in view of it
            std::vector<MapFrame::Pin> per[kTileLevels];
            for (auto& p : want) per[lv - kTileLv0].push_back(p);
            for (auto& [l, p] : in->tiles_prev) {
                auto& v = per[l - kTileLv0];
                const double half = kWorldN / double(1 << l) / 2;
                if (std::fabs(p.x - mcx) > half + ffr::kMapW / 2.0 / ppw || std::fabs(p.y - mcy) > half + ffr::kMapH / 2.0 / ppw) continue;
                if (int(v.size()) < kTilesPerLv && std::none_of(v.begin(), v.end(), [&](const MapFrame::Pin& q) { return q.src == p.src; })) v.push_back(p);
            }
            for (int l = 0; l < kTileLevels; ++l) pins(per[l], in->tile_keys[l], ("wt" + std::to_string(l + kTileLv0) + "_").c_str(), kTilesPerLv);
        }
        if (f.mode == 2 && markers)
            for (int c = 0; c < kAreaClasses; ++c) {
                std::vector<MapFrame::Pin> v;
                for (auto& p : f.areas)
                    if (p.cls == c) v.push_back(p);
                pins(v, in->area_keys[c], ("area" + std::to_string(c) + "_").c_str(), kAreasPerClass);
            }
        // The cursor (the world map, while the player looks around): free in the middle of the map (a still picture over the
        // widget's centre, so it never lags the drag), or snapped onto the nearest place, gliding there over a moment, with that
        // place's card open (its Fast Travel). The view is the host's last drawn one.
        {
            const bool view_ok = f.mode == 2 && std::isfinite(mcx) && std::isfinite(mcy) && std::isfinite(ppw) && ppw > 0;
            // what the cursor snaps onto: the places (their map ids), and the pickups shown (kLootSnap + their index)
            struct Target { int id; double x, y; };
            std::vector<Target> targets;
            for (size_t i = 0; i < f.marks.size() && i < f.mark_ids.size(); ++i) targets.push_back({f.mark_ids[i], f.marks[i].x, f.marks[i].y});
            if (markers)
                for (size_t i = 0; i < f.loot.size() && int(i) < kMaxLoot; ++i)
                    if (LootShown(in->reveal, in->state.collected, f.loot[i]))
                        targets.push_back({kLootSnap + int(i), f.loot[i].x, f.loot[i].y});
            auto target = [&](int id) -> const Target* {
                for (auto& t : targets) if (t.id == id) return &t;
                return nullptr;
            };
            auto loot_of = [&](int id) { return id >= kLootSnap && size_t(id - kLootSnap) < f.loot.size() ? f.loot[size_t(id - kLootSnap)].item : nullptr; };
            // (a search result's: from where the view eases to, once it gets there; it waits for that a moment, the world's view
            // perhaps not drawn yet)
            const bool settling = in->pin_settle && NowMs() < in->pin_settle;
            if (in->pin >= 0 && view_ok) {  // a tapped place (or pickup) holds the cursor until the player moves the view again
                if (!std::isfinite(in->pin_cx)) {
                    in->pin_cx = mcx, in->pin_cy = mcy;
                } else if (std::hypot((mcx - in->pin_cx) * ppw, (mcy - in->pin_cy) * ppw) > 12) {
                    if (!settling) in->pin = -1, in->pin_settle = 0;
                } else {
                    in->pin_settle = 0;  // (there)
                }
            }
            if (in->pin >= 0 && (view_ok ? !target(in->pin) : !settling)) in->pin = -1;
            const bool cur = view_ok && (look || in->pin >= 0);
            const uint64_t now = NowMs();
            int snap = -1;
            if (cur && in->pin >= 0) {
                snap = in->pin;
            } else if (cur) {
                double best = kSnapPx, keep = 1e18;
                for (auto& t : targets) {
                    const double d = std::hypot((t.x - mcx) * ppw, (t.y - mcy) * ppw);
                    if (d < best) best = d, snap = t.id;
                    if (t.id == in->snap) keep = d;
                }
                if (snap < 0 && in->snap >= 0 && keep < kSnapPx * 1.5) snap = in->snap;  // (it lets go a little further out)
            }
            if (in->travel.Busy()) snap = cur ? in->snap : -1;  // (a travel under way keeps its card)
            if (snap != in->snap) {
                if (in->snap >= 0 && in->snap_card && in->card == in->snap && !in->travel.Busy()) in->card = -1, in->travel_refused = 0;
                if (in->snap >= kLootSnap && in->snap_card && in->loot && in->loot == in->snap_loot) in->loot = nullptr;
                in->snap_card = false, in->snap_loot = nullptr;
                if (const Target* t = snap >= 0 ? target(snap) : nullptr) {
                    // glide from where the cursor is (the place it was on, else the middle of the map)
                    const double fx = in->snap >= 0 && std::isfinite(in->cur_x) ? in->cur_x : mcx, fy = in->snap >= 0 && std::isfinite(in->cur_y) ? in->cur_y : mcy;
                    in->snap_dx = (fx - t->x) * ppw, in->snap_dy = (fy - t->y) * ppw;
                    in->snap_t = now;
                    if (const ffr::Collectible* item = loot_of(snap)) {  // a pickup: its card
                        if (in->loot != item) Play(in, kSndTrackOn);
                        in->loot = in->snap_loot = item, in->card = -1, in->snap_card = snap != in->pin;
                    } else {
                        if (in->card != snap) Play(in, kSndTrackOn);  // the game's world-map sound for a place under its cursor
                        in->card = snap, in->snap_card = snap != in->pin, in->travel_refused = 0;  // (a tapped place's card is the player's)
                        in->loot = nullptr;  // (a place's card in place of a pickup's)
                    }
                }
                in->snap = snap;
                ++in->map_serial;
            }
            host->publish_i64(host->userdata, "ffr.map.cur_free", cur && snap < 0);
            if (cur && snap >= 0) {
                if (const Target* p = target(snap)) {
                    const double t = std::min(1.0, double(now - in->snap_t) / 140.0), left = (1 - t) * (1 - t) * (1 - t);
                    std::vector<MapFrame::Pin> v{{p->x + in->snap_dx * left / ppw, p->y + in->snap_dy * left / ppw, std::string(kKeys) + "cur:1"}};
                    in->cur_x = v[0].x, in->cur_y = v[0].y;
                    pins(v, in->cur_keys, "cur", 1);
                }
            }
        }
    }
    // The scope switch (World > this place) in a town or dungeon with a world map to show, Back while the world shows, and the
    // card of the place tapped on the world map (its fast travel and how it goes)
    {
        // (none of these while the search panel lies over them: a finger on its keys must not find them beneath)
        const bool scope = on_map && in->frame.mode == 1 && in->wframe.mode == 2 && !in->search_open;
        const std::string place = ms.name.empty() ? "Here" : ms.name;
        host->publish_i64(host->userdata, "ffr.map.scope", scope);
        host->publish_i64(host->userdata, "ffr.map.back", scope && show_world);
        if (scope) {
            host->publish_text(host->userdata, "ffr.map.scope_src", (std::string(kKeys) + "scope:" + (show_world ? "1:" : "0:") + place).c_str());
            host->publish_text(host->userdata, "ffr.map.back_src", (std::string(kKeys) + "back:" + place).c_str());
        }
        // a pickup tapped on the map (either map): its card in place of a place's, while its pin shows
        const MapFrame::Loot* sel = nullptr;
        if (in->loot && on_map && !in->view.hide_interactive)
            for (auto& l : f.loot)
                if (l.item == in->loot && LootShown(in->reveal, in->state.collected, l)) sel = &l;
        if (in->loot && !sel) in->loot = nullptr, ++in->map_serial;
        const ffr::Landmark* cl = nullptr;
        // (a place while its pin shows: a spoiler's, or one not found that holds what the map shows)
        const auto shown_at = std::find(f.mark_ids.begin(), f.mark_ids.end(), in->card);
        const size_t ci = size_t(shown_at - f.mark_ids.begin());
        if (!sel && shown_at != f.mark_ids.end())
            for (auto& x : ms.landmarks) if (x.map_id == in->card) cl = &x;
        const bool ghost = cl && ci < f.mark_ghost.size() && f.mark_ghost[ci];
        const bool card = on_map && f.mode == 2 && cl && !in->search_open;
        const uint64_t now = NowMs();
        if (card && !in->travel.Busy() && now - in->ui_ms > 150) {  // is the player free in the field? (the button follows it)
            in->ui_ms = now;
            const bool was = in->ui.Free();
            in->reader.ReadUi(host, in->ui);
            if (was != in->ui.Free()) ++in->map_serial;
        }
        char st = 0;
        if (card) {
            const Travel& t = in->travel;
            if (t.Busy() && t.target == cl->map_id)
                st = t.refused ? 'R' : t.phase >= Travel::kCloseList ? 'C' : 'O';
            else if (in->travel_failed > now && in->ui.Free()) st = 'F';
            else if (in->travel_refused) st = 'R';
            else if (here && here->map_id == cl->map_id) st = 'H';
            else if (!cl->known) st = 'U';
            else if (!cl->visited) st = 'V';
            else if (ms.map_type == 1) st = 'D';
            else if (!in->ui.Free()) st = 'B';
            else st = 'T';
        }
        host->publish_i64(host->userdata, "ffr.map.card", card || (sel && !in->search_open));
        host->publish_i64(host->userdata, "ffr.map.card_go", card && (st == 'T' || st == 'F') && !in->travel.Busy());
        host->publish_i64(host->userdata, "ffr.map.card_cancel", card && st == 'O');
        // what it holds that the map shows, in a row over the card: each kind's icon and how many (collected of how many, where the
        // save says; a Vision Crystal by its name)
        std::string inside;
        if (card && ci < f.mark_inside.size())
            for (const LootStyle& sty : kLootStyles) {
                int n = 0, got = 0;
                bool unsure = false;
                const ffr::Collectible* one = nullptr;
                for (const MapFrame::Inside& x : f.mark_inside[ci])
                    if (&LootStyleOf(x.fc->item.kind) == &sty) ++n, got += x.got == 1, unsure |= x.got < 0, one = &x.fc->item;
                if (!n) continue;
                if (!inside.empty()) inside += ",";
                inside += std::string(1, sty.key) + (unsure ? std::string("?") : std::to_string(got)) + "/" + std::to_string(n);
                const std::string who = sty.key == 'V' && n == 1 && one ? LootName(in, *one) : std::string();
                if (!who.empty()) inside += "=" + who;
            }
        // the Inside list: its rows, each section's heading first where the place has more than one; open until its card goes
        std::vector<std::string> rows;
        std::vector<const ffr::FloorCollectible*> row_fc;  // (each row's pickup, nullptr a heading)
        std::vector<const MapFrame::Inside*> order;
        std::vector<const char*> areas;                    // (the place's captures, in order: Area 1, 2, ..)
        std::vector<MapFrame::Inside> items;
        int have = 0, sure = 0;
        if (!inside.empty()) {
            items = f.mark_inside[ci];
            auto kind_order = [](const MapFrame::Inside& x) { return int(&LootStyleOf(x.fc->item.kind) - kLootStyles); };
            std::stable_sort(items.begin(), items.end(), [&](const MapFrame::Inside& a, const MapFrame::Inside& b) {
                const bool ua = !*a.fc->capture, ub = !*b.fc->capture;  // (no spot on the maps: last)
                const int c = ua != ub ? (ua ? 1 : -1) : std::strcmp(a.fc->capture, b.fc->capture);
                return c != 0 ? c < 0 : kind_order(a) < kind_order(b);
            });
            // (headings: each area where there are more than one, and what has no spot where there is anything else)
            const auto spotless = std::count_if(items.begin(), items.end(), [](const MapFrame::Inside& x) { return !*x.fc->capture; });
            const bool sections = std::any_of(items.begin(), items.end(), [&](const MapFrame::Inside& x) {
                return *x.fc->capture && std::strcmp(x.fc->capture, items[0].fc->capture) != 0;
            });
            const bool unmapped_head = spotless > 0 && size_t(spotless) < items.size();
            const char* last = nullptr;
            int area = 0;  // (each of the place's captures in turn: Area 1, 2, ..)
            auto row = [&](const MapFrame::Inside& x) {
                return std::string(kKeys) + "inr:" + std::to_string(x.fc - ffr::kFloorCollectibles) + ":" + std::to_string(x.got) + (x.fc == in->inside_pick ? ":s" : "");
            };
            // (a search result: on top, under its own heading, as the list opens at its top; lit in its place too)
            for (const MapFrame::Inside& x : items)
                if (x.fc == in->inside_pick) rows.push_back(std::string(kKeys) + "inf:"), row_fc.push_back(nullptr), rows.push_back(row(x)), row_fc.push_back(x.fc);
            for (const MapFrame::Inside& x : items) {
                const bool first = !last || std::strcmp(last, x.fc->capture) != 0, spot = *x.fc->capture;
                if (first && spot) areas.push_back(x.fc->capture);
                if (int(rows.size()) < kInsideMaxRows - 1) {
                    if (first && spot && sections)
                        rows.push_back(std::string(kKeys) + "inh:Area " + std::to_string(++area)), row_fc.push_back(nullptr);
                    if (first && !spot && unmapped_head) rows.push_back(std::string(kKeys) + "inh:Unmapped"), row_fc.push_back(nullptr);
                    rows.push_back(row(x)), row_fc.push_back(x.fc);
                }
                last = x.fc->capture;
                order.push_back(&x);
                have += x.got == 1, sure += x.got >= 0;
            }
        }
        if (in->card != in->inside_for) in->inside_for = in->card, in->inside_open = false, in->inside_pick = nullptr;
        if (rows.empty()) in->inside_open = false;
        const bool list = in->inside_open;
        in->inside_rows = list ? row_fc : std::vector<const ffr::FloorCollectible*>();
        in->inside_order.clear();
        for (const MapFrame::Inside* x : order) in->inside_order.push_back(x->fc);
        if (!list || std::find(in->inside_order.begin(), in->inside_order.end(), in->preview) == in->inside_order.end()) in->preview = nullptr;
        const bool view = in->preview != nullptr;  // (a floor's preview in the list's place)
        const bool fits = !view && int(rows.size()) * kInsideRowH <= kInsideListH;
        host->publish_i64(host->userdata, "ffr.map.card_inside", !inside.empty());
        if (!inside.empty()) host->publish_text(host->userdata, "ffr.map.inside_src", (std::string(kKeys) + "inside:" + (list ? "1:" : "0:") + inside).c_str());
        // a list that fits: drawn in the panel, as tall as it needs (ffr.map.in_fit<rows> holds the map's drags over it alone); one that
        // scrolls: the host's rows in the full panel
        host->publish_i64(host->userdata, "ffr.map.in_open", list);
        for (int r = 1; r <= kInsideFitRows; ++r)
            host->publish_i64(host->userdata, ("ffr.map.in_fit" + std::to_string(r)).c_str(), list && fits && int(rows.size()) == r);
        host->publish_i64(host->userdata, "ffr.map.in_more", list && !fits && !view);
        host->publish_i64(host->userdata, "ffr.map.in.n", list && !fits && !view ? int(rows.size()) : 0);
        host->publish_i64(host->userdata, "ffr.map.in_view", list && view);
        host->publish_i64(host->userdata, "ffr.map.in_reset", in->inside_reset);
        if (list) {
            const std::string name = ghost ? std::string("Unknown place") : PlaceName(in, *cl);
            std::string drawn = "-";
            if (fits) {
                drawn.clear();
                for (const std::string& r : rows) {  // (module:ffr:inh:Area N, inf:, inr:<index>:<state>[:s]: as the panel's tokens)
                    const std::string t = r.substr(std::strlen(kKeys));
                    if (!drawn.empty()) drawn += "|";
                    if (t.rfind("inh:", 0) == 0) {
                        const std::string label = t.substr(4);
                        drawn += "h" + (label.rfind("Area ", 0) == 0 ? label.substr(5) : label);
                    } else if (t.rfind("inf:", 0) == 0) {
                        drawn += "f";
                    } else {
                        const size_t a = t.find(':', 4), b = t.find(':', a + 1);
                        drawn += "r" + t.substr(4, a - 4) + "." + t.substr(a + 1, b == std::string::npos ? b : b - a - 1) + (b == std::string::npos ? "" : "*");
                    }
                }
            }
            if (view) {
                // inv:<pickup>:<state>:<area>:<areas>:<its place in the list>:<of>:<the floor's pickups the map shows: index.state | ..>:<place>
                const ffr::FloorCollectible* pv = in->preview;
                const MapFrame::Inside* sel = nullptr;
                std::string there;
                for (const MapFrame::Inside& x : items)
                    if (std::strcmp(x.fc->capture, pv->capture) == 0) {
                        if (x.fc == pv) sel = &x;
                        there += (there.empty() ? "" : "|") + std::to_string(x.fc - ffr::kFloorCollectibles) + "." + std::to_string(x.got);
                    }
                const auto at = std::find(in->inside_order.begin(), in->inside_order.end(), pv) - in->inside_order.begin();
                const auto area_at = !*pv->capture ? -1  // (no spot: no area)
                                   : std::find_if(areas.begin(), areas.end(), [&](const char* c) { return std::strcmp(c, pv->capture) == 0; }) - areas.begin();
                char head[96];
                std::snprintf(head, sizeof head, "inv:%d:%d:%d:%d:%d:%d:", int(pv - ffr::kFloorCollectibles), sel ? sel->got : -1, int(area_at) + 1,
                              int(areas.size()), int(at) + 1, int(in->inside_order.size()));
                drawn = head + there + ":" + name;
                host->publish_text(host->userdata, "ffr.map.in_src", (std::string(kKeys) + drawn).c_str());
            } else {
                host->publish_text(host->userdata, "ffr.map.in_src", (std::string(kKeys) + "inp:" + std::to_string(have) + ":" + std::to_string(sure) + ":" +
                                                                      std::to_string(f.mark_inside[ci].size()) + ":" + drawn + ":" + name).c_str());
            }
            if (!fits && !view)
                for (size_t i = 0; i < rows.size(); ++i) host->publish_text(host->userdata, ("ffr.map.in.row" + std::to_string(i)).c_str(), rows[i].c_str());
        }
        if (card) {
            const char* kind = ghost ? "Place" : PlaceKind(*cl, PlaceName(in, *cl));
            const char why = in->travel.Busy() ? in->travel.refused : in->travel_refused;
            // the game's danger level for it: once visited, or as a spoiler
            const int danger = !ghost && cl->danger > 0 && (cl->visited || (in->reveal & kRevealPlaces)) ? cl->danger : -1;  // (a town's is 0: none)
            const std::string name = ghost ? std::string("Unknown place") : PlaceName(in, *cl);
            host->publish_text(host->userdata, "ffr.map.card_src", (std::string(kKeys) + "card:" + st + (st == 'R' ? std::string(1, why ? why : '?') : "") + ":" + kind + ":" + std::to_string(danger) + ":" + name).c_str());
        } else if (sel) {
            // collected or not: known for the world's pickups, and for a town's or dungeon's as FloorGot says
            const ffr::Collectible& it = *sel->item;
            const bool known = !sel->floor || FloorGot(in->state.collected, *sel->floor) >= 0;
            const char got = !known ? '?' : LootCollected(in->state.collected, *sel) ? 'C' : 'N';
            char head[64];
            std::snprintf(head, sizeof head, "loot:%c%c:%d:%d:%d:", LootStyleOf(it.kind).key, got, int(it.icon), int(it.radar_level), int(it.amount));
            host->publish_text(host->userdata, "ffr.map.card_src", (std::string(kKeys) + head + LootName(in, it)).c_str());
        }
    }
    host->publish_i64(host->userdata, "ffr.map.toggles", on_map);
    {  // the Spoilers switch (lit while any is on) and its panel
        host->publish_i64(host->userdata, "ffr.map.spoil", on_map);
        host->publish_i64(host->userdata, "ffr.map.spoil_open", on_map && in->spoil_open);
        if (on_map) host->publish_text(host->userdata, "ffr.map.spoil_src", (std::string(kKeys) + "tog:s:" + (in->reveal ? "1" : "0")).c_str());
        if (on_map && in->spoil_open) host->publish_text(host->userdata, "ffr.map.spoil_panel_src", (std::string(kKeys) + "spoil:" + std::to_string(in->reveal)).c_str());
    }
    {  // the Search button left of Spoilers (lit while a result holds the view), and its panel in its place while open
        host->publish_i64(host->userdata, "ffr.map.search", on_map && !in->search_open);
        host->publish_i64(host->userdata, "ffr.map.search_open", on_map && in->search_open);
        if (on_map) host->publish_text(host->userdata, "ffr.map.search_btn_src", (std::string(kKeys) + "tog:f:" + (in->focus_kind >= 0 ? "1" : "0")).c_str());
        if (on_map && in->search_open) host->publish_text(host->userdata, "ffr.map.search_src", (std::string(kKeys) + "search:" + std::to_string(in->search_serial)).c_str());
        // the key under the finger, large over it (else the one typed a moment ago)
        int row = -1, column = 0;
        if (on_map && in->search_open) {
            const Instance::Touch& t = in->touch;
            if (t.pad == 0 && t.y0 - kTouchPads[0].y >= ffr::kSearchKeyY - 4) {
                const ffr::SearchTap at = ffr::SearchAt(t.x - kTouchPads[0].x, t.y - kTouchPads[0].y);
                if (at.kind == ffr::SearchTap::kKey) row = at.row, column = at.column;
            } else if (NowMs() < in->pop_until) {
                row = in->pop_row, column = in->pop_column;
            }
        }
        host->publish_i64(host->userdata, "ffr.map.skey", row >= 0);
        if (row >= 0) {
            const ffr::SearchRect at = ffr::SearchKeyPop(row, column);
            host->publish_i64(host->userdata, "ffr.map.skey_x", at.x);
            host->publish_i64(host->userdata, "ffr.map.skey_y", at.y);
            host->publish_text(host->userdata, "ffr.map.skey_src", (std::string(kKeys) + "skey:" + ffr::SearchKeys(row, in->search_digits)[size_t(column)]).c_str());
        }
    }
    if (on_map) host->publish_text(host->userdata, "ffr.map.hide_quests_src", (std::string(kKeys) + "tog:q:" + (in->view.hide_quests ? "0" : "1")).c_str());
    if (on_map) host->publish_text(host->userdata, "ffr.map.hide_interactive_src", (std::string(kKeys) + "tog:i:" + (in->view.hide_interactive ? "0" : "1")).c_str());
    {  // the drawers: the monsters met on the map shown and their loot, each handle only with something in it; their rows a
        // picture each (named by its monster or item) in the host's scroll region. A list that fits: the whole panel holds the map's
        // drags; one that scrolls: its header alone (the region takes the drags over the rows)
        const int shown = ShownMap(in);
        const auto met = on_map ? ffr::DrawerMonsters(in->state, shown) : std::vector<const ffr::BestiaryEntry*>();
        const auto drops = on_map ? ffr::DrawerLoot(in->state, shown) : std::vector<ffr::LootRow>();
        if (shown != in->drawer_map) in->drawer_map = shown, ++in->drawer_reset;
        const int nm = std::min(int(met.size()), ffr::kDrawerMaxRows), nl = std::min(int(drops.size()), ffr::kDrawerMaxRows);
        const bool monsters = nm > 0, loot = nl > 0;
        const bool dm_open = monsters && in->view.drawer_monsters, dl_open = loot && in->view.drawer_loot;
        const bool dm_fits = nm * ffr::kDrawerRowH <= ffr::kDrawerListH, dl_fits = nl * ffr::kDrawerRowH <= ffr::kDrawerListH;
        host->publish_i64(host->userdata, "ffr.map.dm", monsters && !in->search_open);
        host->publish_i64(host->userdata, "ffr.map.dm_open", dm_open);
        host->publish_i64(host->userdata, "ffr.map.dm_fit", dm_open && dm_fits);
        host->publish_i64(host->userdata, "ffr.map.dm_more", dm_open && !dm_fits);
        host->publish_i64(host->userdata, "ffr.map.dm.n", nm);
        host->publish_i64(host->userdata, "ffr.map.dl", loot && !in->search_open);
        host->publish_i64(host->userdata, "ffr.map.dl_open", dl_open);
        host->publish_i64(host->userdata, "ffr.map.dl_fit", dl_open && dl_fits);
        host->publish_i64(host->userdata, "ffr.map.dl_more", dl_open && !dl_fits);
        host->publish_i64(host->userdata, "ffr.map.dl.n", nl);
        host->publish_i64(host->userdata, "ffr.map.drawer_reset", in->drawer_reset);
        const std::string panel = std::to_string(shown) + ":" + std::to_string(in->serial);  // (a new page: drawn again)

        // one row each
        in->drawer_ids.clear();
        for (int i = 0; i < nm; ++i) {
            const int id = met[size_t(i)]->id;
            in->drawer_ids.push_back(id);
            const std::string key = std::string(kKeys) + "dmr:" + std::to_string(shown) + ":" + std::to_string(id) + ":" + std::to_string(in->serial);
            host->publish_text(host->userdata, ("ffr.map.dm.row" + std::to_string(i)).c_str(), key.c_str());
        }
        for (int i = 0; i < nl; ++i) {
            const std::string key = std::string(kKeys) + "dlr:" + std::to_string(shown) + ":" + std::to_string(drops[size_t(i)].item) + ":" + std::to_string(in->serial);
            host->publish_text(host->userdata, ("ffr.map.dl.row" + std::to_string(i)).c_str(), key.c_str());
        }
        if (monsters) {
            host->publish_text(host->userdata, "ffr.map.dm_src", (std::string(kKeys) + "drw:m:" + panel).c_str());
            host->publish_text(host->userdata, "ffr.map.dmh_src", (std::string(kKeys) + "dh:m:" + (in->view.drawer_monsters ? "1" : "0")).c_str());
        }
        if (loot) {
            host->publish_text(host->userdata, "ffr.map.dl_src", (std::string(kKeys) + "drw:l:" + panel).c_str());
            host->publish_text(host->userdata, "ffr.map.dlh_src", (std::string(kKeys) + "dh:l:" + (in->view.drawer_loot ? "1" : "0")).c_str());
        }
    }
    {  // the Bestiary's list: its rows' keys while it shows (made again with each new page), its size and its jump always
        const auto rows = ffr::DexList(in->state, in->view);
        const int n = std::min(int(rows.size()), ffr::kDexMaxRows);
        if (in->dex_keys_page != in->page_key) {
            in->dex_keys_page = in->page_key;
            in->dex_keys.clear();
            for (int i = 0; i < n; ++i) in->dex_keys.push_back(std::string(kKeys) + ffr::DexRowKey(in->state, in->view, rows[size_t(i)]));
            in->rail_keys.clear();
            for (const ffr::Race& r : ffr::DexRaces(in->state, in->view)) in->rail_keys.push_back(std::string(kKeys) + ffr::RailKey(r, in->view));
        }
        while (in->rail_names.size() < in->rail_keys.size()) in->rail_names.push_back("ffr.dex.rail" + std::to_string(in->rail_names.size()));
        host->publish_i64(host->userdata, "ffr.dex.rails", int64_t(in->rail_keys.size()));
        while (int(in->dex_names.size()) < n) in->dex_names.push_back("ffr.dex.row" + std::to_string(in->dex_names.size()));
        host->publish_i64(host->userdata, "ffr.dex.n", n);
        host->publish_i64(host->userdata, "ffr.dex.h", int64_t(n) * ffr::kDexRowH);
        host->publish_i64(host->userdata, "ffr.dex.reset", in->dex_reset);
        host->publish_i64(host->userdata, "ffr.dex.follow", NowMs() < in->dex_follow_until ? in->dex_follow : -1);
        if (in->view.tab == ffr::kTabBestiary) {
            for (int i = 0; i < n && i < int(in->dex_keys.size()); ++i) host->publish_text(host->userdata, in->dex_names[size_t(i)].c_str(), in->dex_keys[size_t(i)].c_str());
            for (size_t i = 0; i < in->rail_keys.size(); ++i) host->publish_text(host->userdata, in->rail_names[i].c_str(), in->rail_keys[i].c_str());
        }
    }
    {  // the Items tab's open list: its rows' keys while it shows (made again with each new page, with the state their pictures are
        // drawn from), its gate (one region per layout), its size and its reset always
        const bool items = in->view.tab == ffr::kTabItems;
        if (in->item_keys_page != in->page_key) {
            in->item_keys_page = in->page_key;
            in->item_keys = items ? ffr::ItemRowKeys(in->state, in->view) : std::vector<std::string>();
            if (in->item_keys.size() > size_t(ffr::kItemMaxRows)) in->item_keys.resize(size_t(ffr::kItemMaxRows));
            std::lock_guard<std::mutex> lk(in->rows_mu);
            in->rows_state = items ? std::make_shared<const ffr::GameState>(in->state) : nullptr;
        }
        const int n = int(in->item_keys.size()), cat = in->view.item_cat;
        while (int(in->item_names.size()) < n) in->item_names.push_back("ffr.items.row" + std::to_string(in->item_names.size()));
        host->publish_i64(host->userdata, "ffr.items.use", items && cat == 0);
        host->publish_i64(host->userdata, "ffr.items.eq", items && cat == 1);
        host->publish_i64(host->userdata, "ffr.items.list", items && (cat == 2 || cat == 3));
        const bool visions = items && cat == ffr::kVisionsCat && in->state.save_ok;
        host->publish_i64(host->userdata, "ffr.items.vis", visions && !in->view.vis_all);
        host->publish_i64(host->userdata, "ffr.items.visall", visions && in->view.vis_all);
        host->publish_i64(host->userdata, "ffr.items.n", n);
        host->publish_i64(host->userdata, "ffr.items.reset", in->item_reset);
        for (int i = 0; i < n; ++i) host->publish_text(host->userdata, in->item_names[size_t(i)].c_str(), (std::string(kKeys) + in->item_keys[size_t(i)]).c_str());
    }
    host->publish_text(host->userdata, "ffr.page", in->page_key.c_str());
    {  // the quest's detail picture: its strips while it shows the chosen quest (ffr.qtext_id: a new quest scrolls back to the top)
        int sel = -1;
        if (in->view.tab == ffr::kTabQuests) {
            const auto list = ffr::QuestsOf(in->state, in->view.quest_cat);
            if (in->view.quest_sel >= 0 && in->view.quest_sel < int(list.size())) sel = list[size_t(in->view.quest_sel)]->id;
        }
        std::lock_guard<std::mutex> lk(in->qdoc.mu);
        const auto& d = in->qdoc;
        const int n = sel >= 0 && d.quest == sel ? d.h / ffr::kQuestStripH : 0;
        host->publish_i64(host->userdata, "ffr.qtext_n", n);
        host->publish_i64(host->userdata, "ffr.qtext_h", n ? d.text_h : 0);
        host->publish_i64(host->userdata, "ffr.qtext_id", sel);
        for (int i = 0; i < n; ++i)
            host->publish_text(host->userdata, ("ffr.qtext." + std::to_string(i)).c_str(),
                               (std::string(kKeys) + "qtext:" + std::to_string(d.serial) + ":" + std::to_string(i)).c_str());
    }
    {  // the chosen vision's abilities, likewise
        const int which = VisionDocId(in->state, in->view);
        std::lock_guard<std::mutex> lk(in->vdoc.mu);
        const auto& d = in->vdoc;
        const int n = which >= 0 && d.quest == which ? d.h / ffr::kQuestStripH : 0;
        host->publish_i64(host->userdata, "ffr.vtext_n", n);
        host->publish_i64(host->userdata, "ffr.vtext_h", n ? d.text_h : 0);
        host->publish_i64(host->userdata, "ffr.vtext_id", which);
        for (int i = 0; i < n; ++i)
            host->publish_text(host->userdata, ("ffr.vtext." + std::to_string(i)).c_str(),
                               (std::string(kKeys) + "vtext:" + std::to_string(d.serial) + ":" + std::to_string(i)).c_str());
    }
    {  // the Logs window's picture: its strips while it shows, its height, and its foot followed while the window follows the log
        std::shared_ptr<const ffr::DialogLayout> d;
        int serial = 0;
        {
            std::lock_guard<std::mutex> lk(in->ddoc.mu);
            d = in->ddoc.d, serial = in->ddoc.serial;
        }
        const int h = d && in->view.tab == ffr::kTabDialog ? d->h : 0, n = (h + ffr::kDialogStripH - 1) / ffr::kDialogStripH;
        host->publish_i64(host->userdata, "ffr.dlog.h", h);
        host->publish_i64(host->userdata, "ffr.dlog.n", n);
        host->publish_i64(host->userdata, "ffr.dlog.reset", in->dialog_reset);
        host->publish_i64(host->userdata, "ffr.dlog.follow", h && in->view.dialog_first < 0 ? h - 1 : -1);
        while (int(in->dlog_names.size()) < n) in->dlog_names.push_back("ffr.dlog." + std::to_string(in->dlog_names.size()));
        const std::string key = std::string(kKeys) + "dl:" + std::to_string(serial) + ":";
        for (int i = 0; i < n; ++i) host->publish_text(host->userdata, in->dlog_names[size_t(i)].c_str(), (key + std::to_string(i)).c_str());
        const ffr::GameState& gs = in->state;  // Latest's picture, with the lines after the window (the host shows it while scrolled up)
        const int newer = std::max(0, gs.dialog_total - gs.dialog_first - int(gs.dialog.size()));
        host->publish_text(host->userdata, "ffr.dlog.latest_src", (std::string(kKeys) + "latest:" + std::to_string(newer)).c_str());
    }
    const int tab = in->view.tab;
    host->publish_i64(host->userdata, "ffr.tab", tab);
    host->publish_i64(host->userdata, "ffr.in_game", in->state.in_game && in->state.save_ok);
    host->publish_i64(host->userdata, "ffr.map_tab", in->state.in_game && in->state.save_ok && in->view.map_ok && !in->state.in_battle);
    host->publish_i64(host->userdata, "ffr.party_list", tab == ffr::kTabParty && in->view.member < 0 && in->state.save_ok);
    host->publish_i64(host->userdata, "ffr.party_detail", tab == ffr::kTabParty && in->view.member >= 0);
    host->publish_i64(host->userdata, "ffr.items", tab == ffr::kTabItems && in->state.save_ok);
    host->publish_i64(host->userdata, "ffr.quests", tab == ffr::kTabQuests && in->state.save_ok);
    const bool bestiary = tab == ffr::kTabBestiary && in->state.save_ok;
    host->publish_i64(host->userdata, "ffr.bestiary", bestiary);
    host->publish_i64(host->userdata, "ffr.dex.races", bestiary && in->view.dex_races);  // (the list's two regions, and the rail)
    host->publish_i64(host->userdata, "ffr.dex.flat", bestiary && !in->view.dex_races);
    host->publish_i64(host->userdata, "ffr.tabs", in->state.in_game && in->state.save_ok && !in->state.in_battle);
    host->publish_i64(host->userdata, "ffr.dialog", tab == ffr::kTabDialog);
    host->publish_i64(host->userdata, "ffr.in_battle", in->state.in_battle && !in->state.result.showing);  // (the view switch: not over the results)
    host->publish_i64(host->userdata, "ffr.victory", tab == ffr::kTabBattle && in->state.in_battle && in->state.result.showing);  // (its own)
}

void Tick(void*, const EdenDsmodHostApi*) {}

// state_mu held. The Bestiary's list to this row (ffr::DexJumpTarget): the region resets, then follows the target a moment
void JumpDex(Instance* in, int row) {
    in->dex_follow = ffr::DexJumpTarget(ffr::DexList(in->state, in->view), row);
    in->dex_follow_until = NowMs() + 500;
    ++in->dex_reset;
}

// state_mu held. The Bestiary on this monster, its row in view (its group's header with it when both fit): the filters that hide it
// are lifted
void OpenBestiary(Instance* in, int id) {
    ffr::View& v = in->view;
    v.tab = ffr::kTabBestiary, v.member = -1, v.dex_sel = id;
    in->talk.automatic = false, in->map_fallback = false;
    for (const ffr::BestiaryEntry& e : in->state.bestiary)
        if (e.id == id) {  // (its group unfolded too)
            v.dex_filters &= ~ffr::DexHiding(e, in->state, v.dex_filters);
            v.dex_folded.erase(std::remove(v.dex_folded.begin(), v.dex_folded.end(), e.race.value), v.dex_folded.end());
        }
    const auto rows = ffr::DexList(in->state, v);
    for (int i = 0; i < int(rows.size()); ++i)
        if (!rows[size_t(i)].header && in->state.bestiary[size_t(rows[size_t(i)].entry)].id == id) JumpDex(in, i);
}

EdenDsmodBool OnAction(void* p, const char* action, int64_t arg) {
    auto* in = static_cast<Instance*>(p);
    std::lock_guard<std::mutex> lk(in->state_mu);
    ffr::View& v = in->view;
    const std::string a = action ? action : "";
    in->touch.taken = true;  // (the host's own tap: StepTouch leaves this finger alone)
    if (a == "tab") {
        if (in->state.in_battle || arg < 0 || arg >= ffr::kTabCount) return EDEN_DSMOD_FALSE;
        if (arg == ffr::kTabMap && !v.map_ok) return EDEN_DSMOD_FALSE;  // no map picture here (MapAvailable)
        if (int(arg) != v.tab) Play(in, kSndCursor);
        in->talk.automatic = false;
        v.tab = int(arg);
        if (v.tab == ffr::kTabDialog) DialogLatest(in);  // (the log opens at its newest line)
        FillDialog(in, in->state);
        v.member = -1;
        in->map_fallback = false;
    } else if (a == "btap") {  // the battle page: the tap point packed as x << 32 | y, relative to the page's content
        const int x = int(int32_t(uint64_t(arg) >> 32)), y = int(int32_t(uint64_t(arg) & 0xffffffffu)) + ffr::kBattleY;
        const ffr::GameState& s = in->state;
        const ffr::BattleTap t = ffr::BattleHit(s, x, y);
        const ffr::BattleMenu& mn = s.menu;
        Drive d;
        d.start = NowMs();
        if (t.kind == ffr::BattleTap::kBack && mn.valid) d.kind = 3;
        else if (t.kind == ffr::BattleTap::kEntry && mn.valid && mn.state == 0) d.kind = 1, d.want = t.index, d.key = mn.entries[size_t(t.index)];
        else if (t.kind == ffr::BattleTap::kUnit && mn.valid && mn.state == 1 && s.battle[size_t(t.index)].unit) d.kind = 2, d.unit = s.battle[size_t(t.index)].unit;
        else if (t.kind == ffr::BattleTap::kFinish && mn.valid && mn.state == 2) d.kind = 4, d.want = mn.finish[size_t(t.index)].dir;
        else return EDEN_DSMOD_FALSE;  // nothing the game would take now
        in->drive = d;
        return EDEN_DSMOD_TRUE;
    } else if (a == "vview") {  // the victory's switch: 0 its Rewards, 1 its Report
        const bool won = v.tab == ffr::kTabBattle && in->state.in_battle && in->state.result.showing;
        if (!won || (arg != 0 && arg != 1) || arg == v.victory_view) return EDEN_DSMOD_FALSE;
        v.victory_view = int(arg);
        Play(in, kSndCursor);
    } else if (a == "drawer") {  // a drawer's handle on the Map tab: 0 the monsters, 1 their loot (open or closed)
        const bool on_map = v.tab == ffr::kTabMap && v.map_ok && in->frame.mode;
        const bool full = arg == 0 ? !ffr::DrawerMonsters(in->state, ShownMap(in)).empty() : !ffr::DrawerLoot(in->state, ShownMap(in)).empty();
        if (!on_map || (arg != 0 && arg != 1) || !full) return EDEN_DSMOD_FALSE;
        bool& open = arg == 0 ? v.drawer_monsters : v.drawer_loot;
        open = !open;
        if (open) ++in->drawer_reset, in->spoil_open = false, in->inside_open = false, in->search_open = false;  // (its list from the top; the panels make way)
        Play(in, open ? kSndCursor : kSndCancel);
    } else if (a == "inside") {  // the Inside row over a place's card: its list open or closed (the drawers and Spoilers make way)
        const bool on_map = v.tab == ffr::kTabMap && v.map_ok && in->frame.mode;
        if (!on_map || in->card < 0 || in->card != in->inside_for) return EDEN_DSMOD_FALSE;
        in->inside_open = !in->inside_open;
        in->preview = nullptr;
        if (!in->inside_open) in->inside_pick = nullptr, in->focus_side = false;
        if (in->inside_open) v.drawer_monsters = v.drawer_loot = false, in->spoil_open = false, in->search_open = false, ++in->inside_reset;
        in->snap_card = false;  // (the player's own: the cursor moving off keeps it)
        Play(in, in->inside_open ? kSndCursor : kSndCancel);
        ++in->map_serial;
    } else if (a == "inrow" || a == "intap") {  // a row of the Inside list: its floor's preview. inrow: the host's row (a list that
        // scrolls); intap: the point packed as x << 32 | y on the rows of a list that fits (the panel draws them from its top)
        if (!in->inside_open || in->card != in->inside_for || in->preview) return EDEN_DSMOD_FALSE;
        const int64_t row = a == "inrow" ? arg : int64_t(int32_t(uint64_t(arg) & 0xffffffffu)) / kInsideRowH;
        if (row < 0 || row >= int64_t(in->inside_rows.size()) || !in->inside_rows[size_t(row)]) return EDEN_DSMOD_FALSE;
        in->preview = in->inside_rows[size_t(row)];
        in->snap_card = false;
        Play(in, kSndCursor);
        ++in->map_serial;
    } else if (a == "inview") {  // a tap on a floor's preview (the point as intap's, on the panel): Back, or the previous or next pickup
        if (!in->inside_open || !in->preview) return EDEN_DSMOD_FALSE;
        const int x = int(int32_t(uint64_t(arg) >> 32)), y = int(int32_t(uint64_t(arg) & 0xffffffffu));
        const auto& o = in->inside_order;
        const auto at = std::find(o.begin(), o.end(), in->preview);
        if (kPreviewBack.Hit(x, y)) {
            in->preview = nullptr;
            Play(in, kSndCancel);
        } else if (kPreviewPrev.Hit(x, y) && at != o.end() && at != o.begin()) {
            in->preview = *(at - 1);
            Play(in, kSndCursor);
        } else if (kPreviewNext.Hit(x, y) && at != o.end() && at + 1 != o.end()) {
            in->preview = *(at + 1);
            Play(in, kSndCursor);
        } else {
            return EDEN_DSMOD_FALSE;
        }
        ++in->map_serial;
    } else if (a == "spoil") {  // the Spoilers switch: its panel open or closed (the drawers make way)
        const bool on_map = v.tab == ffr::kTabMap && v.map_ok && in->frame.mode;
        if (!on_map) return EDEN_DSMOD_FALSE;
        in->spoil_open = !in->spoil_open;
        if (in->spoil_open) v.drawer_monsters = v.drawer_loot = false, in->inside_open = false, in->search_open = false;
        Play(in, in->spoil_open ? kSndCursor : kSndCancel);
        ++in->map_serial;
    } else if (a == "search") {  // the Search button: its panel open (the other panels make way; the query kept from last time)
        const bool on_map = v.tab == ffr::kTabMap && v.map_ok && in->frame.mode;
        if (!on_map) return EDEN_DSMOD_FALSE;
        in->search_open = !in->search_open;
        if (in->search_open) v.drawer_monsters = v.drawer_loot = false, in->spoil_open = false, in->inside_open = false, RunSearch(in);
        Play(in, in->search_open ? kSndCursor : kSndCancel);
        ++in->map_serial;
    } else if (a == "stap" || a == "spage") {  // the search panel: a tap, its point packed as x << 32 | y, relative to it
        // (ffr_map_search.h); spage: a swipe over its rows, the next page (1) or the one before (-1)
        if (!in->search_open || v.tab != ffr::kTabMap) return EDEN_DSMOD_FALSE;
        std::string& q = in->search_query;
        auto turn = [&](int by) {
            const int page = in->search_page + by, pages = std::max(1, int((in->search_hits.size() + ffr::kSearchRows - 1) / ffr::kSearchRows));
            if (page < 0 || page >= pages) return EDEN_DSMOD_FALSE;
            in->search_page = page;
            RunSearch(in, true);
            Play(in, kSndCursor);
            ++in->map_serial;
            return EDEN_DSMOD_TRUE;
        };
        if (a == "spage") return turn(arg > 0 ? 1 : -1);
        auto typed = [&](const std::string& next) {
            if (next == q) return EDEN_DSMOD_FALSE;
            q = next;
            RunSearch(in);
            Play(in, kSndCursor);
            ++in->map_serial;
            return EDEN_DSMOD_TRUE;
        };
        const ffr::SearchTap t = ffr::SearchAt(int(int32_t(uint64_t(arg) >> 32)), int(int32_t(uint64_t(arg) & 0xffffffffu)));
        switch (t.kind) {
        case ffr::SearchTap::kNone: return EDEN_DSMOD_FALSE;  // (the field: nothing)
        case ffr::SearchTap::kClose:
            in->search_open = false;
            Play(in, kSndCancel);
            ++in->map_serial;
            return EDEN_DSMOD_TRUE;
        case ffr::SearchTap::kPrev: return turn(-1);
        case ffr::SearchTap::kNext: return turn(1);
        case ffr::SearchTap::kRow: {
            const size_t at = size_t(in->search_page * ffr::kSearchRows + t.row);
            if (at >= in->search_hits.size()) return EDEN_DSMOD_FALSE;
            const SearchHit h = in->search_all[in->search_hits[at]];
            if (!SearchFocus(in, h)) return EDEN_DSMOD_FALSE;
            Play(in, kSndCursor);
            return EDEN_DSMOD_TRUE;
        }
        case ffr::SearchTap::kDigits:
            in->search_digits = !in->search_digits;
            RunSearch(in, true);
            Play(in, kSndCursor);
            ++in->map_serial;
            return EDEN_DSMOD_TRUE;
        case ffr::SearchTap::kClear: return typed("");
        case ffr::SearchTap::kErase: return q.empty() ? EDEN_DSMOD_FALSE : typed(q.substr(0, q.size() - 1));
        case ffr::SearchTap::kSpace: return q.empty() || q.back() == ' ' || q.size() >= ffr::kSearchQueryMax ? EDEN_DSMOD_FALSE : typed(q + ' ');
        case ffr::SearchTap::kKey: break;
        }
        if (q.size() >= ffr::kSearchQueryMax) return EDEN_DSMOD_FALSE;
        in->pop_row = t.row, in->pop_column = t.column, in->pop_until = NowMs() + 160;  // (a quick tap shows its key large too)
        const char ch = ffr::SearchKeys(t.row, in->search_digits)[size_t(t.column)];
        // (as typed: a capital at the start and after a space, else small)
        const bool cap = q.empty() || q.back() == ' ';
        return typed(q + char(ch >= 'A' && ch <= 'Z' && !cap ? ch + ('a' - 'A') : ch));
    } else if (a == "mrow") {  // a monster's row in the drawer (the host names the row): the Bestiary card of the monster it showed
        if (v.tab != ffr::kTabMap || !v.drawer_monsters || arg < 0 || arg >= int64_t(in->drawer_ids.size())) return EDEN_DSMOD_FALSE;
        OpenBestiary(in, in->drawer_ids[size_t(arg)]);
        Play(in, kSndCursor);
    } else if (a == "hud") {  // the minimap switch: the game's own RS press, sent by StepMinimap once the field is free
        if (!in->hud.Tap(NowMs())) return EDEN_DSMOD_FALSE;
        ++in->map_serial;
    } else if (a == "zoom") {  // the map's following zoom: in (> 0) or out, refused at the limit
        const int kind = in->frame.mode == 2 || (in->world_view && in->frame.mode == 1) ? 1 : 0;
        const double z = std::clamp(in->zoom[kind] * (arg > 0 ? kZoomStep : 1 / kZoomStep), kZoomMin[kind], kZoomMax[kind]);
        if (std::fabs(z - in->zoom[kind]) < 1e-9 || !in->frame.mode) return EDEN_DSMOD_FALSE;
        in->zoom[kind] = z;
        ++in->map_serial;  // a new page: the host redraws the map at the new window now, not at the player's next step
    } else if (a == "scope") {  // the scope switch: 1 the world, 0 the town or dungeon the player is in
        const bool world = arg == 1;
        if (in->frame.mode != 1 || in->wframe.mode != 2 || world == in->world_view) return EDEN_DSMOD_FALSE;
        in->world_view = world;
        in->card = -1, in->loot = nullptr, in->focus_kind = -1;
        in->reset = world ? 1 : 0;  // the shown map's view home: on the player's place
        ++in->map_serial;
    } else if (a == "mark") {  // a place tapped on the world map: its card (again: closed); -1 closes it. A pickup tapped (the slots
        // from kMaxMarks, either map): its card the same way
        const MapFrame& f = in->world_view && in->frame.mode == 1 ? in->wframe : in->frame;
        if (in->travel.Busy()) return EDEN_DSMOD_FALSE;  // the card shows the travel until it is over
        if (arg >= kMaxMarks) {
            const size_t i = size_t(arg - kMaxMarks);
            if (i >= f.loot.size() || in->view.hide_interactive) return EDEN_DSMOD_FALSE;
            const MapFrame::Loot& l = f.loot[i];
            if (!LootShown(in->reveal, in->state.collected, l)) return EDEN_DSMOD_FALSE;  // (no pin there)
            Play(in, l.item != in->loot ? kSndCursor : kSndCancel);
            in->loot = l.item == in->loot ? nullptr : l.item;
            in->card = -1, in->snap_card = false, in->travel_refused = 0;
            in->pin = in->loot && f.mode == 2 ? kLootSnap + int(i) : -1, in->pin_cx = in->pin_cy = NAN;  // (the cursor goes to it)
            ++in->map_serial;
        } else if (arg < 0 && in->loot) {  // (its card tapped: closed, the cursor let go)
            Play(in, kSndCancel);
            in->loot = nullptr;
            if (in->pin >= kLootSnap) in->pin = -1;
            ++in->map_serial;
        } else {
            const int id = arg >= 0 && arg < int(f.mark_ids.size()) ? f.mark_ids[size_t(arg)] : -1;
            if (id < 0 && in->card < 0) return EDEN_DSMOD_FALSE;
            in->loot = nullptr;
            Play(in, id >= 0 && id != in->card ? kSndCursor : kSndCancel);  // the game's menu sounds: a place chosen, its card closed
            in->card = id == in->card ? -1 : id;
            in->pin = in->card, in->pin_cx = in->pin_cy = NAN;  // the cursor goes to the tapped place (closed: lets go of it)
            in->snap_card = false;  // (the player's own choice: the cursor moving off does not close it)
            in->travel_refused = 0;
            ++in->map_serial;
        }
    } else if (a == "travel") {  // Fast Travel on the card
        const ffr::MapState& m = in->state.map;
        const ffr::Landmark* l = nullptr;
        for (auto& x : m.landmarks) if (x.map_id == in->card) l = &x;
        const bool at = m.here >= 0 && m.here < int(m.landmarks.size()) && l && m.landmarks[size_t(m.here)].map_id == l->map_id;
        if (!l || !l->CanTravel() || at || in->travel.Busy() || in->state.in_battle || in->drive.kind) return EDEN_DSMOD_FALSE;
        if (m.map_type == 1) return EDEN_DSMOD_FALSE;  // no fast travel from a dungeon (the game's rule)
        Travel& t = in->travel;
        t = Travel{};
        if (!in->ui.Free()) return EDEN_DSMOD_FALSE;  // a menu, a conversation or a scene has the controls
        const uint64_t now = NowMs();
        t.phase = in->HelperAlive(now) && !in->helper.Busy() ? Travel::kDirect : Travel::kOpenMap;
        t.target = l->map_id, t.from_map = m.map_id, t.ids = l->ids, t.landing = l->landing;
        t.start = t.phase_t = t.next = now;
        in->travel_failed = 0, in->travel_refused = 0;
        ++in->map_serial;
    } else if (a == "travel_cancel") {  // Cancel on the card: close the game's dialog, or stop and close the map
        Travel& t = in->travel;
        if (!t.Busy()) return EDEN_DSMOD_FALSE;
        if (t.phase == Travel::kDirect) {  // before the helper's answer only: once the game travels, it does
            if (t.answered) return EDEN_DSMOD_FALSE;
            in->helper.Abandon();
            t = Travel{};
            ++in->map_serial;
            return EDEN_DSMOD_TRUE;
        }
        if (t.phase == Travel::kDialog) t.cancel = true;
        else if (t.phase < Travel::kCloseList) t.phase = Travel::kCloseList, t.presses = 0;
        ++in->map_serial;
    } else if (a == "home") {  // back to the player, at the map's own zoom (the one it followed at)
        // The host eases its view home (zoom 1, no pan) over the module's window, which it holds still meanwhile, then eases
        // that window to the module's newest. Taking a pinch into the module's zoom here made the second ease zoom back in
        // after the first zoomed out; keeping the module's zoom leaves one ease, home to the player.
        if (!in->frame.mode) return EDEN_DSMOD_FALSE;
        const bool wv = in->world_view && in->frame.mode == 1;  // the world from a town: centred on the town again
        const int kind = in->frame.mode == 2 || wv ? 1 : 0;
        in->reset = kind;
        in->focus_kind = -1;  // (a search result's view: back to the player)
        ++in->map_serial;
    } else if (a == "party_page") {
        if (v.tab != ffr::kTabParty || v.member >= 0 || (arg != -1 && arg != 1)) return EDEN_DSMOD_FALSE;
        const int next = v.party_page + int(arg);
        const int count = int(ffr::Roster(in->state).size());
        if (next < 0 || next * ffr::kPartyCards >= count) return EDEN_DSMOD_FALSE;
        v.party_page = next;
        Play(in, kSndCursor);
    } else if (a == "member") {
        if (arg < 0 || arg >= ffr::kPartyCards) return EDEN_DSMOD_FALSE;
        const int next = v.party_page * ffr::kPartyCards + int(arg);
        if (next >= int(ffr::Roster(in->state).size())) return EDEN_DSMOD_FALSE;
        v.member = next;
        Play(in, kSndCursor);
    } else if (a == "back") {
        v.member = -1;
        Play(in, kSndCancel);
    } else if (a == "cat") {
        if (arg < 0 || arg >= ffr::kItemTabCount) return EDEN_DSMOD_FALSE;
        if (int(arg) != v.item_cat) Play(in, kSndCursor);
        v.item_cat = int(arg);
        v.item_sel = -1;
        ++in->item_reset;  // (the list from its top)
    } else if (a == "itap" || a == "irow") {  // the Items tab: a row of its open list (the host names it), or the tap point elsewhere
        // packed as x << 32 | y, relative to the area below the categories
        const int x = int(int32_t(uint64_t(arg) >> 32)), y = int(int32_t(uint64_t(arg) & 0xffffffffu)) + ffr::kItemListY;
        const ffr::ItemsTap t = a == "irow" ? ffr::ItemRowTap(in->state, v, int(arg)) : ffr::ItemsHit(in->state, v, x, y);
        using T = ffr::ItemsTap;
        const auto roster = ffr::Roster(in->state);
        switch (t.kind) {
        case T::kRow:
            v.item_sel = v.item_sel == t.index ? -1 : t.index;
            Play(in, v.item_sel < 0 ? kSndCancel : kSndCursor);
            break;
        case T::kTarget: {  // a recovery item on this member: the game uses it (its own check first)
            const auto items = ffr::ItemsOf(in->state, 0);
            if (v.item_sel < 0 || v.item_sel >= int(items.size()) || v.act != ffr::View::kActNow) return EDEN_DSMOD_FALSE;
            const int item = items[size_t(v.item_sel)].id;
            const auto ci = in->state.consumables.find(item);
            const ffr::UnitState* u = nullptr;
            for (auto& m : in->state.units) if (m.id == t.id) u = &m;
            if (!u || ci == in->state.consumables.end() || !ffr::UseTargetOk(*u, ci->second)) { Play(in, kSndError); return EDEN_DSMOD_FALSE; }
            if (in->job.kind != Instance::Job::kNone && in->job.kind != Instance::Job::kWearable) return EDEN_DSMOD_FALSE;
            if (in->job.kind == Instance::Job::kWearable && in->job.start) return EDEN_DSMOD_FALSE;  // (one frame: tap again)
            in->job = Instance::Job{};
            in->job.kind = Instance::Job::kUse, in->job.unit = t.id, in->job.item = item;
            for (const ffr::UnitState* m : ffr::UseTargets(in->state))
                if (ci->second.party || m->id == t.id) in->job.before.push_back({m->id, m->hp, m->mp});
            break;
        }
        case T::kMember:
            if (t.index == v.eq_member && !(v.item_cat == ffr::kVisionsCat && v.vis_all)) return EDEN_DSMOD_FALSE;
            if (v.item_cat != ffr::kVisionsCat || v.vis_all) ++in->item_reset;  // (the visions are the same for every member: kept in place)
            if (v.item_cat == ffr::kVisionsCat) v.vis_sel = -1;                // (their own vision first)
            v.eq_member = t.index, v.vis_all = false;
            Play(in, kSndCursor);
            break;
        case T::kSlot:
            if (t.index == v.eq_slot) return EDEN_DSMOD_FALSE;
            v.eq_slot = t.index, ++in->item_reset;
            Play(in, kSndCursor);
            break;
        case T::kAllVisions:
            if (v.vis_all) return EDEN_DSMOD_FALSE;
            v.vis_all = true, ++in->item_reset;
            Play(in, kSndCursor);
            break;
        case T::kVisionTab:
            if (t.index == v.vis_tab) return EDEN_DSMOD_FALSE;
            v.vis_tab = t.index;
            Play(in, kSndCursor);
            break;
        case T::kVision:
            if (t.id == ffr::VisionShown(in->state, v) && !v.vis_all) return EDEN_DSMOD_FALSE;
            if (v.vis_all) v.vis_all = false, ++in->item_reset;
            v.vis_sel = t.id;
            Play(in, kSndCursor);
            break;
        case T::kWearVision: {  // Equip, or Remove the one that is on (the game takes it from whoever wears it: one of each)
            if (v.act != ffr::View::kActNow || (in->job.kind != Instance::Job::kNone && (in->job.kind != Instance::Job::kWearable || in->job.start))) return EDEN_DSMOD_FALSE;
            const ffr::UnitState* u = ffr::EquipMember(in->state, v);
            if (!u || !ffr::VisionOwned(in->state, t.id)) return EDEN_DSMOD_FALSE;
            v.vis_sel = t.id;  // (it stays shown once removed)
            in->job = Instance::Job{};
            in->job.kind = u->vision == t.id ? Instance::Job::kUnequip : Instance::Job::kEquip;
            in->job.unit = u->id, in->job.slot = ffr::kVisionSlot, in->job.item = t.id;
            break;
        }
        case T::kChoice:
        case T::kRemove: {
            if (v.act != ffr::View::kActNow || roster.empty() || (in->job.kind != Instance::Job::kNone && in->job.kind != Instance::Job::kWearable)) return EDEN_DSMOD_FALSE;
            if (in->job.kind == Instance::Job::kWearable && in->job.start) return EDEN_DSMOD_FALSE;
            const ffr::UnitState& u = *roster[size_t(std::clamp(v.eq_member, 0, int(roster.size()) - 1))];
            const int now_id = ffr::SlotItem(u, v.eq_slot);
            if (t.kind == T::kChoice && t.id == now_id) return EDEN_DSMOD_FALSE;  // (already worn there)
            if (t.kind == T::kChoice && (!v.wearable_known || std::find(v.wearable.begin(), v.wearable.end(), t.id) == v.wearable.end()))
                return EDEN_DSMOD_FALSE;  // (only what the game says this member can wear)
            in->job = Instance::Job{};
            in->job.unit = u.id, in->job.slot = v.eq_slot;
            if (t.kind == T::kRemove) in->job.kind = Instance::Job::kUnequip, in->job.item = now_id;
            else in->job.kind = Instance::Job::kEquip, in->job.item = t.id;
            // an accessory goes in its slot: the place in the member's list (the game appends past its end)
            in->job.index = ffr::SlotType(v.eq_slot) == 3 ? std::min<int>(v.eq_slot - 2, int(u.accessories.size())) : 0;
            break;
        }
        default:
            return EDEN_DSMOD_FALSE;
        }
        ++in->map_serial;
    } else if (a == "qtap" || a == "qtapc" || a == "qtapd") {  // the Quests tab: the tap point packed as x << 32 | y, relative to its area
        // the areas' corners: qtap the tabs and the list (from the left), qtapc the tabs' right part, qtapd Track
        const int ox = a == "qtap" ? 0 : ffr::kQuestTextX, oy = (a == "qtapd" ? ffr::kQuestTrackY : ffr::kQuestCatY) - ffr::kTapPad;
        const int x = int(int32_t(uint64_t(arg) >> 32)) + ox, y = int(int32_t(uint64_t(arg) & 0xffffffffu)) + oy;
        const ffr::QuestsTap t = ffr::QuestsHit(in->state, v, x, y);
        const auto quests = ffr::QuestsOf(in->state, v.quest_cat);
        switch (t.kind) {
        case ffr::QuestsTap::kCat:
            if (t.index == v.quest_cat) return EDEN_DSMOD_FALSE;
            v.quest_cat = t.index, v.quest_scroll = 0, v.quest_sel = -1, in->quest_shown = -1;
            Play(in, kSndCursor);
            break;
        case ffr::QuestsTap::kRow:
            v.quest_sel = v.quest_sel == t.index ? -1 : t.index;
            Play(in, v.quest_sel < 0 ? kSndCancel : kSndCursor);
            in->quest_shown = v.quest_sel >= 0 ? quests[size_t(v.quest_sel)]->id : -1;
            break;
        case ffr::QuestsTap::kTrack: {  // the journal's Track (the tracked quest again: untrack)
            if (v.quest_act != ffr::View::kActNow || v.quest_sel < 0 || v.quest_sel >= int(quests.size())) return EDEN_DSMOD_FALSE;
            if (in->job.kind != Instance::Job::kNone && (in->job.kind != Instance::Job::kWearable || in->job.start)) return EDEN_DSMOD_FALSE;
            in->job = Instance::Job{};
            in->job.kind = Instance::Job::kTrack, in->job.item = quests[size_t(v.quest_sel)]->id, in->job.tracked = quests[size_t(v.quest_sel)]->tracked;
            break;
        }
        default:
            return EDEN_DSMOD_FALSE;
        }
        ++in->map_serial;
    } else if (a == "dearlier") {  // a strip of the Logs window (the host names it): its first is Earlier, while lines come before
        int first = 0;
        {
            std::lock_guard<std::mutex> lk(in->ddoc.mu);
            first = in->ddoc.d ? in->ddoc.d->first : 0;  // (as laid out: past the strips, its oldest lines may be left out)
        }
        if (v.tab != ffr::kTabDialog || arg != 0 || first <= 0) return EDEN_DSMOD_FALSE;
        v.dialog_first = std::max(0, first - ffr::kTalkWindow + ffr::kTalkOverlap);
        ++in->dialog_reset;  // (the earlier window from its top: a touch on the list holds off the host's follow)
        FillDialog(in, in->state);
        Play(in, kSndCursor);
    } else if (a == "dlatest") {  // always: the reader may have left the foot by hand, which the module cannot see
        if (v.tab != ffr::kTabDialog) return EDEN_DSMOD_FALSE;
        DialogLatest(in);
        FillDialog(in, in->state);
        Play(in, kSndCursor);
    } else if (a == "drow") {  // a row of the Bestiary's list (the host names it): an entry is chosen (again: none), a header folds
        const auto rows = ffr::DexList(in->state, v);
        if (v.tab != ffr::kTabBestiary || arg < 0 || arg >= int64_t(rows.size())) return EDEN_DSMOD_FALSE;
        const ffr::BestiaryEntry& e = in->state.bestiary[size_t(rows[size_t(arg)].entry)];
        if (rows[size_t(arg)].header) {  // its group folded to it, or unfolded
            const auto at = std::find(v.dex_folded.begin(), v.dex_folded.end(), e.race.value);
            if (at == v.dex_folded.end()) v.dex_folded.push_back(e.race.value);
            else v.dex_folded.erase(at);
            Play(in, kSndCursor);
        } else {
            v.dex_sel = v.dex_sel == e.id ? -1 : e.id;
            Play(in, v.dex_sel < 0 ? kSndCancel : kSndCursor);
        }
    } else if (a == "dsort") {  // a tab of the Bestiary's sorts: its sort (the shown one again: the other way), the list at once, from its top
        if (v.tab != ffr::kTabBestiary || arg < 0 || arg >= ffr::kDexSortCount) return EDEN_DSMOD_FALSE;
        v.dex_reverse = arg == v.dex_sort && !v.dex_reverse;
        v.dex_sort = int(arg);
        ++in->dex_reset;  // (the list from its top)
        in->state.bestiary = ffr::DexOrder(ffr::MergeBestiary(in->dex.entries, in->state), v, Words(in));
        Play(in, kSndCursor);
    } else if (a == "drail") {  // a cell of the Bestiary's rail: the list to its group's header, the cell lit
        const auto races = ffr::DexRaces(in->state, v);
        if (v.tab != ffr::kTabBestiary || arg < 0 || arg >= int64_t(races.size())) return EDEN_DSMOD_FALSE;
        v.dex_rail = races[size_t(arg)].value;
        v.dex_folded.erase(std::remove(v.dex_folded.begin(), v.dex_folded.end(), v.dex_rail), v.dex_folded.end());  // (unfolded)
        const auto rows = ffr::DexList(in->state, v);
        for (int i = 0; i < int(rows.size()); ++i)
            if (rows[size_t(i)].header && in->state.bestiary[size_t(rows[size_t(i)].entry)].race.value == v.dex_rail) {
                JumpDex(in, i);
                break;
            }
        Play(in, kSndCursor);
    } else if (a == "draces") {  // Races: the Bestiary's groups and their rail, or one list in the sort's order; the list from its top
        if (v.tab != ffr::kTabBestiary) return EDEN_DSMOD_FALSE;
        v.dex_races = !v.dex_races;
        ++in->dex_reset;
        in->state.bestiary = ffr::DexOrder(ffr::MergeBestiary(in->dex.entries, in->state), v, Words(in));
        Play(in, kSndCursor);
    } else if (a == "dfilter") {  // a filter of the Bestiary (0 Boss, 1 Here): on or off, the list from its top
        const bool here_off = arg == 1 && !ffr::DexHereKnown(in->state) && !(v.dex_filters & ffr::kDexHere);
        if (v.tab != ffr::kTabBestiary || arg < 0 || arg > 1 || here_off) return EDEN_DSMOD_FALSE;
        v.dex_filters ^= 1 << arg;
        ++in->dex_reset;
        // the choice stays on a monster still shown, else goes to the first one shown
        const auto& dex = in->state.bestiary;
        const auto chosen = std::find_if(dex.begin(), dex.end(), [&](const ffr::BestiaryEntry& e) { return e.id == v.dex_sel; });
        if (chosen != dex.end() && ffr::DexHiding(*chosen, in->state, v.dex_filters)) {
            const auto first = std::find_if(dex.begin(), dex.end(), [&](const ffr::BestiaryEntry& e) { return !ffr::DexHiding(e, in->state, v.dex_filters); });
            v.dex_sel = first == dex.end() ? -1 : first->id;
        }
        Play(in, kSndCursor);
    } else if (a == "scroll") {  // the Quests' list (the host scrolls the Bestiary's and the Items')
        if (v.tab != ffr::kTabQuests) return EDEN_DSMOD_FALSE;
        const int n = int(ffr::QuestsOf(in->state, v.quest_cat).size()), rows = ffr::kQuestRows;
        int& first = v.quest_scroll;
        const int s = std::max(0, std::min(first + int(arg) * (rows - 1), n - rows));
        if (s == first) return EDEN_DSMOD_FALSE;
        first = s;
    } else {
        return EDEN_DSMOD_FALSE;
    }
    NewPageIfChanged(in);
    return EDEN_DSMOD_TRUE;
}

constexpr ffr::Rgba kGold = ffr::C(0xFFE6C36B), kBlue = ffr::C(0xFF5AA8F0);  // the objectives: main story, side quests (the game's own blue)

// A treasure chest, size px square around x, y (the game has no menu icon for one)
void DrawChest(ffr::Canvas& c, int x, int y, int size, bool dim) {
    const float s = size / 48.0f, l = x - size / 2.0f, t = y - size / 2.0f;
    const ffr::Rgba wood = dim ? ffr::C(0xFF8C8C8C) : ffr::C(0xFFC98A4B), band = dim ? ffr::C(0xFFB0B0B0) : kGold, dark = ffr::C(0xFF101E28);
    auto fill = [&](int x0, int y0, int w, int h, ffr::Rgba col) { c.Fill(int(l + x0 * s), int(t + y0 * s), std::max(1, int(w * s)), std::max(1, int(h * s)), col); };
    fill(8, 12, 32, 10, wood);   // the lid
    fill(8, 23, 32, 15, wood);   // the box
    fill(8, 21, 32, 3, dark);    // the seam
    fill(12, 12, 4, 26, band), fill(32, 12, 4, 26, band);  // the bands
    fill(21, 20, 6, 8, band);    // the lock
    fill(23, 23, 2, 3, dark);
}

// A pickup's symbol, size px square around x, y: the game's menu icon for it where there is one, else a small drawing
void DrawLootSymbol(ffr::Canvas& c, Assets& assets, ffr::LootIcon icon, int x, int y, int size) {
    using ffr::LootIcon;
    static constexpr const char* textures[] = {
        "ICON_Item_Bug", nullptr, "ICON_Item_Brade", "ICON_Item_Bow", "ICON_Item_Hummer", "ICON_Item_Book",
        "ICON_Item_Whip", "ICON_Item_Gun", "ICON_Item_Rod", "ICON_Item_LightArmor", "ICON_Item_HeavyArmor",
        "ICON_Item_Dress", "ICON_Item_Ling", nullptr, nullptr, nullptr, nullptr, "ICON_Item_Key",
        "ICON_Item_Material02", nullptr, "ICON_Item_Crystal", "ICON_Menu_GILL", nullptr,
    };
    static_assert(std::size(textures) == unsigned(LootIcon::Count));
    if (const char* texture = textures[unsigned(icon)]) {
        if (const ffr::Image* art = assets.Image(std::string("FFRS/Content/UI/Textures/Icon/Menu/") + texture + ".uasset")) {
            const int width = icon == LootIcon::Gil ? size * 5 / 4 : size;
            c.BlitFit(*art, x - width / 2, y - width / 2, width, width);
            return;
        }
    }
    constexpr auto ink = ffr::C(0xFFF2F6FC), dark = ffr::C(0xFF101E28), aqua = ffr::C(0xFF55CCC7);
    const float scale = size / 48.0f, left = x - size / 2.0f, top = y - size / 2.0f;
    const auto fill = [&](int x0, int y0, int w, int h, ffr::Rgba color) {
        c.Fill(int(left + x0 * scale), int(top + y0 * scale), int(w * scale), int(h * scale), color);
    };
    const auto disc = [&](int cx, int cy, int radius, ffr::Rgba color) { c.Disc(left + cx * scale, top + cy * scale, radius * scale, color); };
    const auto tri = [&](int x0, int y0, int x1, int y1, int x2, int y2, ffr::Rgba color) {
        c.Triangle(left + x0 * scale, top + y0 * scale, left + x1 * scale, top + y1 * scale, left + x2 * scale, top + y2 * scale, color);
    };
    switch (icon) {
    case LootIcon::Potion:
        disc(24, 30, 14, ink), fill(18, 9, 12, 16, ink), fill(16, 4, 16, 6, kGold);
        disc(24, 31, 10, aqua), fill(20, 13, 8, 3, dark), disc(20, 29, 2, ink);
        break;
    case LootIcon::Scroll:
        fill(14, 12, 22, 24, ink), disc(31, 11, 7, kGold), disc(17, 37, 7, kGold);
        fill(18, 19, 13, 3, dark), fill(18, 26, 10, 3, dark);
        break;
    case LootIcon::Throwing:
        tri(24, 5, 31, 23, 16, 18, ink), tri(43, 24, 25, 31, 30, 16, ink), tri(24, 43, 17, 25, 32, 30, ink), tri(5, 24, 23, 17, 18, 32, ink);
        disc(24, 24, 4, dark);
        break;
    case LootIcon::Bomb:
        disc(22, 30, 13, ink), fill(21, 13, 9, 7, ink), tri(28, 15, 34, 6, 32, 17, kGold), disc(37, 8, 4, kGold), disc(18, 26, 3, kBlue);
        break;
    case LootIcon::Feather:
        tri(12, 40, 37, 8, 26, 33, kGold), tri(15, 31, 34, 9, 37, 8, ink), tri(15, 31, 24, 34, 37, 8, ink), tri(13, 25, 15, 31, 29, 12, ink);
        break;
    case LootIcon::Tablet:
        fill(11, 15, 26, 25, ink), tri(11, 15, 20, 8, 37, 15, ink);
        fill(17, 19, 13, 3, dark), fill(17, 26, 13, 3, dark), fill(17, 33, 8, 3, dark);
        break;
    case LootIcon::Pot:
        disc(24, 29, 14, ink), fill(16, 10, 16, 8, ink), fill(13, 8, 22, 4, kGold), fill(13, 27, 22, 4, kBlue), disc(20, 23, 2, kBlue);
        break;
    default:
        disc(24, 27, 11, ink), fill(19, 13, 10, 5, ink);
        break;
    }
}

// The map's pictures: the area's capture in the game's map tone, an island padded into its marker square, a UI texture as is,
// the objectives and their arrows, and the zoom buttons.
// The chosen vision's abilities, remade when what it shows changes (assets.mu held: the page is being composed)
void MakeVisionDoc(Instance* in, const ffr::GameState& s, const ffr::View& v, const ffr::Art& a) {
    const int which = VisionDocId(s, v);
    const int vision = which >= 0 ? ffr::VisionShown(s, v) : -1, unit = which >= 0 ? ffr::EquipMember(s, v)->id : -1;
    uint64_t sig = 0;
    if (which >= 0) {
        sig = 1469598103934665603ull;
        const ffr::OwnedVision* w = ffr::VisionOwned(s, vision);
        for (int x : {vision, unit, v.vis_tab, w->awakening, ffr::MasteryOf(s, vision, unit).points, int(s.awakening_preview), int(bool(s.effects)), int(bool(s.skill_details))})
            sig = (sig ^ uint32_t(x)) * 1099511628211ull;
    }
    {
        std::lock_guard<std::mutex> lk(in->vdoc.mu);
        if (sig == in->vdoc.sig) return;
    }
    int text_h = 0;
    ffr::Canvas c = sig ? ffr::VisionDoc(s, unit, vision, v.vis_tab, a, &text_h) : ffr::Canvas(1, 1);
    std::lock_guard<std::mutex> lk(in->vdoc.mu);
    in->vdoc.sig = sig, in->vdoc.quest = which, ++in->vdoc.serial;
    in->vdoc.text_h = text_h, in->vdoc.w = c.w(), in->vdoc.h = sig ? c.h() : 0;
    in->vdoc.px = sig ? c.pixels() : std::vector<uint8_t>();
}

// The chosen quest's detail picture, remade when what it shows changes (assets.mu held: the page is being composed)
void MakeQuestDoc(Instance* in, const ffr::GameState& s, const ffr::View& v, const ffr::Art& a, bool art) {
    const ffr::Quest* q = nullptr;
    if (v.tab == ffr::kTabQuests) {
        const auto list = ffr::QuestsOf(s, v.quest_cat);
        if (v.quest_sel >= 0 && v.quest_sel < int(list.size())) q = list[size_t(v.quest_sel)];
    }
    uint64_t sig = 0;
    if (q) {
        sig = 1469598103934665603ull;
        auto mix = [&](const std::string& t) { for (unsigned char ch : t) sig = (sig ^ ch) * 1099511628211ull; sig = (sig ^ 0xff) * 1099511628211ull; };
        mix(std::to_string(q->id)), mix(q->name), mix(q->subtitle), mix(q->place), mix(q->desc), mix(art ? "a" : "-");
        for (auto& l : q->log) mix(l);
    }
    {
        std::lock_guard<std::mutex> lk(in->qdoc.mu);
        if (sig == in->qdoc.sig) return;
    }
    int text_h = 0;
    ffr::Canvas c = q ? ffr::QuestDoc(*q, a, &text_h) : ffr::Canvas(1, 1);
    std::lock_guard<std::mutex> lk(in->qdoc.mu);
    in->qdoc.sig = sig, in->qdoc.quest = q ? q->id : -1, ++in->qdoc.serial;
    in->qdoc.text_h = q ? text_h : 0, in->qdoc.w = c.w(), in->qdoc.h = q ? c.h() : 0;
    in->qdoc.px = q ? c.pixels() : std::vector<uint8_t>();
}

// The Logs window's picture, laid out again when what it shows changes (assets.mu held: the page is being composed)
void MakeDialogDoc(Instance* in, const ffr::GameState& s, const ffr::View& v, const ffr::Art& a) {
    uint64_t sig = 0;
    if (v.tab == ffr::kTabDialog && s.dialog_total) {
        sig = 1469598103934665603ull;
        auto mix = [&](const std::string& t) { for (unsigned char ch : t) sig = (sig ^ ch) * 1099511628211ull; sig = (sig ^ 0xff) * 1099511628211ull; };
        mix(std::to_string(s.dialog_first)), mix(std::to_string(s.dialog_total));
        for (const auto& l : s.dialog) mix(l.speaker), mix(l.text);
    }
    {
        std::lock_guard<std::mutex> lk(in->ddoc.mu);
        if (sig == in->ddoc.sig) return;
    }
    auto d = sig ? std::make_shared<const ffr::DialogLayout>(ffr::DialogDoc(s, a)) : nullptr;
    std::lock_guard<std::mutex> lk(in->ddoc.mu);
    in->ddoc.sig = sig, in->ddoc.d = std::move(d), ++in->ddoc.serial;
}

bool MapPicture(Instance* in, const std::string& k, void* receiver, EdenDsmodImageSink sink) {
    auto send = [&](const ffr::Canvas& c) { sink(receiver, uint32_t(c.w()), uint32_t(c.h()), c.pixels().data(), c.pixels().size()); return true; };
    auto img = [&](const std::string& path) { return in->assets.Image(path); };
    if (k.rfind("dl:", 0) == 0) {  // dl:<serial>:<strip>: a strip of the Logs window's picture
        unsigned serial = 0, strip = 0;
        if (std::sscanf(k.c_str() + 3, "%u:%u", &serial, &strip) != 2) return false;
        std::shared_ptr<const ffr::DialogLayout> d;
        {
            std::lock_guard<std::mutex> lk(in->ddoc.mu);
            if (int(serial) == in->ddoc.serial) d = in->ddoc.d;
        }
        if (!d || int(strip) * ffr::kDialogStripH >= d->h) return false;
        return send(ffr::DialogStrip(*d, int(strip), PageArt(in)));
    }
    if (k.rfind("qtext:", 0) == 0 || k.rfind("vtext:", 0) == 0) {  // qtext:<serial>:<strip>: a strip of the quest's detail picture (vtext: the vision's)
        unsigned serial = 0, strip = 0;
        if (std::sscanf(k.c_str() + 6, "%u:%u", &serial, &strip) != 2) return false;
        auto& d = k[0] == 'v' ? in->vdoc : in->qdoc;
        std::lock_guard<std::mutex> lk(d.mu);
        if (int(serial) != d.serial || int(strip + 1) * ffr::kQuestStripH > d.h) return false;
        const size_t row = size_t(d.w) * 4, at = size_t(strip) * ffr::kQuestStripH * row;
        sink(receiver, uint32_t(d.w), uint32_t(ffr::kQuestStripH), d.px.data() + at, row * ffr::kQuestStripH);
        return true;
    }
    if (k.rfind("ui:", 0) == 0) {
        const ffr::Image* im = img("FFRS/Content/UI/Textures/" + k.substr(3) + ".uasset");
        if (!im) return false;
        sink(receiver, uint32_t(im->w), uint32_t(im->h), im->rgba.data(), im->rgba.size());
        return true;
    }
    if (k == "dot") {  // a person to talk to: the game's dot (12 of its 64-px icon square, white at 0.8), a faint rim to read on any map
        ffr::Canvas c(64, 64);
        c.Disc(32, 32, 7.2f, ffr::C(0x70000000));
        c.Disc(32, 32, 6.f, ffr::C(0xCCFFFFFF));
        return send(c);
    }
    if (k.rfind("caps:", 0) == 0) {
        // A town's or dungeon's areas in the middle square, transparent around it (the common background sits fixed behind the
        // widget, so only the map moves when it follows the player): each capture in the land colour of the game's minimap
        // (DA_MapLandProperty.DefaultProperty, linear 0.13 0.099 0.041) times its clarity, in the game's order
        std::pair<int, std::vector<MapFrame::Cap>> e;
        {
            std::lock_guard<std::mutex> lk(in->caps_mu);
            auto it = in->caps.find(k);
            if (it == in->caps.end()) return false;
            e = it->second;
        }
        const int n = std::clamp(e.first, 256, 2048), pad = int(std::lround(double(n) * kTownPad / kTownN)), w = n + 2 * pad;
        ffr::Canvas c(w, n);
        auto srgb = [](double lin) {
            lin = std::clamp(lin, 0.0, 1.0);
            const double v = lin <= 0.0031308 ? 12.92 * lin : 1.055 * std::pow(lin, 1 / 2.4) - 0.055;
            return uint8_t(std::lround(v * 255));
        };
        bool any = false;
        for (auto& l : e.second) {
            const ffr::Image* im = img(l.tex);
            if (!im) continue;
            any = true;
            const ffr::Rgba tint{srgb(0.13 * l.shade), srgb(0.099 * l.shade), srgb(0.041 * l.shade), 255};
            const int x = pad + int(std::lround(l.x0 * n)), y = int(std::lround(l.y0 * n)), d = std::max(1, int(std::lround(l.w * n)));
            c.Blit(*im, x, y, d, d, l.alpha, tint);
        }
        if (!any) return false;
        return send(c);
    }
    if (k.rfind("wt:", 0) == 0) {  // wt:<gen>:<level>:<tx>:<ty>: a detail tile of the world map (kTilePx), its islands smoothed
        unsigned long long gen = 0;
        int lv = 0, tx = 0, ty = 0;
        if (std::sscanf(k.c_str() + 3, "%llu:%d:%d:%d", &gen, &lv, &tx, &ty) != 4 || lv < kTileLv0 || lv >= kTileLv0 + kTileLevels) return false;
        std::vector<MapFrame::Isl> isl;
        {
            std::lock_guard<std::mutex> tk(in->tiles.mu);
            if (gen != in->tiles.gen) return false;
            isl = in->tiles.isl;
        }
        const double size = kWorldN / double(1 << lv), scale = kTilePx / size, x0 = tx * size, ytop = (ty + 1) * size;
        ffr::Canvas c(kTilePx, kTilePx);
        bool missing = false;
        for (auto& b : isl) {
            const double h = b.side / 2;
            if (b.cx + h <= x0 || b.cx - h >= x0 + size || b.cy + h <= ytop - size || b.cy - h >= ytop) continue;
            // the tile's pixel grid is the world's at this level (x0 * scale is a whole number of tiles), so neighbours meet exactly
            const long long ax = std::llround(b.cx * scale - h * scale), ay = std::llround((kWorldN - b.cy) * scale - h * scale);
            const int dx = int(ax - std::llround(x0 * scale)), dy = int(ay - std::llround((kWorldN - ytop) * scale));
            const int d = std::max(1, int(std::llround(b.side * scale)));
            // Drawn much smaller than the capture, a bilinear blit would skip texels and shimmer: halve it first (2x2 boxes) until
            // it is less than twice the size drawn (the halves are kept: the capture itself is then not read again for a small one)
            auto& mips = in->tiles.mips[b.tex];
            size_t level = 0;  // (0 the capture, m its m-th half)
            while (level < mips.size() && mips[level].w >= d) ++level;
            const ffr::Image* src = level ? &mips[level - 1] : img(b.tex);
            if (!src) { missing = true; continue; }
            for (size_t m = level; src->w >= 2 * d && src->w >= 4; ++m) {
                if (mips.size() <= m) {
                    if (in->tiles.mips.size() > 32) break;  // (bounded: a handful of islands)
                    const ffr::Image& a = *src;
                    ffr::Image hlf;
                    hlf.w = a.w / 2, hlf.h = a.h / 2, hlf.rgba.resize(size_t(hlf.w) * hlf.h * 4);
                    for (int y = 0; y < hlf.h; ++y)
                        for (int x = 0; x < hlf.w; ++x) {
                            const uint8_t* q[4] = {&a.rgba[(size_t(2 * y) * a.w + 2 * x) * 4], &a.rgba[(size_t(2 * y) * a.w + 2 * x + 1) * 4],
                                                   &a.rgba[(size_t(2 * y + 1) * a.w + 2 * x) * 4], &a.rgba[(size_t(2 * y + 1) * a.w + 2 * x + 1) * 4]};
                            uint8_t* o = &hlf.rgba[(size_t(y) * hlf.w + x) * 4];
                            const int as = q[0][3] + q[1][3] + q[2][3] + q[3][3];
                            for (int ch = 0; ch < 3; ++ch)  // (alpha-weighted, so the sea's transparent texels do not darken the coast)
                                o[ch] = as ? uint8_t((q[0][ch] * q[0][3] + q[1][ch] * q[1][3] + q[2][ch] * q[2][3] + q[3][ch] * q[3][3]) / as) : 0;
                            o[3] = uint8_t(as / 4);
                        }
                    mips.push_back(std::move(hlf));
                }
                src = &mips[m];
            }
            c.Blit(*src, dx, dy, d, d);
        }
        {
            std::lock_guard<std::mutex> tk(in->tiles.mu);
            if (gen != in->tiles.gen) return false;
            if (missing && ++in->tiles.misses[k] <= 8) return false;  // (the host asks again; after a while without it)
            in->tiles.made.insert(k);
        }
        return send(c);
    }
    if (k.rfind("alt:", 0) == 0 && k.size() > 6) {  // alt:<u|d>:<key>: that marker with the game's arrow up or down on it
        std::vector<uint8_t> px;
        uint32_t w = 0, h = 0;
        struct Cap { std::vector<uint8_t>* px; uint32_t *w, *h; } cap{&px, &w, &h};
        auto grab = [](void* r, uint32_t iw, uint32_t ih, const uint8_t* data, size_t n) {
            auto* c = static_cast<Cap*>(r);
            c->px->assign(data, data + n), *c->w = iw, *c->h = ih;
        };
        if (!MapPicture(in, k.substr(6), &cap, grab) || !w || !h || px.size() != size_t(w) * h * 4)
            return false;
        ffr::Canvas c{int(w), int(h)};
        c.CopyFrom(px);
        // (an objective is drawn at 54 px, three quarters of the others' 72: its arrow grows by as much to keep its size on screen)
        const float share = k.compare(6, 4, "goal") == 0 ? 0.46f / 0.75f : 0.46f;
        const int s = int(std::min(w, h) * share), x = int(w) - s, y = 0;
        c.Disc(x + s / 2.f, y + s / 2.f, s * 0.5f, ffr::C(0xA0000000));
        if (const ffr::Image* a = img(std::string("FFRS/Content/UI/Textures/Icon/Menu/Icon_quest_") + (k[4] == 'u' ? "up" : "down") + ".uasset"))
            c.Blit(*a, x, y, s, s);
        return send(c);
    }
    if (k.rfind("area:", 0) == 0) {  // area:<fraction of the square>: a circle the world map draws around a spot, as the game's
        const float frac = std::clamp(float(std::atof(k.c_str() + 5)), 0.02f, 1.f);
        const int n = kAreaPx;
        const float r = std::max(3.f, frac * n / 2 - 3);
        const ffr::Rgba ring = ffr::C(0xFFF5CE3E), fill = ffr::C(0x7BFFEFA6);  // a yellow ring over a light yellow wash
        std::vector<uint8_t> px(size_t(n) * n * 4, 0);
        const float lo = n / 2.f - r - 3, hi = n / 2.f + r + 3;
        for (int j = std::max(0, int(lo)); j < std::min(n, int(hi) + 1); ++j)
            for (int i = std::max(0, int(lo)); i < std::min(n, int(hi) + 1); ++i) {
                const float d = std::hypot(i + .5f - n / 2.f, j + .5f - n / 2.f);
                const float in_c = std::clamp(r - d + .5f, 0.f, 1.f);           // inside the circle
                const float edge = std::clamp(1.6f - std::fabs(d - (r - 1.2f)), 0.f, 1.f);  // the ring, about 3 px
                const float fa = fill.a / 255.f * in_c, ea = edge;
                const float a = ea + fa * (1 - ea);
                if (a <= 0.004f) continue;
                uint8_t* p = &px[(size_t(j) * n + i) * 4];
                auto mix = [&](uint8_t e, uint8_t f2) { return uint8_t((e * ea + f2 * fa * (1 - ea)) / a + .5f); };
                p[0] = mix(ring.r, fill.r), p[1] = mix(ring.g, fill.g), p[2] = mix(ring.b, fill.b), p[3] = uint8_t(a * 255 + .5f);
            }
        ffr::Canvas c(n, n);
        c.CopyFrom(px);
        return send(c);
    }
    if (k.rfind("pulse:", 0) == 0) {  // pulse:<RRGGBB>: the encounter sensor's ring at its full size (the host grows and fades it)
        unsigned rgb = 0;
        if (std::sscanf(k.c_str() + 6, "%6x", &rgb) != 1) return false;
        const int n = kPulsePx;
        const float r = n / 2.f - 10;  // the ring near the edge, with room for its glow
        const float cr = float(rgb >> 16), cg = float((rgb >> 8) & 0xFF), cb = float(rgb & 0xFF);
        std::vector<uint8_t> px(size_t(n) * n * 4, 0);
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) {
                const float d = std::hypot(i + .5f - n / 2.f, j + .5f - n / 2.f);
                const float core = std::exp(-((d - r) * (d - r)) / (2 * 2.2f * 2.2f));   // a crisp ring
                const float glow = 0.45f * std::exp(-((d - r) * (d - r)) / (2 * 7.f * 7.f));  // its soft halo
                const float fill = d < r ? 0.16f * std::pow(d / r, 2.f) : 0;            // a faint wash, brightest at the ring
                const float a = std::clamp(core + glow + fill, 0.f, 1.f);
                if (a <= 0.004f) continue;
                uint8_t* p = &px[(size_t(j) * n + i) * 4];
                // the ring's middle whitened a little, so it reads as light over the map
                const float w = 0.35f * core;
                p[0] = uint8_t(cr + (255 - cr) * w), p[1] = uint8_t(cg + (255 - cg) * w), p[2] = uint8_t(cb + (255 - cb) * w);
                p[3] = uint8_t(a * 255 + .5f);
            }
        ffr::Canvas c(n, n);
        c.CopyFrom(px);
        return send(c);
    }
    if (k.rfind("btn:", 0) == 0) {  // a round map button: zoom in, zoom out
        ffr::Canvas c(96, 96);
        const bool gray = k.rfind("btn:hud_auto", 0) == 0;
        c.Disc(48, 48, 44, gray ? ffr::C(0xFFACACAC) : ffr::C(0xFF5EC4E6));
        c.Disc(48, 48, 41, gray ? ffr::C(0xF01B1B1B) : ffr::C(0xF0101E28));
        const ffr::Rgba ink = ffr::C(0xFFF2F5F7);
        const std::string b = k.substr(4);
        if (b == "in" || b == "out") c.Fill(28, 45, 40, 6, ink);
        if (b == "in") c.Fill(45, 28, 6, 40, ink);
        if (b == "home" || b == "home_on") {
            // home_on: the map follows the player (a gold rim, the sight lit); home: they looked away (a dim sight to tap back)
            const bool on = b == "home_on";
            const ffr::Rgba sight = on ? ffr::C(0xFFFFE7A0) : ffr::C(0xFF8A99A6), dot = on ? ffr::C(0xFFE6C36B) : ffr::C(0xFF5A6875);
            if (on) {
                c.Disc(48, 48, 44, ffr::C(0xFFE6C36B));
                c.Disc(48, 48, 41, ffr::C(0xF0182A36));
            }
            c.Disc(48, 48, 20, sight);
            c.Disc(48, 48, 15, ffr::C(0xF0101E28));
            c.Disc(48, 48, 7, dot);
            c.Fill(46, 18, 4, 12, sight), c.Fill(46, 66, 4, 12, sight), c.Fill(18, 46, 12, 4, sight), c.Fill(66, 46, 12, 4, sight);
        }
        if (b.rfind("hud", 0) == 0) {  // the game's minimap: hud (shown), hud_off (hidden: struck through), hud_na (no field HUD);
            // ":dim": the switch can't be pressed now (a menu, a talk, a battle): dimmed, as it stands
            const bool dim = b.size() > 4 && b.compare(b.size() - 4, 4, ":dim") == 0;
            const bool off = b.rfind("hud_off", 0) == 0, na = b.rfind("hud_na", 0) == 0 || dim;
            const ffr::Rgba fg = na ? ffr::C(0xFF6A7884) : ink, bgc = ffr::C(0xF0101E28);
            const ffr::Rgba face = ffr::C(0xFF1E3A4C);
            c.Disc(48, 48, 24, fg);  // a round minimap with the player's arrow in it
            c.Disc(48, 48, 20, face);
            c.Triangle(48, 34, 39, 58, 57, 58, na ? fg : ffr::C(0xFFE6C36B));
            c.Triangle(48, 52, 41, 58, 55, 58, face);
            if (off)  // a stroke from the upper left to the lower right, on a dark edge so it reads over the icon
                for (int i = -3; i <= 3; ++i) {
                    const float w = std::abs(i) == 3 ? 0.f : 1.f;
                    c.Triangle(24 + i, 22 - i, 74 + i, 72 - i, 72 + i, 74 - i, w ? ffr::C(0xFFFF6B5E) : bgc);
                }
        }
        return send(c);
    }
    // a small blue badge on a gold one's lower right: a place both the story and a side quest lead to
    auto side_badge = [&](ffr::Canvas& c, float cx, float cy, float r) {
        c.Disc(cx, cy, r + 4, ffr::C(0x90000000));
        c.Disc(cx, cy, r, kBlue);
        c.Disc(cx, cy, r * 0.74f, ffr::C(0xF0182C3A));
        c.Fill(int(cx - r * 0.12f), int(cy - r * 0.5f), int(r * 0.24f) + 1, int(r * 0.55f), ffr::C(0xFFF2F5F7));
        c.Fill(int(cx - r * 0.12f), int(cy + r * 0.18f), int(r * 0.24f) + 1, int(r * 0.24f) + 1, ffr::C(0xFFF2F5F7));
    };
    // The quest icons the game's own minimap shows over a quest's NPC (DT_QuestIcon: UI.Common.Quest.Icon.Main, .Sub, .Sub.Preferred,
    // .Sub.Available)
    auto quest_icon = [&](char kind) -> const ffr::Image* {
        const char* n = kind == 'm' ? "ICON_Menu_MainStory" : kind == 'p' ? "ICON_Menu_PriorityStory" : kind == 'a' ? "ICON_Menu_NoOrderStory" : "ICON_Menu_SubStory";
        return img(std::string("FFRS/Content/UI/Textures/Icon/Menu/") + n + ".uasset");
    };
    if (k == "goal" || k == "goal:side" || k == "goal:both" || k == "goal:pref" || k == "goal:avail") {  // the game's quest icon as it draws it
        ffr::Canvas c(128, 128);
        const bool both = k == "goal:both", main = k == "goal" || both;
        const ffr::Image* ic = quest_icon(main ? 'm' : k == "goal:pref" ? 'p' : k == "goal:avail" ? 'a' : 's');
        if (ic) {
            if (main)  // the story's ripple (MI_MainQuestRipples): a soft gold glow around it
                for (int r = 62; r >= 44; r -= 6) c.Disc(64, 64, float(r), ffr::C(0x1CE6C36B));
            c.Blit(*ic, 16, 16, 96, 96);  // (the game's icon has its own dark edge: drawn as it is)
            if (both)
                if (const ffr::Image* side = quest_icon('s')) c.Blit(*side, 76, 76, 52, 52);
            return send(c);
        }
        // (without the game's icon: the earlier badge)
        const float r = both ? 46.f : 54.f, cx = both ? 56.f : 64.f;
        c.Disc(cx, cx, r + 6, ffr::C(0x60000000));
        c.Disc(cx, cx, r, main ? kGold : kBlue);
        c.Disc(cx, cx, r - 7, ffr::C(0xF0182C3A));
        const int is = int(r * 1.48f);
        if (const ffr::Image* ck = img("FFRS/Content/UI/Textures/Icon/MAP/ICON_MAP_L_Check.uasset")) c.Blit(*ck, int(cx) - is / 2, int(cx) - is / 2, is, is);
        if (both) side_badge(c, 100, 100, 22);
        return send(c);
    }
    if (k.rfind("cur:", 0) == 0 && k.size() >= 5) {  // cur:<0 free | 1 on a place>: the world map's cursor (a 120 px square)
        ffr::Canvas c(120, 120);
        const bool on = k[4] == '1';
        const ffr::Rgba col = on ? kGold : ffr::C(0xFF5EC4E6), shade = ffr::C(0x90000000);
        const float r = on ? 38.f : 22.f;  // on a place: around its pin (60 px)
        c.Ring(60, 60, r - 3.5f, r + 3.5f, shade);
        c.Ring(60, 60, r - 2.f, r + 2.f, col);
        for (int q = 0; q < 4; ++q) {  // four ticks pointing in, as a sight
            const double a = q * M_PI / 2 + (on ? M_PI / 4 : 0), ux = std::cos(a), uy = std::sin(a);
            const float o = r + (on ? 16.f : 18.f), in_ = r + 4.f, w = on ? 9.f : 7.f;
            c.Triangle(float(60 + ux * (o + 2)) - float(uy) * (w + 2), float(60 + uy * (o + 2)) + float(ux) * (w + 2),
                       float(60 + ux * (o + 2)) + float(uy) * (w + 2), float(60 + uy * (o + 2)) - float(ux) * (w + 2),
                       float(60 + ux * (in_ - 2)), float(60 + uy * (in_ - 2)), shade);
            c.Triangle(float(60 + ux * o) - float(uy) * w, float(60 + uy * o) + float(ux) * w, float(60 + ux * o) + float(uy) * w,
                       float(60 + uy * o) - float(ux) * w, float(60 + ux * in_), float(60 + uy * in_), col);
        }
        if (!on) c.Disc(60, 60, 5.f, shade), c.Disc(60, 60, 3.5f, col);
        return send(c);
    }
    if (k.rfind("arrow:", 0) == 0 && k.size() >= 9) {  // arrow:<m|s|p|b (main, side, tracked side, both)>:<15 degree step, 0 = right, clockwise>
        const ffr::Rgba col = k[6] == 's' || k[6] == 'p' ? kBlue : kGold;
        const double rad = std::atoi(k.c_str() + 8) * 15 * M_PI / 180, ux = std::cos(rad), uy = std::sin(rad);
        ffr::Canvas c(128, 128);
        auto tri = [&](double tip, double back, double half, ffr::Rgba cc) {  // a point toward the objective
            c.Triangle(float(64 + ux * tip), float(64 + uy * tip), float(64 + ux * back - uy * half), float(64 + uy * back + ux * half),
                       float(64 + ux * back + uy * half), float(64 + uy * back - ux * half), cc);
        };
        tri(63, 20, 30, ffr::C(0x70000000));
        tri(58, 24, 24, col);
        c.Disc(64, 64, 34, ffr::C(0x70000000));
        c.Disc(64, 64, 31, col);
        c.Disc(64, 64, 26, ffr::C(0xF0182C3A));
        if (const ffr::Image* qi = quest_icon(k[6] == 'b' ? 'm' : k[6])) c.Blit(*qi, 36, 36, 56, 56);  // the game's quest icon inside
        else if (const ffr::Image* ic = img("FFRS/Content/UI/Textures/Icon/MAP/ICON_MAP_L_Check.uasset")) c.Blit(*ic, 38, 38, 52, 52);
        else c.Fill(60, 46, 8, 22, ffr::C(0xFFF2F5F7)), c.Fill(60, 72, 8, 8, ffr::C(0xFFF2F5F7));
        if (k[6] == 'b') side_badge(c, 64 - float(ux) * 30 + float(uy) * 22, 64 - float(uy) * 30 - float(ux) * 22, 15);  // behind, off to one side
        return send(c);
    }
    // The world map's places, the scope switch, Back and the place card: the game's map palette (deep navy, its light blue
    // frame, gold for the player and what can be done)
    const ffr::Rgba kInk = ffr::C(0xFFF2F5F7), kNavy = ffr::C(0xFF101E28), kFrameBlue = ffr::C(0xFF5EC4E6), kDim = ffr::C(0xFF8A99A6);
    const ffr::Rgba kSpoil = ffr::C(0xFFB2A5D4);  // a spoiler: a place the game does not show yet (lavender)
    auto pill = [](ffr::Canvas& c, float x, float y, float w, float h, ffr::Rgba col) {
        const float r = h / 2;
        c.Disc(x + r, y + r, r, col);
        c.Disc(x + w - r, y + r, r, col);
        c.Fill(int(x + r), int(y), int(w - 2 * r), int(h), col);
    };
    auto field = [&](const std::string& key, int n) {  // the n-th ':' separated field of key; the last takes the rest
        size_t a = 0;
        for (int i = 0; i < n && a != std::string::npos; ++i) a = key.find(':', a), a = a == std::string::npos ? a : a + 1;
        if (a == std::string::npos) return std::string();
        return key.substr(a);
    };
    auto upto = [](const std::string& v) { const size_t c = v.find(':'); return c == std::string::npos ? v : v.substr(0, c); };
    // the game's map icon for a kind of place: c a dungeon (its cave), s a shrine, t a town
    auto place_icon = [&](char ic) {
        return img(std::string("FFRS/Content/UI/Textures/Icon/MAP/ICON_MAP_L_") +
                   (ic == 'c' ? "Cave" : ic == 's' ? "Shrine" : ic == 'o' ? "ColosseumRank" : "Town") + ".uasset");
    };
    if (k.rfind("lm:", 0) == 0 && k.size() >= 5) {  // lm:<h here | t can travel | d cannot><1 selected><icon>
        const char st = k[3];
        const bool sel = k[4] == '1';
        const char icon = k.size() > 5 ? k[5] : 't';
        ffr::Canvas c(112, 112);
        const ffr::Rgba ring = st == 'h' ? kGold : st == 't' ? kFrameBlue : st == 'u' ? kSpoil : kDim;
        if (sel) c.Disc(56, 56, 54, ffr::C(0xC0F2F5F7));
        c.Disc(56, 56, 46, ffr::C(0x90000000));
        c.Disc(56, 56, 42, ring);
        c.Disc(56, 56, 36, st == 'd' || st == 'u' ? ffr::C(0xFF1A2630) : kNavy);
        if (const ffr::Image* ic = place_icon(icon)) c.Blit(*ic, 22, 22, 68, 68, st == 'd' ? 0.45f : st == 'u' ? 0.7f : 1.f);
        else c.Disc(56, 56, 14, ring);
        if (k.size() > 7 && k[6] == ':') {  // :<left> or :c: what it holds that the map shows, in a bubble at its top right
            const std::string b = k.substr(7);
            const bool done = b == "c";
            c.Disc(88, 24, 22, kNavy);
            c.Disc(88, 24, 19, done ? ffr::C(0xFF8C8C8C) : kGold);
            if (done) {  // a check
                c.Triangle(76, 24, 81, 19, 88, 31, kNavy), c.Triangle(81, 34, 76, 24, 88, 31, kNavy);
                c.Triangle(84, 30, 97, 15, 101, 19, kNavy), c.Triangle(84, 30, 101, 19, 88, 34, kNavy);
            } else {
                c.Text(in->assets.bold, b, 88, 33, b.size() > 1 ? 22.f : 26.f, kNavy, ffr::Align::Center);
            }
        }
        return send(c);
    }
    if ((k.rfind("lmn:", 0) == 0 || k.rfind("lms:", 0) == 0) && k.size() > 6) {  // lmn | lms:<h | t | u | d>:<name>: a place's name tag, under its pin (centred)
        const char st = k[4];
        const std::string name = k.substr(6);
        const int n = k[2] == 's' ? kTagSmall : kTagLarge;  // square (the host's markers are); the pin (60 px) sits at the centre, the tag just below it
        ffr::Canvas c(n, n);
        const ffr::Font& f = in->assets.bold;
        const float px = 22, tw = std::min(float(n - 28), f.Measure(name, px));
        const float w = tw + 24, h = 32, x = (n - w) / 2, y = n / 2 + 34;
        const ffr::Rgba ink = st == 'h' ? kGold : st == 't' ? kInk : st == 'u' ? kSpoil : kDim;
        pill(c, x - 2, y - 2, w + 4, h + 4, ffr::C(0x90000000));
        pill(c, x, y, w, h, ffr::C(0xE0101E28));
        c.Text(f, name, n / 2.f, y + 23, px, ink, ffr::Align::Center, float(n - 28));
        return send(c);
    }
    if (k.rfind("scope:", 0) == 0) {  // scope:<1 world shown | 0 the place>:<place name>: World > Village of Kol
        const bool world = field(k, 1).rfind("1", 0) == 0;
        const std::string place = field(k, 2);
        const int w = 560, h = 84, split = 196;
        ffr::Canvas c(w, h);
        pill(c, 0, 0, w, h, kFrameBlue);
        pill(c, 2, 2, w - 4, h - 4, kNavy);
        if (world) pill(c, 6, 6, split - 6, h - 12, kGold);
        else pill(c, split + 22, 6, w - split - 28, h - 12, kGold);
        const ffr::Font& f = in->assets.bold;
        c.Text(f, "World", split / 2 + 3, 53, 31, world ? kNavy : kInk, ffr::Align::Center);
        c.Triangle(split + 4, 32, split + 4, 52, split + 15, 42, kDim);  // the breadcrumb's chevron: the place is in the world
        c.Text(f, place, (split + 22 + w - 6) / 2, 53, 31, world ? kInk : kNavy, ffr::Align::Center, float(w - split - 60));
        return send(c);
    }
    if (k.rfind("back:", 0) == 0) {  // back:<place name>: the way back to the player
        const int w = 420, h = 88;
        ffr::Canvas c(w, h);
        pill(c, 0, 0, w, h, ffr::C(0xFF8A6A1E));
        pill(c, 3, 3, w - 6, h - 6, kGold);
        c.Triangle(30, 44, 48, 30, 48, 58, kNavy);  // an arrow pointing back
        c.Fill(46, 39, 18, 10, kNavy);
        c.Text(in->assets.bold, "Back to " + field(k, 1), 80, 55, 31, kNavy, ffr::Align::Left, float(w - 104));
        return send(c);
    }
    // pickup:<style><state: 1 selected, 2 collected>:<icon>: a pickup's pin. loot:<style><C collected, N not, ? unknown>:<icon>:
    // <radar upgrade, 0 none>:<amount>:<name>: its card at the foot of the map
    if (k.rfind("pickup:", 0) == 0 || k.rfind("loot:", 0) == 0) {
        const bool pin = k[0] == 'p';
        const std::string spec = upto(field(k, 1));
        const LootStyle* style = spec.size() == 2 ? LootStyleOf(spec[0]) : nullptr;
        const unsigned icon = unsigned(std::atoi(upto(field(k, 2)).c_str()));
        if (!style || icon >= unsigned(ffr::LootIcon::Count)) return false;
        const bool collected = pin ? ((spec[1] - '0') & 2) != 0 : spec[1] == 'C';
        const ffr::Rgba edge = collected ? ffr::C(0xFF8C8C8C) : ffr::C(style->argb);
        auto badge = [&](ffr::Canvas& c, int x, int y, int r, bool selected) {
            c.Disc(x, y, r + 5, selected ? kGold : kNavy);
            c.Disc(x, y, r, edge);
            c.Disc(x, y, r - 3, collected ? ffr::C(0xFF2E3338) : kNavy);
            DrawLootSymbol(c, in->assets, ffr::LootIcon(icon), x, y, r * 52 / 31);
            if (collected) c.Disc(x, y, r - 3, ffr::C(0x8C1A1E22));  // (greyed: a veil over the symbol)
        };
        if (pin) {
            ffr::Canvas c(96, 96);
            badge(c, 48, 48, 31, ((spec[1] - '0') & 1) != 0);
            return send(c);
        }
        const int w = 620, h = 124;
        ffr::Canvas c(w, h);
        c.Fill(0, 0, w, h, edge);
        c.Fill(2, 2, w - 4, h - 4, ffr::C(0xFF0E1A23));
        c.GradientV(2, 2, w - 4, h / 2, ffr::C(0xFF1B2C38), ffr::C(0xFF0E1A23));
        badge(c, 62, 62, 34, false);
        const int radar = std::atoi(upto(field(k, 3)).c_str()), amount = std::atoi(upto(field(k, 4)).c_str());
        const std::string name = field(k, 5), count = amount > 1 ? "  \xC3\x97" + std::to_string(amount) : std::string();
        const ffr::Font& title = in->assets.title.ok() ? in->assets.title : in->assets.bold;
        const ffr::Font& digits = title.Has(0xD7) ? title : in->assets.bold;  // (the game's title face has no multiplication sign)
        std::string sub = style->label;
        if (spec[1] == 'C') sub += "  \xC2\xB7  Collected";
        else if (spec[1] == 'N') sub += "  \xC2\xB7  Not collected yet";
        std::string need;  // (the radar's upgrades: Valuables 27006 to 27008)
        if (radar >= 1 && radar <= 3) {
            need = std::string("Needs the radar's ") + (radar == 1 ? "first" : radar == 2 ? "second" : "third") + " upgrade";
            const std::string part = ffr::GameItemName(Words(in), 27005 + radar);
            if (!part.empty()) need += " (" + part + ")";
        }
        const int ty = !need.empty() ? 46 : 58;
        const float count_w = count.empty() ? 0 : digits.Measure(count, 34);
        const float name_w = c.Text(title, name, 118, ty, 34, collected ? kDim : kInk, ffr::Align::Left, float(w - 118 - 24) - count_w);
        if (!count.empty()) c.Text(digits, count, 118 + name_w, ty, 34, collected ? kDim : kInk, ffr::Align::Left);
        c.Text(in->assets.regular, sub, 118, ty + 34, 24, kDim, ffr::Align::Left, float(w - 118 - 24));
        if (!need.empty()) c.Text(in->assets.regular, need, 118, ty + 64, 22, kGold, ffr::Align::Left, float(w - 118 - 24));
        return send(c);
    }
    if (k.rfind("inside:", 0) == 0 && k.size() > 9) {  // inside:<list open 0 | 1>:<key><collected | ?>/<count>[=<name>],...: the row
        // over a place's card, what it holds; on its right, its list's button
        const int w = 620, h = kInsideBarH, mid = h / 2;
        ffr::Canvas c(w, h);
        c.Fill(0, 0, w, h, kFrameBlue);
        c.Fill(2, 2, w - 4, h - 2, ffr::C(0xFF0E1A23));
        c.GradientV(2, 2, w - 4, h - 2, ffr::C(0xFF1B2C38), ffr::C(0xFF0E1A23));
        const bool open = k[7] == '1';
        {  // the list's button, as the card's: Show all (opens it, above), Hide
            const int bw = 200, bh = 64, bx = w - 216, by = mid - bh / 2 + 1;
            pill(c, float(bx), float(by), float(bw), float(bh), kFrameBlue);
            pill(c, float(bx + 3), float(by + 3), float(bw - 6), float(bh - 6), kNavy);
            c.Text(in->assets.bold, open ? "Hide" : "Show all", bx + bw / 2 - 16, by + bh / 2 + 10, 28, kInk, ffr::Align::Center);
            const float ax = float(bx + bw - 34), ay = float(by + bh / 2);
            if (open) c.Triangle(ax - 11, ay - 6, ax + 11, ay - 6, ax, ay + 8, kFrameBlue);
            else c.Triangle(ax - 11, ay + 7, ax + 11, ay + 7, ax, ay - 7, kFrameBlue);
        }
        float x = 18;
        size_t at = 9;
        c.SetClip(2, 2, w - 224, h - 2);  // (short of the button)
        while (at < k.size() && x < w - 260) {
            size_t end = k.find(',', at);
            if (end == std::string::npos) end = k.size();
            const std::string t = k.substr(at, end - at);
            at = end + 1;
            const LootStyle* sty = t.empty() ? nullptr : LootStyleOf(t[0]);
            const size_t slash = t.find('/'), eq = t.find('=');
            if (!sty || slash == std::string::npos) continue;
            const std::string got = t.substr(1, slash - 1), n = t.substr(slash + 1, eq == std::string::npos ? std::string::npos : eq - slash - 1);
            const bool all = got != "?" && got == n;
            static constexpr std::pair<char, ffr::LootIcon> kIcon[] = {
                {'I', ffr::LootIcon::Potion}, {'E', ffr::LootIcon::Accessory}, {'C', ffr::LootIcon::Key}, {'S', ffr::LootIcon::Tablet},
                {'R', ffr::LootIcon::Item}, {'V', ffr::LootIcon::Vision}, {'P', ffr::LootIcon::Pot}};
            ffr::LootIcon icon = ffr::LootIcon::Item;
            for (auto& [kk, ic] : kIcon) if (kk == sty->key) icon = ic;
            c.Disc(x + 21, float(mid), 22, all ? ffr::C(0xFF8C8C8C) : ffr::C(sty->argb));
            c.Disc(x + 21, float(mid), 19, all ? ffr::C(0xFF2E3338) : kNavy);
            if (sty->key == 'C') DrawChest(c, int(x + 21), mid, 31, all);
            else DrawLootSymbol(c, in->assets, icon, int(x + 21), mid, 31);
            x += 50;
            // a Vision Crystal: its name; else how many (collected of how many, where the save says)
            const std::string label = eq != std::string::npos ? t.substr(eq + 1) : got == "?" ? "\xC3\x97" + n : got + "/" + n;
            const float room = float(w - 232) - x, tw = std::min(room, in->assets.bold.Measure(label, 27));
            if (room > 20) c.Text(in->assets.bold, label, x, float(mid + 10), 27, all ? kDim : kInk, ffr::Align::Left, room);
            x += tw + 16;
        }
        c.ResetClip();
        return send(c);
    }
    // The Inside list. inp:<collected>:<known of them>:<count>:<rows | ->:<place>: its panel; rows (a list that fits: drawn in it,
    // the panel as tall as they need, at the foot of its square over the Inside row): r<index in kFloorCollectibles>.<1 collected |
    // 0 not | -1 unknown> or h<area> (hUnmapped: what has no spot), '|' between; - (a list that scrolls): the full panel, its rows the host's (inh:Area <n>,
    // inr:<index>:<state>: a section's heading, a pickup's row).
    auto inside_row = [&](ffr::Canvas& c, int ox, int oy, const std::string& tok) {
        if (tok.empty()) return false;
        if (tok[0] == 'f') {
            c.Text(in->assets.bold, "Search result", ox + 18, oy + kInsideRowH - 20, 22, kGold, ffr::Align::Left);
            c.Fill(ox + 18, oy + kInsideRowH - 8, kInsideW - 40, 1, ffr::C(0x80E6C36B));
            return true;
        }
        if (tok[0] == 'h') {
            const std::string label = tok == "hUnmapped" ? std::string("Not on the map") : "Area " + tok.substr(1);
            c.Text(in->assets.bold, label, ox + 18, oy + kInsideRowH - 20, 22, kGold, ffr::Align::Left);
            c.Fill(ox + 18, oy + kInsideRowH - 8, kInsideW - 40, 1, ffr::C(0x80E6C36B));
            return true;
        }
        const size_t dot = tok.find('.');
        if (tok[0] != 'r' || dot == std::string::npos) return false;
        const int idx = std::atoi(tok.c_str() + 1), got = std::atoi(tok.c_str() + dot + 1);
        if (idx < 0 || size_t(idx) >= std::size(ffr::kFloorCollectibles)) return false;
        const ffr::FloorCollectible& fc = ffr::kFloorCollectibles[idx];
        const ffr::Collectible& it = fc.item;
        const LootStyle& sty = LootStyleOf(it.kind);
        const bool done = got == 1;
        const int cy = oy + kInsideRowH / 2;
        if (tok.back() == '*') {  // (the search result: lit)
            c.Fill(ox + 10, oy + 2, kInsideW - 26, kInsideRowH - 4, ffr::C(0xFF2A3326));
            c.Fill(ox + 10, oy + 2, 4, kInsideRowH - 4, kGold);
        }
        c.Fill(ox + 14, oy + kInsideRowH - 1, kInsideW - 32, 1, ffr::C(0xFF22323E));
        c.Disc(ox + 46, cy, 26, done ? ffr::C(0xFF8C8C8C) : ffr::C(sty.argb));
        c.Disc(ox + 46, cy, 23, done ? ffr::C(0xFF2E3338) : kNavy);
        DrawLootSymbol(c, in->assets, it.icon, ox + 46, cy, 38);
        std::string name = LootName(in, it);
        if (it.amount > 1) name += "  \xC3\x97" + std::to_string(it.amount);
        const char* status = got == 1 ? "Collected" : got == 0 ? "Not collected" : "";
        const float sw = *status ? in->assets.regular.Measure(status, 21) : 0;
        const bool kind = it.kind != ffr::kTabletShards;  // (a Tablet Shard is named as its kind: one line)
        c.Text(in->assets.bold, name, ox + 88, oy + (kind ? 38 : 50), 27, done ? kDim : kInk, ffr::Align::Left, kInsideW - 120 - sw);
        if (kind) c.Text(in->assets.regular, fc.how ? fc.how : sty.label, ox + 88, oy + 65, 20, kDim, ffr::Align::Left, kInsideW - 120 - sw);
        if (*status) c.Text(in->assets.regular, status, ox + kInsideW - 28 - sw, oy + 50, 21, done ? kDim : kGold, ffr::Align::Left);
        return true;
    };
    if (k.rfind("inp:", 0) == 0) {
        const int have = std::atoi(upto(field(k, 1)).c_str()), sure = std::atoi(upto(field(k, 2)).c_str()), n = std::atoi(upto(field(k, 3)).c_str());
        const std::string rows = upto(field(k, 4));
        std::vector<std::string> toks;
        if (rows != "-")
            for (size_t at = 0; at <= rows.size();) {
                size_t end = rows.find('|', at);
                if (end == std::string::npos) end = rows.size();
                toks.push_back(rows.substr(at, end - at));
                at = end + 1;
            }
        const int ph = toks.empty() ? kInsideH : std::min(kInsideH, kInsideHeadH + int(toks.size()) * kInsideRowH + 8);
        const int y0 = kInsideH - ph;  // (a short list: the panel at the foot, over the Inside row)
        ffr::Canvas c(kInsideW, kInsideH);
        c.Fill(0, y0, kInsideW, ph, ffr::C(0xFF0E1A23));
        c.Frame(0, y0, kInsideW, ph, 2, kFrameBlue);
        const ffr::Font& title = in->assets.title.ok() ? in->assets.title : in->assets.bold;
        const std::string count = sure > 0 ? std::to_string(have) + " of " + std::to_string(sure) + " collected" : std::to_string(n) + (n == 1 ? " item" : " items");
        const float cw = in->assets.regular.Measure(count, 22);
        c.Text(title, field(k, 5), 20, y0 + 49, 32, kGold, ffr::Align::Left, kInsideW - 60 - cw);
        c.Text(in->assets.regular, count, kInsideW - 20 - cw, y0 + 47, 22, kDim, ffr::Align::Left);
        c.Fill(14, y0 + kInsideHeadH - 2, kInsideW - 28, 1, ffr::C(0xFF2A3A46));
        for (size_t i = 0; i < toks.size(); ++i) inside_row(c, 2, y0 + kInsideHeadH + int(i) * kInsideRowH, toks[i]);
        return send(c);
    }
    // A floor's preview in the Inside list's panel: inv:<pickup>:<state>:<area>:<areas>:<n>:<of>:<the floor's pickups the map shows,
    // index.state | ..>:<place>. Its row as the list draws it, then its floor's picture (the capture, in the game's land colour as on
    // the town map), framed on the land and the pickups, each a pin in its kind's colour, the chosen one large.
    if (k.rfind("inv:", 0) == 0) {
        const int sel = std::atoi(upto(field(k, 1)).c_str()), got = std::atoi(upto(field(k, 2)).c_str());
        const int area = std::atoi(upto(field(k, 3)).c_str()), areas = std::atoi(upto(field(k, 4)).c_str());
        const int pos = std::atoi(upto(field(k, 5)).c_str()), of = std::atoi(upto(field(k, 6)).c_str());
        const std::string there = upto(field(k, 7)), place = field(k, 8);
        if (sel < 0 || size_t(sel) >= std::size(ffr::kFloorCollectibles)) return false;
        const ffr::FloorCollectible& pv = ffr::kFloorCollectibles[sel];
        const ffr::Rgba line = ffr::C(0xFF2A3A46), key_bg = ffr::C(0xFF1B2C38);
        ffr::Canvas c(kInsideW, kInsideH);
        c.Fill(0, 0, kInsideW, kInsideH, ffr::C(0xFF0E1A23));
        c.Frame(0, 0, kInsideW, kInsideH, 2, kFrameBlue);
        // the header: Back, the place, the previous and next pickup
        auto button = [&](const PanelRect& r, bool on) {
            c.Fill(r.x, r.y, r.w, r.h, on ? key_bg : ffr::C(0x80142836));
            c.Frame(r.x, r.y, r.w, r.h, 2, on ? line : ffr::C(0x602A3A46));
        };
        button(kPreviewBack, true);
        c.Triangle(kPreviewBack.x + 18.f, kPreviewBack.y + 32.f, kPreviewBack.x + 34.f, kPreviewBack.y + 18.f, kPreviewBack.x + 34.f, kPreviewBack.y + 46.f, kInk);
        c.Text(in->assets.bold, "List", kPreviewBack.x + 48.f, kPreviewBack.y + 42.f, 28, kInk, ffr::Align::Left);
        const bool prev = pos > 1, next = pos < of;
        button(kPreviewPrev, prev), button(kPreviewNext, next);
        {
            const float py = kPreviewPrev.y + kPreviewPrev.h / 2.f, lx = kPreviewPrev.x + kPreviewPrev.w / 2.f, rx = kPreviewNext.x + kPreviewNext.w / 2.f;
            c.Triangle(lx - 12, py, lx + 9, py - 17, lx + 9, py + 17, prev ? kInk : ffr::C(0xFF4A5A66));
            c.Triangle(rx + 12, py, rx - 9, py - 17, rx - 9, py + 17, next ? kInk : ffr::C(0xFF4A5A66));
        }
        const ffr::Font& title = in->assets.title.ok() ? in->assets.title : in->assets.bold;
        const float tx = kPreviewBack.x + kPreviewBack.w + 16.f, troom = float(kPreviewPrev.x - 12) - tx;
        c.Text(title, place, tx, 37, 26, kGold, ffr::Align::Left, troom);
        std::string sub = std::to_string(pos) + " of " + std::to_string(of);
        if (areas > 1 && area > 0) sub = "Area " + std::to_string(area) + "  \xC2\xB7  " + sub;
        c.Text(in->assets.regular, sub, tx, 62, 19, kDim, ffr::Align::Left, troom);
        c.Fill(14, kInsideHeadH - 2, kInsideW - 28, 1, line);
        inside_row(c, 2, kInsideHeadH, "r" + std::to_string(sel) + "." + std::to_string(got));
        // the floor
        const PanelRect& b = kPreviewBox;
        c.Fill(b.x, b.y, b.w, b.h, ffr::C(0xFF07121A));
        c.Frame(b.x, b.y, b.w, b.h, 1, line);
        if (!*pv.capture) {  // (no spot on the maps: somewhere in the place, or won as it says)
            const float mx = b.x + b.w / 2.f, my = b.y + b.h / 2.f;
            c.Text(in->assets.bold, "Not on the map", mx, my - 8, 26, kInk, ffr::Align::Center);
            c.Text(in->assets.regular, pv.how ? pv.how : "Somewhere in this place; its spot isn't on our maps", mx, my + 26, 21, kDim, ffr::Align::Center, float(b.w - 40));
            return send(c);
        }
        const std::string path = in->assets.CapturePath(pv.capture);
        const ffr::Image* im = path.empty() ? nullptr : img(path);
        if (!im || !im->ok()) {
            c.Text(in->assets.regular, "No map of this area", b.x + b.w / 2.f, b.y + b.h / 2.f + 8, 22, kDim, ffr::Align::Center);
            return send(c);
        }
        struct Pin { const ffr::Collectible* it; int got; bool chosen; };
        std::vector<Pin> pins;
        for (size_t at = 0; at <= there.size();) {
            size_t end = there.find('|', at);
            if (end == std::string::npos) end = there.size();
            const std::string t = there.substr(at, end - at);
            at = end + 1;
            const size_t dot = t.find('.');
            const int idx = dot == std::string::npos ? -1 : std::atoi(t.c_str());
            if (idx < 0 || size_t(idx) >= std::size(ffr::kFloorCollectibles)) continue;
            pins.push_back({&ffr::kFloorCollectibles[idx].item, std::atoi(t.c_str() + dot + 1), idx == sel});
        }
        // the land's bounds in the picture (its opaque pixels), and the pickups', with a margin
        double u0 = 1, v0 = 1, u1 = 0, v1 = 0;
        const int step = std::max(1, std::max(im->w, im->h) / 512);
        for (int y = 0; y < im->h; y += step)
            for (int x = 0; x < im->w; x += step)
                if (im->rgba[(size_t(y) * im->w + x) * 4 + 3] > 24) {
                    const double u = (x + .5) / im->w, v = (y + .5) / im->h;
                    u0 = std::min(u0, u), u1 = std::max(u1, u), v0 = std::min(v0, v), v1 = std::max(v1, v);
                }
        for (const Pin& p : pins) u0 = std::min(u0, double(p.it->x)), u1 = std::max(u1, double(p.it->x)), v0 = std::min(v0, double(p.it->y)), v1 = std::max(v1, double(p.it->y));
        if (u1 <= u0 || v1 <= v0) u0 = v0 = 0, u1 = v1 = 1;
        // (fitted inside the box less a pin's reach, so one at the land's edge shows whole; no closer than 2.5 of the picture's
        // pixels to one, so a small room stays sharp)
        const double reach = 34;
        const double side = std::min({(b.w - 2 * reach) / (u1 - u0), (b.h - 2 * reach) / (v1 - v0), 2.5 * std::max(im->w, im->h)});  // (the whole picture's side, px)
        const double ox = b.x + b.w / 2.0 - (u0 + u1) / 2 * side, oy = b.y + b.h / 2.0 - (v0 + v1) / 2 * side;
        auto srgb = [](double lin) {
            lin = std::clamp(lin, 0.0, 1.0);
            return uint8_t(std::lround((lin <= 0.0031308 ? 12.92 * lin : 1.055 * std::pow(lin, 1 / 2.4) - 0.055) * 255));
        };
        const double shade = 1.6;  // (brighter than the town map's: no art behind it here)
        c.SetClip(b.x + 1, b.y + 1, b.w - 2, b.h - 2);
        c.Blit(*im, int(std::lround(ox)), int(std::lround(oy)), int(std::lround(side)), int(std::lround(side)), 1.f,
               ffr::Rgba{srgb(0.13 * shade), srgb(0.099 * shade), srgb(0.041 * shade), 255});
        // the others first, small; the chosen one last, large, ringed in gold
        std::stable_sort(pins.begin(), pins.end(), [](const Pin& a, const Pin& p) { return !a.chosen && p.chosen; });
        for (const Pin& p : pins) {
            const float px = float(ox + p.it->x * side), py = float(oy + p.it->y * side);
            const LootStyle& sty = LootStyleOf(p.it->kind);
            const bool done = p.got == 1;
            const ffr::Rgba col = done ? ffr::C(0xFF8C8C8C) : ffr::C(sty.argb);
            if (!p.chosen) {
                c.Disc(px, py, 9, kNavy), c.Disc(px, py, 7, col);
                continue;
            }
            c.Disc(px, py, 27, ffr::C(0x90000000));
            c.Disc(px, py, 25, kGold);
            c.Disc(px, py, 21, col);
            c.Disc(px, py, 18, done ? ffr::C(0xFF2E3338) : kNavy);
            if (sty.key == 'C') DrawChest(c, int(px), int(py), 28, done);
            else DrawLootSymbol(c, in->assets, p.it->icon, int(px), int(py), 26);
        }
        c.ResetClip();
        return send(c);
    }
    if (k.rfind("inh:", 0) == 0 || k.rfind("inr:", 0) == 0 || k.rfind("inf:", 0) == 0) {
        const std::string tok = k[2] == 'f' ? std::string("f")
                              : k[2] == 'h' ? "h" + k.substr(4).substr(k.substr(4).rfind(' ') == std::string::npos ? 0 : k.substr(4).rfind(' ') + 1)
                                            : "r" + upto(field(k, 1)) + "." + upto(field(k, 2)) + (field(k, 3) == "s" ? "*" : "");
        ffr::Canvas c(kInsideW - 4, kInsideRowH);
        if (!inside_row(c, 0, 0, tok)) return false;
        return send(c);
    }
    // The search panel (search:<serial>): its query, the page of what matches, the keyboard; drawn from the panel's state (as its
    // serial was made: a newer one draws the newest), every part where ffr_map_search.h says its taps go
    if (k.rfind("search:", 0) == 0) {
        std::string q;
        std::vector<SearchHit> rows;
        size_t found = 0, all = 0;
        int page = 0;
        bool hidden = false, digits = false;
        {
            std::lock_guard<std::mutex> lk(in->state_mu);
            digits = in->search_digits;
            q = in->search_query, found = in->search_hits.size(), all = in->search_all.size(), page = in->search_page;
            hidden = in->view.hide_interactive;
            for (size_t r = size_t(page) * ffr::kSearchRows; r < found && r < size_t(page + 1) * ffr::kSearchRows; ++r)
                rows.push_back(in->search_all[in->search_hits[r]]);
        }
        const int pages = std::max(1, int((found + ffr::kSearchRows - 1) / ffr::kSearchRows));
        const ffr::Rgba line = ffr::C(0xFF2A3A46), key_bg = ffr::C(0xFF1B2C38);
        const ffr::Font& bold = in->assets.bold;
        const ffr::Font& reg = in->assets.regular;
        ffr::Canvas c(ffr::kSearchW, ffr::kSearchH);
        c.Fill(0, 0, c.w(), c.h(), ffr::C(0xFF0E1A23));
        c.Frame(0, 0, c.w(), c.h(), 2, kFrameBlue);
        auto box = [&](const ffr::SearchRect& r, ffr::Rgba bg, ffr::Rgba edge) { c.Fill(r.x, r.y, r.w, r.h, bg), c.Frame(r.x, r.y, r.w, r.h, 2, edge); };
        auto label = [&](const ffr::SearchRect& r, const std::string& t, float px, ffr::Rgba col) {
            c.Text(bold, t, r.x + r.w / 2.f, r.y + r.h / 2.f + px * 0.36f, px, col, ffr::Align::Center, float(r.w - 8));
        };
        // the field: a magnifier, the query and its caret (or what to type)
        {
            const ffr::SearchRect& f = ffr::kSearchField;
            box(f, ffr::C(0xFF07121A), q.empty() ? line : kGold);
            const float mx = f.x + 36.f, my = f.y + f.h / 2.f - 3;
            c.Ring(mx, my, 9, 13, kDim);
            c.Triangle(mx + 8, my + 6, mx + 11, my + 3, mx + 21, my + 15, kDim), c.Triangle(mx + 8, my + 6, mx + 21, my + 15, mx + 18, my + 18, kDim);
            std::string tally = found ? std::to_string(found) + (found == 1 ? " result" : " results") : "";
            if (pages > 1) tally = std::to_string(page + 1) + " / " + std::to_string(pages) + "  \xC2\xB7  " + tally;
            const float aside = tally.empty() ? 0 : reg.Measure(tally, 22) + 24;
            if (!tally.empty()) c.Text(reg, tally, f.x + f.w - aside + 4, f.y + f.h / 2.f + 8, 22, kDim, ffr::Align::Left);
            const float tx = f.x + 70.f, base = f.y + f.h / 2.f + 11, room = float(f.w - 88) - aside;
            if (q.empty()) {
                c.Text(reg, "Search places and items", tx, base, 30, kDim, ffr::Align::Left, room);
                c.Fill(int(tx) - 2, f.y + 12, 3, f.h - 24, kGold);
            } else {
                // (the end of a long query in view, its caret after it)
                const float w = bold.Measure(q, 32);
                const float x0 = w > room - 8 ? tx + room - 8 - w : tx;
                c.SetClip(int(tx), f.y, int(room), f.h);
                c.Text(bold, q, x0, base, 32, kInk, ffr::Align::Left);
                c.ResetClip();
                c.Fill(int(std::min(x0 + w, tx + room - 6)) + 3, f.y + 12, 3, f.h - 24, kGold);
            }
        }
        box(ffr::kSearchClose, key_bg, line);
        label(ffr::kSearchClose, "Close", 30, kInk);
        // the rows: what matches, or why there is nothing
        const ffr::SearchRect top = ffr::SearchRow(0), bottom = ffr::SearchRow(ffr::kSearchRows - 1);
        auto note = [&](const std::string& head, const std::string& more) {
            const float cy = (top.y + bottom.y + bottom.h) / 2.f;
            c.Text(bold, head, top.x + top.w / 2.f, cy - 6, 30, kInk, ffr::Align::Center, top.w - 40.f);
            if (!more.empty()) c.Text(reg, more, top.x + top.w / 2.f, cy + 32, 22, kDim, ffr::Align::Center, top.w - 40.f);
        };
        if (hidden) {
            note("Interactive is off", "The map shows no places or items: turn Interactive on to search them");
        } else if (ffr::SearchText(q).empty()) {
            note("Find it on the map", std::to_string(all) + (all == 1 ? " place or item" : " places and items") +
                                           " the map shows now. Spoilers show more.");
        } else if (!found) {
            note("Nothing on the map matches \"" + q + "\"", "Only what the map shows can be found: Spoilers show more");
        }
        for (size_t i = 0; i < rows.size(); ++i) {
            const SearchHit& h = rows[i];
            const ffr::SearchRect r = ffr::SearchRow(int(i));
            const int cy = r.y + r.h / 2;
            c.Fill(r.x, r.y, r.w, r.h, ffr::C(0xFF13222D)), c.Frame(r.x, r.y, r.w, r.h, 1, line);
            const bool done = h.got == 1;
            std::string name = h.name, sub = h.where;
            ffr::Rgba ring = kFrameBlue;
            if (h.what == SearchHit::kPlace) {
                ring = h.known ? kFrameBlue : kSpoil;
                c.Disc(r.x + 34.f, float(cy), 28, ring);
                c.Disc(r.x + 34.f, float(cy), 24, kNavy);
                if (const ffr::Image* ic = place_icon(h.icon)) c.Blit(*ic, r.x + 34 - 22, cy - 22, 44, 44);
                if (!h.known) sub += "  \xC2\xB7  not found yet";
            } else {
                const LootStyle& sty = LootStyleOf(h.item->kind);
                c.Disc(r.x + 34.f, float(cy), 28, done ? ffr::C(0xFF8C8C8C) : ffr::C(sty.argb));
                c.Disc(r.x + 34.f, float(cy), 24, done ? ffr::C(0xFF2E3338) : kNavy);
                if (sty.key == 'C') DrawChest(c, r.x + 34, cy, 40, done);
                else DrawLootSymbol(c, in->assets, h.item->icon, r.x + 34, cy, 38);
                if (h.item->amount > 1) name += "  \xC3\x97" + std::to_string(h.item->amount);
                if (h.name != sty.label) sub = std::string(sty.label) + "  \xC2\xB7  " + sub;
            }
            const char* status = h.what == SearchHit::kPlace ? "" : h.got == 1 ? "Collected" : h.got == 0 ? "Not collected" : "";
            const float sw = *status ? reg.Measure(status, 21) : 0;
            const float room = r.w - 84 - 48 - (sw ? sw + 16 : 0);
            c.Text(bold, name, r.x + 78.f, r.y + 36.f, 28, done ? kDim : kInk, ffr::Align::Left, room);
            c.Text(reg, sub, r.x + 78.f, r.y + 65.f, 20, kDim, ffr::Align::Left, room);
            if (*status) c.Text(reg, status, r.x + r.w - 40 - sw, cy + 8.f, 21, done ? kDim : kGold, ffr::Align::Left);
            // (a chevron: it opens on the map)
            const float ax = r.x + r.w - 20.f;
            c.Triangle(ax - 8, cy - 10.f, ax - 8, cy + 10.f, ax + 2, float(cy), kDim);
        }
        // the pages
        {
            const bool prev = page > 0, next = page + 1 < pages;
            const ffr::Rgba off = ffr::C(0x80142836), off_edge = ffr::C(0x602A3A46), faint = ffr::C(0xFF4A5A66);
            const ffr::SearchRect &u = ffr::kSearchPrev, &d = ffr::kSearchNext;
            box(u, prev ? key_bg : off, prev ? line : off_edge), box(d, next ? key_bg : off, next ? line : off_edge);
            const float ux = u.x + u.w / 2.f, uy = u.y + u.h / 2.f, dy = d.y + d.h / 2.f;
            c.Triangle(ux, uy - 16, ux - 20, uy + 12, ux + 20, uy + 12, prev ? kInk : faint);
            c.Triangle(ux, dy + 16, ux - 20, dy - 12, ux + 20, dy - 12, next ? kInk : faint);
        }
        // the keyboard
        c.Fill(12, ffr::kSearchKeyY - 6, ffr::kSearchW - 24, 1, line);
        for (int r = 0; r < ffr::kSearchKeyRows; ++r)
            for (int col = 0; col < int(ffr::SearchKeys(r, digits).size()); ++col) {
                const ffr::SearchRect kr = ffr::SearchKey(r, col);
                box(kr, key_bg, line);
                label(kr, std::string(1, ffr::SearchKeys(r, digits)[size_t(col)]), 38, kInk);
            }
        box(ffr::kSearchDigits, key_bg, digits ? kGold : line), label(ffr::kSearchDigits, digits ? "ABC" : "123", 28, digits ? kGold : kInk);
        box(ffr::kSearchClear, key_bg, line), label(ffr::kSearchClear, "Clear", 28, q.empty() ? kDim : kInk);
        box(ffr::kSearchSpace, key_bg, line), label(ffr::kSearchSpace, "Space", 28, kDim);
        box(ffr::kSearchErase, key_bg, line);
        {  // backspace: a key-shaped arrow pointing left
            const ffr::SearchRect& e = ffr::kSearchErase;
            const float ex = e.x + e.w / 2.f, ey = e.y + e.h / 2.f;
            const ffr::Rgba col = q.empty() ? kDim : kInk;
            c.Triangle(ex - 40, ey, ex - 18, ey - 19, ex - 18, ey + 19, col);
            c.Fill(int(ex - 18), int(ey - 19), 58, 38, col);
            c.Text(bold, "\xC3\x97", ex + 11, ey + 12, 36, key_bg, ffr::Align::Center);
        }
        return send(c);
    }
    if (k.rfind("skey:", 0) == 0 && k.size() == 6) {  // skey:<key>: the search's key under the finger, large, pointing down at it
        const int w = ffr::kSearchPopW, h = ffr::kSearchPopH, foot = 24;
        ffr::Canvas c(w, h);
        c.Triangle(w / 2.f - 30, float(h - foot - 3), w / 2.f + 30, float(h - foot - 3), w / 2.f, float(h), kGold);
        c.Fill(0, 0, w, h - foot, kGold);
        c.Fill(4, 4, w - 8, h - foot - 8, kNavy);
        c.GradientV(4, 4, w - 8, h - foot - 8, ffr::C(0xFF2A5568), ffr::C(0xFF14303E));
        c.Text(in->assets.bold, k.substr(5), w / 2.f, (h - foot) / 2.f + 30, 84, kInk, ffr::Align::Center);
        return send(c);
    }
    if (k.rfind("card:", 0) == 0) {  // card:<state>:<kind>:<danger, -1 none>:<name>: a place tapped on the world map, and its fast travel
        const char st = k.size() > 5 ? k[5] : 'T';
        const std::string kind = upto(field(k, 2)), name = field(k, 4).empty() ? kind : field(k, 4);
        const int danger = std::atoi(upto(field(k, 3)).c_str());
        const int w = 620, h = 124;
        ffr::Canvas c(w, h);
        c.Fill(0, 0, w, h, kFrameBlue);
        c.Fill(2, 2, w - 4, h - 4, ffr::C(0xFF0E1A23));
        c.GradientV(2, 2, w - 4, h / 2, ffr::C(0xFF1B2C38), ffr::C(0xFF0E1A23));
        const bool here = st == 'H', can = st == 'T' || st == 'O' || st == 'R' || st == 'C' || st == 'F' || st == 'B' || st == 'D';
        const char why = st == 'R' && k.size() > 6 ? k[6] : '?';
        const ffr::Rgba ring = here ? kGold : can ? kFrameBlue : st == 'U' ? kSpoil : kDim;
        c.Disc(62, 62, 40, ring);
        c.Disc(62, 62, 34, kNavy);
        if (const ffr::Image* ic = place_icon(kind == "Dungeon" || kind == "Cave" ? 'c' : kind == "Shrine" || kind == "Sanctum" ? 's' : 't')) c.Blit(*ic, 30, 30, 64, 64, can || here ? 1.f : 0.5f);
        const ffr::Font& title = in->assets.title.ok() ? in->assets.title : in->assets.bold;
        const int bx = w - 216, bw = 200;  // the button (or the status) on the right
        const bool button = st == 'T' || st == 'F' || st == 'O';
        const float text_w = float(button ? bx - 130 : w - 118 - 24);  // the text runs to the edge when no button is there
        c.Text(title, name, 118, 58, 36, kInk, ffr::Align::Left, text_w);
        std::string sub = kind, status;
        switch (st) {
        case 'H': sub += "  \xC2\xB7  You are here"; break;
        case 'V': sub += "  \xC2\xB7  Not visited yet"; break;
        case 'U': sub += "  \xC2\xB7  Not found yet"; break;
        case 'O': sub = "Travelling\xE2\x80\xA6"; break;
        case 'R':
            sub = why == 'E' ? "Not now: a story event is under way" : why == 'L' ? "That place is closed for now"
                : why == 'M' ? "No fast travel from here" : "The game won't travel there now";
            break;
        case 'C': sub = "Closing the game's map\xE2\x80\xA6"; break;
        case 'F': sub = "The game's map did not open"; break;
        case 'B': sub = "Close the game's menu to fast travel"; break;
        case 'D': sub = "Leave the dungeon to fast travel"; break;
        default: sub += "  \xC2\xB7  Fast travel"; break;
        }
        if (danger >= 0 && (st == 'H' || st == 'V' || st == 'U' || st == 'T')) sub += "  \xC2\xB7  Danger " + std::to_string(danger);
        c.Text(in->assets.regular, sub, 118, 96, 25, st == 'R' || st == 'F' || st == 'B' || st == 'D' ? kGold : kDim, ffr::Align::Left, text_w);
        if (st == 'T' || st == 'F') {  // Fast Travel (again after a failure)
            pill(c, bx, 26, bw, 72, ffr::C(0xFF8A6A1E));
            pill(c, bx + 3, 29, bw - 6, 66, kGold);
            c.Text(in->assets.bold, "Fast Travel", bx + bw / 2, 72, 29, kNavy, ffr::Align::Center);
        } else if (st == 'O') {  // Cancel while it runs
            pill(c, bx, 26, bw, 72, kFrameBlue);
            pill(c, bx + 3, 29, bw - 6, 66, kNavy);
            c.Text(in->assets.bold, "Cancel", bx + bw / 2, 72, 29, kInk, ffr::Align::Center);
        }
        return send(c);
    }
    if (k.rfind("sea:", 0) == 0) {  // sea:<w>x<h>: the world's ocean fixed behind the widget at a widget's size, like the menu art
        int w = 0, h = 0;
        if (std::sscanf(k.c_str() + 4, "%dx%d", &w, &h) != 2 || w < 16 || h < 16 || w > 2048 || h > 2048) return false;
        const ffr::Image* im = img("FFRS/Content/UI/Textures/MapCapture/Wld/T_Wld_ocean.uasset");
        ffr::Canvas c(w, h);
        c.Clear(ffr::C(0xFF485756));  // the ocean's own tone
        // The game's sea chart (a 1920 x 1080 picture, compass roses and lines) once, filling the widget with its aspect kept:
        // only the islands and markers move when the map follows or zooms, and the chart stays sharp at any zoom
        if (im) c.BlitFit(*im, 0, 0, w, h, 1.f, true);
        return send(c);
    }
    if (k.rfind("drw:", 0) == 0 && k.size() > 6) {  // drw:<m monsters | l loot>:<map id>:<page serial>: a drawer's panel
        ffr::GameState s;
        {
            std::lock_guard<std::mutex> lk(in->state_mu);
            s = in->state;
        }
        const int map_id = std::atoi(k.c_str() + 6);
        const ffr::Art a = PageArt(in);
        return send(k[4] == 'm' ? ffr::MonsterDrawer(s, map_id, a) : ffr::LootDrawer(s, map_id, a));
    }
    if ((k.rfind("dmr:", 0) == 0 || k.rfind("dlr:", 0) == 0) && k.size() > 6) {  // dmr:<map>:<unit id>:<serial>, dlr:<map>:<item>:<serial>: a drawer's row
        ffr::GameState s;
        {
            std::lock_guard<std::mutex> lk(in->state_mu);
            s = in->state;
        }
        int map_id = 0, id = 0;
        if (std::sscanf(k.c_str() + 4, "%d:%d", &map_id, &id) != 2) return false;
        const ffr::Art a = PageArt(in);
        if (k[1] == 'm') {
            for (const ffr::BestiaryEntry* e : ffr::DrawerMonsters(s, map_id))
                if (e->id == id) return send(ffr::MonsterDrawerRow(*e, s, a));
            return false;
        }
        for (const ffr::LootRow& r : ffr::DrawerLoot(s, map_id))
            if (r.item == id) return send(ffr::LootDrawerRow(r, s, a));
        return false;
    }
    if (k.rfind("dx:", 0) == 0) return send(ffr::DexRowPicture(k, PageArt(in)));  // a row of the Bestiary's list
    if (k.rfind("ir:", 0) == 0) {  // a row of the Items tab's open list, from the state its keys were made with
        std::shared_ptr<const ffr::GameState> s;
        {
            std::lock_guard<std::mutex> lk(in->rows_mu);
            s = in->rows_state;
        }
        return s && send(ffr::ItemRowPicture(k, *s, PageArt(in)));
    }
    if (k.rfind("rl:", 0) == 0) return send(ffr::RailPicture(k, PageArt(in)));    // a cell of its rail
    if (k.rfind("tog:f:", 0) == 0 && k.size() == 7) {  // tog:f:<a result shown>: the Search button (a magnifier: the game has no icon)
        const bool on = k[6] == '1';
        ffr::Canvas c = ffr::MapToggle(nullptr, "Search", on, in->assets.bold);
        const ffr::Rgba ink = on ? ffr::C(0xFFF2F5F7) : ffr::C(0xFFB4C0CA);
        c.Ring(39, 25, 11, 16, ink);
        c.Triangle(49, 33, 53, 29, 66, 46, ink), c.Triangle(49, 33, 66, 46, 62, 50, ink);
        return send(c);
    }
    if (k.rfind("tog:s:", 0) == 0 && k.size() == 7)  // tog:s:<any on>: the Spoilers switch (the game's map check icon)
        return send(ffr::MapToggle(img("FFRS/Content/UI/Textures/Icon/MAP/ICON_MAP_L_Check.uasset"), "Spoilers", k[6] == '1', in->assets.bold));
    if (k.rfind("spoil:", 0) == 0) return send(ffr::SpoilerPanel(unsigned(std::strtoul(k.c_str() + 6, nullptr, 10)), PageArt(in)));
    if (k.rfind("tog:", 0) == 0 && k.size() == 7) {  // tog:<q|i>:<shown>: a map switch, Quests (the game's book) or Interactive (its shop), lit while its group shows
        const bool q = k[4] == 'q';
        const ffr::Image* icon = img(q ? "FFRS/Content/UI/Textures/Icon/Menu/ICON_Item_Book.uasset" : "FFRS/Content/UI/Textures/Icon/MAP/ICON_MAP_L_Shop.uasset");
        return send(ffr::MapToggle(icon, q ? "Quests" : "Interactive", k[6] == '1', in->assets.bold));
    }
    if (k.rfind("dh:", 0) == 0 && k.size() >= 6) {  // dh:<m | l>:<open>: the game's icon of the Bestiary's tab, or its bag
        const bool monsters = k[3] == 'm';
        return send(ffr::DrawerHandle(img(monsters ? ffr::TabIcon(ffr::kTabBestiary) : ffr::kLootIcon), monsters, k[5] == '1'));
    }
    if (k.rfind("latest:", 0) == 0) return send(ffr::LatestButton(std::atoi(k.c_str() + 7), in->assets.bold));  // the Logs' Latest
    if (k == "blank") return send(ffr::Canvas(4, 4));  // transparent
    return false;
}

EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
    auto* in = static_cast<Instance*>(p);
    if (!key || std::strncmp(key, kKeys, std::strlen(kKeys)) != 0) return EDEN_DSMOD_FALSE;
    if (std::strncmp(key, kPrefix, std::strlen(kPrefix)) != 0) {
        try {
            std::lock_guard<std::mutex> alk(in->assets.mu);
            if (!in->assets.Ensure(host)) return EDEN_DSMOD_FALSE;
            return MapPicture(in, key + std::strlen(kKeys), receiver, sink) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
        } catch (...) {
            return EDEN_DSMOD_FALSE;
        }
    }
    try {
        std::lock_guard<std::mutex> alk(in->assets.mu);
        const bool art = in->assets.Ensure(host);
        if (art && !in->assets.markup_logged) {
            in->assets.markup_logged = true;
            Log(host, EDEN_DSMOD_LOG_INFO, "text markup: " + (in->assets.markup.empty() ? std::string("none") : in->assets.markup));
        }
        ffr::GameState s;
        ffr::View v;
        {
            std::lock_guard<std::mutex> lk(in->state_mu);
            s = in->state;
            v = in->view;
        }
        for (auto& q : s.quests)  // names the game has not looked up yet: through its own localization files
            if (q.name.empty() && !q.name_src.empty()) {
                q.name = in->assets.English(q.name_ns, q.name_src);
            }
        auto english = [&](ffr::TextRef& t) { if (t.text.empty() && !t.src.empty()) t.text = in->assets.English(t.ns, t.src); };
        for (auto& [k, t] : s.libra_text) english(t);  // the Libra's labels and the enemies' texts, the same way
        for (auto& e : s.enemies) {
            english(e.name);
            for (auto& t : e.traits) english(t);
        }
        ffr::Canvas c(ffr::kW, ffr::kH);
        if (!art) {
            ffr::Background(c);
            Log(host, EDEN_DSMOD_LOG_WARNING, "game files: " + in->assets.why);
            sink(receiver, uint32_t(c.w()), uint32_t(c.h()), c.pixels().data(), c.pixels().size());
            return EDEN_DSMOD_TRUE;
        }
        const ffr::Art a = PageArt(in);
        ffr::ComposePage(c, s, v, a);
        MakeQuestDoc(in, s, v, a, art);
        MakeVisionDoc(in, s, v, a);
        MakeDialogDoc(in, s, v, a);
        sink(receiver, uint32_t(c.w()), uint32_t(c.h()), c.pixels().data(), c.pixels().size());
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

void Configure(void* p, const EdenDsmodHostExtensions* ext) {
    auto* in = static_cast<Instance*>(p);
    std::lock_guard<std::mutex> lk(in->state_mu);
    in->helper_beat = 0, in->helper_beat_ms = 0, in->helper_logged = false;
    const bool bound = in->helper.Bind(ext);
    Log(&in->host, EDEN_DSMOD_LOG_INFO, bound ? "helper: mailbox bound" : "helper: no mailbox (fast travel through the game's map)");
}

const EdenDsmodModuleApi kApi = {
    EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0, EDEN_DSMOD_MODULE_ABI_HASH, kTitle,
    "FINAL FANTASY RESONANCE dual screen", EDEN_DSMOD_CAP_EXTENSIONS, SupportsBuild, Create, Destroy, Sample, Tick,
};
const EdenDsmodModuleExtensions kExt = {
    EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, Configure, OnAction, LoadImage,
};
} // namespace

extern "C" __attribute__((visibility("default"))) const EdenDsmodModuleApi* eden_dsmod_get_module(uint32_t v, uint64_t h) {
    return v == EDEN_DSMOD_MODULE_ABI_VERSION && h == EDEN_DSMOD_MODULE_ABI_HASH ? &kApi : nullptr;
}
extern "C" __attribute__((visibility("default"))) const EdenDsmodModuleExtensions* eden_dsmod_get_extensions(uint32_t v, uint64_t h) {
    return v == EDEN_DSMOD_EXT_VERSION && h == EDEN_DSMOD_EXT_HASH ? &kExt : nullptr;
}
