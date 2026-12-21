// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace dktf {

enum class WorldId : uint8_t {
    W1_LostMangroves = 0,
    W2_AutumnHeights = 1,
    W3_BrightSavannah = 2,
    W4_SeaBreezeCove = 3,
    W5_JuicyJungle = 4,
    W6_DonkeyKongIsland = 5,
    W7_SecretSeclusion = 6,
    Count = 7
};

struct WorldMeta {
    uint8_t index; // 1..7
    const char* short_code;
    const char* name;
    const char* subtitle;
};

inline constexpr std::array<WorldMeta, 7> kWorlds{{
    {1, "W1", "Lost Mangroves", "Tropical Shipwreck Coast"},
    {2, "W2", "Autumn Heights", "Alpine Timber & Windmills"},
    {3, "W3", "Bright Savannah", "Sunbaked Baobab Plains"},
    {4, "W4", "Sea Breeze Cove", "Coral Reefs & Sunken Ruins"},
    {5, "W5", "Juicy Jungle", "Harvest Orchard & Jelly"},
    {6, "W6", "Donkey Kong Island", "Snowmad Frozen Homeland"},
    {7, "W7", "Secret Seclusion", "Ancient Golden Temple"},
}};

struct TimeAttackTargets {
    uint16_t bronze_sec;
    uint16_t silver_sec;
    uint16_t gold_sec;
    uint16_t shiny_gold_sec;
};

struct StageMeta {
    uint8_t world; // 1..7
    const char* code;
    const char* name;
    uint8_t puzzle_pieces; // 5, 7, 9, or 0 for Boss
    uint8_t bonus_rooms;   // 0..3
    bool is_boss;
    bool is_k_stage;
    bool has_kong_letters;
    bool has_secret_exit;
    const char* secret_unlocks; // e.g. "1-A", "2-B", or ""
    TimeAttackTargets ta;
};

