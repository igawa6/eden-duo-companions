// SPDX-FileCopyrightText: Copyright 2026 Unicorn Overlord Companion Contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef UO_DATA_H
#define UO_DATA_H

#include <stdint.h>

typedef enum UoRegion {
    UO_REG_CORNIA = 0,
    UO_REG_DRAKENHOLD = 1,
    UO_REG_ELHEIM = 2,
    UO_REG_BASTORIAS = 3,
    UO_REG_ALBION = 4,
    UO_REG_OTHER = 5
} UoRegion;

typedef enum UoRecruitKind {
    UO_REC_STORY = 0,
    UO_REC_SIDE = 1,
    UO_REC_OVERWORLD = 2,
    UO_REC_COLISEUM = 3,
    UO_REC_SPARE = 4,
    UO_REC_TALK = 5,
    UO_REC_SHARDS = 6,
    UO_REC_DUEL = 7,
    UO_REC_CHAIN = 8
} UoRecruitKind;

typedef struct UoHeroInfo {
    uint16_t name_id;
    uint8_t region;
    uint8_t missable;     /* 1 = missable choice or timed recruitment */
    uint8_t recruit_kind; /* UoRecruitKind; display text comes from runtime RomFS tables */
} UoHeroInfo;

/*
 * Structural index of the 62 unique recruitable allies by Character.NameID
 * (verified against v1.05). All character, class, region, and quest display
 * names are loaded at runtime from the player's own RomFS MsgSheet .fms files.
 */
static const UoHeroInfo UO_HEROES[] = {
    /* Region 0 */
    {  2, UO_REG_CORNIA,     0, UO_REC_STORY },
    {  4, UO_REG_CORNIA,     0, UO_REC_STORY },
    {  5, UO_REG_CORNIA,     0, UO_REC_STORY },
    {  6, UO_REG_CORNIA,     0, UO_REC_STORY },
    {  7, UO_REG_CORNIA,     0, UO_REC_STORY },
    { 12, UO_REG_CORNIA,     0, UO_REC_STORY },
    { 13, UO_REG_CORNIA,     0, UO_REC_STORY },
    { 15, UO_REG_CORNIA,     0, UO_REC_STORY },
    { 16, UO_REG_CORNIA,     0, UO_REC_STORY },
    { 20, UO_REG_CORNIA,     1, UO_REC_SIDE },
    { 21, UO_REG_CORNIA,     1, UO_REC_SHARDS },
    { 23, UO_REG_CORNIA,     0, UO_REC_SIDE },
    { 27, UO_REG_CORNIA,     1, UO_REC_SPARE },
    { 29, UO_REG_CORNIA,     0, UO_REC_STORY },
    { 32, UO_REG_CORNIA,     0, UO_REC_SIDE },
    { 36, UO_REG_CORNIA,     0, UO_REC_SIDE },
    { 37, UO_REG_CORNIA,     0, UO_REC_SIDE },
    { 38, UO_REG_CORNIA,     0, UO_REC_SIDE },
    { 41, UO_REG_CORNIA,     1, UO_REC_SPARE },
    { 43, UO_REG_CORNIA,     1, UO_REC_TALK },
    { 46, UO_REG_CORNIA,     1, UO_REC_TALK },
    { 52, UO_REG_CORNIA,     0, UO_REC_SIDE },
    { 60, UO_REG_CORNIA,     1, UO_REC_DUEL },
    { 61, UO_REG_CORNIA,     1, UO_REC_DUEL },
    { 63, UO_REG_CORNIA,     1, UO_REC_SPARE },
    { 72, UO_REG_CORNIA,     1, UO_REC_SPARE },
    { 73, UO_REG_CORNIA,     1, UO_REC_SPARE },
    { 75, UO_REG_CORNIA,     0, UO_REC_OVERWORLD },
    {130, UO_REG_CORNIA,     1, UO_REC_CHAIN },
    {131, UO_REG_CORNIA,     1, UO_REC_CHAIN },
    {172, UO_REG_CORNIA,     0, UO_REC_OVERWORLD },

    /* Region 1 */
    { 76, UO_REG_DRAKENHOLD, 0, UO_REC_STORY },
    { 77, UO_REG_DRAKENHOLD, 0, UO_REC_STORY },
    { 78, UO_REG_DRAKENHOLD, 0, UO_REC_STORY },
    { 79, UO_REG_DRAKENHOLD, 1, UO_REC_TALK },
    { 82, UO_REG_DRAKENHOLD, 0, UO_REC_SIDE },
    { 83, UO_REG_DRAKENHOLD, 1, UO_REC_SPARE },
    { 84, UO_REG_DRAKENHOLD, 1, UO_REC_TALK },
    { 85, UO_REG_DRAKENHOLD, 1, UO_REC_TALK },
    { 87, UO_REG_DRAKENHOLD, 0, UO_REC_COLISEUM },
    {100, UO_REG_DRAKENHOLD, 0, UO_REC_STORY },
    {108, UO_REG_DRAKENHOLD, 1, UO_REC_SPARE },
    {109, UO_REG_DRAKENHOLD, 0, UO_REC_SIDE },

    /* Region 2 */
    {115, UO_REG_ELHEIM,     0, UO_REC_STORY },
    {116, UO_REG_ELHEIM,     0, UO_REC_STORY },
    {121, UO_REG_ELHEIM,     0, UO_REC_SIDE },
    {129, UO_REG_ELHEIM,     0, UO_REC_SIDE },
    {133, UO_REG_ELHEIM,     0, UO_REC_STORY },
    {142, UO_REG_ELHEIM,     0, UO_REC_STORY },
    {143, UO_REG_ELHEIM,     0, UO_REC_STORY },
    {144, UO_REG_ELHEIM,     0, UO_REC_SIDE },

    /* Region 3 */
    {145, UO_REG_BASTORIAS,  0, UO_REC_STORY },
    {146, UO_REG_BASTORIAS,  0, UO_REC_STORY },
    {148, UO_REG_BASTORIAS,  0, UO_REC_STORY },
    {153, UO_REG_BASTORIAS,  0, UO_REC_STORY },
    {156, UO_REG_BASTORIAS,  1, UO_REC_SPARE },
    {157, UO_REG_BASTORIAS,  1, UO_REC_SPARE },

    /* Region 4 */
    {163, UO_REG_ALBION,     0, UO_REC_STORY },
    {164, UO_REG_ALBION,     0, UO_REC_SIDE },
    {168, UO_REG_ALBION,     1, UO_REC_SPARE },
    {169, UO_REG_ALBION,     0, UO_REC_SIDE },
    {171, UO_REG_ALBION,     0, UO_REC_SIDE },
};

