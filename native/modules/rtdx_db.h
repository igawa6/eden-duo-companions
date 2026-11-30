// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "rtdx_art.h"

#define DB_MAXCI 1200
#define DB_NCAMP 57
#define DB_MAXDNG 64
#define DB_MAXROWS 160
#define DB_MAXITEMS 24
#define DB_MAXRES 32

typedef struct { u64 lo, hi; } Floors;  // bit f-1 = floor f (1..128)

typedef struct {
    const char* name;  // null: not a displayable species
    s16 dex;
    u8 t1, t2;         // type ids (0 = none)
    s16 camp;          // -1 = none
    const char* tex;   // portrait texture in ui.ab, or null
    s16 evfrom;        // creature index it evolves from, 0 = none
    s16 st[6];         // base HP, Atk, Sp.Atk, Def, Sp.Def, Speed
} DbMon;

typedef struct {
    u16 id;
    const char* name;
    s32 price, sort;
    char bg[16];
    char unlock[64];
    s16 legendary;
    u8 theme;
    u8 nres;
    u16 res[DB_MAXRES];
} DbCamp;

typedef struct { u16 ci; Floors fl; u8 lvmin, lvmax; } DbRow;
typedef struct { const char* name; Floors fl; u16 pct10; } DbItem;

typedef struct {
    u16 id;
    const char* name;
    s32 sort;
    u8 theme, max_team, balance, kecleon, nboss;
    u8 floors;
    u8 boss[8];
    u8 up;             // 1 = floors count up ("2F"), 0 = basement ("B2F")
    u8 parsed;         // 0 = not yet, 1 = ok, 2 = failed
    u16 nrows, nitems;
    DbRow rows[DB_MAXROWS];
    DbItem items[DB_MAXITEMS];
} DbDng;

typedef struct {
    int stage;         // 0 start, 1 base tables ready, 2 every dungeon parsed
    int err;           // first failure code
    DbMon mon[DB_MAXCI];
    const char* type_name[32];
    const char* type_key[32];   // art key, e.g. "Fire"
    const char* waza[800];      // move names by move index
    int stat_max[2];            // highest base HP, and highest of the other five (bar scales)
    DbCamp camp[DB_NCAMP];      // in the game's camp-list order (sort)
    int ncamp;
    DbDng dng[DB_MAXDNG];       // in the game's dungeon-list order (sort)
    int ndng;
    int next_parse;
} Db;

extern Db g_db;
// Advances loading by one bounded step; call each sample until stage == 2.
void db_step(const EdenDsmodHostApi* h);
// Level-up moves of a species (up to 26): move index and level. Returns how many.
typedef struct { u16 to; u8 lv, flags, count; const char* item; } DbEvo;  // flags: 1 = level, 2 = item
int db_evo(int ci, DbEvo* out, int max);
// evolution branches of a species (only displayable targets)
const char* db_item_name(u32 idx);  // 0 when unknown
int db_item_key(u32 idx, char* out, int cap);  // picture key (lower-case symbol); returns the bag category 0..6
int db_levelup(int ci, u16* move, u8* level);
int db_parse_dungeon(const EdenDsmodHostApi* h, DbDng* d);
void floors_text(const Floors* f, char* out, u32 cap, int up);
const char* db_item_desc(u32 idx);  // cleaned game description or 0
void floor_label(int up, int f, char* out, u32 cap);  // "B2F" / "2F"

// Wonder Mail gift mails (wonder_mail.bin + reward.bin from the player's romfs), sorted by mail number
#define DB_NMAIL 74
typedef struct { u8 num, special; char code[9]; u8 nrw; u16 rq[3]; u32 rid[3]; const char* title; const char* reward; } DbMail;
extern DbMail g_mail[DB_NMAIL];
extern int g_nmail;