// Complete Donkey Kong Country: Tropical Freeze stage table (Worlds 1-7).
inline constexpr StageMeta kStages[] = {
    // ---- World 1: Lost Mangroves ----
    {1, "1-1",    "Mangrove Cove",       9, 1, false, false, true,  false, "",         {150, 115,  90,  76}},
    {1, "1-2",    "Shipwreck Shore",     9, 1, false, false, true,  true,  "1-A",      {155, 120,  95,  80}},
    {1, "1-3",    "Canopy Chaos",        7, 2, false, false, true,  true,  "1-B",      {165, 130, 102,  86}},
    {1, "1-A",    "Zip-Line Shrine",     5, 1, false, false, true,  false, "",         {125,  95,  74,  62}},
    {1, "1-4",    "Trunk Twister",       5, 1, false, false, true,  false, "",         {175, 138, 108,  92}},
    {1, "1-B",    "Busted Bayou",        9, 0, false, false, true,  false, "",         {130, 100,  78,  65}},
    {1, "1-K",    "Swinger Flinger",     5, 0, false, true,  false, false, "",         {115,  88,  68,  56}},
    {1, "1-Boss", "Big Top Bop",         0, 0, true,  false, false, false, "",         {180, 140, 105,  85}},

    // ---- World 2: Autumn Heights ----
    {2, "2-1",    "Windmill Hills",      9, 2, false, false, true,  false, "",         {185, 145, 115,  98}},
    {2, "2-2",    "Mountain Mania",      7, 1, false, false, true,  false, "",         {170, 135, 105,  88}},
    {2, "2-3",    "Horn Top Hop",        5, 1, false, false, true,  false, "",         {175, 140, 110,  92}},
    {2, "2-4",    "Sawmill Thrill",      5, 1, false, false, true,  true,  "2-A",      {180, 142, 112,  95}},
    {2, "2-A",    "Crumble Cavern",      7, 2, false, false, true,  false, "",         {135, 105,  82,  68}},
    {2, "2-5",    "Alpine Incline",      5, 2, false, false, true,  false, "",         {190, 150, 118,  99}},
    {2, "2-6",    "Wing Ding",           5, 2, false, false, true,  false, "",         {185, 145, 114,  96}},
    {2, "2-B",    "Rodent Ruckus",       5, 1, false, false, true,  false, "",         {140, 110,  86,  72}},
    {2, "2-K",    "Bopopolis",           5, 0, false, true,  false, false, "",         {125,  96,  74,  62}},
    {2, "2-Boss", "Mountaintop Tussle",  0, 0, true,  false, false, false, "",         {195, 150, 115,  92}},

    // ---- World 3: Bright Savannah ----
    {3, "3-1",    "Grassland Groove",    9, 1, false, false, true,  false, "",         {195, 155, 122, 104}},
    {3, "3-2",    "Baobab Bonanza",      7, 1, false, false, true,  false, "",         {185, 145, 115,  96}},
    {3, "3-3",    "Frantic Fields",      5, 2, false, false, true,  false, "",         {180, 140, 110,  92}},
    {3, "3-4",    "Scorch 'n' Torch",    7, 2, false, false, true,  false, "",         {195, 152, 120, 100}},
    {3, "3-A",    "Rickety Rafters",     5, 1, false, false, true,  false, "",         {145, 112,  88,  74}},
    {3, "3-5",    "Twilight Terror",     5, 1, false, false, true,  true,  "3-A, 3-B", {185, 145, 115,  96}},
    {3, "3-B",    "Bramble Scramble",    7, 2, false, false, true,  false, "",         {150, 118,  92,  76}},
    {3, "3-6",    "Cannon Canyon",       5, 2, false, false, true,  false, "",         {190, 148, 116,  98}},
    {3, "3-K",    "Precarious Pendulums",5, 0, false, true,  false, false, "",         {130, 100,  78,  65}},
    {3, "3-Boss", "Triple Trouble",      0, 0, true,  false, false, false, "",         {210, 165, 125, 100}},

    // ---- World 4: Sea Breeze Cove ----
    {4, "4-1",    "Deep Keep",           7, 2, false, false, true,  true,  "4-A",      {205, 162, 128, 108}},
    {4, "4-2",    "High Tide Ride",      5, 1, false, false, true,  false, "",         {185, 145, 114,  95}},
    {4, "4-3",    "Amiss Abyss",         9, 2, false, false, true,  false, "",         {215, 170, 134, 112}},
    {4, "4-A",    "Rockin' Relics",      9, 2, false, false, true,  true,  "4-B",      {150, 118,  92,  76}},
    {4, "4-4",    "Irate Eight",         5, 2, false, false, true,  false, "",         {220, 174, 136, 115}},
    {4, "4-B",    "Shoal Atoll",         5, 1, false, false, true,  false, "",         {145, 115,  90,  75}},
    {4, "4-5",    "Sea Stack Attack",    7, 2, false, false, true,  false, "",         {200, 158, 124, 104}},
    {4, "4-6",    "Current Capers",      5, 1, false, false, true,  false, "",         {195, 152, 120, 100}},
    {4, "4-K",    "Spinning Spines",     5, 0, false, true,  false, false, "",         {135, 105,  82,  68}},
    {4, "4-Boss", "Fugu Fright",         0, 0, true,  false, false, false, "",         {215, 168, 130, 105}},

    // ---- World 5: Juicy Jungle ----
    {5, "5-1",    "Harvest Hazards",     7, 2, false, false, true,  false, "",         {195, 154, 120, 102}},
    {5, "5-2",    "Reckless Ride",       5, 2, false, false, true,  false, "",         {180, 142, 112,  94}},
    {5, "5-3",    "Fruity Factory",      5, 1, false, false, true,  true,  "5-A",      {205, 162, 126, 106}},
    {5, "5-A",    "Beekeeping",          7, 2, false, false, true,  false, "",         {150, 118,  92,  78}},
    {5, "5-4",    "Panicky Paddles",     9, 2, false, false, true,  true,  "5-B",      {210, 165, 130, 110}},
    {5, "5-5",    "Jelly Jamboree",      7, 1, false, false, true,  false, "",         {190, 150, 118,  98}},
    {5, "5-B",    "Platform Problems",   5, 2, false, false, true,  false, "",         {155, 122,  95,  80}},
    {5, "5-6",    "Frosty Fruits",       5, 1, false, false, true,  false, "",         {200, 158, 124, 104}},
    {5, "5-K",    "Slippy Spikes",       5, 0, false, true,  false, false, "",         {140, 110,  86,  72}},
    {5, "5-Boss", "Punch Bowl",          0, 0, true,  false, false, false, "",         {225, 175, 135, 110}},

    // ---- World 6: Donkey Kong Island ----
    {6, "6-1",    "Homecoming Hijinx",   5, 1, false, false, true,  false, "",         {205, 162, 128, 108}},
    {6, "6-2",    "Seashore War",        5, 2, false, false, true,  false, "",         {195, 154, 120, 102}},
    {6, "6-3",    "Aqueduct Assault",    5, 1, false, false, true,  false, "",         {190, 150, 118,  98}},
    {6, "6-4",    "Blurry Flurry",       7, 2, false, false, true,  false, "",         {185, 145, 115,  96}},
    {6, "6-5",    "Forest Folly",        5, 1, false, false, true,  false, "",         {200, 158, 124, 104}},
    {6, "6-6",    "Cliffside Slide",     5, 0, false, false, true,  false, "",         {190, 150, 118,  98}},
    {6, "6-A",    "Dynamite Dash",       5, 2, false, false, true,  false, "",         {145, 112,  88,  74}},
    {6, "6-7",    "Frozen Frenzy",       5, 2, false, false, true,  true,  "6-A, 6-B", {210, 165, 130, 110}},
    {6, "6-8",    "Meltdown Mayhem",     5, 1, false, false, true,  false, "",         {205, 162, 128, 108}},
    {6, "6-B",    "Icicle Arsenal",      7, 2, false, false, true,  false, "",         {155, 122,  95,  80}},
    {6, "6-K",    "Crazy Clouds",        5, 0, false, true,  false, false, "",         {145, 114,  88,  74}},
    {6, "6-Boss", "Volcano Dome",        0, 0, true,  false, false, false, "",         {260, 205, 160, 130}},

    // ---- World 7: Secret Seclusion (no K-O-N-G letters in W7) ----
    {7, "7-1",    "Levitation Station",  5, 0, false, false, false, false, "",         {165, 130, 102,  85}},
    {7, "7-2",    "Rocket Rails",        5, 0, false, false, false, false, "",         {160, 126,  98,  82}},
    {7, "7-3",    "Golden Temple",       5, 0, false, false, false, false, "",         {175, 138, 108,  90}},
};

inline constexpr size_t kStageCount = sizeof(kStages) / sizeof(kStages[0]);

inline int find_stage_index(const char* code) {
    if (!code)
        return -1;
    for (size_t i = 0; i < kStageCount; ++i) {
        const char* a = kStages[i].code;
        const char* b = code;
        while (*a && *b && *a == *b) {
            ++a;
            ++b;
        }
        if (*a == '\0' && *b == '\0')
            return static_cast<int>(i);
    }
    return -1;
}

inline int count_stages_in_world(uint8_t world) {
    int count = 0;
    for (size_t i = 0; i < kStageCount; ++i) {
        if (kStages[i].world == world)
            ++count;
    }
    return count;
}

} // namespace dktf
