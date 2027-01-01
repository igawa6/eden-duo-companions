// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ctr_hub.h"

#include "core/mods/modules/dsmod_module_sdk.h"

#include <algorithm>
#include <cstring>

namespace CtrHub {
namespace {

using namespace dsmod_sdk::int_types;

constexpr u64 OffGameManager = 0x4D5D7F8;
constexpr u64 OffZoneInfoSystem = 0x4D74030;
constexpr u32 MaxZones = 512; // the game lists about 60 levels

template <class T>
bool Get(const EdenDsmodHostApi& host, u64 at, T& out) {
    return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, at, &out, sizeof out);
}
/// A non-null object pointer at `at`.
bool Ptr(const EdenDsmodHostApi& host, u64 at, u64& out) {
    return Get(host, at, out) && out != 0;
}
std::string Str(const EdenDsmodHostApi& host, u64 at, std::size_t max = 96) {
    std::string s;
    while (at && s.size() < max) {
        char buf[32];
        // chunks never cross a guest page
        const u64 now = at + s.size();
        const std::size_t n = std::min({sizeof buf, std::size_t{0x1000 - (now & 0xFFF)}, max - s.size()});
        if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, now, buf, n))
            return {};
        if (const void* nul = std::memchr(buf, 0, n)) {
            s.append(buf, static_cast<const char*>(nul) - buf);
            return s;
        }
        s.append(buf, n);
    }
    return {};
}

int TrackIndex(std::string_view zone_name) {
    constexpr std::string_view prefix = "octane/";
    if (!zone_name.starts_with(prefix))
        return -1;
    zone_name.remove_prefix(prefix.size());
    zone_name = zone_name.substr(0, zone_name.find('/'));
    for (int i = 0; i < TrackCount; ++i)
        if (Tracks[i].id == zone_name)
            return i;
    return -1;
}

} // namespace

const std::array<Track, TrackCount> Tracks{{
    {"t111_crash_cove", "Crash Cove"},
    {"t112_roos_tubes", "Roo's Tubes"},
    {"t113_mystery_caves", "Mystery Caves"},
    {"t114_sewer_speedway", "Sewer Speedway"},
    {"t121_slide_coliseum", "Slide Coliseum"},
    {"t122_turbo_track", "Turbo Track"},
    {"t131_coco_park", "Coco Park"},
    {"t132_tiger_temple", "Tiger Temple"},
    {"t133_papus_pyramid", "Papu's Pyramid"},
    {"t134_dingo_canyon", "Dingo Canyon"},
    {"t141_blizzard_bluff", "Blizzard Bluff"},
    {"t142_dragon_mines", "Dragon Mines"},
    {"t143_polar_pass", "Polar Pass"},
    {"t144_tiny_arena", "Tiny Arena"},
    {"t151_ngin_labs", "N. Gin Labs"},
    {"t152_cortex_castle", "Cortex Castle"},
    {"t153_hot_air_skyway", "Hot Air Skyway"},
    {"t154_oxide_station", "Oxide Station"},
    {"a115_skull_rock", "Skull Rock"},
    {"a135_rampage_ruins", "Rampage Ruins"},
    {"a145_rocky_road", "Rocky Road"},
    {"a155_nitro_court", "Nitro Court"},
}};

