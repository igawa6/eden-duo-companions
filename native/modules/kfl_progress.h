// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Kirby and the Forgotten Land 1.1.0: reads the progress the companion pages show from one
// Storage.File.Root (the scene's live one, kfl_reader.h). Layout (docs/recon.md):
// - fields follow the save's order, 8 bytes each; objects are pointers, structs are inline;
// - a table (keyed by an enum) has its entry count at +0x20 and a data pointer at +0x28; object
//   entries are pointers, enum entries are 8-byte values (low 32 bits);
// - an array has its count (u32) at +0x10 and a data pointer at +0x18; enum elements take 8 bytes,
//   bools 4.
#pragma once

#include <array>
#include <cstdint>
#include <functional>

namespace KflProgress {

using u64 = std::uint64_t;
using u32 = std::uint32_t;
using ReadFn = std::function<bool(u64, void*, std::size_t)>;

inline constexpr int StageCount = 34;    // Storage.File.StoryStageKind: Invalid, Level0Stage1, Level1Stage1 ... Level7Stage1
inline constexpr int MissionSlots = 4;   // StoryStageData.Mission.CustomMissionPhaseArray
inline constexpr int RescueSlots = 5;    // StoryStageData.Mission.IsRescuedArray
inline constexpr int UnlockCount = 56;   // Storage.File.TownUnlockType
inline constexpr int AbilityCount = 15;  // ScnContext.Step.CopyAbilityKindType
inline constexpr int SubKindCount = 37;  // Storage.File.CopyAbilitySubKindSerialId
inline constexpr int FigureCount = 257;  // Storage.File.FigureKind (Invalid first)
inline constexpr int CstageCount = 58;   // Storage.File.CstageStageKind (Invalid first)

// Root fields
inline constexpr u64 RootPlayer = 0x28, RootStoryStages = 0x38, RootCstages = 0x40, RootAbilities = 0x50,
                     RootSubKinds = 0x58, RootFigures = 0x68, RootTown = 0x70;
// Player: the inline StageKey LastStageInStoryWmap
inline constexpr u64 PlayerLastCategory = 0x38, PlayerLastLevel = 0x40, PlayerLastIndex = 0x58;
// Town
inline constexpr u64 TownLevelAt = 0x18, TownUnlock = 0x20, TownStreetLive = 0x80, TownFoodSpend = 0x98;
// tables and arrays
inline constexpr u64 TableCount = 0x20, TableData = 0x28, ArrayCount = 0x10, ArrayData = 0x18;

enum Phase : std::uint8_t { Secret = 0, Disclosed = 1, Successed = 2 };

struct Stage {
    bool unlocked{}, cleared{};
    u32 best{}; // BestPointStar
    std::array<std::uint8_t, MissionSlots> phase{};
    std::array<bool, RescueSlots> rescued{};
    bool operator==(const Stage&) const = default;
};

struct Progress {
    std::array<Stage, StageCount> stages{};
    u32 last_category{}, last_level{}, last_index{}; // Player.LastStageInStoryWmap
    // where the player is now, from the scene's map path (kfl_place.h): 0 unknown, 1 town, 2 world map,
    // 3 elsewhere, 4 a story stage "Level<live_level>/Stage<live_stage>"
    int place{}, live_level{-1}, live_stage{-1};
    int recent_level{-1}, recent_stage{-1}; // the stage just left, until the map entry is written (KflView::Track)
    // the missions of the stage being played (place 4), read live (kfl_live.h): live_ok when read
    bool live_ok{};
    std::array<std::uint8_t, MissionSlots> live_phase{};
    std::array<bool, RescueSlots> live_rescued{};
    std::array<int, MissionSlots> live_count{}; // how far each mission is in this run (kfl_live.h)
    u32 town_level{}, street_live{}, food_spend{};
    std::array<std::uint8_t, UnlockCount> unlock{};  // TownUnlockPhase: Locked 0, Unlocked 1, WatchedUnlockEvent 3
    u32 figures_got{}, figures_total{};               // Figures with GetNum > 0, of all but Invalid
    std::array<bool, AbilityCount> ability_gotten{};  // CopyAbilitys[].IsGotten
    u32 ability_count{};
    std::array<bool, SubKindCount> blueprint{}, evolved{}; // CopyAbilitySubKindDatas[]: IsGotBlueprint, IsEvolved
    u32 cstage_cleared{}, cstage_total{};             // CstageStages (Treasure Road)
    std::array<bool, FigureCount> figure_got{};       // Figures[].GetNum > 0, by FigureKind
    struct Cstage {
        bool unlocked{}, cleared{};
        u32 best_ms{}; // BestClearTimeMsec
        bool operator==(const Cstage&) const = default;
    };
    std::array<Cstage, CstageCount> cstages{};        // by CstageStageKind
    bool operator==(const Progress&) const = default;
};

/// Reads everything from the Root at `root`; false (and `out` partly filled) when the stages or
/// the town cannot be read. The collection counts stay 0 when their tables cannot be read.
bool Read(const ReadFn& read, u64 root, Progress& out);

} // namespace KflProgress