enum { UO_HERO_COUNT = (int)(sizeof(UO_HEROES) / sizeof(UO_HEROES[0])) };

static const UoHeroInfo *uo_find_hero(uint16_t name_id) {
    for (int i = 0; i < UO_HERO_COUNT; ++i) {
        if (UO_HEROES[i].name_id == name_id) return &UO_HEROES[i];
    }
    return 0;
}

/* Class role short tag for quick battle arrangement reading. */
static const char *uo_class_role(uint8_t cls, uint8_t f50, uint8_t f51) {
    if (f51 & 0x10) return "HEAL";
    if (f50 & 0x20) return "TANK";
    if (f50 & 0x10) return "FLY";
    if (f50 & 0x08) return "CAV";
    if (f50 & 0x80) return "ARCH";
    if (f50 & 0x40) return "SCOUT";
    if (f51 & 0x20) return "MAG";
    if (cls == 1 || cls == 2 || cls == 55 || cls == 56) return "LEAD";
    if (cls == 17 || cls == 18) return "BRKR";
    return "ATK";
}

/* Renown rank helper (exact thresholds from GetFameRank @ 0x48b34). */
static int uo_renown_rank(uint32_t fame) {
    if (fame < 120) return 0;   /* E */
    if (fame < 450) return 1;   /* D */
    if (fame < 1750) return 2;  /* C */
    if (fame < 3000) return 3;  /* B */
    if (fame < 5000) return 4;  /* A */
    return 5;                   /* S */
}

static const char *const UO_RANK_LETTER[6] = {"E", "D", "C", "B", "A", "S"};
static const uint32_t UO_RANK_NEXT[6] = {120, 450, 1750, 3000, 5000, 5000};
static const uint32_t UO_RANK_PREV[6] = {0, 120, 450, 1750, 3000, 5000};
static const char *const UO_RANK_UNLOCK[6] = {
    "Next D (120): 3-unit squads & forts",
    "Next C (450): 4-unit squads & mercs",
    "Next B (1,750): Promotions (+1 AP/+1 PP)",
    "Next A (3,000): 5-unit squad expansion",
    "Next S (5,000): Max Renown & Arena",
    "Max Renown Rank S reached!"
};

#endif /* UO_DATA_H */
