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

static const char *const UO_REGION_NAMES[6] = {
    "Cornia", "Drakenhold", "Elheim", "Bastorias", "Albion", "Fevrith"
};

typedef struct UoHeroInfo {
    uint16_t name_id;
    uint8_t region;
    uint8_t missable; /* 1 = missable choice or timed recruitment */
    const char *name;
    const char *recruit_hint; /* shown ONLY when spoilers are enabled */
} UoHeroInfo;

/* All 62 unique recruitable allies mapped by Character.NameID (verified against v1.05). */
static const UoHeroInfo UO_HEROES[] = {
    /* Cornia */
    {  2, UO_REG_CORNIA,     0, "Alain",      "PROTAGONIST - JOINS AT START." },
    {  4, UO_REG_CORNIA,     0, "Scarlett",   "STORY - RESCUED IN THE PRIESTESS, ABDUCTED - CORNIA." },
    {  5, UO_REG_CORNIA,     0, "Lex",        "STORY - JOINS IN PROLOGUE." },
    {  6, UO_REG_CORNIA,     0, "Chloe",      "STORY - JOINS AFTER BATTLE FOR PALEVIA." },
    {  7, UO_REG_CORNIA,     0, "Josef",      "STORY - JOINS AT START." },
    { 12, UO_REG_CORNIA,     0, "Hodrick",    "STORY - JOINS AFTER THE UNWAVERING SPEAR." },
    { 13, UO_REG_CORNIA,     0, "Clive",      "STORY - JOINS IN PROLOGUE." },
    { 15, UO_REG_CORNIA,     0, "Travis",     "STORY - JOINS IN PROLOGUE." },
    { 16, UO_REG_CORNIA,     0, "Aubin",      "STORY - JOINS AFTER THE MERCENARYS TRIAL." },
    { 20, UO_REG_CORNIA,     1, "Bruno",      "SIDE - CLEAR THE WINDING WOOD - CORNIA." },
    { 21, UO_REG_CORNIA,     1, "Ochlys",     "SIDE - CLEAR THE WINGED KNIGHT, RECRUIT SHARON + DELIVER SHARDS." },
    { 23, UO_REG_CORNIA,     0, "Sharon",     "SIDE - CLEAR THE WINGED KNIGHT - CORNIA." },
    { 27, UO_REG_CORNIA,     1, "Mordon",     "SIDE - CLEAR THE GENERAL IN BLACK AND SPARE HIM." },
    { 29, UO_REG_CORNIA,     0, "Yahna",      "STORY - JOINS IN THE RAVAGED SWAMP." },
    { 32, UO_REG_CORNIA,     0, "Adel",       "SIDE - CLEAR A SOLITARY RESISTANCE - CORNIA." },
    { 36, UO_REG_CORNIA,     0, "Kitra",      "SIDE - JOINS WITH MIRIAM + FRAN IN BATTLE FOR BARBATIMO." },
    { 37, UO_REG_CORNIA,     0, "Miriam",     "SIDE - JOINS IN THE BATTLE FOR BARBATIMO - CORNIA." },
    { 38, UO_REG_CORNIA,     0, "Fran",       "SIDE - JOINS IN THE BATTLE FOR BARBATIMO - CORNIA." },
    { 41, UO_REG_CORNIA,     1, "Berenice",   "SIDE - CLEAR THE SELLSWORDS VOW AND ACCEPT HER OFFER." },
    { 43, UO_REG_CORNIA,     1, "Nina",       "SIDE - HAVE MORDON TALK TO NINA IN HAMMER OF CORNIA, OR SPARE." },
    { 46, UO_REG_CORNIA,     1, "Bryce",      "SIDE - HAVE NINA TALK TO BRYCE IN ROCK RATS PRIDE, OR SPARE." },
    { 52, UO_REG_CORNIA,     0, "Rolf",       "SIDE - CLEAR THE HUNTER OF THE WOOD - CORNIA." },
    { 60, UO_REG_CORNIA,     1, "Melisandre", "SIDE - LET ALAIN FIGHT MELISANDRE IN BLADEMASTERS TRIAL, ACCEPT." },
    { 61, UO_REG_CORNIA,     1, "Colm",       "SIDE - AUTOMATICALLY JOINS IF MELISANDRE IS RECRUITED." },
    { 63, UO_REG_CORNIA,     1, "Monica",     "SIDE - CLEAR THE NOBLEWOMANS HONOR AND ACCEPT HER." },
    { 72, UO_REG_CORNIA,     1, "Tatiana",    "SIDE - CLEAR THE PLAGUE DOCTOR AND LET HER CONTINUE RESEARCH." },
    { 73, UO_REG_CORNIA,     1, "Auch",       "SIDE - CLEAR THE SORCERERS CONNECTION AND SPARE/RECRUIT HIM." },
    { 75, UO_REG_CORNIA,     0, "Selvie",     "OVERWORLD - VISIT ANCIENT SIGIL IN CORNIA - ANCIENT RITUAL." },
    {130, UO_REG_CORNIA,     1, "Gammel",     "MISSABLE: SPARE GAMMEL IN CORNIA, THEN RECRUIT IN ELHEIM." },
    {131, UO_REG_CORNIA,     1, "Mandrin",    "MISSABLE: SPARE MANDRIN IN CORNIA, THEN RECRUIT IN ELHEIM." },
    {172, UO_REG_CORNIA,     0, "Renault",    "OVERWORLD - LIBERATE CORNIA TOWNS FOR KNIGHT OF SACRED HEART." },

    /* Drakenhold */
    { 76, UO_REG_DRAKENHOLD, 0, "Virginia",   "STORY - JOINS AT START OF DRAKENHOLD - HEIR TO DRAGONLANDS." },
    { 77, UO_REG_DRAKENHOLD, 0, "Leah",       "STORY - JOINS ALONGSIDE VIRGINIA IN DRAKENHOLD." },
    { 78, UO_REG_DRAKENHOLD, 0, "Primm",      "STORY - JOINS IN ANOTHER PRINCE - DRAKENHOLD." },
    { 79, UO_REG_DRAKENHOLD, 1, "Aramis",     "MISSABLE: HAVE PRIMM TALK TO ARAMIS DURING ANOTHER PRINCE." },
    { 82, UO_REG_DRAKENHOLD, 0, "Magellan",   "SIDE - CLEAR THE SELLSWORD OF THE DESERT - DRAKENHOLD." },
    { 83, UO_REG_DRAKENHOLD, 1, "Jeremy",     "SIDE - CLEAR THE BLACK MARKET DEALER AND ACCEPT HIM." },
    { 84, UO_REG_DRAKENHOLD, 1, "Hilda",      "MISSABLE: HAVE PRIMM TALK TO HILDA IN WYVERNS NEST, OR SPARE." },
    { 85, UO_REG_DRAKENHOLD, 1, "Gilbert",    "MISSABLE: RECRUIT ARAMIS FIRST, TALK TO GILBERT BEFORE HEIR." },
    { 87, UO_REG_DRAKENHOLD, 0, "Amalia",     "COLISEUM - REACH RANK 1 IN DRAKENHOLD COLISEUM + DEFEAT AMALIA." },
    {100, UO_REG_DRAKENHOLD, 0, "Berengaria", "STORY - REJOINS DURING DRAKENHOLD MAIN STORY WITH TRAVIS." },
    {108, UO_REG_DRAKENHOLD, 1, "Gloucester", "SIDE - CLEAR THE DARK KNIGHTS PLIGHT AND RECRUIT HIM." },
    {109, UO_REG_DRAKENHOLD, 0, "Liza",       "SIDE - JOINS DURING DRAKENHOLD DESERT LIBERATION." },

    /* Elheim */
    {115, UO_REG_ELHEIM,     0, "Rosalinde",  "STORY - JOINS UPON ENTERING ELHEIM - THE DARK MARQUESS." },
    {116, UO_REG_ELHEIM,     0, "Lhinalagos", "STORY - JOINS IN ELHEIM MAIN STORY." },
    {121, UO_REG_ELHEIM,     0, "Ithilion",   "SIDE - CLEAR ELHEIM SIDE QUEST - THE ELVEN FENCER." },
    {129, UO_REG_ELHEIM,     0, "Celeste",    "SIDE - CLEAR THE GRYPHON KNIGHT OF ELHEIM." },
    {133, UO_REG_ELHEIM,     0, "Eltolinde",  "STORY - JOINS AFTER CLEARING ELHEIMS FINAL MAIN BATTLE." },
    {142, UO_REG_ELHEIM,     0, "Galadmir",   "STORY - JOINS DURING ELHEIM MAIN STORY." },
    {143, UO_REG_ELHEIM,     0, "Railanor",   "STORY - JOINS ALONGSIDE ROSALINDE IN ELHEIM." },
    {144, UO_REG_ELHEIM,     0, "Ridiel",     "SIDE - CLEAR ELHEIM ARCHER RESCUE SIDE QUEST." },

    /* Bastorias */
    {145, UO_REG_BASTORIAS,  0, "Yunifi",     "STORY - JOINS AT START OF BASTORIAS." },
    {146, UO_REG_BASTORIAS,  0, "Morard",     "STORY - JOINS ALONGSIDE YUNIFI IN BASTORIAS." },
    {148, UO_REG_BASTORIAS,  0, "Dinah",      "STORY - JOINS DURING BASTORIAS MAIN STORY." },
    {153, UO_REG_BASTORIAS,  0, "Ramona",     "STORY - JOINS DURING BASTORIAS MAIN STORY." },
    {156, UO_REG_BASTORIAS,  1, "Govil",      "SIDE - SIDE WITH GOVIL OR RESOLVE PEACE WITH BERTRAND." },
    {157, UO_REG_BASTORIAS,  1, "Bertrand",   "SIDE - SIDE WITH BERTRAND OR RESOLVE PEACE WITH GOVIL." },

    /* Albion */
    {163, UO_REG_ALBION,     0, "Raenys",     "STORY - JOINS DURING ALBION MAIN STORY." },
    {164, UO_REG_ALBION,     0, "Umerus",     "SIDE - CLEAR ALBION FEATHERSHIELD QUEST." },
    {168, UO_REG_ALBION,     1, "Sanatio",    "STORY - JOINS IN ALBION MAIN STORY - SPARE/FORGIVE." },
    {169, UO_REG_ALBION,     0, "Jerome",     "SIDE - CLEAR ALBION GREAT KNIGHT QUEST." },
    {171, UO_REG_ALBION,     0, "Fodoquia",   "SIDE - CLEAR ALBION LIBERATION QUEST." },
};

