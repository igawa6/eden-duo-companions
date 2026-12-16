// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// FANTASY LIFE i display text and level data, read at runtime from the player's own IoStore (pakchunk0-Switch):
//  - Life names:  Game/Content/GameData/Life/GDSLifeText_Noun   ("life0004" -> row "name_life0004" -> "Magician")
//  - NPC names:   Game/Content/GameData/Chara/GDSCharaText_Noun ("para_chr002500" -> row "name_chr002500" -> "Kunugi")
//  - EXP curve:   Game/Content/GameData/Chara/GDSCharaLevelConfig (cumulative EXP to reach each level, 1..100)
// The GDS packages are zen packages whose name map holds the row keys; the text rows carry every language, English
// being the first ASCII string of a row. No game text is shipped.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include <string_view>
#include <unordered_map>

#include "fli_iostore.h"

namespace FliText {

enum class ExpKind { Chara, Life }; // both use GDSCharaLevelConfig (no separate Life table exists in GameData)

class Texts {
public:
    // `chunk0` is the container path without extension, e.g. ".../Paks/pakchunk0-Switch". False when nothing loaded.
    bool Load(FliIo::FileReader read, const std::string& chunk0);

    // "life0004" (or "name_life0004") -> "Magician"; empty when unknown
    std::string LifeName(std::string_view life_id) const;
    // "para_chr002500" (or "chr002500") -> "Kunugi"; empty when unknown
    std::string CharaName(std::string_view param_id) const;
    // A companion's Life id from its GDSCharaParameter row ("para_chr002500" -> "life0011"); empty when the row has none
    std::string CharaLife(std::string_view param_id) const;
    // Cumulative EXP needed to reach `level` (1..100; level 1 = 0); 0 when the table is not loaded or out of range.
    std::uint64_t ExpForLevel(ExpKind kind, int level) const;
    // EXP between `level` and `level + 1` (0 at the cap or when unknown).
    std::uint64_t ExpToNext(ExpKind kind, int level) const;

    // "Map_000100" -> "Base Camp" (GDSMapText_Noun); empty when unknown
    std::string MapName(std::string_view map_id) const;
    // Life rank names (GDSLifeText_Noun "name_life_rank_0001".."0008" = None, Novice, Fledgling, Apprentice, Adept, Expert, Master, Hero);
    // `license_rank` is the 0-based GDSLicenseRankData row (0 -> "None", 1 -> "Novice", 2 -> "Fledgling" ...); empty when out of range
    std::string LifeRankName(int license_rank) const;
    // "iwp02000230" / "iam01007040" / "imt01000010" / "ics01000780" (or "name_<id>") -> display name (GDSItemText_Noun); empty when unknown
    std::string ItemName(std::string_view item_id) const;
    // chapter number 1..7 -> "Life on a Mysterious Island" (GDSPhaseTitleText "title_c01_0010"); empty when unknown
    std::string ChapterTitle(int chapter_no) const;
    // GDSBattleAddStatus id ("add_st_burn" or "burn") -> "Burned" (GDSMenuText rows "add_st_*"); empty when unknown
    std::string StatusEffectName(std::string_view id) const;
    // "qm010000_01", "qsb100101_0603", "qsa_life01_020" (or "title_<id>"; a trailing "_01" is optional) -> title (GDSQuestTitleText)
    std::string QuestName(std::string_view quest_id) const;
    // research: the first `n` rows of one table ("item", "quest", "chapter", "status", "rank") as "key=text"
    std::string TableSample(std::string_view table, std::size_t n) const;
    std::size_t ItemNameCount() const { return item_names.size(); }
    std::size_t QuestNameCount() const { return quest_names.size(); }
    std::size_t StatusNameCount() const { return status_names.size(); }

    // research: the first `n` rows of GDSMapText_Noun as "key=text"
    std::string MapKeysSample(std::size_t n) const;
    // The area's minimap bounds from its GDSMapMinimap sheet in pakchunk0 (world minX, maxX, minY, maxY over the whole area
    // texture): the row "minimap_<area>" or "<area>_minimap", else the sheet's only row. False for areas without a sheet and
    // for the tiled open-world maps (rows "..._parts..."), which use the HUD's tiles instead.
    bool MinimapBounds(std::string_view area, int (&out)[4]) const;
    std::size_t MinimapSheetCount() const { return minimap_sheets.size(); }
    std::string MinimapSample(std::size_t n) const;
    std::size_t MapNameCount() const { return map_names.size(); }
    std::size_t CharaLifeCount() const { return chara_life.size(); }

    bool HasNames() const { return !names.empty(); }
    bool HasExp() const { return have_exp; }
    std::size_t NameCount() const { return names.size(); }
    std::size_t LifeCount() const { return CountPrefix("name_life"); }
    std::size_t CharaCount() const { return CountPrefix("name_chr"); }

private:
    std::size_t CountPrefix(std::string_view prefix) const {
        std::size_t n = 0;
        for (const auto& kv : names)
            n += kv.first.starts_with(prefix) ? 1 : 0;
        return n;
    }
    std::unordered_map<std::string, std::string> names; // "name_life0004" -> "Magician"
    std::unordered_map<std::string, std::string> chara_life; // "para_chr002500" -> "life0011"
    std::unordered_map<std::string, std::string> item_names; // "name_iwp02000230" -> "Napdragon Sword" (GDSItemText_Noun)
    std::unordered_map<std::string, std::string> quest_names; // "title_qm010000_01" -> title (GDSQuestTitleText)
    std::unordered_map<std::string, std::string> chapter_titles; // "title_c01_0010" (GDSPhaseTitleText)
    std::unordered_map<std::string, std::string> status_names; // "add_st_burn" -> "Burned" (GDSMenuText)
    std::unordered_map<std::string, std::string> map_names; // every row of GDSMapText_Noun
    struct MinimapRow {
        std::string key;
        int b[4]{};
    };
    std::map<std::string, std::vector<MinimapRow>> minimap_sheets; // "Map_100300" -> its rows
    std::uint32_t exp[101]{};
    bool have_exp{};
};

} // namespace FliText
