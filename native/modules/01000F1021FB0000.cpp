// SPDX-License-Identifier: GPL-3.0-or-later
// DRAGON QUEST MONSTERS: The Withered World (01000F1021FB0000) companion module, update 1.0.1, build 0AB1F8E1ADFA5416.
// Serves the game's own area map to the bottom screen in 16 tiles ("module:tile/<key>", dqmww_picture.h), decoded from the picture the game
// already has in memory, with unexplored ground hidden; also the game's own map pins ("module:pin/<try>/<name>"). Where the player is, what
// they have uncovered and the party come from live memory (dqmww_reader.h). Nothing is ever written to the game.
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <mutex>
#include <string>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "dqmww_reader.h"

namespace {
using namespace dqmww;

constexpr std::uint64_t TitleId = UINT64_C(0x01000F1021FB0000);
constexpr const char* Builds[]{"0AB1F8E1ADFA5416"}; // update 1.0.1
constexpr std::string_view TileSource = "module:tile/", PinSource = "module:pin/";
constexpr const char* NoPicture = "file:img/none.png";
constexpr const char* ExitPicture = "file:img/exit.png"; ///< the game draws a plain bar that it turns along the doorway
constexpr std::size_t MaxPins = 60, MaxGoals = 4;
constexpr u64 PlaceMs = 100, RestMs = 500, GroundMs = 1000;
constexpr u64 BlankMs = 300;    ///< a new area starts empty, so that nothing of the last one shows through
constexpr u64 TitleMs = 1000;   ///< back on the title for this long: the adventure is closed
constexpr u64 LostMs = 12000;   ///< nothing readable for this long: the same
constexpr u64 NoMapMs = 3000;   ///< an area without a picture for this long has none
constexpr u64 RetryMs = 2000;
constexpr double None = std::numeric_limits<double>::quiet_NaN();

struct Spot {
    double x, y;
    std::string picture;
};

/// What the timing thread and the picture thread share, always under `lock`.
struct Shared {
    std::mutex lock;
    int generation = 0;               ///< of the area picture: every new one gets new keys
    Texture picture;
    int pin_try = 0;
    std::map<std::string, Texture> pins;
    std::optional<Box> content;       ///< where the area picture is not empty, once it is decoded
    bool tile_failed = false, pin_failed = false;
};

struct Companion {
    Shared shared;
    // The timing thread's half
    std::string why;                  ///< the last reason nothing was read, logged once per change
    u64 next_place = 0, next_rest = 0, next_ground = 0, last_good = 0, title_since = 0, map_since = 0, blank_until = 0, retry_at = 0;
    bool ready = false, no_map = false;
    std::string map;                  ///< the area on show
    std::optional<Area> area;
    std::string picture;              ///< the name of its picture
    int generation = 0, pin_try = 0;
    Cells cells;
    Box view;
    int views = 0;                    ///< counts the changes of `view`
    std::optional<Arrow> arrow;
    std::string name;
    std::string tiles[kTiles];
    std::vector<Spot> pins, goals;
    Party party;
    // The picture thread's half
    EdenDsmodHostExtensions host{};
    int base_generation = -1;
    Image base;
};

EdenDsmodBool SupportsBuild(const char* id) {
    if (!id || std::strlen(id) < 16)
        return EDEN_DSMOD_FALSE;
    for (const char* b : Builds) {
        int i = 0;
        while (i < 16 && std::toupper(static_cast<unsigned char>(id[i])) == b[i])
            ++i;
        if (i == 16)
            return EDEN_DSMOD_TRUE;
    }
    return EDEN_DSMOD_FALSE;
}
void* Create(const EdenDsmodHostApi* h, const char*) {
    try {
        if (!dsmod_sdk::HostAbiMatches(h) || h->title_id != TitleId || !h->read_memory || !h->publish_text || !h->publish_f64 || !h->publish_i64)
            return nullptr;
        return new Companion;
    } catch (...) {
        return nullptr;
    }
}
void Destroy(void* p) {
    delete static_cast<Companion*>(p);
}

#ifdef DQMWW_TEST
u64 test_clock = 1000;
u64 Now() {
    return test_clock;
}
#else
u64 Now() {
    return static_cast<u64>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
#endif

Game GameOf(const EdenDsmodHostApi* h) {
    return {[h](u64 a, void* out, std::size_t n) { return (!h->is_mapped || h->is_mapped(h->userdata, a, n)) && h->read_memory(h->userdata, a, out, n); },
            h->main_base};
}
/// The map widget shows every area in the same 0..1000 square; y runs up there, and down in the game.
double AcrossX(const Area& a, double x) {
    return (x - a.x) / a.size * 1000.0 + 500.0;
}
double AcrossY(const Area& a, double y) {
    return 500.0 - (y - a.y) / a.size * 1000.0;
}

void Close(Companion& c) {
    c.ready = c.no_map = false;
    c.map.clear();
    c.area.reset();
    c.picture.clear();
    c.arrow.reset();
    c.pins.clear();
    c.goals.clear();
}

void EnterArea(Companion& c, const Game& g, const Place& place, u64 now) {
    c.map = place.map;
    c.area = ReadArea(g, place);
    c.picture.clear();
    c.arrow.reset();
    c.no_map = false;
    c.map_since = now;
    c.blank_until = now + BlankMs;
    c.next_rest = c.next_ground = 0;
}

/// Everything that changes slowly: the picture, uncovered ground, pins, name.
void ReadRest(Companion& c, const Game& g, u64 field, const Place& place, u64 now) {
    c.name = ReadAreaName(g, field);
    const auto picture = c.area ? ReadPicture(g, place) : std::nullopt;
    if (!picture) {
        c.no_map = c.picture.empty() && now - c.map_since >= NoMapMs;
        return; // while it loads, or for good
    }
    c.no_map = false;
    const Area& a = *c.area;
    if (now >= c.next_ground) { // walking uncovers about a square a second
        c.next_ground = now + GroundMs;
        c.cells = a.fog ? ReadExplored(g, place.row) : Cells{};
    }
    const std::vector<Pin> pins = ReadPins(g, place);
    const Box shown = c.view;
    Box content;
    {
        const std::lock_guard hold(c.shared.lock);
        Shared& s = c.shared;
        const bool again = now >= c.retry_at && (s.tile_failed || s.pin_failed);
        if (c.picture != picture->name || (again && s.tile_failed)) {
            ++s.generation;
            s.content.reset();
            s.tile_failed = false;
            c.picture = picture->name;
        }
        if (again && s.pin_failed) {
            ++s.pin_try;
            s.pin_failed = false;
        }
        if (again)
            c.retry_at = now + RetryMs;
        s.picture = *picture; // after a battle the same picture lies elsewhere
        for (const Pin& p : pins)
            s.pins[p.picture.name] = p.picture;
        c.generation = s.generation;
        c.pin_try = s.pin_try;
        content = s.content.value_or(Box{});
    }
    for (int i = 0; i < kTiles; ++i)
        c.tiles[i] = now >= c.blank_until && TileSeen(i, a.reach, c.cells) ? std::string(TileSource) + WriteTile(c.generation, i, a.reach, c.cells) : NoPicture;
    c.view = ViewOf(c.cells, a.reach, content);
    c.pins.clear();
    c.goals.clear();
    for (const Pin& p : pins) {
        const double x = AcrossX(a, p.x), y = AcrossY(a, p.y);
        if (x < 0 || x > 1000 || y < 0 || y > 1000)
            continue;
        const bool goal = p.kind == kGoal;
        auto& list = goal ? c.goals : c.pins;
        const float across = static_cast<float>(x / 1000), down = static_cast<float>(1 - y / 1000);
        if (list.size() >= (goal ? MaxGoals : MaxPins) || (!goal && Visible(c.cells, a.reach, across, down) < .5f))
            continue;
        list.push_back({x, y, p.kind == kExit ? ExitPicture : std::string(PinSource) + std::to_string(c.pin_try) + '/' + p.picture.name});
        if (goal) { // the way to go belongs in the view
            constexpr float room = .03f;
            c.view = {std::min(c.view.x0, across - room), std::min(c.view.y0, down - room), std::max(c.view.x1, across + room), std::max(c.view.y1, down + room)};
        }
    }
    if (!(c.view == shown) || !c.views)
        ++c.views;
}

void Look(Companion& c, const Game& g, u64 now, std::string* why) {
    const Live live = FindField(g, why);
    if (live.where != Where::Nowhere)
        c.last_good = now;
    if (live.where != Where::Title)
        c.title_since = now;
    if (now - c.title_since >= TitleMs || now - c.last_good >= LostMs)
        Close(c);
    if (live.where == Where::Field) {
        if (const auto place = ReadPlace(g, live.field)) {
            c.ready = true;
            if (place->map != c.map)
                EnterArea(c, g, *place, now);
            if (c.area)
                c.arrow = SteadyArrow(c.arrow, {AcrossX(*c.area, place->x), AcrossY(*c.area, place->y), place->facing, now});
            if (now >= c.next_rest || (c.blank_until && now >= c.blank_until)) {
                c.next_rest = now + RestMs;
                ReadRest(c, g, live.field, *place, now);
                if (now >= c.blank_until)
                    c.blank_until = 0;
                c.party = ReadParty(g);
            }
            return;
        }
        *why = "the player's place cannot be read";
    }
    if (c.ready && now >= c.next_rest) { // a battle or a scene: the last map stays up
        c.next_rest = now + RestMs;
        c.party = ReadParty(g);
    }
}

void Publish(const Companion& c, const EdenDsmodHostApi* h) {
    const auto number = [h](const std::string& name, std::int64_t v) { h->publish_i64(h->userdata, name.c_str(), v); };
    const auto real = [h](const std::string& name, double v) { h->publish_f64(h->userdata, name.c_str(), v); };
    const auto text = [h](const std::string& name, const std::string& v) { h->publish_text(h->userdata, name.c_str(), v.c_str()); };
    number("ww.ready", c.ready);
    text("ww.diag", c.why);
    if (!c.ready)
        return;
    text("area.name", c.name);
    const bool on = c.area && !c.no_map;
    number("map.on", on);
    number("map.off", c.no_map);
    if (on) {
        for (int i = 0; i < kTiles; ++i)
            text("t" + std::to_string(i), c.picture.empty() ? NoPicture : c.tiles[i]);
        const auto edge = [](float v) { return std::clamp(static_cast<double>(v), 0.0, 1.0) * 1000.0; };
        real("map.x0", edge(c.view.x0));
        real("map.x1", edge(c.view.x1));
        real("map.y0", 1000.0 - edge(c.view.y1));
        real("map.y1", 1000.0 - edge(c.view.y0));
        number("map.view", c.views); // the app does not redraw the map for new edges alone
        real("map.me_x", c.arrow ? c.arrow->x : None);
        real("map.me_y", c.arrow ? c.arrow->y : None);
        real("map.me_dir", c.arrow ? std::round(c.arrow->heading) : 0.0);
        const auto spots = [&](const char* count, const char* group, const std::vector<Spot>& list) {
            number(count, static_cast<std::int64_t>(list.size()));
            for (std::size_t i = 0; i < list.size(); ++i) {
                const std::string n = group + std::to_string(i);
                real(n + ".x", list[i].x);
                real(n + ".y", list[i].y);
                text(n + ".pic", list[i].picture);
            }
        };
        spots("pins", "n", c.pins);
        spots("goals", "g", c.goals);
    }
    const bool big = c.party.reserve.empty(); // four large cards, or two rows of small ones
    const auto count = [](const std::vector<Monster>& v) { return static_cast<std::int64_t>(v.size()); };
    number("big.n", big ? count(c.party.front) : 0);
    number("front.n", big ? 0 : count(c.party.front));
    number("rest.n", count(c.party.reserve));
    const auto cards = [&](const char* group, const std::vector<Monster>& list) {
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Monster& m = list[i];
            const std::string n = group + std::to_string(i);
            text(n + ".name", m.name);
            text(n + ".lv", "Lv " + std::to_string(m.level));
            number(n + ".hp", m.hp);
            number(n + ".hpm", std::max(1, m.hp_max));
            number(n + ".mp", m.mp);
            number(n + ".mpm", std::max(1, m.mp_max));
            text(n + ".hpt", std::to_string(m.hp) + " / " + std::to_string(m.hp_max));
            text(n + ".mpt", std::to_string(m.mp) + " / " + std::to_string(m.mp_max));
            text(n + ".hps", std::to_string(m.hp));
            text(n + ".mps", std::to_string(m.mp));
        }
    };
    cards("m", c.party.front);
    cards("r", c.party.reserve);
}

void Sample(void* p, const EdenDsmodHostApi* h) {
    try {
        if (!p || !h)
            return;
        auto& c = *static_cast<Companion*>(p);
        const u64 now = Now();
        if (!c.last_good)
            c.last_good = c.title_since = now;
        if (now >= c.next_place) { // the values below stay published in between
            c.next_place = now + PlaceMs;
            std::string why;
            Look(c, GameOf(h), now, &why);
            if (why != c.why) {
                c.why = why;
                if (!why.empty() && h->log)
                    h->log(h->userdata, EDEN_DSMOD_LOG_INFO, ("Withered World companion: " + why).c_str());
            }
        }
        Publish(c, h);
    } catch (...) {
    }
}
void Tick(void*, const EdenDsmodHostApi*) {}
void Configure(void* p, const EdenDsmodHostExtensions* host) {
    if (p && host)
        static_cast<Companion*>(p)->host = *host;
}
EdenDsmodBool OnAction(void*, const char*, std::int64_t) {
    return EDEN_DSMOD_FALSE;
}

/// Copies a picture out of the running game and decodes it.
std::optional<Image> Fetch(const Companion& c, const EdenDsmodHostApi* h, const Texture& t) {
    if (!c.host.decode_astc)
        return std::nullopt;
    const auto pixels = CopyPixels(GameOf(h), t);
    return pixels ? DecodePicture([&c](u32 w, u32 high, const u8* in, std::size_t n, u8* out, std::size_t m) {
                        return c.host.decode_astc(c.host.userdata, w, high, kBlock, kBlock, in, n, out, m) != 0;
                    }, *pixels, t.width, t.height)
                  : std::nullopt;
}
void Hand(const Image& picture, void* receiver, EdenDsmodImageSink sink) {
    for (std::size_t i = 3; i < picture.rgba.size(); i += 4)
        if (picture.rgba[i])
            return sink(receiver, picture.width, picture.height, picture.rgba.data(), picture.rgba.size());
    constexpr u8 nothing[4 * 16]{}; // an empty tile needs no megabyte
    sink(receiver, 4, 4, nothing, sizeof nothing);
}

bool LoadTile(Companion& c, const EdenDsmodHostApi* h, std::string_view key, void* receiver, EdenDsmodImageSink sink) {
    const auto k = ReadTile(key);
    if (!k)
        return false;
    if (c.base_generation != k->generation) {
        Texture t;
        {
            const std::lock_guard hold(c.shared.lock);
            if (c.shared.generation != k->generation)
                return false; // the player has moved on
            t = c.shared.picture;
        }
        auto picture = Fetch(c, h, t);
        const Box content = picture ? ContentOf(*picture) : Box{};
        const std::lock_guard hold(c.shared.lock);
        if (c.shared.generation != k->generation)
            return false;
        if (!picture) {
            c.shared.tile_failed = true;
            return false;
        }
        c.shared.content = content;
        c.base = std::move(*picture);
        c.base_generation = k->generation;
    }
    Hand(CutTile(c.base, *k), receiver, sink);
    return true;
}

bool LoadPin(Companion& c, const EdenDsmodHostApi* h, std::string_view key, void* receiver, EdenDsmodImageSink sink) {
    const std::size_t cut = key.find('/');
    Texture t;
    {
        const std::lock_guard hold(c.shared.lock);
        const auto i = cut == key.npos ? c.shared.pins.end() : c.shared.pins.find(std::string(key.substr(cut + 1)));
        if (i == c.shared.pins.end())
            return false;
        t = i->second;
    }
    const auto picture = Fetch(c, h, t);
    if (!picture) {
        const std::lock_guard hold(c.shared.lock);
        c.shared.pin_failed = true;
        return false;
    }
    Hand(*picture, receiver, sink);
    return true;
}

EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
    try {
        if (!p || !host || !host->read_memory || !key || !sink)
            return EDEN_DSMOD_FALSE;
        auto& c = *static_cast<Companion*>(p);
        const std::string_view k = key;
        if (k.starts_with(TileSource))
            return LoadTile(c, host, k.substr(TileSource.size()), receiver, sink);
        if (k.starts_with(PinSource))
            return LoadPin(c, host, k.substr(PinSource.size()), receiver, sink);
    } catch (...) {
    }
    return EDEN_DSMOD_FALSE;
}

const EdenDsmodModuleApi Api{EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0, EDEN_DSMOD_MODULE_ABI_HASH, TitleId,
                             "DRAGON QUEST MONSTERS: The Withered World", EDEN_DSMOD_CAP_EXTENSIONS, &SupportsBuild, &Create, &Destroy, &Sample, &Tick};
const EdenDsmodModuleExtensions Extensions{EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, &Configure, &OnAction,
                                           &LoadImage};
} // namespace
DSMOD_SDK_EXPORT_MODULE(Api)
DSMOD_SDK_EXPORT_EXTENSIONS(Extensions)
