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
inline constexpr std::uint64_t GameQuestFlags = 0x3700;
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
inline constexpr ItemArray Cylinders{0xD4BF8, 316, 1};
inline constexpr ItemArray Collectibles{0xD5FB8, 2300, 3};
inline constexpr ItemArray Accessories{0xDEF78, 1500, 5};
inline constexpr ItemArray KeyItems{0xE4D38, 296, 7};

} // namespace xc3::layout