enum { UO_HERO_COUNT = (int)(sizeof(UO_HEROES) / sizeof(UO_HEROES[0])) };

static const UoHeroInfo *uo_find_hero(uint16_t name_id) {
    for (int i = 0; i < UO_HERO_COUNT; ++i) {
        if (UO_HEROES[i].name_id == name_id) return &UO_HEROES[i];
    }
    return 0;
}

/* Class ID -> short English class name (verified against v1.05 ClassDef table @ 0xD2DFC8). */
static const char *uo_class_name(uint8_t cls) {
    switch (cls) {
    case  1: return "Lord";
    case  2: return "High Lord";
    case  3: return "Fighter";
    case  4: return "Vanguard";
    case  5: return "Soldier";
    case  6: return "Sergeant";
    case  7: return "Housecarl";
    case  8: return "Viking";
    case  9: return "Swordfighter";
    case 10: return "Swordmaster";
    case 11: return "Sellsword";
    case 12: return "Landsknecht";
    case 13: return "Hoplite";
    case 14: return "Legionnaire";
    case 15: return "Gladiator";
    case 16: return "Berserker";
    case 17: return "Warrior";
    case 18: return "Breaker";
    case 19: return "Hunter";
    case 20: return "Sniper";
    case 21: return "Arbalist";
    case 22: return "Shieldshooter";
    case 23: return "Thief";
    case 24: return "Rogue";
    case 25: return "Knight";
    case 26: return "Great Knight";
    case 27: return "Radiant Knight";
    case 28: return "Sainted Knight";
    case 29: return "Dark Knight";
    case 30: return "Doom Knight";
    case 31: return "Cleric";
    case 32: return "Bishop";
    case 33: return "Wizard";
    case 34: return "Warlock";
    case 35: return "Witch";
    case 36: return "Sorceress";
    case 37: return "Shaman";
    case 38: return "Druid";
    case 39: return "Wyvern Knight";
    case 40: return "Wyvern Master";
    case 41: return "Gryphon Knight";
    case 42: return "Gryphon Master";
    case 43: return "Elven Fencer";
    case 44: return "Elven Archer";
    case 45: return "Werewolf";
    case 46: return "Werefox";
    case 47: return "Werebear";
    case 48: return "Wereowl";
    case 49: return "Feathersword";
    case 50: return "Featherbow";
    case 51: return "Featherstaff";
    case 52: return "Feathershield";
    case 53: return "Priestess";
    case 54: return "High Priestess";
    case 55: return "Crusader";
    case 56: return "Valkyria";
    case 57: return "Elven Augur";
    case 58: return "Elven Sibyl";
    case 59: return "Snow Ranger";
    case 60: return "Werelion";
    case 61: return "Paladin";
    case 62: return "Prince";
    case 63: return "Dreadnought";
    case 64: return "Dreadnought";
    case 69: return "Dark Marquess";
    case 70: return "Dark Marquess";
    case 71: return "Dark Marquess";
    case 72: return "Dark Marquess";
    default: return "Class";
    }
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
    "Next S (5,000): Max Renown & Coliseum",
    "Max Renown Rank S reached!"
};

#endif /* UO_DATA_H */
