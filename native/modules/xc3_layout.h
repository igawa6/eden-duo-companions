// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Xenoblade Chronicles 3 Ver. 2.2.0 (main 82D187FE9EF9BE921B8E1B1CDDF7BD28) memory layout.
//
// Movement component: vtable main+0x1B05598 (slot 2 = per-frame update at main+0xB4668C, which
// integrates position in main+0xB470D0). Fields: +0x10 owner, +0x130 position (x, y, z, w),
// +0x1C0 velocity, +0x1D0 acceleration. Same layout as 1.0.0 (vtable main+0x1733C60, integrator
// main+0x89B790). The player's component is the one whose [[+0x10]+0x10] has vtable
// main+0x1B05DA8 (party members: main+0x1B05D60).
//
// Map points: 0x50-byte entries, vtable main+0x1C4DDC0 at +0, position (x, y, z, 0) at +8, kind
// u16 at +0x18. Quest objectives use 0x50x; route/landmark points use 0x2xx.
//
// Navmesh: one live object for the current region, vtable main+0x1B2DF68, path
// "map/<region>.nvda" at +0x58. (Every region's menu/minimap/<region>.mi stays loaded, so those
// do not tell the current one.)
#pragma once

#include <cstdint>

namespace xc3::layout {

inline constexpr std::uint64_t MoverVtable = 0x1B05598;
inline constexpr std::uint64_t MoverOwner = 0x10;
inline constexpr std::uint64_t MoverPosition = 0x130;
inline constexpr std::uint64_t PlayerOwnerVtable = 0x1B05DA8;

inline constexpr std::uint64_t PointVtable = 0x1C4DDC0;
inline constexpr std::uint64_t PointPosition = 0x8;
inline constexpr std::uint64_t PointKind = 0x18;
// Quest points: 0x503 the main story's objective (drawn red), 0x501 the tracked side quest's
// (teal; both stay on the game's minimap at once).
inline constexpr std::uint16_t ObjectiveKind = 0x503;
inline constexpr std::uint16_t TrackedKind = 0x501;

inline constexpr std::uint64_t NavmeshVtable = 0x1B2DF68;
inline constexpr std::uint64_t NavmeshPath = 0x58;

// Party: one object, vtable main+0x1ACA608 (registered as type 5 by a main+0x1ACA5E0 entry),
// holding up to 12 members of 0x3B0 bytes from +0x28; an id of 0 ends the list. Member fields:
// +0x0 character id (1 Noah .. 6 Sena), +0x38 the current class's role (1 defender, 2 attacker,
// 3 healer, as in btl.bdat's class table), +0x3C
// level, +0x40 current HP, +0x44 maximum HP (live during battle). The level is not in the save
// data, which keeps experience only.
inline constexpr std::uint64_t PartyVtable = 0x1ACA608;
inline constexpr std::uint64_t PartyFirst = 0x28;
inline constexpr std::uint64_t PartyStride = 0x3B0;
inline constexpr std::uint32_t PartyMax = 12;
inline constexpr std::uint64_t MemberId = 0x0;
inline constexpr std::uint64_t MemberRole = 0x38;
inline constexpr std::uint64_t MemberLevel = 0x3C;
inline constexpr std::uint64_t MemberHp = 0x40;
inline constexpr std::uint64_t MemberHpMax = 0x44;

// Game data: the component the gold getter at main+0xE895DC returns,
// [[[[[[main+0x1B4B820]]+0x8]]+0x678]+0x198][type id], the type id the u32 at [main+0x1B4D508].
// Most of the save file (bf3game*.sav) is a copy of it; the offsets differ per region.
inline constexpr std::uint64_t GameRoot = 0x1B4B820;
inline constexpr std::uint64_t GameTypeId = 0x1B4D508;
inline constexpr std::uint64_t GameContext = 0x8;
inline constexpr std::uint64_t GameComponents = 0x678;
inline constexpr std::uint64_t GameComponentArray = 0x198;
// 2-bit states (0 not started, 1 in progress, 2 done), four per byte from bit 0, numbered by
// qst.bdat's flag columns: one per quest and one per quest step. Save offset 0x2710.
inline constexpr std::uint64_t GameQuestFlags = 0x3700; // = GameFlags2
inline constexpr std::uint64_t GameQuestFlagsSize = 0x800;
// u32 id of the quest active in the quest menu, 0 when none (its activate routine,
// main+0x643C4C, keeps it current). Save offset 0x7D000, the field settings' first member.
inline constexpr std::uint64_t GameTrackedQuest = 0x102000;
// Explored map cells (the area map's fog), one bitmap per floor: 1 bit per FogCell x FogCell
// world-unit cell, from bit 0 of each byte. Cell (c, r) is the square from the floor's .mi box
// minimum + FogCell * (c, r); a row is the box's width in cells rounded up to whole bytes. A
// region's bitmaps follow each other from its base in floor order (_01, _02, ..), each the size
// the game hardcodes (FogRegions). Save offset 0x7E000.
inline constexpr std::uint64_t GameFog = 0x103000;
inline constexpr float FogCell = 4.0f;
struct FogLayers {
    const char* region;
    std::uint32_t base;
    std::uint32_t sizes[7]; ///< per floor; 0 past the last
};
inline constexpr FogLayers FogRegions[]{
    {"ma01a", 0x00000, {0x12000, 0x6000, 0x1000}},
    {"ma04a", 0x19000, {0x15000, 0x1000, 0x1000, 0x1000}},
    {"ma07a", 0x31000, {0xD000, 0x1000, 0x3000, 0x1000}},
    {"ma09a", 0x43000, {0x15000, 0x1000, 0x1000, 0x2000, 0x2000, 0x1000, 0x1000}},
    {"ma11a", 0x60000, {0x98000, 0x1000}},
    {"ma14a", 0xF9000, {0x1000}},
    {"ma15a", 0xFA000, {0x1000}},
    {"ma21a", 0xFA000, {0x1000}}, // shares ma15a's
    {"ma17a", 0xFB000, {0x5000}},
    {"ma22a", 0x100000, {0x2000}},
};

// User markers (the area map's "Place Marker"): 400 slots of 8 bytes {s16 x, s16 z, u8 map id,
// u8 floor id, u8 kind, u8}, one per floor: slot = region index * MarkersPerRegion + the floor's
// place among the floors the area map lists for its region (mnu.bdat AA6D70CA's rows, the hidden
// ones left out). A map id of 0 is an empty slot; kind 0 is a marker set at the cursor, 1 one
// set on a map icon. The area map stores through main+0xADBD10 and clears a slot inline (its
// hold-Y handler zeroes it between its own drawing calls). In the save, after the fog.
// The game data block's 1-bit flags, 32-bit words. A location (map.bdat <region>_GMK_Location
// row id, 1..3000) is discovered when flag LocationFlagBase + id is set: main+0x3036F4.
inline constexpr std::uint64_t GameFlags1 = 0x1700;
inline constexpr std::uint32_t LocationFlagBase = 0x4537;
inline constexpr std::uint32_t LocationIdMax = 3000;
// The other flag widths follow in one run: 65536 1-bit flags, 65536 2-bit (the quest flags are
// their first ones), 8192 4-bit, 8192 8-bit, then 3072 16-bit ones. 16-bit flag ScenarioFlag is
// the story's progress, the number fld.bdat's scenario conditions give ranges of.
inline constexpr std::uint64_t GameFlags2 = 0x3700;
inline constexpr std::uint64_t GameFlags16 = 0xA700;
inline constexpr std::uint32_t Flags1Count = 65536, Flags2Count = 65536, Flags16Count = 3072;
inline constexpr std::uint32_t ScenarioFlag = 1;
// A container's opened state is the 2-bit flag GameFlags2[ContainerFlagBase + sequential id],
// where the id is SYS_GimmickLocation's SequentialID (the gimmick's u16 at +0x35). The game
// treats 2 as opened. The ids it counts as containers fall in 0 .. ContainerSeqMax.
inline constexpr std::uint32_t ContainerFlagBase = 0x11CC;
inline constexpr std::uint32_t ContainerSeqMax = 0x190;

inline constexpr std::uint64_t GameMarkers = 0x206000;
inline constexpr std::uint32_t MarkerSize = 8;
inline constexpr std::uint32_t MarkersPerRegion = 20;
struct MarkerRegion {
    const char* region;
    std::uint8_t map_id; ///< the id main+0x6257C4 gives the region index, stored in the slot
    std::uint8_t index;  ///< the region index (main+0x6256C4)
    std::uint8_t floors; ///< how many floors the area map lists
};
inline constexpr MarkerRegion MarkerRegions[]{
    {"ma01a", 18, 0, 3}, {"ma04a", 19, 1, 3}, {"ma07a", 20, 2, 3}, {"ma09a", 21, 3, 7},
    {"ma11a", 22, 4, 2}, {"ma14a", 23, 5, 1}, {"ma15a", 24, 6, 1}, {"ma17a", 25, 7, 1},
    {"ma21a", 28, 8, 1}, {"ma22a", 29, 6, 1},
};

// Quest menu state: one object, vtable main+0x1ACA548 (its owner, vtable main+0x1ACA520, points
// to it at +0x48). The quest menu's activate routine (main+0x643C4C) keeps the active quest's id
// by kind: +0x20 the story chapter (always set), +0x28 a hero quest, +0x2C a side quest; at most
// one of the last two is non-zero. The routine sets GameTrackedQuest as well.
inline constexpr std::uint64_t QuestStateVtable = 0x1ACA548;
inline constexpr std::uint64_t QuestStateTrackedHero = 0x28;
inline constexpr std::uint64_t QuestStateTracked = 0x2C;
// Autosave manager: one object in the field, vtable main+0x1B167B0 (+0x10 the per-frame update
// main+0xD3DE48, +0x18 the event handler main+0xD3E3B0). +0x20 is its state, 0 while idle; a
// request event moves it to 1 and it saves slot 0 (bf3game00a) over the next frames, checking
// the game's can-save rules (main+0xD3E8CC on the request, main+0xD3E9AC before writing).
inline constexpr std::uint64_t AutosaveVtable = 0x1B167B0;
inline constexpr std::uint64_t AutosaveState = 0x20;
// f32 seconds since its last save (counts up to a limit; FLT_MAX until the first one).
inline constexpr std::uint64_t AutosaveSinceSave = 0x10;
// Inventory arrays of 16-byte slots {u16 item id, u16 slot, u32 type, u32 serial, u16 amount,
// u16 flags}; an id of 0 is an empty slot. Save offsets are 0x80F58 lower. The serial counts
// pickups across all categories (the menu's "Chronological" order); flag 0x4 is "not checked yet".
inline constexpr std::uint64_t ItemSlotSize = 16;
struct ItemArray {
    std::uint64_t offset;
    std::uint32_t capacity, type;
};
// The first array is the 16 cylinder slots; the 300 gem slots (one per gem crafted, type 2)
// follow it.
inline constexpr ItemArray Cylinders{0xD4BF8, 16, 1};
inline constexpr ItemArray Gems{0xD4CF8, 300, 2};
inline constexpr ItemArray Collectibles{0xD5FB8, 2300, 3};
inline constexpr ItemArray Accessories{0xDEF78, 1500, 5};
inline constexpr ItemArray KeyItems{0xE4D38, 296, 7};

// Characters: 64 records in the game-data block (index = character id - 1). They hold what the
// save's 0x115C-byte records (save offset 0xE3A0) hold, unpacked: a class record is 0xC0 bytes
// here against 0x44 in the save, an art 4 bytes against 2, a skill 6 against 2.
inline constexpr std::uint64_t GameCharacters = 0xF380;
inline constexpr std::uint32_t CharacterStride = 0x3100;
inline constexpr std::uint32_t CharacterCount = 64;
/// u8 class id, 1 .. CharacterClassCount; the byte after it is the class to give back while
/// the story has swapped the character's (0 otherwise).
inline constexpr std::uint32_t CharacterSelected = 0x20;
inline constexpr std::uint32_t CharacterClasses = 0x28;  ///< 64 class records
inline constexpr std::uint32_t CharacterClassCount = 64;
// The stats part after the class records: a vtable (main+CharacterStatsVtable), then u32 level,
// u32 experience. The vtable tells a record of this layout from anything else.
inline constexpr std::uint32_t CharacterStats = 0x3028;
inline constexpr std::uint64_t CharacterStatsVtable = 0x1AAE098;
inline constexpr std::uint32_t ClassRecordSize = 0xC0;
inline constexpr std::uint32_t ClassCp = 0;    ///< u32
inline constexpr std::uint32_t ClassLevel = 6; ///< u8 rank
// u16: the class points the character still needs to unlock the class (rank 0), counted down
// from btl.bdat's NeedTalentPoint<character>; it stays at the full number once unlocked.
inline constexpr std::uint32_t ClassUnlockPoints = 4;
// 7 x {u16 id, u8 level, u8}: the talent art, then the right-hand button group's three (the
// menu's circles) and the left-hand group's three (its diamonds). The class's own arts are in
// its nation's group -- the right for a Kevesi class, the left for an Agnian -- and the master
// arts in the other. An id of 0 is an empty slot, 0xFFFF one not unlocked yet.
inline constexpr std::uint32_t ClassArts = 0x18;
// 8 x {u16 id, u16 level, u16}: the class's four, then three master skills (0xFFFF = locked).
inline constexpr std::uint32_t ClassSkills = 0x34;
inline constexpr std::uint32_t ClassSkillsOwn = 4;
inline constexpr std::uint32_t ClassSkillsShown = 7;
// 3 x {u16 id, u16 inventory index, u16 type}: the first six bytes of the accessory's inventory
// slot, as the game's equip routine (main+0x58689C) copies them.
inline constexpr std::uint32_t ClassAccessories = 0x6A;
// The class record's gem list, an object of its own at +0x98: a vtable (main+GemListVtable),
// +8 the character id, +0x10 a pointer to GameGemLevels, +0x18 one byte per slot -- the gem's
// kind (ITM_Gem's Category - 1, the index into GameGemLevels) or 0xFF when empty -- and at +0x20
// two bytes whose sum is how many slots the character's level has unlocked (the list's own
// count method, vtable +0x48). The gem menu stores through the list's setter (vtable +0x50,
// main+0x2D5740), which refuses a slot past that count.
inline constexpr std::uint32_t ClassGems = 0xB0;
inline constexpr std::uint32_t ClassGemSlots = 0xB8;
inline constexpr std::uint32_t GemCount = 3;
inline constexpr std::uint32_t GemKinds = 20;
inline constexpr std::uint32_t GemEmpty = 0xFF;
// The final numbers the Characters screen lists, in the stats part: u32 HP, f32, then u16
// attack, healing power, dexterity, agility, physical and ether defence %, critical and block
// rate %.
inline constexpr std::uint32_t StatsExperience = 0xC; ///< u32, the total
inline constexpr std::uint32_t StatsHp = 0x98;
inline constexpr std::uint32_t StatsList = 0xA0;
inline constexpr std::uint32_t StatsListCount = 8;
inline constexpr std::uint32_t ArtCount = 7;
inline constexpr std::uint32_t ArtSize = 4;
inline constexpr std::uint32_t SkillCount = 8;
inline constexpr std::uint32_t SkillSize = 6;
inline constexpr std::uint32_t AccessoryCount = 3;
inline constexpr std::uint32_t AccessorySize = 6;


// Gems: one u16 per kind, the item id of the level crafted (ITM_Gem: 12001 + kind * 10 +
// level - 1) or 0 while that kind has none.
inline constexpr std::uint64_t GameGemLevels = 0xD4B48;
inline constexpr std::uint32_t GemItemBase = 12001;
inline constexpr std::uint32_t GemLevels = 10;

// Ouroboros forms: 0x1B0-byte records, index = form id - 1 (the first six are the party's, in
// character order). +0 u16 id; +2 five arts {u16 id, u16 level}, the first and the last its
// talent arts; +0x16 skills {u16 id, u16 level, u16}, 0xFFFF past the last; +0x19C u32 the SP
// left to spend; +0x1A4 u64 the Soul Tree's acquired nodes, bit = the tree table's row - 1.
inline constexpr std::uint64_t GameOuroboros = 0xD3398;
inline constexpr std::uint32_t OuroborosStride = 0x1B0;
inline constexpr std::uint32_t OuroborosCount = 6;
inline constexpr std::uint32_t OuroborosArts = 2;
inline constexpr std::uint32_t OuroborosArtCount = 5;
inline constexpr std::uint32_t OuroborosSkills = 0x16;
inline constexpr std::uint32_t OuroborosSkillCount = 24;
inline constexpr std::uint32_t OuroborosSp = 0x19C;
inline constexpr std::uint32_t OuroborosTree = 0x1A4;
// The 1-bit game flag that a form is in use (the Interlink menu lists it): Noah's, then the
// other five in form order.
inline constexpr std::uint32_t OuroborosFlagFirst = 21557, OuroborosFlagRest = 21574;

// The meal in effect: u16 kind (1 one Manana cooked, 2 a canteen's), u16 the recipe's row,
// then f32 seconds left and f32 seconds it lasts. A kind of 0 or no time left: none.
inline constexpr std::uint64_t GameMeal = 0x16C6;
inline constexpr std::uint64_t GameMealTime = 0x16CC;
// Key items the main menu counts in its top bar.
inline constexpr std::uint16_t SilverCoinItem = 16090, GoldCoinItem = 16091, EtherCylinderItem = 6001;

} // namespace xc3::layout
