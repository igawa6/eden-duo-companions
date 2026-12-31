// SPDX-License-Identifier: GPL-3.0-or-later
// DRAGON QUEST MONSTERS: The Dark Prince (0100A77018EA0000) companion module, update 1.0.6, build 99C5DEFFA2A401BA.
// Serves the game's own area map to the bottom screen, put together from the player's files ("module:map/<key>", dqmdp_picture.h), with
// unexplored ground hidden. Where the player is, what they have explored, the season and the party come from live memory
// (dqmdp_reader.h). Nothing is ever written to the game.
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "dqmdp_reader.h"

namespace {
using namespace dqmdp;

constexpr std::uint64_t TitleId = UINT64_C(0x0100A77018EA0000);
constexpr const char* Builds[]{"99C5DEFFA2A401BA"}; // update 1.0.6
constexpr const char* MapKey = "module:map/";
constexpr const char* MapFolder = "/Data/StreamingAssets/AB/2d/map/";
constexpr u32 PictureSide = 1024;
constexpr int MaxSpots = 40;
constexpr u64 LoadingMs = 12000; ///< a closed field shorter than this is a loading screen: the last map stays up
constexpr double None = std::numeric_limits<double>::quiet_NaN();

struct Spot {
    double x, y;
    const char* picture;
};

struct Companion {
    // The timing thread's half
    std::string why;               ///< the last reason nothing was read, logged once per change
    u64 next_place = 0, next_rest = 0, last_seen = 0;
    bool ready = false;
    std::optional<Place> place;
    const Map* map = nullptr;
    std::optional<Arrow> arrow;
    std::string source, name, clock;
    Bounds view{};
    std::vector<Spot> spots, pins;
    std::vector<Monster> party;
    // The picture thread's half
    EdenDsmodHostExtensions host{};
    std::string base_key;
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
        if (!dsmod_sdk::HostAbiMatches(h) || h->title_id != TitleId || !h->read_memory || !h->publish_text || !h->publish_f64 ||
            !h->publish_i64 || !h->read_romfs)
            return nullptr;
        return new Companion;
    } catch (...) {
        return nullptr;
    }
}
void Destroy(void* p) {
    delete static_cast<Companion*>(p);
}

