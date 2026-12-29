#pragma once

#include "captures.h"

namespace spira::captures {

// The capture ID is a position in the game's history array. It is neither
// the battle model ID nor the order in which the arena lists each area.
// The journal column preserves the original Area conquests flag numbering.
struct Fiend { int id; const char* name; };
struct Area {
    const char* name;
    int journal, size;
    Fiend fiends[12];

    int reached(const Arena& arena, int target) const {
        if (!arena.known) return -1;
        int count = 0;
        for (int i = 0; i < size; ++i)
            count += arena.counts[fiends[i].id] >= target;
        return count;
    }
};

inline constexpr int area_count = 13, species_count = 102;
inline constexpr Area areas[area_count] = {
    {"Besaid", 1, 3, {
        {8,"Dingo"}, {27,"Condor"}, {15,"Water Flan"}}},
    {"Kilika", 2, 4, {
        {21,"Dinonix"}, {30,"Killer Bee"}, {61,"Yellow Element"}, {38,"Ragora"}}},
    {"Mi'ihen Highroad", 3, 8, {
        {9,"Mi'ihen Fang"}, {22,"Ipiria"}, {34,"Floating Eye"}, {62,"White Element"},
        {0,"Raldo"}, {50,"Vouivre"}, {85,"Bomb"}, {47,"Dual Horn"}}},
    {"Mushroom Rock", 4, 7, {
        {23,"Raptor"}, {5,"Gandarewa"}, {16,"Thunder Flan"}, {63,"Red Element"},
        {51,"Lamashtu"}, {91,"Funguar"}, {40,"Garuda"}}},
    {"Djose Road", 5, 7, {
        {10,"Garm"}, {28,"Simurgh"}, {31,"Bite Bug"}, {17,"Snow Flan"},
        {1,"Bunyip"}, {79,"Basilisk"}, {83,"Ochu"}}},
    {"Thunder Plains", 6, 8, {
        {24,"Melusine"}, {6,"Aerouge"}, {35,"Buer"}, {64,"Gold Element"},
        {52,"Kusariqqu"}, {89,"Larva"}, {76,"Iron Giant"}, {87,"Qactuar"}}},
    {"Macalania", 7, 10, {
        {11,"Snow Wolf"}, {25,"Iguion"}, {32,"Wasp"}, {36,"Evil Eye"}, {18,"Ice Flan"},
        {65,"Blue Element"}, {2,"Murussu"}, {3,"Mafdet"}, {94,"Xiphos"}, {71,"Chimera"}}},
    {"Bikanel", 8, 6, {
        {12,"Sand Wolf"}, {29,"Alcyone"}, {53,"Mushussu"}, {41,"Zu"}, {42,"Sand Worm"}, {88,"Cactuar"}}},
    {"Calm Lands", 0, 9, {
        {13,"Skoll"}, {33,"Nebiros"}, {19,"Flame Flan"}, {4,"Shred"}, {80,"Anacondaur"},
        {57,"Ogre"}, {73,"Coeurl"}, {72,"Chimera Brain"}, {55,"Malboro"}}},
    {"Stolen Fayth", 9, 9, {
        {26,"Yowie"}, {7,"Imp"}, {66,"Dark Element"}, {54,"Nidhogg"}, {92,"Thorn"},
        {48,"Valaha"}, {68,"Epaaj"}, {44,"Ghost"}, {98,"Tonberry"}}},
    {"Mt. Gagazet", 10, 12, {
        {14,"Bandersnatch"}, {37,"Ahriman"}, {20,"Dark Flan"}, {86,"Grenade"},
        {39,"Grat"}, {49,"Grendel"}, {58,"Bashura"}, {84,"Mandragora"},
        {69,"Behemoth"}, {60,"Splasher"}, {45,"Achelous"}, {46,"Maelspike"}}},
    {"Inside Sin", 11, 9, {
        {93,"Exoray"}, {97,"Wraith"}, {77,"Gemini A"}, {78,"Gemini B"}, {75,"Demonolith"},
        {56,"Great Malboro"}, {90,"Barbatos"}, {81,"Adamantoise"}, {70,"Behemoth King"}}},
    {"Omega Ruins", 12, 10, {
        {100,"Zaurus"}, {102,"Floating Death"}, {67,"Black Element"}, {101,"Halma"}, {95,"Puroboros"},
        {96,"Spirit"}, {103,"Machea"}, {74,"Master Coeurl"}, {99,"Master Tonberry"}, {82,"Varuna"}}}
};

constexpr bool valid_catalog() {
    bool seen[Arena::span]{}, used[area_count]{};
    int n = 0;
    for (const auto& area : areas) {
        if (area.journal < 0 || area.journal >= area_count || used[area.journal] ||
            area.size < 1 || area.size > 12) return false;
        used[area.journal] = true;
        for (int i = 0; i < area.size; ++i) {
            const auto& f = area.fiends[i];
            if (!f.name || f.id < 0 || f.id >= Arena::span || seen[f.id]) return false;
            seen[f.id] = true;
            ++n;
        }
    }
    return n == species_count && !seen[43] && !seen[59];
}
static_assert(valid_catalog());

inline int reached(const Arena& arena, int target) {
    if (!arena.known) return -1;
    int count = 0;
    for (const auto& area : areas) count += area.reached(arena, target);
    return count;
}

inline uint64_t completed_areas(const Arena& arena) {
    uint64_t bits = 0;
    for (const auto& a : areas)
        if (a.reached(arena, 1) == a.size) bits |= uint64_t{1} << a.journal;
    return bits;
}
} // namespace spira::captures
