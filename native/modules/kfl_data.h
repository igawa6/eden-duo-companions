// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Kirby and the Forgotten Land 1.1.0: names and mission texts from the player's own romfs, read
// once at runtime (nothing is shipped).
// - yaml/Scn/Step/Mission/CustomMissionData.bin: per stage ("Level1/Stage1") its 4 custom
//   missions (Kind, Label, Count, TimeLimitSec, CopyAbilityName, DeformAbilityName). XBIN version
//   4 with absolute offsets (Kirby's Return to Dream Land's reader expects relative ones).
// - msg/Kirby15/<lang>/Mission.msbt: Title_<Label or Kind>; tags 3.1 = Count, 3.3 = time limit,
//   3.10 = ability name, 3.28 / 3.29 = the in-game progress (left out here).
// - msg/Kirby15/<lang>/Name/StageName.msbt (Level1Stage1), AreaName.msbt (Level1),
//   AbilityName.msbt (Copy_<name>, Deform_<name>), Town.msbt (Title_<place>), FigureName.msbt,
//   CstageName.msbt; AbilityList.msbt (CopyAbility_Detail_<name>).
// - yaml/Scn/Step/Map/TownAbilityRoomData.bin: Performance.<name>.Attack / RapidFire (0..5).
// - yaml/Scn/Step/Map/WmapData.bin: Cstage.Level<w>.<group>[].StageKind, the Treasure Roads per world.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "kfl_progress.h"
#include "kirby_assets.h"

namespace KflData {

/// A Forgotten Land XBIN YAML document (version 4: absolute offsets).
std::optional<KirbyAssets::YamlNode> ReadXbin4(std::span<const std::uint8_t> bin);

/// "Level<w>Stage<s>" for a StoryStageKind index (1 = Level0Stage1, 2 = Level1Stage1 ...), "" for 0
/// or out of range.
std::string StageKey(int index);
/// The world (StoryLevelKind 1 = Level0 ...) a stage belongs to: 0 = Level0 ... 7 = Level7, -1 for none.
int StageWorld(int index);
/// The stage's number inside its world, from 1.
int StageNumber(int index);
/// The StoryStageKind index of world `w` (0..7) stage `s` (1..), -1 when there is none.
int StageIndex(int world, int stage);
/// Stages in world `w` (Level0: 1, Level1-5: 5, Level6: 6, Level7: 1).
int StagesInWorld(int world);

struct StageInfo {
    std::string name;                                   // one line
    int hidden{};                                       // Waddle Dees hidden in the stage (RescueWaddleDee Count)
    int rescue{-1};                                     // the RescueWaddleDee mission slot, -1 for none
    std::array<int, KflProgress::MissionSlots> target{}; // each mission's goal ("Count": 3 burgers), 0 for none
    std::array<std::string, KflProgress::MissionSlots> missions; // empty when the stage has none
};

struct Ability {
    std::string name, detail;  // AbilityName Copy_<n>; AbilityList CopyAbility_Detail_<n> (one paragraph)
    int attack2{-1}, rapid2{-1}; // the shop's Attack / RapidFire in half stars (0..10), -1 = unknown
};

struct Road {
    std::string title, name; // CstageName: "Slice!" / "Cutter Road"
};

struct Data {
    std::array<StageInfo, KflProgress::StageCount> stages;
    std::array<std::string, 8> worlds;                  // Level0 .. Level7
    std::map<std::string, std::string> town;            // Town.msbt Title_<place> -> text
    std::array<Ability, KflProgress::SubKindCount> abilities;  // by CopyAbilitySubKind (kfl_enums.h)
    std::array<std::string, KflProgress::FigureCount> figures; // FigureName, by FigureKind
    std::array<Road, KflProgress::CstageCount> roads;          // by CstageStageKind
    std::array<std::vector<int>, 7> world_roads;               // [1..6]: the world's Treasure Roads, map order
};

/// Everything above, in UTF-8; nullopt when CustomMissionData or the messages cannot be read.
std::optional<Data> Load(const KirbyAssets::RomfsReader& read, const std::string& lang = "US_English");

/// The text of one custom mission (exposed for tests).
std::string MissionText(std::span<const std::uint8_t> mission_msbt, std::span<const std::uint8_t> ability_msbt,
                        const KirbyAssets::YamlNode& mission);

/// UTF-32 to UTF-8.
std::string Utf8(const std::u32string& s);

} // namespace KflData