#ifdef DQMDP_TEST
u64 test_clock = 1000;
u64 Now() {
    return test_clock;
}
#else
u64 Now() {
    return static_cast<u64>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
#endif
/// The map widget shows every area in the same 0..1000 square; y runs up, like north.
double AcrossX(const Map& m, double x) {
    return (x - static_cast<double>(m.cx)) / static_cast<double>(m.size) * 1000.0 + 500.0;
}
double AcrossY(const Map& m, double z) {
    return (z - static_cast<double>(m.cz)) / static_cast<double>(m.size) * 1000.0 + 500.0;
}
const char* SpotPicture(std::uint8_t kind) {
    switch (static_cast<PointKind>(kind)) {
    case PointKind::Exit: return "file:img/exit.png";
    case PointKind::Inn: return "file:img/inn.png";
    case PointKind::Bank: return "file:img/bank.png";
    case PointKind::Shop: return "file:img/shop.png";
    case PointKind::Travel: return "file:img/travel.png";
    case PointKind::Ladder: return "file:img/ladder.png";
    default: return nullptr; // the story's own objects: not for a map without spoilers
    }
}
/// "4:20" in steps of ten seconds, the last minute second by second: every change redraws the screen.
std::string Clock(int seconds) {
    if (seconds > 60)
        seconds = (seconds + 9) / 10 * 10;
    const std::string s = std::to_string(seconds % 60);
    return std::to_string(seconds / 60) + (s.size() < 2 ? ":0" : ":") + s;
}

/// Everything that changes slowly: floor, explored ground, story parts, icons, name, clock, party.
void ReadRest(Companion& c, const Game& g) {
    c.name = ReadAreaName(g);
    const auto left = ReadSeasonSeconds(g);
    c.clock = left ? Clock(*left) : "";
    c.party = ReadParty(g);
    c.spots.clear();
    c.pins.clear();
    c.source.clear();
    if (!c.map)
        return;
    const Map& m = *c.map;
    PictureKey key;
    key.map = m.id;
    key.season = c.place->season;
    key.floor = m.floors ? std::clamp(ReadFloor(g), 1, m.floors) : 0;
    ReadExplored(g, m, key);
    const Hidden hidden = ReadHidden(g, m);
    if (std::find(hidden.parts.begin(), hidden.parts.end(), true) != hidden.parts.end())
        key.hidden = hidden.parts;
    c.source = MapKey + WriteKey(key);
    c.view = ViewOf(m, key);
    for (int i = 0; i < m.points && c.spots.size() < static_cast<std::size_t>(MaxSpots); ++i) {
        const Point& p = kPointTable[m.point + i];
        const char* picture = SpotPicture(p.kind);
        if (!picture || hidden.points[static_cast<std::size_t>(i)] || (p.season >= 0 && p.season != key.season) ||
            (p.floor && p.floor != key.floor) || Visible(key, m.cx + p.x, m.cz + p.y) < .5f)
            continue;
        c.spots.push_back({static_cast<double>(p.x) / static_cast<double>(m.size) * 1000.0 + 500.0,
                           static_cast<double>(p.y) / static_cast<double>(m.size) * 1000.0 + 500.0, picture});
    }
    for (const Pin2& p : ReadStoryPins(g))
        c.pins.push_back({AcrossX(m, static_cast<double>(p.x)), AcrossY(m, static_cast<double>(p.z)), "file:img/pin.png"});
}

void Publish(const Companion& c, const EdenDsmodHostApi* h) {
    const auto number = [h](const std::string& name, std::int64_t v) { h->publish_i64(h->userdata, name.c_str(), v); };
    const auto real = [h](const std::string& name, double v) { h->publish_f64(h->userdata, name.c_str(), v); };
    const auto text = [h](const std::string& name, const std::string& v) { h->publish_text(h->userdata, name.c_str(), v.c_str()); };
    number("dqm.ready", c.ready);
    text("dqm.diag", c.why);
    if (!c.ready || !c.place)
        return;
    text("area.name", c.name);
    for (int s = 0; s < 4; ++s)
        number("season.is" + std::to_string(s), s == c.place->season);
    text("season.clock", c.clock);
    number("season.runs", !c.clock.empty());
    number("map.on", c.map != nullptr);
    number("map.off", c.map == nullptr);
    if (c.map) {
        const Map& m = *c.map;
        text("map.src", c.source);
        const auto edge = [](double v) { return std::clamp(v, 0.0, 1000.0); };
        real("map.x0", edge(AcrossX(m, static_cast<double>(c.view.x0))));
        real("map.y0", edge(AcrossY(m, static_cast<double>(c.view.z0))));
        real("map.x1", edge(AcrossX(m, static_cast<double>(c.view.x1))));
        real("map.y1", edge(AcrossY(m, static_cast<double>(c.view.z1))));
        real("map.me_x", c.arrow ? c.arrow->x : None);
        real("map.me_y", c.arrow ? c.arrow->y : None);
        real("map.me_dir", c.arrow ? std::round(c.arrow->heading) : 0.0);
        const auto spots = [&](const char* group, const std::vector<Spot>& list) {
            for (std::size_t i = 0; i < list.size(); ++i) {
                const std::string n = group + std::to_string(i);
                real(n + ".x", list[i].x);
                real(n + ".y", list[i].y);
                text(n + ".pic", list[i].picture);
            }
        };
        spots("s", c.spots);
        spots("p", c.pins);
    }
    number("party.n", static_cast<std::int64_t>(c.party.size()));
    for (std::size_t i = 0; i < c.party.size(); ++i) {
        const Monster& m = c.party[i];
        const std::string n = "m" + std::to_string(i);
        text(n + ".name", m.name);
        text(n + ".lv", m.level ? "Lv " + std::to_string(m.level) : "");
        number(n + ".hp", m.hp);
        number(n + ".hpm", std::max(1, m.hp_max));
        number(n + ".mp", m.mp);
        number(n + ".mpm", std::max(1, m.mp_max));
        text(n + ".hpt", std::to_string(m.hp) + " / " + std::to_string(m.hp_max));
        text(n + ".mpt", std::to_string(m.mp) + " / " + std::to_string(m.mp_max));
    }
}

void Sample(void* p, const EdenDsmodHostApi* h) {
    try {
        if (!p || !h)
            return;
        auto& c = *static_cast<Companion*>(p);
        const u64 now = Now();
        if (now >= c.next_place) { // the values below stay published in between
            c.next_place = now + 100;
            const MemRead read = [h](u64 a, void* out, std::size_t n) {
                return (!h->is_mapped || h->is_mapped(h->userdata, a, n)) && h->read_memory(h->userdata, a, out, n);
            };
            std::string why;
            const auto game = FindGame(read, h->main_base, &why);
            const auto place = game ? ReadPlace(*game) : std::nullopt;
            if (game && !place)
                why = "the player's place cannot be read";
            if (place) {
                const bool moved = !c.place || c.place->map != place->map || c.place->season != place->season;
                c.place = place;
                c.last_seen = now;
                c.map = FindMap(place->map);
                c.ready = true;
                if (!c.map)
                    why = "no picture for area " + std::to_string(place->map);
                if (moved) {
                    c.arrow.reset();
                    c.next_rest = 0;
                }
                if (c.map)
                    c.arrow = SteadyArrow(c.arrow, {AcrossX(*c.map, static_cast<double>(place->x)), AcrossY(*c.map, static_cast<double>(place->z)),
                                                    static_cast<double>(place->facing), now});
                if (now >= c.next_rest) {
                    c.next_rest = now + 500;
                    ReadRest(c, *game);
                }
            } else if (now - c.last_seen >= LoadingMs) {
                c.ready = false;
                c.place.reset();
                c.arrow.reset();
            }
            if (why != c.why) {
                c.why = why;
                if (!why.empty() && h->log)
                    h->log(h->userdata, EDEN_DSMOD_LOG_INFO, ("Dark Prince companion: " + why).c_str());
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

/// The area without its fog, from the player's files; walking only changes the fog, so the last area is kept.
bool BuildArea(Companion& c, const EdenDsmodHostApi* h, const Map& map, const PictureKey& key, std::string* why) {
    PictureKey plain = key;
    plain.seen.reset();
    plain.columns = plain.rows = plain.wide = plain.high = 0;
    const std::string name = WriteKey(plain);
    if (name == c.base_key)
        return true;
    c.base_key.clear();
    c.base = Image{PictureSide, PictureSide, std::vector<u8>(std::size_t{PictureSide} * PictureSide * 4)};
    const RomfsRead read = [h](const char* path, u64 at, void* out, std::size_t n) { return h->read_romfs(h->userdata, path, at, out, n) == n; };
    const std::string path = std::string(MapFolder) + map.file;
    int last = -1;
    Image picture;
    for (int i = 0; i < map.parts; ++i) {
        if (!PartShown(map, i, key))
            continue;
        const Part& part = kPartTable[map.part + i];
        if (part.pin != last) {
            const Pin& pin = kPinTable[part.pin];
            const auto tiled = ReadBundleRange(read, path.c_str(), pin.at, pin.bytes, why);
            if (!tiled)
                return false;
            const auto rows = Untile(*tiled, (pin.width + pin.block - 1u) / pin.block, (pin.height + pin.block - 1u) / pin.block, pin.block_height);
            picture = Image{pin.width, pin.height, std::vector<u8>(std::size_t{pin.width} * pin.height * 4)};
            if (!rows || !c.host.decode_astc ||
                !c.host.decode_astc(c.host.userdata, pin.width, pin.height, pin.block, pin.block, rows->data(), rows->size(), picture.rgba.data(),
                                    picture.rgba.size())) {
                *why = "the picture cannot be decoded";
                return false;
            }
            last = part.pin;
        }
        DrawPart(c.base, map.size, part, picture);
    }
    c.base_key = name;
    return true;
}

EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
    try {
        if (!p || !host || !host->read_romfs || !key || !sink || std::strncmp(key, MapKey, std::strlen(MapKey)) != 0)
            return EDEN_DSMOD_FALSE;
        auto& c = *static_cast<Companion*>(p);
        const auto k = ReadKey(key + std::strlen(MapKey));
        const Map* map = k ? FindMap(k->map) : nullptr;
        if (!map)
            return EDEN_DSMOD_FALSE;
        std::string why;
        if (!BuildArea(c, host, *map, *k, &why)) {
            if (host->log)
                host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, ("Dark Prince companion: " + std::string(map->file) + ": " + why).c_str());
            return EDEN_DSMOD_FALSE;
        }
        if (!k->seen) {
            sink(receiver, c.base.width, c.base.height, c.base.rgba.data(), c.base.rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        Image out = c.base;
        HideUnexplored(out, *map, *k);
        sink(receiver, out.width, out.height, out.rgba.data(), out.rgba.size());
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

const EdenDsmodModuleApi Api{EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0, EDEN_DSMOD_MODULE_ABI_HASH, TitleId,
                             "DRAGON QUEST MONSTERS: The Dark Prince", EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ, &SupportsBuild,
                             &Create, &Destroy, &Sample, &Tick};
const EdenDsmodModuleExtensions Extensions{EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, &Configure, &OnAction,
                                           &LoadImage};
} // namespace
DSMOD_SDK_EXPORT_MODULE(Api)
DSMOD_SDK_EXPORT_EXTENSIONS(Extensions)