const std::array<Zone, ZoneCount> Zones{{
    // N. Sanity Beach
    {0, 1, Kind::Race, Red, 0, 0, -32327, 2353, {}},
    {1, 1, Kind::Race, Green, 0, 0, -39287, 13203, {}},
    {2, 1, Kind::Race, Red, 1, 0, -25239, 16061, {}},
    {3, 1, Kind::Race, Blue, 3, 0, -13795, 4901, {}},
    {18, 1, Kind::Arena, Purple, 0, 1, -27841, 3937, {}},
    {1, 1, Kind::Boss, -1, 4, 0, -24023, 9274, "Ripper Roo"},
    // Gemstone Valley
    {4, 2, Kind::Relic, -1, 0, 0, -17134, -11129, {}},
    {5, 2, Kind::Relic, -1, 0, 0, -15359, -11220, {}},
    {0, 2, Kind::Cup, Red, 0, 0, -15718, -32407, "Red Gem Cup"},
    {9, 2, Kind::Cup, Yellow, 0, 0, -20888, -34035, "Yellow Gem Cup"},
    {1, 2, Kind::Cup, Green, 0, 0, -17466, -33784, "Green Gem Cup"},
    {7, 2, Kind::Cup, Blue, 0, 0, -19111, -35294, "Blue Gem Cup"},
    {1, 2, Kind::Cup, Purple, 0, 0, -22667, -32793, "Purple Gem Cup"},
    {17, 2, Kind::Boss, -1, 0, 4, -27470, -23038, "N. Oxide"},
    // The Lost Ruins
    {6, 3, Kind::Race, Green, 4, 0, -1085, -12079, {}},
    {7, 3, Kind::Race, Blue, 4, 0, 11531, -31073, {}},
    {8, 3, Kind::Race, Red, 6, 0, 9259, -12019, {}},
    {9, 3, Kind::Race, Yellow, 7, 0, 9207, -25402, {}},
    {19, 3, Kind::Arena, Purple, 0, 2, 18562, -24182, {}},
    {8, 3, Kind::Boss, -1, 8, 0, 6575, -21932, "Papu Papu"},
    // Glacier Park
    {10, 4, Kind::Race, Red, 8, 0, 11950, -7846, {}},
    {11, 4, Kind::Race, Blue, 9, 0, 21399, -6908, {}},
    {12, 4, Kind::Race, Green, 10, 0, -4295, 7564, {}},
    {13, 4, Kind::Race, Yellow, 11, 0, 20508, 4613, {}},
    {20, 4, Kind::Arena, Purple, 0, 3, 8740, 205, {}},
    {11, 4, Kind::Boss, -1, 12, 0, 14224, 4537, "Komodo Joe"},
    // Citadel City (Cortex Castle lies under Hot Air Skyway, one floor down)
    {14, 5, Kind::Race, Blue, 12, 0, 5540, 38695, {}},
    {15, 5, Kind::Race, Green, 12, 0, -4094, 33066, {}},
    {16, 5, Kind::Race, Yellow, 14, 0, -4202, 33671, {}},
    {17, 5, Kind::Race, Yellow, 15, 0, 15828, 33683, {}},
    {21, 5, Kind::Arena, Purple, 0, 4, 10434, 35921, {}},
    {16, 5, Kind::Boss, -1, 16, 0, 4038, 31916, "Pinstripe"},
}};

const std::array<Exit, ExitCount> Exits{{
    {1, 2, 1, -15183, -4623},
    {1, 4, 2, -12452, 12794},
    {2, 1, 1, -22275, -671},
    {2, 3, 0, -2703, -26234},
    {3, 2, 0, -12315, -24218},
    {3, 4, 2, 14230, -11207},
    {4, 1, 2, -14337, 17264},
    {4, 5, 3, 8268, 20303},
    {4, 3, 2, 20181, -17871},
    {5, 4, 3, 1985, 14906},
}};

const std::array<Area, AreaCount + 1> Areas{{
    {},
    {"N. SANITY BEACH", "octane_ui_minimaps_hub_nsanitybeach", -33500, 22300, -2000, -9400, 1},
    {"GEMSTONE VALLEY", "octane_ui_minimaps_hub_gemstonevalley", -24000, -100, 16000, -39000, 0},
    {"THE LOST RUINS", "octane_ui_minimaps_hub_lostruins", -4300, -5800, 32000, -42500, 2},
    {"GLACIER PARK", "octane_ui_minimaps_hub_glacierpark", -6000, 20500, 36500, -23000, 3},
    {"CITADEL CITY", "octane_ui_minimaps_hub_citadelcity", -200, 39400, 25500, 13000, 4},
}};

