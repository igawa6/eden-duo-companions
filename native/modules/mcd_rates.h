// 0.0.18: how often the module reads the game. Every rate is a named constant in this one file.
//
// The host calls the module's tick 60 times a second. Until 0.0.17 the module read the game on every tick (about 80 module reads, 240 host reads a tick on the Thor). From 0.0.18
// the game is read in passes, spread over the ticks so that no tick carries more than one section's reads; the ticks in between make no game read and only publish what the
// last pass found. Everything the second screen shows is still published on every tick.
//
//   what                                   how often                              where it is set
//   emeralds, level and XP, arrows, souls,
//   item ids, usable flags, slot states,
//   max values, the pointer chain check,
//   the cooldown walk                      kDefaultSampleHz (3), manifest "mcd_sample_hz" 1..60
//   health and its maximum                 kHealthEvery ticks (10 = 6 Hz)        the coordinator's choice, see FIXES.md
//   hide: the plate byte, while hiding     every kPlateEvery ticks (2 = 30 Hz); no read while not hiding
//   hide: the two Solo visibility fields   the sample rate
//   hide: the world pointers, while hiding every kWorldEvery ticks (10)
//   hide: full validation before a store  every 90, 93 and 99 ticks (unchanged since 0.0.14)
//
//   0.0.21, the map tab (mcd_mapview.cpp). All of it runs only while the page "map" is on screen (get_text "__page"); otherwise the map does no read at all.
//   GameBP check (registry, grid pointer, load state, list headers)   the sample rate (kDefaultSampleHz), one tick in kPeriod
//   hero position and yaw (2 reads)                                    every kMapHeroEvery ticks (10 a second)
//   objectives and rewards, the chest and secret counters, players     every kMapListsEvery ticks (2 s), each on its own tick
//   terrain rows (type and height), once per level                     kMapSliceReads reads a tick, the rows nearest the hero first
//   fog near the hero (rows within the reveal radius plus a margin)    every kMapFogNearEvery ticks (1 s) when the hero changed its coarse cell
//   fog, the whole layer                                               every kMapFogFullEvery ticks (15 s)
//   terrain header check (a regenerated or replaced row)               every kMapVerifyEvery ticks (15 s)
//   a new picture (at most)                                            every kMapPublishEvery ticks (10 a second), only when something changed
// To set the health rate to 3 Hz make kHealthEvery equal to the sample period (20); for 10 Hz make it 6. It is only a number of ticks.
#pragma once
#include <algorithm>
#include <cstdint>

namespace McdRates {
constexpr std::uint32_t kTickHz = 60;          // the host's tick rate
constexpr std::uint32_t kDefaultSampleHz = 3;  // everything shown, unless the manifest says otherwise
constexpr std::uint32_t kMinSampleHz = 1, kMaxSampleHz = 60;
constexpr std::uint64_t kHealthEvery = 10;     // ticks between two health reads (6 Hz). The coordinator's choice; 20 gives 3 Hz, 6 gives 10 Hz
constexpr std::uint64_t kPlateEvery = 2;       // ticks between two plate reads while hiding
constexpr std::uint64_t kWorldEvery = 10;      // ticks between two world pointer reads while hiding steadily
// the phase of each section inside its period, so that the sections do not fall on the same tick
constexpr std::uint64_t kPhaseHud = 2, kPhaseChain = 5, kPhaseSlots = 9, kPhaseHealth = 7, kPhaseSoloU = 3, kPhaseSoloS = 13, kPhaseWorld = 1;

// ticks between two passes for a rate in Hz (1 = every tick)
constexpr std::uint64_t PeriodFor(std::uint32_t hz) {
    const std::uint32_t h = std::clamp(hz, kMinSampleHz, kMaxSampleHz);
    return (kTickHz + h / 2) / h;
}
constexpr std::uint64_t kMapHeroEvery = 6, kMapListsEvery = 120, kMapFogNearEvery = 60, kMapFogFullEvery = 900, kMapVerifyEvery = 900, kMapPublishEvery = 6;
constexpr int kMapSliceReads = 4;
} // namespace McdRates