void ProjectToArea(const Area& a, float x, float y, float& u, float& v) {
    u = (x - a.left) / (a.right - a.left) + 106.0f / 400;
    v = (a.top - y) / (a.top - a.bottom) + 16.0f / 400;
}

bool HasRelic(std::uint32_t rewarded, std::uint32_t tier) {
    if (tier == RelicSapphire)
        return (rewarded & AnyRelic) != 0;
    if (tier == RelicGold)
        return (rewarded & (RelicGold | RelicPlatinum)) != 0;
    return (rewarded & RelicPlatinum) != 0;
}

int Progress::RelicTier(std::uint32_t tier) const {
    int n = 0;
    for (const auto r : rewarded)
        n += HasRelic(r, tier);
    return n;
}
int Progress::Relics() const {
    return RelicTier(RelicSapphire);
}
int Progress::Tokens(int colour) const {
    int n = 0;
    for (const auto r : rewarded)
        n += (r & TokenBit(colour)) != 0;
    return n;
}
int Progress::Tokens() const {
    int n = 0;
    for (int c = 0; c < ColourCount; ++c)
        n += Tokens(c);
    return n;
}
int Progress::Gems() const {
    int n = 0;
    for (const Zone& z : Zones)
        n += z.kind == Kind::Cup && (rewarded[z.track] & GemBit(z.colour));
    return n;
}

std::uint64_t Progress::Hash() const {
    u64 h = 0xCBF29CE484222325ull;
    const auto byte = [&h](u8 b) { h = (h ^ b) * 0x100000001B3ull; };
    const auto word = [&](u32 v) {
        for (int i = 0; i < 4; ++i)
            byte(static_cast<u8>(v >> (8 * i)));
    };
    word(static_cast<u32>(trophies));
    word(static_cast<u32>(keys));
    byte(static_cast<u8>(oxide_first | oxide_final << 1));
    for (const auto r : rewarded)
        word(r);
    for (const auto* list : {&names, &bosses})
        for (const auto& s : *list) {
            for (const char c : s)
                byte(static_cast<u8>(c));
            byte(0);
        }
    return h;
}

bool ZoneOpen(const Progress& p, const Zone& z) {
    switch (z.kind) {
    case Kind::Cup:
        return p.Tokens(z.colour) >= 4;
    case Kind::Relic: // Slide Coliseum: 10 relics, Turbo Track: the five gems
        return z.track == 4 ? p.Relics() >= 10 : p.Gems() >= GemTotal;
    default:
        return p.trophies >= z.trophies && p.keys >= z.keys;
    }
}

bool ChallengeOpen(const Progress& p, const Zone& z) {
    return z.kind == Kind::Race && (p.rewarded[z.track] & Trophy) && p.keys >= Areas[z.area].challenge_keys;
}

State ZoneState(const Progress& p, const Zone& z) {
    const u32 have = p.rewarded[z.track];
    const auto single = [&](bool got) {
        return got ? State::Complete : ZoneOpen(p, z) ? State::Open : State::Locked;
    };
    switch (z.kind) {
    case Kind::Arena:
        return single(have & TokenBit(z.colour));
    case Kind::Cup:
        return single(have & GemBit(z.colour));
    case Kind::Relic:
        return single(have & AnyRelic);
    case Kind::Boss:
        if (z.area != 2)
            return single(have & BossKey);
        if (p.oxide_final)
            return State::Complete;
        return p.oxide_first ? State::Won : single(false);
    case Kind::Race:
        break;
    }
    if (!(have & Trophy))
        return ZoneOpen(p, z) ? State::Open : State::Locked;
    return (have & TokenBit(z.colour)) && (have & AnyRelic) ? State::Complete : State::Won;
}

Tally AreaTally(const Progress& p, int area) {
    Tally t;
    const auto add = [&t](bool got) { ++t.total, t.have += got; };
    for (const Zone& z : Zones) {
        if (z.area != area)
            continue;
        const u32 have = p.rewarded[z.track];
        switch (z.kind) {
        case Kind::Race:
            add(have & Trophy);
            add(have & TokenBit(z.colour));
            add(have & AnyRelic);
            break;
        case Kind::Arena:
            add(have & TokenBit(z.colour));
            break;
        case Kind::Cup:
            add(have & GemBit(z.colour));
            break;
        case Kind::Relic:
            add(have & AnyRelic);
            break;
        case Kind::Boss:
            if (z.area != 2) {
                add(have & BossKey);
            } else {
                add(p.oxide_first || p.oxide_final);
                add(p.oxide_final);
            }
            break;
        }
    }
    return t;
}

HubReader::Live HubReader::ReadLive(const EdenDsmodHostApi& host, std::uint64_t statics,
                                    std::uint64_t client, const std::string& level) {
    Live live;
    live.in_hub = level.starts_with("octane/h100_hub/");
    s32 mode = 0;
    // CClient +0x144: the game mode, 1 = adventure (COctaneGameManager::isAdventureMode)
    live.adventure = live.in_hub || (Get(host, client + 0x144, mode) && mode == 1);
    u64 manager = 0;
    s32 area = 0;
    if (live.adventure && Ptr(host, statics + OffGameManager, manager) && Get(host, manager + 0xD60, area) &&
        area >= 1 && area <= AreaCount)
        live.area = area;
    return live;
}

bool HubReader::ReadProgress(const EdenDsmodHostApi& host, std::uint64_t statics, Progress& out) {
    u64 manager = 0, slot = 0, system = 0, list = 0, items = 0;
    u32 count = 0;
    problem = "the save slot or the level list";
    if (!Ptr(host, statics + OffGameManager, manager) || !Ptr(host, manager + 0xDC0, slot) ||
        !Ptr(host, statics + OffZoneInfoSystem, system) || !Ptr(host, system + 0x28, list) ||
        !Get(host, list + 0x0C, count) || !Ptr(host, list + 0x20, items) || count == 0 || count > MaxZones)
        return false;
    if (items != list_items || count != list_count) {
        problem = "a track missing from the level list";
        // the level list: find each track's entry once (it is built when the game starts)
        zone = {};
        for (u32 i = 0; i < count; ++i) {
            u64 info = 0, save = 0, name = 0;
            if (!Ptr(host, items + 8ull * i, info))
                continue;
            int t = Ptr(host, info + 0x10, name) ? TrackIndex(Str(host, name)) : -1;
            if (t < 0 && Ptr(host, info + 0x160, save) && Ptr(host, save + 0x10, name))
                t = TrackIndex(Str(host, name));
            if (t < 0)
                continue;
            zone[t] = info;
            u64 text = 0;
            names[t] = Ptr(host, info + 0xA0, text) ? Str(host, text) : std::string{};
            bosses[t] = Ptr(host, info + 0xB0, text) ? Str(host, text) : std::string{};
        }
        if (std::find(zone.begin(), zone.end(), u64{0}) != zone.end())
            return false; // not all there yet: look again next time
        list_items = items;
        list_count = count;
    }
    problem = "the trophy and key counts";
    Progress p;
    s32 counts[2]{};
    u8 oxide[2]{};
    if (!Get(host, slot + 0x0C, counts) || !Get(host, slot + 0x54, oxide) || counts[0] < 0 ||
        counts[0] > TrophyTotal || counts[1] < 0 || counts[1] > KeyTotal)
        return false;
    p.trophies = counts[0];
    p.keys = counts[1];
    p.oxide_first = oxide[0] != 0;
    p.oxide_final = oxide[1] != 0;
    problem = "a track's record";
    for (int t = 0; t < TrackCount; ++t) {
        u64 save = 0, session = 0;
        if (!Ptr(host, zone[t] + 0x160, save) || !Ptr(host, save + 0x20, session) ||
            !Get(host, session + 0x50, p.rewarded[t])) {
            list_items = 0; // the list may have been rebuilt
            return false;
        }
    }
    p.names = names;
    p.bosses = bosses;
    out = std::move(p);
    problem = "";
    return true;
}

} // namespace CtrHub
