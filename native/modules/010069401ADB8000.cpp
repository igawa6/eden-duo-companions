// SPDX-FileCopyrightText: Copyright 2026 Unicorn Overlord Companion Contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "uo_data.h"
#include "uo_cpk.h"

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define UO_TITLE_ID UINT64_C(0x010069401ADB8000)
#define UO_BUILD_FULL "C841FFE2717FF03A13990480C51DA73F091C04FA000000000000000000000000"
#define UO_BUILD_SHORT "C841FFE2717FF03A"
#ifdef __cplusplus
#define EXPORT extern "C" __attribute__((visibility("default")))
#else
#define EXPORT __attribute__((visibility("default")))
#endif

/* Verified v1.05 (C841FFE2717FF03A) main-relative offsets */
enum {
    OFF_CLASS_TABLE       = 0x00D2DFC8u, /* .rodata, stride 0x58, 75 entries */
    OFF_CLASS_SKILL_TABLE = 0x00D36D94u, /* .rodata, stride 0x8C, 74 entries */
    OFF_ITEM_TABLE        = 0x02716168u, /* .data, stride 0xB8, 983 entries */
    OFF_CHARA_IMG_TABLE   = 0x0276DD98u, /* .data, stride 0x48, indexed by name_id -> "CharaImgXXX" */
    OFF_SKILL_TABLE       = 0x02787F28u, /* .data, stride 0x130, 471 entries */
    OFF_TOWN_DEF_TABLE    = 0x027DF1E8u, /* .data, stride 0x90, 485 entries (+0x10=ft, +0x54=max_del) */
    OFF_RAPPORT_CONVS     = 0x027F7CD8u, /* .data, stride 0x28, 376 entries */
    OFF_QUEST_TABLE       = 0x028039A0u, /* .data, stride 0x40, 187 entries */
    OFF_STAGE_DEF_TABLE   = 0x028C19F8u, /* .data, stride 0x50, 164 entries (+0x00=code, +0x30=d/h/m) */
    OFF_SAVE_MGR_PTR      = 0x028FE100u, /* .bss -> [+0xF8] = SAVE_BUF */
    OFF_FIELD_MGR_PTR     = 0x02904348u, /* .bss -> Overworld Field Manager */
    OFF_WORLD_MAP_PTR     = 0x02904360u, /* .bss -> WorldMapMgr (+0x2C10C = w, h, ..., sx, sy) */
    OFF_STAGE_MGR_PTR     = 0x02904948u, /* .bss -> Active Stage Battle Manager */
    OFF_FL_MINIMAP_PTR    = 0x03914D28u, /* .bss -> UcUI_FlMiniMap* singleton */
    OFF_FL_QUESTINFO_PTR  = 0x03914D30u, /* .bss -> UcUI_FlQuestInfo* singleton (ZR objective HUD) */
    OFF_PARAM_MGR_PTR     = 0x03AF67F0u, /* .bss -> ParamMgr -> [+0x8] float table (3788/3789, 4276=QI Y) */
    PARAM_FL_QI_Y         = 0x10B4u,     /* Param index 4276: UcUI_FlQuestInfo screen Y (-305.0 default) */

    SAVE_GOLD           = 0x000020u,
    SAVE_FAME           = 0x000024u,
    SAVE_ITEMS          = 0x0000A0u, /* stride 20, max 3800 */
    SAVE_CHARAS         = 0x02AF40u, /* stride 464, max 500 */
    SAVE_CHARA_COUNT    = 0x063984u,
    SAVE_SQUADS         = 0x10D870u, /* stride 1720, 10 squads */
    SAVE_BONDS          = 0x1B5830u, /* stride 1316, max 164 */
    SAVE_QMARK_NAMES    = 0x3EC180u, /* 512 x 0x40 active quest marker names */
    SAVE_QMARK_POS      = 0x3F4180u, /* 512 x 8 (float x, float y) */
    SAVE_QMARK_QID      = 0x3F5180u, /* 512 x 4 (int32 quest_id) */
    SAVE_QUEST_STATUS   = 0x422980u, /* u32[188]: 1=pre, 2=open, 3=done, 4=fail */
    SAVE_PINNED_QUEST   = 0x4231A0u, /* i32, -1 if none */

    FIELD_CLOCK_FRAMES  = 0x00AD78u,
    FIELD_CAM_PTR       = 0x00AE38u, /* -> FieldCamera (+0xB0/C0 pos, +0x118/384 flags) */
    FIELD_SYM_MGR_PTR   = 0x00AE40u, /* -> [+0x3F8] -> [+0xB0] X, [+0xB8] Y */
    FIELD_IN_STAGE_PTR  = 0x00AEC8u,
    FIELD_PLAYER_POS    = 0x001190u, /* FieldMgr cached player vec4 (x, 0, z, 1) */

    STAGE_TIMER_FRAMES  = 0x0008B0u, /* Special sub-event countdown timer (UcUI_StTimer) */
    STAGE_ELAPSED_REAL  = 0x000908u, /* Real-time battle frames elapsed (+1/frame) */
    STAGE_CLOCK_FRAMES  = 0x0009B8u, /* Stage in-game clock frames (+Param(632)/frame, /3600 = mins) */
    STAGE_LIMIT_OVR     = 0x0009D0u, /* Optional limit override: i16 days, i8 hours, i8 mins */
    STAGE_VALOR_GAUGE   = 0x0009E4u,
    STAGE_VALOR_PTS     = 0x0009E8u,
    STAGE_UNIT_MGR_PTR  = 0x000AC8u,
    STAGE_SCRIPT_PTR    = 0x0012B0u, /* -> [+0x108] -> [+0xF0] stage code std::string */

    MAX_CHARS           = 200,
    MAX_SQUADS          = 10,
    MAX_STAGE_UNITS     = 12,
    MAX_STAGE_ENEMIES   = 24,
    MAX_STAGE_DEFS      = 164,
    MAX_BAT_HQ          = 4,
    MAX_BAT_BASE        = 24,
    MAX_BAT_STRUCT      = 24,
    MAX_BAT_COL         = 24,
    MAX_OW_PINS         = 112,
    MAX_OW_POOL         = 320,
    MAX_FT_FAC          = 256,
    MAX_TOWN_DEFS       = 485,
    MAX_CONVS           = 380,
    MAX_QUESTS          = 188,
    MAX_CHARA_IMGS      = 256,
    MAX_BOND_PAIRS      = 512,
    MAX_ITEM_DEFS       = 984,
    MAX_SKILL_DEFS      = 472,
    MAX_FACTOR_NAMES    = 204,
    MAX_BAG_ITEMS       = 1024,
    ALLY_ROWS           = 6,
    GEAR_BAG_ROWS       = 4,
    INV_ROWS            = 6,
    TAC_PAGE_ROWS       = 4,
    BENCH_PICK_ROWS     = 4,
    RAPPORT_ROWS        = 6,
    QUEST_ROWS          = 6,
    BATTLE_ROWS         = 4,
};

typedef struct ClassMeta {
    uint8_t stam;
    uint8_t f50; /* bit0=promo, 2=inf, 3=cav, 4=fly, 5=arm, 6=scout, 7=arch */
    uint8_t f51; /* bit0=caster, 4=healer, 5=magic, 6=can_promo */
    uint8_t slot_wep;   /* ClassDef +0x38 */
    uint8_t slot_shd;   /* ClassDef +0x39 */
    uint8_t slot_acc;   /* ClassDef +0x3A */
    uint8_t wep_cat;    /* ClassDef +0x3C: 18=Sword, 19=Axe, 20=Lance, 21=Bow, 22=Staff */
    uint8_t shd_cat;    /* ClassDef +0x40: 0=None, 23=Shield, 24=Greatshield */
    float mobility;     /* ClassDef +0x2C */
    uint16_t leader_eff;
    uint16_t act_lv[4];
    uint16_t act_sid[4];
    uint16_t pas_lv[4];
    uint16_t pas_sid[4];
} ClassMeta;

typedef struct ItemDef {
    uint8_t cat;          /* 1..25 (18..22=Wep, 23..24=Shd, 25=Acc) */
    uint16_t p18_a;       /* Wep: PhysAtk; Shd/Acc: PhysDef */
    uint16_t p18_b;       /* Wep: MagAtk; Shd: GuardRate%; Acc: MagDef */
    uint16_t granted_sk;  /* +0x28: skill_id granted when equipped */
    int8_t add_ap;        /* 0x53 */
    int8_t add_pp;        /* 0x54 */
    int8_t add_hp;        /* 0x55 - (0xcc/0xcf) */
    int8_t add_all;       /* 0x52 */
    int8_t add_patk;      /* 0x57 */
    int8_t add_pdef;      /* 0x58 */
    int8_t add_matk;      /* 0x59 */
    int8_t add_mdef;      /* 0x5A */
    int8_t add_acc;       /* 0x69 */
    int8_t add_eva;       /* 0x6A */
    int8_t add_crit;      /* 0x6D (%) */
    int8_t add_grd;       /* 0x6E (%) */
    int8_t add_geff;      /* 0x70 (%) */
    int8_t add_init;      /* 0x72 - 0xdc */
    uint8_t patk_pct;     /* 0x82 (%) */
    uint8_t matk_pct;     /* 0x83 (%) */
    uint8_t has_imm;      /* 0x40..0x49 count */
    uint8_t exp_pct;      /* 0x0F (%) */
} ItemDef;

typedef struct SkillDef {
    uint8_t ap;        /* +0x0A */
    uint8_t pp;        /* +0x0C */
    uint8_t kind;      /* +0x10: 1=Atk, 2=Debuff, 3=Heal, 4=Buff/Passive */
    uint8_t tgt_side;  /* +0x24: 1=Enemy, 4=Self/Ally, 5/6=Ally, 7=Self/React */
    uint8_t tgt_scope; /* +0x28: 1=Single, 2=Dual, 5=All, 6=Row, 7=Column */
    uint8_t hits;      /* +0x20 */
    uint16_t phys_pot; /* +0x18 */
    uint16_t mag_pot;  /* +0x1C */
    uint8_t eff_tag;   /* 1=AntiCav, 2=AntiFly, 3=AntiArm, 4=Cover, 5=Guard, 6=Evade, 7=Heal, 8=MagBarrier, 9=Truestrike */
} SkillDef;

typedef struct TacticRow {
    int16_t cond1;       /* +0x00: UcFactorList.fms index */
    int16_t cond2;       /* +0x02: UcFactorList.fms index */
    uint32_t skill_slot; /* +0x04: 0=empty, 3..6=ClassAct, 7..10=ClassPas, >10=Equip skill_id */
    uint16_t unk_08;     /* +0x08: 0xFFFF */
    uint16_t pad_0a;     /* +0x0A: 0 */
    uint32_t flags_0c;   /* +0x0C: bit0=disabled, bit1=placeholder */
} TacticRow;

typedef struct LiveBagItem {
    uint16_t save_slot;  /* index in SAVE_ITEMS (0..3799) */
    uint16_t iid;
    uint32_t uid;
    uint16_t count;      /* >0 stackable, 0 unique equipment */
    uint8_t equip_slot;  /* 0..3 or 0xFF */
    int32_t owner_cid;   /* UcChara.cid or -1 if unequipped */
} LiveBagItem;

enum {
    UO_OP_NONE            = 0,
    UO_OP_EQUIP           = 1, /* a=char_idx, b=slot(0..3), c=bag_idx */
    UO_OP_UNEQUIP         = 2, /* a=char_idx, b=slot(0..3) */
    UO_OP_OPT_HERO_GEAR   = 3, /* a=char_idx */
    UO_OP_OPT_SQUAD_GEAR  = 4, /* a=sq_idx */
    UO_OP_OPT_ALL_GEAR    = 5,
    UO_OP_TAC_MOVE        = 6, /* a=char_idx, b=row(0..7), c=-1/+1 */
    UO_OP_TAC_TOGGLE      = 7, /* a=char_idx, b=row(0..7) */
    UO_OP_TAC_CYCLE_SKILL = 8, /* a=char_idx, b=row(0..7) */
    UO_OP_TAC_CYCLE_COND  = 9, /* a=char_idx, b=row(0..7), c=0(c1)/1(c2) */
    UO_OP_TAC_CLEAR       = 10,/* a=char_idx, b=row(0..7) */
    UO_OP_OPT_HERO_TAC    = 11,/* a=char_idx */
    UO_OP_SQ_SWAP         = 12,/* a=sq_idx, b=slot_a, c=slot_b */
    UO_OP_SQ_LEADER       = 13,/* a=sq_idx, b=slot */
    UO_OP_SQ_REMOVE       = 14,/* a=sq_idx, b=slot */
    UO_OP_SQ_ADD_BENCH    = 15,/* a=sq_idx, b=slot, c=char_idx */
    UO_OP_OPT_SQ_ARRANGE  = 16,/* a=sq_idx */
    UO_OP_OPT_SQ_FULL     = 17,/* a=sq_idx */
};

typedef struct RapportConvDef {
    uint16_t name_a;
    uint16_t name_b;
    uint8_t conv_lv; /* 1..3 */
    float pos_x;
    float pos_y;
} RapportConvDef;

typedef struct QuestDef {
    uint16_t id;
    uint8_t qtype;  /* 0=Main, 1=Side, 2=Overworld, 3=Liberation, 4=Treasure */
    uint8_t region; /* UoRegion */
    char code[36];
} QuestDef;

typedef struct LiveChar {
    uint16_t save_idx;   /* raw index in SAVE_CHARAS (0..499) for live writes */
    uint32_t cid;
    uint32_t form_id;
    uint16_t name_id;
    uint16_t lv;
    uint32_t exp;
    uint8_t cls;
    uint8_t grid_pos; /* 0..5, 0xFF=bench */
    uint8_t status;   /* bit0=leader, bit4=merc, bit5=inactive */
    uint8_t dew_sum;
    uint8_t eq_count;
    uint8_t squad_idx; /* 0..9, 0xFF=bench */
    uint8_t ap;
    uint8_t pp;
    uint8_t stam;
    uint8_t promoted;
    uint8_t can_promote;
    uint8_t f50;
    uint8_t f51;
    uint16_t rapport_hearts;
    uint32_t equip_uid[4]; /* UcChara +0x4C..+0x5B */
    TacticRow tactics[8];  /* UcChara +0x5C..+0xDB (8 active tactic rows) */
    uint32_t tactics_flag; /* UcChara +0x15C */
    char name[48];
} LiveChar;

typedef struct LiveSquad {
    uint32_t squad_id;
    uint8_t valid;
    uint8_t max_slots;
    uint8_t member_count;
    int16_t slot_char_idx[6]; /* index into State.chars, -1 if empty */
    int16_t leader_char_idx;
    int avg_lv;
    int rapport_links;
} LiveSquad;

typedef struct BondPair {
    int16_t idx_a;
    int16_t idx_b;
    uint16_t pts;
    uint16_t watched;
    uint8_t lv;          /* 0..3 */
    uint8_t max_convs;   /* 0..3 from game table */
    uint8_t ready_conv;  /* 1..3 if an unwatched conv is ready now, else 0 */
    uint16_t pts_to_next;
    float conv_x;
    float conv_y;
    uint8_t has_conv_pos;
} BondPair;

typedef struct StageUnit {
    uint32_t hp;
    uint32_t max_hp;
    int16_t stamina;
    int16_t max_stamina;
    uint32_t state;
    float x;
    float y;
    uint8_t has_pos;
    uint16_t leader_name_id;
    char name[32];
} StageUnit;

typedef struct StageEnemy {
    uint32_t hp;
    uint32_t max_hp;
    float x;
    float y;
    uint8_t is_boss;
} StageEnemy;

typedef struct StageEnemyProfile {
    int squads;
    int soldiers;
    int lv_sum;
    int lv_min;
    int lv_max;
    int armor;
    int cav;
    int fly;
    int arch;
    int scout;
    int mag;
    int heal;
    int inf;
    uint16_t class_cnt[80];
} StageEnemyProfile;

typedef struct TownDef {
    uint8_t fac_type;
    uint8_t max_del;
    uint16_t icon_id; /* +0x14 (181 = Harbor) */
    float x;          /* +0x1C (exact fast-travel landing X) */
    float y;          /* +0x20 (exact fast-travel landing Z) */
} TownDef;

typedef struct StageDef {
    char code[28];
    uint32_t limit_mins;
} StageDef;

typedef struct MapPin {
    float x;
    float y;
    uint8_t subkind; /* Battle struct icon subkind (0=tower/gimmick, 1=catapult, 2=camp, 3=barricade) */
} MapPin;

enum {
    OWPIN_NONE         = 0,
    OWPIN_FACILITY     = 1,
    OWPIN_QUEST        = 2,
    OWPIN_PINNED_QUEST = 3,
    OWPIN_RAPPORT      = 4,
    OWPIN_TASK         = 5,
    OWPIN_COLLECT      = 6,
};

typedef struct OwPin {
    float wx;
    float wy;
    uint8_t kind;        /* OWPIN_* */
    uint8_t priority;    /* Lower = higher priority in unified 112-pin pool */
    uint8_t fac_type;
    uint8_t can_ft;      /* 1 if directly fast-travelable */
    uint8_t unlocked;    /* 1 if liberated / b2 set */
    uint8_t needs_del;   /* 1 if liberated & cur_del < max_del */
    uint8_t cur_del;
    uint8_t max_del;
    uint8_t filter_mask; /* bits 0..5 matching map_filter tabs */
    uint8_t dim;         /* 1 for unliberated/locked facility */
    int16_t tid;         /* TownDef tid (for facilities) or nearest unlocked tid */
    int16_t qid;         /* QuestDef qid (for quests) */
    char icon[24];       /* module:uo/icon/<icon> */
    char title[56];      /* Real localized English name */
    char subtitle[72];   /* Status/type line for Selected Pin Card */
} OwPin;

typedef struct FtPoint {
    int16_t tid;
    float x;
    float y;
} FtPoint;

typedef struct UoState {
    /* Cached static tables read from guest main & RomFS MsgSheet .fms once */
    int tables_loaded;
    int fms_loaded;
    int fms_tries;
    ClassMeta classes[80];
    ItemDef items[MAX_ITEM_DEFS];
    SkillDef skills[MAX_SKILL_DEFS];
    int item_defs_loaded;
    RapportConvDef convs[MAX_CONVS];
    int conv_count;
    QuestDef quests[MAX_QUESTS];
    int quest_def_count;
    TownDef town_defs[MAX_TOWN_DEFS];
    StageDef stage_defs[MAX_STAGE_DEFS];
    int stage_def_count;
    char chara_img[MAX_CHARA_IMGS][20];   /* indexed by name_id -> "CharaImgALN" */
    char chara_names[MAX_CHARA_IMGS][40]; /* from MsgSheet/UcCharaList.fms[name_id] */
    char class_names[80][36];             /* from MsgSheet/UcClassList.fms[class_id] */
    char quest_titles[MAX_QUESTS][64];    /* from MsgSheet/UcQuestList.fms[qid] */
    char region_names[6][24];             /* from MsgSheet/UcSysMsg.fms[1215..1219, 1227] */
    char fac_type_names[32][32];          /* from MsgSheet/UcFacilityList.fms[0..28] */
    char town_names[MAX_TOWN_DEFS][48];   /* from MsgSheet/UcFacilityList.fms[29..513] */
    char item_names[MAX_ITEM_DEFS][36];   /* from MsgSheet/UcItemList.fms (exact 0x30b50 map) */
    char skill_names[MAX_SKILL_DEFS][32]; /* from MsgSheet/UcSkillList.fms[sid + 486] */
    char factor_names[MAX_FACTOR_NAMES][36]; /* from MsgSheet/UcFactorList.fms[fid] (markup stripped) */

    /* Live telemetry */
    int in_game;
    uint32_t gold;
    uint32_t fame;
    int renown_rank;
    uint32_t honors;
    uint32_t coliseum_coins;
    uint32_t divine_shards;
    int item_types;
    int equip_count;

    /* Overworld & stage */
    int in_stage;
    uint64_t clock_frames;
    int clock_hour;
    int clock_min;
    int is_night;
    int has_pos;
    float pos_x;
    float pos_y;
    int current_region;
    uint32_t valor_pts;
    uint32_t valor_gauge;
    uint64_t stage_timer_frames;   /* 0x8B0: optional special sub-event countdown */
    uint64_t stage_clock_frames;   /* 0x9B8: live stage clock (in-game mins = val / 3600) */
    uint64_t stage_elapsed_real;   /* 0x908: real-time battle frames (+1/frame) */
    uint32_t stage_limit_mins;     /* Stage time limit in in-game mins (from StageDef / override) */
    uint64_t cached_smgr_ptr;
    int stage_player_units;
    int stage_enemy_units;
    StageUnit stage_units[MAX_STAGE_UNITS];
    int stage_unit_count;
    StageEnemy stage_enemies[MAX_STAGE_ENEMIES];
    int stage_enemy_count;
    StageEnemyProfile enemy_prof;
    MapPin bat_hq_a[MAX_BAT_HQ];
    int bat_hq_a_cnt;
    MapPin bat_hq_e[MAX_BAT_HQ];
    int bat_hq_e_cnt;
    MapPin bat_base_a[MAX_BAT_BASE];
    int bat_base_a_cnt;
    MapPin bat_base_e[MAX_BAT_BASE];
    int bat_base_e_cnt;
    MapPin bat_struct[MAX_BAT_STRUCT];
    int bat_struct_cnt;
    MapPin bat_col[MAX_BAT_COL];
    int bat_col_cnt;

    /* Roster, bag, squads, bonds, quests */
    LiveChar chars[MAX_CHARS];
    int char_count;
    LiveBagItem bag[MAX_BAG_ITEMS];
    int bag_count;
    int unique_recruited_count;
    uint8_t hero_recruited[UO_HERO_COUNT];
    uint8_t region_visited[6];

    LiveSquad squads[MAX_SQUADS];
    int active_squad_count;

    BondPair bonds[MAX_BOND_PAIRS];
    int bond_count;
    int ready_conv_count;
    int promotable_count;

    uint8_t quest_status[MAX_QUESTS];
    int pinned_quest_id;
    int active_quest_count;
    int completed_quest_count;

    /* UI selection state */
    int sel_squad;
    int squad_view;      /* 0=Formation & Advisor, 1=Class Counter Matrix */
    int sq_sel_slot;     /* 0..5 selected grid slot on Squads page */
    int sq_swap_mode;    /* 1 while awaiting second slot tap to swap/move */
    int sq_bench_mode;   /* 1 while Bench Picker is open for an empty slot */
    int sq_bench_page;
    int sq_bench_row_ci[BENCH_PICK_ROWS]; /* char_idx mapped to each bench picker row */
    int ally_mode;       /* 0=Roster, 1=Gear, 2=Skills & Tactics, 3=Inventory */
    int ally_filter;     /* 0=Recruited, 1=Bench, 2=Promotable, 3=Unrecruited */
    int ally_page;
    int ally_sel_row;
    int edit_char_idx;   /* active hero index in Gear / Tactics workbench (0..char_count-1) */
    int gear_sel_slot;   /* 0..3 selected equipment slot */
    int gear_bag_page;
    int gear_row_bag[GEAR_BAG_ROWS]; /* bag index for each visible compatible item row */
    int tac_page;        /* 0=(rows 0..3), 1=(rows 4..7) */
    int tac_sel_row;     /* 0..7 selected tactic row */
    int inv_cat;         /* 0=Weapons, 1=Shields, 2=Accessories, 3=Consumables */
    int inv_page;
    int inv_sel_row;
    int inv_row_bag[INV_ROWS];
    int pending_op;
    int pending_a;
    int pending_b;
    int pending_c;
    char edit_toast[96];
    int edit_toast_ticks;
    int rapport_filter; /* 0=Ready Convs, 1=Near Next Lv, 2=All Bonds */
    int rapport_page;
    int quest_filter;   /* 0=Active, 1=Completed, 2=By Region, 3=Missables */
    int quest_page;
    int q_row_qid[QUEST_ROWS];    /* quest_id currently shown on each row (for tap-to-pin) */
    int q_row_ft_tid[QUEST_ROWS]; /* nearest unlocked fast-travel tid for each quest row */
    int rap_row_ft_tid[RAPPORT_ROWS]; /* nearest unlocked fast-travel tid for each rapport row */
    int pending_pin_write;
    int32_t pending_pin_qid;
    int pending_ft_write;
    int16_t pending_ft_tid;
    char ft_toast[72];
    int ft_toast_ticks;
    int map_filter;     /* 0=All, 1=Deliveries, 2=Towns, 3=Quests, 4=Tasks, 5=Rapport */
    int map_zoom;       /* 0=Full, 1=Wide, 2=Med (default), 3=Close, 4=Near */
    int map_zoom_gen;   /* Monotonic generation counter hashed by map widget group to force redraw on +/- */
    int guide_tab;      /* 0=Economy, 1=Counters, 2=Tactics, 3=Valor & Towns */
    int battle_page;
    int battle_view;    /* 0=Live Map & Units, 1=Deploy Matchup Advisor */

    /* Unified clickable Overworld pins + unlocked fast-travel points */
    OwPin ow_pool[MAX_OW_POOL];
    int ow_pool_cnt;
    OwPin vis_pins[MAX_OW_PINS];
    int vis_pin_cnt;
    FtPoint ft_pts[MAX_FT_FAC];
    int ft_cnt;
    uint8_t quest_has_pos[MAX_QUESTS];
    float quest_wx[MAX_QUESTS];
    float quest_wy[MAX_QUESTS];
    /* Selected map pin state (for interactive detail card + fast travel) */
    int sel_pin_active;
    OwPin sel_pin;
    int ow_cnt_del;
    int ow_cnt_town;
    int ow_cnt_fort;
    int ow_cnt_quest;
    int ow_cnt_task;
    int ow_cnt_col;

    /* Settings flags read from host snapshot */
    int hide_spoilers;
    int show_tips;
    int show_rapport_locs;
    int auto_battle;
    int hide_top_minimap; /* 0=Off, 1=Map Tab, 2=Map + Battle */

    /* Tracked UI pointers whose +0x410 (CTask) and +0x3d0/+0x7b0 (CUIForm 0x3c) hide bits we set */
    uint64_t fl_hidden_ptr;
    uint64_t wi_hidden_ptr;
    uint64_t clk_hidden_ptr;
    uint64_t st_hidden_ptr;
    uint64_t fl_form_ptr;
    uint64_t wi_form_ptr;
    uint64_t clk_form_ptr;
    uint64_t st_form_ptr;
    /* Tracked UcUI_FlQuestInfo Y reposition (ParamMgr[0x10B4] + live +0x214) while minimap is hidden */
    int qi_moved;
    uint64_t qi_param_addr;
    uint64_t qi_ptr_saved;
    float qi_orig_y;
    int ticks_since_sample;

    /* Live world-to-Minimap_BG.ftx transform (0x225694 + 0x3f0f9c) */
    int has_map_xform;
    float map_ox, map_oy;
    float map_sx, map_sy;
    float map_pad_x, map_pad_y;
    int map_w, map_h;

    uint64_t last_heavy_tick;
} UoState;

/* ---------- safe memory helpers ---------- */
static int rmem(const EdenDsmodHostApi *h, uint64_t addr, void *out, size_t sz) {
    if (!h || !addr || addr < 0x10000000ULL) return 0;
    return h->read_memory(h->userdata, addr, out, sz) != 0;
}

static uint64_t ru64(const EdenDsmodHostApi *h, uint64_t addr) {
    uint64_t v = 0;
    return rmem(h, addr, &v, sizeof(v)) ? v : 0;
}

static uint32_t ru32(const EdenDsmodHostApi *h, uint64_t addr) {
    uint32_t v = 0;
    return rmem(h, addr, &v, sizeof(v)) ? v : 0;
}

static int32_t ri32(const EdenDsmodHostApi *h, uint64_t addr) {
    int32_t v = 0;
    return rmem(h, addr, &v, sizeof(v)) ? v : 0;
}

static int16_t ri16(const EdenDsmodHostApi *h, uint64_t addr) {
    int16_t v = 0;
    return rmem(h, addr, &v, sizeof(v)) ? v : 0;
}

static float rf32(const EdenDsmodHostApi *h, uint64_t addr, int *ok) {
    float v = 0.0f;
    int res = rmem(h, addr, &v, sizeof(v));
    if (ok) *ok = res;
    return res ? v : 0.0f;
}

static uint64_t data_addr(const EdenDsmodHostApi *h, uint32_t off, int64_t reloc) {
    uint64_t a = h->main_base + off;
    if (reloc != 0 && !h->is_mapped(h->userdata, a, 8)) {
        a = (uint64_t)((int64_t)h->main_base + (int64_t)off + reloc);
    }
    return a;
}

static void pub_i(const EdenDsmodHostApi *h, const char *k, int64_t v) {
    h->publish_i64(h->userdata, k, v);
}

static void pub_f(const EdenDsmodHostApi *h, const char *k, double v) {
    if (h->publish_f64) h->publish_f64(h->userdata, k, v);
}

static void pub_s(const EdenDsmodHostApi *h, const char *k, const char *v) {
    h->publish_text(h->userdata, k, v ? v : "");
}

static void pub_sf(const EdenDsmodHostApi *h, const char *k, const char *fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    h->publish_text(h->userdata, k, buf);
}

static void format_num(uint32_t v, char *out, size_t cap) {
    if (v >= 1000000u)
        snprintf(out, cap, "%u,%03u,%03u", v / 1000000u, (v / 1000u) % 1000u, v % 1000u);
    else if (v >= 1000u)
        snprintf(out, cap, "%u,%03u", v / 1000u, v % 1000u);
    else
        snprintf(out, cap, "%u", v);
}

static int infer_region_from_code(const char *code) {
    if (!code || !code[0]) return UO_REG_OTHER;
    if (strstr(code, "_C") || strstr(code, "_CORNIA")) return UO_REG_CORNIA;
    if (strstr(code, "_D") || strstr(code, "INTRO_D")) return UO_REG_DRAKENHOLD;
    if (strstr(code, "_E") || strstr(code, "INTRO_E")) return UO_REG_ELHEIM;
    if (strstr(code, "_B") || strstr(code, "INTRO_B")) return UO_REG_BASTORIAS;
    if (strstr(code, "_A") || strstr(code, "INTRO_A")) return UO_REG_ALBION;
    if (strstr(code, "_Z")) return UO_REG_CORNIA;
    return UO_REG_OTHER;
}

static int infer_region_from_pos(float x, float y) {
    /* Approximate Fevrith world map quadrants from overworld coordinates */
    if (x < -12000.0f) return UO_REG_ALBION;
    if (y < -4000.0f) return UO_REG_BASTORIAS;
    if (x > 3500.0f && y > 1000.0f) return UO_REG_DRAKENHOLD;
    if (x < -4000.0f && y > 9000.0f) return UO_REG_ELHEIM;
    return UO_REG_CORNIA;
}

static const char *uo_region_name(const UoState *st, int reg) {
    if (reg < 0 || reg >= 6) reg = 5;
    if (st && st->region_names[reg][0]) return st->region_names[reg];
    static const char *const FALLBACK[6] = {
        "Region 1", "Region 2", "Region 3", "Region 4", "Region 5", "Overworld"
    };
    return FALLBACK[reg];
}

static const char *uo_hero_name(const UoState *st, uint16_t nid, char *fallback, size_t cap) {
    if (st && nid > 0 && nid < MAX_CHARA_IMGS && st->chara_names[nid][0]) {
        return st->chara_names[nid];
    }
    snprintf(fallback, cap, "Ally #%u", (unsigned)nid);
    return fallback;
}

static const char *uo_cls_name(const UoState *st, uint8_t cls, char *fallback, size_t cap) {
    if (st && cls > 0 && cls < 80 && st->class_names[cls][0]) {
        return st->class_names[cls];
    }
    snprintf(fallback, cap, "Class #%u", (unsigned)cls);
    return fallback;
}

static void uo_format_recruit_hint(const UoState *st, const UoHeroInfo *hi, char *out, size_t cap) {
    const char *reg = uo_region_name(st, hi->region);
    switch (hi->recruit_kind) {
    case UO_REC_STORY:
        snprintf(out, cap, "Story recruitment in %s.", reg);
        break;
    case UO_REC_SIDE:
        snprintf(out, cap, "Side quest recruitment in %s.", reg);
        break;
    case UO_REC_OVERWORLD:
        snprintf(out, cap, "Overworld encounter or town liberation in %s.", reg);
        break;
    case UO_REC_COLISEUM:
        snprintf(out, cap, "Arena / Coliseum progression in %s.", reg);
        break;
    case UO_REC_SPARE:
        snprintf(out, cap, "Missable in %s: spare or accept after battle.", reg);
        break;
    case UO_REC_TALK:
        snprintf(out, cap, "Missable in %s: talk with a linked ally during battle, or spare.", reg);
        break;
    case UO_REC_SHARDS:
        snprintf(out, cap, "Missable in %s: recruit linked ally and deliver Divine Shards.", reg);
        break;
    case UO_REC_DUEL:
        snprintf(out, cap, "Missable in %s: duel with your squad leader during the side battle, then accept.", reg);
        break;
    case UO_REC_CHAIN:
        snprintf(out, cap, "Missable in %s: spare during early quest to unlock recruitment later.", reg);
        break;
    default:
        snprintf(out, cap, "Recruitable in %s.", reg);
        break;
    }
}

static void humanize_quest_code(const UoState *st, const char *code, char *out, size_t cap) {
    const char *p = code;
    if (strncmp(p, "UC_QUESTID_", 11) == 0) p += 11;
    if (strncmp(p, "OW_", 3) == 0) p += 3;

    if (strcmp(p, "INTRO_D") == 0) { snprintf(out, cap, "%s Main Entry", uo_region_name(st, UO_REG_DRAKENHOLD)); return; }
    if (strcmp(p, "INTRO_E") == 0) { snprintf(out, cap, "%s Main Entry", uo_region_name(st, UO_REG_ELHEIM)); return; }
    if (strcmp(p, "INTRO_B") == 0) { snprintf(out, cap, "%s Main Entry", uo_region_name(st, UO_REG_BASTORIAS)); return; }
    if (strcmp(p, "INTRO_A") == 0) { snprintf(out, cap, "%s Main Entry", uo_region_name(st, UO_REG_ALBION)); return; }
    if (strncmp(p, "TREASURE_", 9) == 0) { snprintf(out, cap, "Treasure Map %s", p + 9); return; }
    if (strncmp(p, "ANGEL_", 6) == 0) { snprintf(out, cap, "Divine Shard Offering %s", p + 6); return; }
    if (strncmp(p, "GRAVEYARD_", 10) == 0) { snprintf(out, cap, "Cemetery Restoration (%s)", p + 10); return; }
    if (strncmp(p, "FREESTAGE", 9) == 0) { snprintf(out, cap, "Auxiliary Sigil Trial"); return; }
    if (strncmp(p, "TU_MAP_", 7) == 0) { snprintf(out, cap, "Quarry / Map Survey %s", p + 7); return; }
    if (strncmp(p, "TK_", 3) == 0) { snprintf(out, cap, "Town Liberation %s", p + 3); return; }
    if (strncmp(p, "GK_", 3) == 0) { snprintf(out, cap, "Stronghold Siege %s", p + 3); return; }

    /* Clean underscores -> spaces */
    size_t j = 0;
    for (size_t i = 0; p[i] && j + 1 < cap; ++i) {
        out[j++] = (p[i] == '_') ? ' ' : p[i];
    }
    out[j] = '\0';
}

static void uo_quest_title(const UoState *st, int qid, char *out, size_t cap) {
    if (st && qid > 0 && qid < MAX_QUESTS && st->quest_titles[qid][0]) {
        snprintf(out, cap, "%s", st->quest_titles[qid]);
        return;
    }
    if (st && qid > 0 && qid < MAX_QUESTS && st->quests[qid].code[0]) {
        humanize_quest_code(st, st->quests[qid].code, out, cap);
        return;
    }
    snprintf(out, cap, "Quest %d", qid);
}

/* Strip Vanillaware inline color/icon markup (#c(14), #/c, #(54), %%) into crisp display text */
static void uo_clean_fms_markup(char *s) {
    if (!s) return;
    char *r = s, *w = s;
    while (*r) {
        if (r[0] == '#' && r[1] == '/') {
            r += 2;
            while (*r && ((*r >= 'a' && *r <= 'z') || (*r >= 'A' && *r <= 'Z'))) r++;
            continue;
        }
        if (r[0] == '#' && (r[1] == '(' || (r[1] == 'c' && r[2] == '('))) {
            while (*r && *r != ')') r++;
            if (*r == ')') r++;
            continue;
        }
        if (r[0] == '%' && r[1] == '%') {
            *w++ = '%';
            r += 2;
            continue;
        }
        if (*r == ' ' && (w == s || w[-1] == ' ')) {
            r++;
            continue;
        }
        *w++ = *r++;
    }
    while (w > s && w[-1] == ' ') --w;
    *w = '\0';
}

static const char *uo_item_name(const UoState *st, uint16_t iid, char *fb, size_t cap) {
    if (st && iid > 0 && iid < MAX_ITEM_DEFS && st->item_names[iid][0]) {
        return st->item_names[iid];
    }
    snprintf(fb, cap, "Item #%u", (unsigned)iid);
    return fb;
}

static const char *uo_skill_name(const UoState *st, uint16_t sid, char *fb, size_t cap) {
    if (st && sid > 0 && sid < MAX_SKILL_DEFS && st->skill_names[sid][0]) {
        return st->skill_names[sid];
    }
    snprintf(fb, cap, "Skill #%u", (unsigned)sid);
    return fb;
}

static const char *uo_factor_name(const UoState *st, int16_t fid, char *fb, size_t cap) {
    if (fid <= 0) return "None";
    if (st && fid < MAX_FACTOR_NAMES && st->factor_names[fid][0]) {
        return st->factor_names[fid];
    }
    snprintf(fb, cap, "Cond #%d", (int)fid);
    return fb;
}

static const char *uo_cat_label(uint8_t cat) {
    switch (cat) {
    case 18u: return "Sword";
    case 19u: return "Axe";
    case 20u: return "Lance";
    case 21u: return "Bow";
    case 22u: return "Staff";
    case 23u: return "Shield";
    case 24u: return "Greatshield";
    case 25u: return "Accessory";
    default:  return "Item";
    }
}

static const char *uo_cat_plural(uint8_t cat) {
    switch (cat) {
    case 18u: return "Swords";
    case 19u: return "Axes";
    case 20u: return "Lances";
    case 21u: return "Bows";
    case 22u: return "Staves";
    case 23u: return "Shields";
    case 24u: return "Greatshields";
    case 25u: return "Accessories";
    default:  return "Items";
    }
}

static uint8_t uo_class_slot_cat(const ClassMeta *cm, int slot) {
    if (!cm || slot < 0 || slot >= 4) return 0u;
    int w = (int)cm->slot_wep;
    int s = (int)cm->slot_shd;
    int a = (int)cm->slot_acc;
    if (slot < w) return cm->wep_cat;
    if (slot < w + s) return cm->shd_cat;
    if (slot < w + s + a) return 25u;
    return 0u;
}

static void uo_format_item_stats(const UoState *st, uint16_t iid, char *out, size_t cap) {
    if (!st || iid == 0 || iid >= MAX_ITEM_DEFS) { out[0] = '\0'; return; }
    const ItemDef *d = &st->items[iid];
    size_t p = 0;
    out[0] = '\0';
    if (d->cat >= 18u && d->cat <= 22u) {
        if (d->p18_a > 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "PATK %u ", (unsigned)d->p18_a);
        if (d->p18_b > 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "MATK %u ", (unsigned)d->p18_b);
    } else if (d->cat == 23u || d->cat == 24u) {
        if (d->p18_a > 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "PDEF %u ", (unsigned)d->p18_a);
        if (d->p18_b > 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "GRD %u%% ", (unsigned)d->p18_b);
        if (d->add_geff > 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "EFF %d%% ", (int)d->add_geff);
    } else if (d->cat == 25u) {
        if (d->p18_a > 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "PDEF +%u ", (unsigned)d->p18_a);
        if (d->p18_b > 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "MDEF +%u ", (unsigned)d->p18_b);
    }
    if (d->add_ap != 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "%+dAP ", (int)d->add_ap);
    if (d->add_pp != 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "%+dPP ", (int)d->add_pp);
    if (d->add_all != 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "ALL%+d ", (int)d->add_all);
    if (d->add_hp != 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "HP%+d ", (int)d->add_hp);
    if (d->add_patk != 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "PA%+d ", (int)d->add_patk);
    if (d->add_matk != 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "MA%+d ", (int)d->add_matk);
    if (d->add_pdef != 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "PD%+d ", (int)d->add_pdef);
    if (d->add_mdef != 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "MD%+d ", (int)d->add_mdef);
    if (d->patk_pct > 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "PA+%u%% ", (unsigned)d->patk_pct);
    if (d->matk_pct > 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "MA+%u%% ", (unsigned)d->matk_pct);
    if (d->add_init != 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "INI%+d ", (int)d->add_init);
    if (d->add_eva != 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "EVA%+d ", (int)d->add_eva);
    if (d->add_acc != 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "ACC%+d ", (int)d->add_acc);
    if (d->add_crit != 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "CRT%+d%% ", (int)d->add_crit);
    if (d->add_grd != 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "GRD%+d%% ", (int)d->add_grd);
    if (d->exp_pct > 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "EXP+%u%% ", (unsigned)d->exp_pct);
    if (d->has_imm > 0) p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "IMM ");
    if (d->granted_sk > 0 && d->granted_sk < MAX_SKILL_DEFS) {
        char sfb[32];
        p += (size_t)snprintf(out + p, p < cap ? cap - p : 0, "+%s", uo_skill_name(st, d->granted_sk, sfb, sizeof(sfb)));
    }
    if (p > 0 && p < cap && out[p - 1] == ' ') out[p - 1] = '\0';
    if (out[0] == '\0') snprintf(out, cap, "%s", uo_cat_label(d->cat));
}

/* Load character, class, quest, region, item, skill, and tactic factor names live from RomFS */
static void load_fms_strings(UoState *st, const EdenDsmodHostApi *h) {
    if (!st || !h || !h->read_romfs || st->fms_loaded) return;
    if (st->fms_tries >= 10) return;
    st->fms_tries++;

    static const char *const LANG_CPKS[] = {
        "Unicorn_US.CPK", "Unicorn_FR.CPK", "Unicorn_DE.CPK",
        "Unicorn_ES.CPK", "Unicorn_IT.CPK"
    };
    const char *chosen = 0;
    uint8_t *toc = 0;
    uint64_t toc_off = 0, toc_sz = 0;
    for (int i = 0; i < 5; ++i) {
        toc = uo_cpk_open_toc(h, LANG_CPKS[i], &toc_off, &toc_sz);
        if (toc) { chosen = LANG_CPKS[i]; break; }
    }
    if (!toc || !chosen) return;

    int got_any = 0;
    size_t fsz = 0;
    uint8_t *buf = uo_cpk_read_from_toc(h, chosen, toc, toc_off, toc_sz, "MsgSheet", "UcCharaList.fms", &fsz);
    if (buf) {
        if (uo_fmsb_extract(buf, fsz, 0, MAX_CHARA_IMGS, &st->chara_names[0][0], sizeof(st->chara_names[0])) > 0)
            got_any = 1;
        free(buf);
    }
    buf = uo_cpk_read_from_toc(h, chosen, toc, toc_off, toc_sz, "MsgSheet", "UcClassList.fms", &fsz);
    if (buf) {
        if (uo_fmsb_extract(buf, fsz, 0, 80, &st->class_names[0][0], sizeof(st->class_names[0])) > 0)
            got_any = 1;
        free(buf);
    }
    buf = uo_cpk_read_from_toc(h, chosen, toc, toc_off, toc_sz, "MsgSheet", "UcQuestList.fms", &fsz);
    if (buf) {
        uo_fmsb_extract(buf, fsz, 0, MAX_QUESTS, &st->quest_titles[0][0], sizeof(st->quest_titles[0]));
        free(buf);
    }
    buf = uo_cpk_read_from_toc(h, chosen, toc, toc_off, toc_sz, "MsgSheet", "UcSysMsg.fms", &fsz);
    if (buf) {
        uo_fmsb_extract(buf, fsz, 1215, 5, &st->region_names[0][0], sizeof(st->region_names[0]));
        uo_fmsb_extract(buf, fsz, 1227, 1, &st->region_names[5][0], sizeof(st->region_names[0]));
        free(buf);
    }
    buf = uo_cpk_read_from_toc(h, chosen, toc, toc_off, toc_sz, "MsgSheet", "UcFacilityList.fms", &fsz);
    if (buf) {
        uo_fmsb_extract(buf, fsz, 0, 29, &st->fac_type_names[0][0], sizeof(st->fac_type_names[0]));
        uo_fmsb_extract(buf, fsz, 29, MAX_TOWN_DEFS, &st->town_names[0][0], sizeof(st->town_names[0]));
        free(buf);
    }
    buf = uo_cpk_read_from_toc(h, chosen, toc, toc_off, toc_sz, "MsgSheet", "UcItemList.fms", &fsz);
    if (buf) {
        /* Verified exact piecewise mapping from GetItemName @ 0x30b50:
         * 1..280 -> fms[31..310], 281..640 -> fms[592..951],
         * 641..782 -> fms[952..1093], 783..982 -> fms[1094..1293]. */
        uo_fmsb_extract(buf, fsz,   31, 280, &st->item_names[1][0],   sizeof(st->item_names[0]));
        uo_fmsb_extract(buf, fsz,  592, 360, &st->item_names[281][0], sizeof(st->item_names[0]));
        uo_fmsb_extract(buf, fsz,  952, 142, &st->item_names[641][0], sizeof(st->item_names[0]));
        uo_fmsb_extract(buf, fsz, 1094, 200, &st->item_names[783][0], sizeof(st->item_names[0]));
        free(buf);
    }
    buf = uo_cpk_read_from_toc(h, chosen, toc, toc_off, toc_sz, "MsgSheet", "UcSkillList.fms", &fsz);
    if (buf) {
        /* Verified from GetSkillName @ 0x1250c4: battle skills 1..470 live at fms[sid + 486] */
        uo_fmsb_extract(buf, fsz, 487, 470, &st->skill_names[1][0], sizeof(st->skill_names[0]));
        free(buf);
    }
    buf = uo_cpk_read_from_toc(h, chosen, toc, toc_off, toc_sz, "MsgSheet", "UcFactorList.fms", &fsz);
    if (buf) {
        /* Verified from GetFactorName @ 0x229d0: factor 0..203 at fms[fid] */
        uo_fmsb_extract(buf, fsz, 0, MAX_FACTOR_NAMES, &st->factor_names[0][0], sizeof(st->factor_names[0]));
        for (int i = 0; i < MAX_FACTOR_NAMES; ++i) {
            uo_clean_fms_markup(st->factor_names[i]);
        }
        free(buf);
    }
    free(toc);
    if (got_any) st->fms_loaded = 1;
}

/* ---------- one-time static table loading from running game ---------- */
static void load_static_tables(UoState *st, const EdenDsmodHostApi *h, int64_t reloc) {
    load_fms_strings(st, h);
    if (st->tables_loaded) return;

    /* 1. ClassDef table (.rodata @ 0xD2DFC8, stride 0x58) + ClassSkill (.rodata @ 0xD36D94, stride 0x8C) */
    uint8_t cbuf[0x58];
    int got_any_cls = 0;
    for (int i = 1; i < 76; ++i) {
        if (rmem(h, h->main_base + OFF_CLASS_TABLE + (uint64_t)i * 0x58u, cbuf, sizeof(cbuf))) {
            uint32_t stam = 0, wcat = 0, scat = 0;
            float mob = 100.0f;
            memcpy(&mob, cbuf + 0x2C, 4);
            memcpy(&stam, cbuf + 0x30, 4);
            memcpy(&wcat, cbuf + 0x3C, 4);
            memcpy(&scat, cbuf + 0x40, 4);
            st->classes[i].stam = (uint8_t)(stam > 9 ? 6 : stam);
            st->classes[i].f50 = cbuf[0x50];
            st->classes[i].f51 = cbuf[0x51];
            st->classes[i].slot_wep = cbuf[0x38];
            st->classes[i].slot_shd = cbuf[0x39];
            st->classes[i].slot_acc = cbuf[0x3A];
            st->classes[i].wep_cat  = (uint8_t)(wcat < 32u ? wcat : 0u);
            st->classes[i].shd_cat  = (uint8_t)(scat < 32u ? scat : 0u);
            st->classes[i].mobility = isfinite(mob) ? mob : 100.0f;
            if (stam > 0) got_any_cls = 1;
        }
    }
    if (!got_any_cls) return;

    uint8_t csbuf[0x8C];
    for (int row = 0; row < 74; ++row) {
        if (!rmem(h, h->main_base + OFF_CLASS_SKILL_TABLE + (uint64_t)row * 0x8Cu, csbuf, sizeof(csbuf))) continue;
        uint32_t cid = 0, leff = 0;
        memcpy(&cid, csbuf + 0x00, 4);
        memcpy(&leff, csbuf + 0x04, 4);
        if (cid == 0 || cid >= 80u) continue;
        st->classes[cid].leader_eff = (uint16_t)(leff < 65535u ? leff : 0u);
        for (int k = 0; k < 4; ++k) {
            uint32_t alv = 0, asid = 0, plv = 0, psid = 0;
            memcpy(&alv,  csbuf + 0x20 + k * 8, 4);
            memcpy(&asid, csbuf + 0x24 + k * 8, 4);
            memcpy(&plv,  csbuf + 0x50 + k * 8, 4);
            memcpy(&psid, csbuf + 0x54 + k * 8, 4);
            st->classes[cid].act_lv[k]  = (uint16_t)(alv <= 99u ? alv : 0u);
            st->classes[cid].act_sid[k] = (uint16_t)(asid < MAX_SKILL_DEFS ? asid : 0u);
            st->classes[cid].pas_lv[k]  = (uint16_t)(plv <= 99u ? plv : 0u);
            st->classes[cid].pas_sid[k] = (uint16_t)(psid < MAX_SKILL_DEFS ? psid : 0u);
        }
    }

    /* 1b. ItemDef table (.data @ 0x2716168, stride 0xB8, 982 entries) */
    {
        uint64_t ibase = data_addr(h, OFF_ITEM_TABLE, reloc);
        uint8_t ib[0xB8];
        int got_items = 0;
        for (int iid = 1; iid < MAX_ITEM_DEFS - 1; ++iid) {
            if (!rmem(h, ibase + (uint64_t)iid * 0xB8u, ib, sizeof(ib))) break;
            uint32_t id0 = 0, cat = 0, gsk = 0;
            uint16_t p18a = 0, p18b = 0;
            memcpy(&id0, ib + 0x00, 4);
            if (id0 != (uint32_t)iid) continue;
            memcpy(&cat,  ib + 0x10, 4);
            memcpy(&p18a, ib + 0x18, 2);
            memcpy(&p18b, ib + 0x1A, 2);
            memcpy(&gsk,  ib + 0x28, 4);
            ItemDef *d = &st->items[iid];
            memset(d, 0, sizeof(*d));
            d->cat = (uint8_t)(cat < 32u ? cat : 0u);
            d->p18_a = p18a;
            d->p18_b = p18b;
            d->granted_sk = (uint16_t)(gsk < MAX_SKILL_DEFS ? gsk : 0u);
            for (int m = 0; m < 3; ++m) {
                uint32_t mt = 0;
                float vf = 0.0f;
                memcpy(&mt, ib + 0x38 + m * 0x20, 4);
                memcpy(&vf, ib + 0x3C + m * 0x20, 4);
                if (mt == 0 || !isfinite(vf)) continue;
                int vi = (int)(vf + (vf >= 0.0f ? 0.5f : -0.5f));
                int vp = (int)(vf * 100.0f + 0.5f);
                switch (mt) {
                case 0x0Fu: d->exp_pct  = (uint8_t)(vp > 255 ? 255 : (vp < 0 ? 0 : vp)); break;
                case 0x52u: d->add_all  = (int8_t)(d->add_all + vi); break;
                case 0x53u: d->add_ap   = (int8_t)(d->add_ap + vi); break;
                case 0x54u: d->add_pp   = (int8_t)(d->add_pp + vi); break;
                case 0x55u: d->add_hp   = (int8_t)(d->add_hp + vi); break;
                case 0x57u: d->add_patk = (int8_t)(d->add_patk + vi); break;
                case 0x58u: d->add_pdef = (int8_t)(d->add_pdef + vi); break;
                case 0x59u: d->add_matk = (int8_t)(d->add_matk + vi); break;
                case 0x5Au: d->add_mdef = (int8_t)(d->add_mdef + vi); break;
                case 0x69u: d->add_acc  = (int8_t)(d->add_acc + vi); break;
                case 0x6Au: d->add_eva  = (int8_t)(d->add_eva + vi); break;
                case 0x6Du: d->add_crit = (int8_t)(d->add_crit + vp); break;
                case 0x6Eu: d->add_grd  = (int8_t)(d->add_grd + vp); break;
                case 0x70u: d->add_geff = (int8_t)(d->add_geff + vp); break;
                case 0x72u: d->add_init = (int8_t)(d->add_init + vi); break;
                case 0x82u: d->patk_pct = (uint8_t)(vp > 255 ? 255 : (vp < 0 ? 0 : vp)); break;
                case 0x83u: d->matk_pct = (uint8_t)(vp > 255 ? 255 : (vp < 0 ? 0 : vp)); break;
                case 0xCCu:
                case 0xCFu: d->add_hp   = (int8_t)(d->add_hp - vi); break;
                case 0xDCu: d->add_init = (int8_t)(d->add_init - vi); break;
                default:
                    if (mt >= 0x40u && mt <= 0x49u) d->has_imm++;
                    break;
                }
            }
            got_items++;
        }
        if (got_items > 100) st->item_defs_loaded = 1;
    }

    /* 1c. SkillDef table (.data @ 0x2787F28, stride 0x130, 470 entries) */
    {
        uint64_t sbase = data_addr(h, OFF_SKILL_TABLE, reloc);
        uint8_t sb[0x60];
        for (int sid = 1; sid <= 470; ++sid) {
            if (!rmem(h, sbase + (uint64_t)sid * 0x130u, sb, sizeof(sb))) break;
            uint32_t id0 = 0, pp = 0, kind = 0, tside = 0, tscope = 0, u30 = 0, u38 = 0;
            uint16_t ap = 0, hits = 0;
            float ppot = 0.0f, mpot = 0.0f;
            memcpy(&id0,    sb + 0x00, 4);
            if (id0 != (uint32_t)sid) continue;
            memcpy(&ap,     sb + 0x0A, 2);
            memcpy(&pp,     sb + 0x0C, 4);
            memcpy(&kind,   sb + 0x10, 4);
            memcpy(&ppot,   sb + 0x18, 4);
            memcpy(&mpot,   sb + 0x1C, 4);
            memcpy(&hits,   sb + 0x20, 2);
            memcpy(&tside,  sb + 0x24, 4);
            memcpy(&tscope, sb + 0x28, 4);
            memcpy(&u30,    sb + 0x30, 4);
            memcpy(&u38,    sb + 0x38, 4);
            SkillDef *sd = &st->skills[sid];
            memset(sd, 0, sizeof(*sd));
            sd->ap = (uint8_t)(ap <= 4u ? ap : 0u);
            sd->pp = (uint8_t)(pp <= 4u ? pp : 0u);
            sd->kind = (uint8_t)(kind <= 8u ? kind : 0u);
            sd->tgt_side = (uint8_t)(tside <= 15u ? tside : 0u);
            sd->tgt_scope = (uint8_t)(tscope <= 15u ? tscope : 0u);
            sd->hits = (uint8_t)(hits <= 9u ? hits : 1u);
            sd->phys_pot = (uint16_t)((isfinite(ppot) && ppot > 0.0f && ppot < 5000.0f) ? (uint16_t)(ppot + 0.5f) : 0u);
            sd->mag_pot  = (uint16_t)((isfinite(mpot) && mpot > 0.0f && mpot < 5000.0f) ? (uint16_t)(mpot + 0.5f) : 0u);
            if (kind == 3u) sd->eff_tag = 7u; /* Heal */
            else if (u38 == 0x99u) sd->eff_tag = 4u; /* Cover */
            else if (u38 == 0x6Fu) sd->eff_tag = 5u; /* Guard */
            else if (u38 == 0xA3u) sd->eff_tag = 6u; /* Evade */
            else if (u38 == 0x8Cu || u38 == 0xA1u) sd->eff_tag = 8u; /* Magick Barrier */
            else if (u38 == 0x9Fu) sd->eff_tag = 9u; /* Truestrike / Eagle Eye */
            else if (u30 == 0x21u) sd->eff_tag = 1u; /* Anti-Cavalry */
            else if (u30 == 0x22u) sd->eff_tag = 2u; /* Anti-Flying */
            else if (u30 == 0x23u || u38 == 0xE5u || (kind == 1u && sd->mag_pot > 0u && sd->phys_pot == 0u)) sd->eff_tag = 3u; /* Anti-Armor / Magic */
        }
    }

    /* 2. Rapport Conv table (.data @ 0x27F7CD8, stride 0x28, 376 entries) */
    uint64_t conv_base = data_addr(h, OFF_RAPPORT_CONVS, reloc);
    uint8_t rbuf[0x28];
    st->conv_count = 0;
    for (int i = 1; i <= 376 && st->conv_count < MAX_CONVS; ++i) {
        if (!rmem(h, conv_base + (uint64_t)i * 0x28u, rbuf, sizeof(rbuf))) break;
        uint32_t id = 0, na = 0, nb = 0, clv = 0;
        float px = 0.0f, py = 0.0f;
        memcpy(&id, rbuf + 0x00, 4);
        memcpy(&na, rbuf + 0x04, 4);
        memcpy(&nb, rbuf + 0x08, 4);
        memcpy(&clv, rbuf + 0x18, 4);
        memcpy(&px, rbuf + 0x20, 4);
        memcpy(&py, rbuf + 0x24, 4);
        if (id == 0 || na == 0 || nb == 0 || clv == 0 || clv > 3) continue;
        RapportConvDef *c = &st->convs[st->conv_count++];
        c->name_a = (uint16_t)na;
        c->name_b = (uint16_t)nb;
        c->conv_lv = (uint8_t)clv;
        c->pos_x = px;
        c->pos_y = py;
    }

    /* 3. Quest Def table (.data @ 0x28039A0, stride 0x40, 187 entries) */
    uint64_t q_base = data_addr(h, OFF_QUEST_TABLE, reloc);
    uint8_t qbuf[0x40];
    st->quest_def_count = 0;
    for (int i = 1; i < MAX_QUESTS; ++i) {
        if (!rmem(h, q_base + (uint64_t)i * 0x40u, qbuf, sizeof(qbuf))) break;
        uint32_t qid = 0, qtype = 0;
        uint64_t sptr = 0;
        memcpy(&qid, qbuf + 0x00, 4);
        memcpy(&sptr, qbuf + 0x08, 8);
        memcpy(&qtype, qbuf + 0x10, 4);
        if (qid != (uint32_t)i) continue;
        QuestDef *qd = &st->quests[i];
        qd->id = (uint16_t)qid;
        qd->qtype = (uint8_t)(qtype <= 4 ? qtype : 2);
        qd->code[0] = '\0';
        /* In relocated runtime memory sptr is either full guest VA or main-relative */
        if (sptr > 0 && sptr < 0x4000000ULL) sptr += h->main_base;
        if (sptr >= 0x10000000ULL) {
            rmem(h, sptr, qd->code, sizeof(qd->code) - 1);
            qd->code[sizeof(qd->code) - 1] = '\0';
        }
        qd->region = (uint8_t)infer_region_from_code(qd->code);
        st->quest_def_count++;
    }

    /* 4. Character Portrait Asset table (.data @ 0x276DD98, stride 0x48, indexed by name_id) */
    uint64_t cimg_base = data_addr(h, OFF_CHARA_IMG_TABLE, reloc);
    for (int nid = 1; nid < MAX_CHARA_IMGS; ++nid) {
        uint64_t sptr = ru64(h, cimg_base + (uint64_t)nid * 0x48u);
        if (sptr > 0 && sptr < 0x4000000ULL) sptr += h->main_base;
        if (sptr >= 0x10000000ULL) {
            char tmp[20];
            memset(tmp, 0, sizeof(tmp));
            if (rmem(h, sptr, tmp, sizeof(tmp) - 1) && strncmp(tmp, "CharaImg", 8) == 0) {
                tmp[sizeof(tmp) - 1] = '\0';
                memcpy(st->chara_img[nid], tmp, sizeof(tmp));
            }
        }
    }

    /* 5. Town/Facility Def table (.data @ 0x27DF1E8, stride 0x90, 485 entries) */
    uint64_t tdef_base = data_addr(h, OFF_TOWN_DEF_TABLE, reloc);
    for (int tid = 1; tid < MAX_TOWN_DEFS; ++tid) {
        uint64_t td = tdef_base + (uint64_t)tid * 0x90u;
        uint32_t ft = ru32(h, td + 0x10u);
        uint32_t ic = ru32(h, td + 0x14u);
        uint32_t md = ru32(h, td + 0x54u);
        int okx = 0, oky = 0;
        float tx = rf32(h, td + 0x1Cu, &okx);
        float ty = rf32(h, td + 0x20u, &oky);
        st->town_defs[tid].fac_type = (uint8_t)(ft < 64u ? ft : 0u);
        st->town_defs[tid].icon_id = (uint16_t)(ic < 65535u ? ic : 0u);
        st->town_defs[tid].max_del = (uint8_t)(md < 16u ? md : 0u);
        st->town_defs[tid].x = (okx && isfinite(tx)) ? tx : 0.0f;
        st->town_defs[tid].y = (oky && isfinite(ty)) ? ty : 0.0f;
    }

    /* 6. Stage Definition table (.data @ 0x28C19F8, stride 0x50, 164 entries -> stage time limits) */
    uint64_t sdef_base = data_addr(h, OFF_STAGE_DEF_TABLE, reloc);
    st->stage_def_count = 0;
    for (int sid = 0; sid < MAX_STAGE_DEFS; ++sid) {
        uint64_t ent = sdef_base + (uint64_t)sid * 0x50u;
        uint64_t sptr = ru64(h, ent);
        if (sptr > 0 && sptr < 0x4000000ULL) sptr += h->main_base;
        if (sptr < 0x10000000ULL) continue;
        StageDef *sd = &st->stage_defs[st->stage_def_count];
        memset(sd, 0, sizeof(*sd));
        if (!rmem(h, sptr, sd->code, sizeof(sd->code) - 1) || sd->code[0] == '\0') continue;
        sd->code[sizeof(sd->code) - 1] = '\0';
        for (int c = 0; sd->code[c]; ++c) {
            if (sd->code[c] >= 'a' && sd->code[c] <= 'z') sd->code[c] = (char)(sd->code[c] - 32);
        }
        uint8_t tb[4] = {0};
        if (rmem(h, ent + 0x30u, tb, 4)) {
            uint16_t days = (uint16_t)((uint16_t)tb[0] | ((uint16_t)tb[1] << 8));
            uint8_t hrs = tb[2];
            uint8_t mins = tb[3];
            sd->limit_mins = (uint32_t)days * 1440u + (uint32_t)hrs * 60u + (uint32_t)mins;
        }
        st->stage_def_count++;
    }

    if (st->quests[1].code[0] != '\0') {
        st->tables_loaded = 1;
    }
}

static void pub_portrait(const UoState *st, const EdenDsmodHostApi *h,
                         const char *k_img, const char *k_has,
                         uint16_t name_id, int allow) {
    if (allow && name_id > 0 && name_id < MAX_CHARA_IMGS && st->chara_img[name_id][0]) {
        pub_sf(h, k_img, "module:uo/portrait/%s", st->chara_img[name_id]);
        pub_i(h, k_has, 1);
    } else {
        pub_s(h, k_img, "");
        pub_i(h, k_has, 0);
    }
}

static const char *compass_dir(float dx, float dy) {
    if (fabsf(dx) < 80.0f && fabsf(dy) < 80.0f) return "HERE";
    /* Note: on Fevrith overworld, +X is East, -Y is North (or +Y South). */
    double ang = atan2((double)dy, (double)dx) * 180.0 / 3.14159265;
    if (ang >= -22.5 && ang < 22.5) return "E";
    if (ang >= 22.5 && ang < 67.5) return "SE";
    if (ang >= 67.5 && ang < 112.5) return "S";
    if (ang >= 112.5 && ang < 157.5) return "SW";
    if (ang >= -67.5 && ang < -22.5) return "NE";
    if (ang >= -112.5 && ang < -67.5) return "N";
    if (ang >= -157.5 && ang < -112.5) return "NW";
    return "W";
}

static int bit512(const uint64_t bits[8], uint32_t id) {
    return (id < 512u) ? (int)((bits[id >> 6] >> (id & 63u)) & 1ULL) : 0;
}

static void add_mappin_sub(MapPin *arr, int *cnt, int cap, float wx, float wy, float min_sep, uint8_t subkind) {
    if (*cnt >= cap || !isfinite(wx) || !isfinite(wy)) return;
    if (fabsf(wx) < 1.0f && fabsf(wy) < 1.0f) return;
    if (min_sep > 0.0f) {
        for (int i = 0; i < *cnt; ++i) {
            if (fabsf(arr[i].x - wx) < min_sep && fabsf(arr[i].y - wy) < min_sep) return;
        }
    }
    arr[*cnt].x = wx;
    arr[*cnt].y = wy;
    arr[*cnt].subkind = subkind;
    (*cnt)++;
}

static void add_mappin_r(MapPin *arr, int *cnt, int cap, float wx, float wy, float min_sep) {
    add_mappin_sub(arr, cnt, cap, wx, wy, min_sep, 0u);
}

static const char *uo_town_name(const UoState *st, int tid, char *buf, size_t cap) {
    if (st && tid > 0 && tid < MAX_TOWN_DEFS && st->town_names[tid][0] && strcmp(st->town_names[tid], "—") != 0) {
        snprintf(buf, cap, "%s", st->town_names[tid]);
        return buf;
    }
    snprintf(buf, cap, "Location #%d", tid);
    return buf;
}

static const char *uo_fac_type_name(const UoState *st, uint8_t ft, uint16_t icon_id) {
    if (ft == 3u && icon_id == 181u) return "Harbor";
    if (st && ft < 29u && st->fac_type_names[ft][0] && strcmp(st->fac_type_names[ft], "—") != 0) {
        return st->fac_type_names[ft];
    }
    switch (ft) {
    case 1u:  return "Coliseum";
    case 2u:  return "Cathedral";
    case 3u:  return "Town";
    case 4u:  return "Fort";
    case 6u:  return "Walled City";
    case 7u:  return "Ruins";
    case 8u:  return "Quarry";
    case 9u:  return "Gate";
    case 10u: return "Checkpoint";
    case 18u: return "Bridge";
    case 19u: return "Dig Site";
    case 21u: return "Sanctuary";
    case 22u: return "Carving";
    case 23u: return "Hero's Monument";
    case 24u: return "Blacksmith";
    case 25u: return "Black Market";
    case 26u: return "Stone Circle";
    case 27u: return "Cemetery";
    case 28u: return "Anemoi Monument";
    default:  return "Landmark";
    }
}

static int is_ft_fac_type(uint8_t ft) {
    /* Fast-travelable Overworld settlements & hubs (matches UcUI_FlWorldMap):
     * 1=Coliseum, 2=Cathedral, 3=Town/Harbor, 4=Fort, 6=Walled City, 19=Quarry/Dig Site */
    return (ft == 1u || ft == 2u || ft == 3u || ft == 4u || ft == 6u || ft == 19u);
}

static int find_nearest_ft_tid(const UoState *st, float wx, float wy, float *out_dist) {
    if (!st || st->ft_cnt <= 0) return 0;
    int best_tid = 0;
    float best_d2 = 1e30f;
    for (int i = 0; i < st->ft_cnt; ++i) {
        float dx = st->ft_pts[i].x - wx;
        float dy = st->ft_pts[i].y - wy;
        float d2 = dx * dx + dy * dy;
        if (d2 < best_d2) {
            best_d2 = d2;
            best_tid = (int)st->ft_pts[i].tid;
        }
    }
    if (out_dist) *out_dist = (best_tid > 0) ? sqrtf(best_d2) : 0.0f;
    return best_tid;
}

static OwPin *push_ow_pin(UoState *st, float wx, float wy, uint8_t kind, float min_sep) {
    if (st->ow_pool_cnt >= MAX_OW_POOL || !isfinite(wx) || !isfinite(wy)) return 0;
    if (fabsf(wx) < 1.0f && fabsf(wy) < 1.0f) return 0;
    if (min_sep > 0.0f) {
        for (int i = 0; i < st->ow_pool_cnt; ++i) {
            if (st->ow_pool[i].kind == kind &&
                fabsf(st->ow_pool[i].wx - wx) < min_sep &&
                fabsf(st->ow_pool[i].wy - wy) < min_sep) {
                return 0;
            }
        }
    }
    OwPin *p = &st->ow_pool[st->ow_pool_cnt++];
    memset(p, 0, sizeof(*p));
    p->wx = wx;
    p->wy = wy;
    p->kind = kind;
    return p;
}

static uint32_t resolve_stage_limit_mins(const UoState *st, const EdenDsmodHostApi *h, uint64_t smgr) {
    /* 1. Check direct per-stage override at smgr + 0x9D0 (i16 days, i8 hours, i8 mins) */
    uint8_t ovr[4] = {0};
    if (rmem(h, smgr + STAGE_LIMIT_OVR, ovr, 4)) {
        int16_t d = (int16_t)((uint16_t)ovr[0] | ((uint16_t)ovr[1] << 8));
        int8_t hr = (int8_t)ovr[2];
        int8_t mn = (int8_t)ovr[3];
        if (d >= 0 && hr >= 0 && mn >= 0) {
            uint32_t tot = (uint32_t)d * 1440u + (uint32_t)hr * 60u + (uint32_t)mn;
            if (tot > 0 && tot < 14400u) return tot;
        }
    }
    /* 2. Look up stage code std::string at [[smgr + 0x12B0] + 0x108] + 0xF0 in cached StageDef table */
    uint64_t sc = ru64(h, smgr + STAGE_SCRIPT_PTR);
    uint64_t info = sc ? ru64(h, sc + 0x108u) : 0;
    if (!info) return 0;
    uint8_t sso = 0;
    if (!rmem(h, info + 0xF0u, &sso, 1)) return 0;
    char raw[96];
    memset(raw, 0, sizeof(raw));
    if (sso & 1u) {
        uint64_t p = ru64(h, info + 0x100u);
        if (p < 0x10000000ULL || !rmem(h, p, raw, sizeof(raw) - 1)) return 0;
    } else {
        if (!rmem(h, info + 0xF1u, raw, 22)) return 0;
    }
    raw[sizeof(raw) - 1] = '\0';
    /* Basename without directory or extension, uppercased (matches 0x270890) */
    const char *base = raw;
    for (const char *p = raw; *p; ++p) {
        if (*p == '/' || *p == '\\') base = p + 1;
    }
    char norm[28];
    int k = 0;
    for (const char *p = base; *p && *p != '.' && k < (int)sizeof(norm) - 1; ++p) {
        char c = *p;
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        norm[k++] = c;
    }
    norm[k] = '\0';
    if (norm[0] == '\0') return 0;
    for (int i = 0; i < st->stage_def_count; ++i) {
        if (strcmp(st->stage_defs[i].code, norm) == 0) {
            return st->stage_defs[i].limit_mins;
        }
    }
    return 0;
}

static void format_stage_clock(const UoState *st, char *buf, size_t n) {
    if (st->stage_timer_frames > 0) {
        /* Rare special sub-event countdown timer (UcUI_StTimer @ 0x8B0, real-time frames) */
        int ssec = (int)((st->stage_timer_frames / 60ULL) % 60ULL);
        int smin = (int)((st->stage_timer_frames / 3600ULL) % 60ULL);
        int shr  = (int)(st->stage_timer_frames / 216000ULL);
        if (shr > 0) snprintf(buf, n, "%d:%02d:%02d", shr, smin, ssec);
        else snprintf(buf, n, "%02d:%02d", smin, ssec);
        return;
    }
    if (st->stage_limit_mins > 0) {
        /* Standard stage countdown matching top-center sun/moon dial (UcUI_StTimeOver @ 0x3fed90) */
        uint64_t el = st->stage_clock_frames / 3600ULL;
        uint64_t rem = (el < (uint64_t)st->stage_limit_mins) ? ((uint64_t)st->stage_limit_mins - el) : 0ULL;
        unsigned days = (unsigned)(rem / 1440ULL);
        unsigned hrs  = (unsigned)((rem % 1440ULL) / 60ULL);
        unsigned mins = (unsigned)(rem % 60ULL);
        if (days > 0) snprintf(buf, n, "%ud %02u:%02u", days, hrs, mins);
        else snprintf(buf, n, "%02u:%02u", hrs, mins);
        return;
    }
    if (st->stage_clock_frames > 0) {
        uint64_t el = st->stage_clock_frames / 3600ULL;
        snprintf(buf, n, "%02u:%02u", (unsigned)((el / 60ULL) % 24ULL), (unsigned)(el % 60ULL));
        return;
    }
    uint64_t rsec = st->stage_elapsed_real / 60ULL;
    snprintf(buf, n, "%02u:%02u", (unsigned)((rsec / 60ULL) % 60ULL), (unsigned)(rsec % 60ULL));
}

static void sample_overworld_pins(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf, uint64_t fmgr) {
    st->ow_pool_cnt = 0;
    st->ft_cnt = 0;
    st->ow_cnt_del = 0;
    st->ow_cnt_town = 0;
    st->ow_cnt_fort = 0;
    st->ow_cnt_quest = 0;
    st->ow_cnt_task = 0;
    st->ow_cnt_col = 0;
    memset(st->quest_has_pos, 0, sizeof(st->quest_has_pos));
    if (!fmgr || st->in_stage) return;

    uint64_t sym_mgr = ru64(h, fmgr + FIELD_SYM_MGR_PTR);
    if (!sym_mgr) return;

    /* 1. ALL Overworld Facilities (Towns, Harbors, Walled Cities, Coliseum, Cathedrals, Forts,
     *    Ruins, Quarries/Dig Sites, Gates, Checkpoints, Bridges, Sanctuaries, Carvings,
     *    Hero's Monuments, Blacksmith, Black Market, Stone Circles, Cemeteries, Anemoi) */
    uint64_t b0[8] = {0}, b2[8] = {0};
    rmem(h, fmgr + 0xC0u + 0x1008u, b0, sizeof(b0));
    rmem(h, fmgr + 0xC0u + 0x1088u, b2, sizeof(b2));

    uint64_t t0 = ru64(h, sym_mgr + 0x288u), t1 = ru64(h, sym_mgr + 0x290u);
    int nt = (t1 >= t0 && (t1 - t0) < 0x40000ULL) ? (int)((t1 - t0) / 0x20u) : 0;
    for (int i = 0; i < nt; ++i) {
        uint64_t sym = ru64(h, t0 + (uint64_t)i * 0x20u + 8u);
        if (!sym) continue;
        uint32_t tid = ru32(h, sym + 0x14E8u);
        if (tid == 0 || tid >= MAX_TOWN_DEFS) continue;
        if (!bit512(b0, tid)) continue; /* Respect fog of war / discovered locations */

        int okx = 0, oky = 0;
        float sx = rf32(h, sym + 0xB0u, &okx);
        float sy = rf32(h, sym + 0xB8u, &oky);
        if (!okx || !oky) continue;

        uint8_t ft = st->town_defs[tid].fac_type;
        uint16_t ic_id = st->town_defs[tid].icon_id;
        uint8_t max_del = st->town_defs[tid].max_del;
        int d2 = bit512(b2, tid);
        uint32_t cur_del = (max_del > 0 && d2) ? ru32(h, sym + 0x162Cu) : 0u;
        int needs_del = (max_del > 0 && d2 && cur_del < (uint32_t)max_del) ? 1 : 0;
        int can_ft = (d2 && is_ft_fac_type(ft) &&
                      (fabsf(st->town_defs[tid].x) > 1.0f || fabsf(st->town_defs[tid].y) > 1.0f)) ? 1 : 0;

        if (can_ft && st->ft_cnt < MAX_FT_FAC) {
            st->ft_pts[st->ft_cnt].tid = (int16_t)tid;
            st->ft_pts[st->ft_cnt].x = st->town_defs[tid].x;
            st->ft_pts[st->ft_cnt].y = st->town_defs[tid].y;
            st->ft_cnt++;
        }

        const char *ic = 0;
        uint8_t fmask = 0;
        uint8_t prio = 5;
        if (ft == 1u) {
            ic = "coliseum";
            fmask = (uint8_t)(0x01u | 0x04u | (needs_del ? 0x02u : 0u));
            prio = needs_del ? 3u : 4u;
            if (needs_del) st->ow_cnt_del++; else st->ow_cnt_town++;
        } else if (ft == 2u) {
            ic = "cathedral";
            fmask = 0x01u | 0x04u;
            prio = 5u;
            st->ow_cnt_fort++;
        } else if (ft == 3u) {
            int is_harbor = (ic_id == 181u);
            ic = is_harbor ? (needs_del ? "harbor_del" : "harbor")
                           : (needs_del ? "town_del" : "town");
            fmask = (uint8_t)(0x01u | 0x04u | (needs_del ? 0x02u : 0u));
            prio = needs_del ? 3u : 4u;
            if (needs_del) st->ow_cnt_del++; else st->ow_cnt_town++;
        } else if (ft == 4u) {
            ic = "fort";
            fmask = 0x01u | 0x04u;
            prio = 5u;
            st->ow_cnt_fort++;
        } else if (ft == 6u) {
            ic = needs_del ? "city_del" : "city";
            fmask = (uint8_t)(0x01u | 0x04u | (needs_del ? 0x02u : 0u));
            prio = needs_del ? 3u : 4u;
            if (needs_del) st->ow_cnt_del++; else st->ow_cnt_town++;
        } else if (ft == 7u) {
            ic = "ruins";
            fmask = 0x01u | 0x10u;
            prio = 7u;
            st->ow_cnt_task++;
        } else if (ft == 8u || ft == 19u) {
            ic = "quarry";
            fmask = 0x01u | 0x10u;
            prio = 6u;
            st->ow_cnt_task++;
        } else if (ft == 9u) {
            ic = "gate";
            fmask = 0x04u | 0x10u;
            prio = 7u;
            st->ow_cnt_fort++;
        } else if (ft == 10u) {
            ic = "checkpoint";
            fmask = 0x04u | 0x10u;
            prio = 7u;
            st->ow_cnt_fort++;
        } else if (ft == 18u) {
            ic = "bridge";
            fmask = 0x10u;
            prio = 8u;
            st->ow_cnt_task++;
        } else if (ft == 21u) {
            ic = "sanctuary";
            fmask = 0x01u | 0x10u;
            prio = 6u;
            st->ow_cnt_task++;
        } else if (ft == 22u) {
            ic = "carving";
            fmask = 0x01u | 0x10u;
            prio = 6u;
            st->ow_cnt_task++;
        } else if (ft == 23u || ft == 28u) {
            ic = "monument";
            fmask = 0x01u | 0x10u;
            prio = 6u;
            st->ow_cnt_task++;
        } else if (ft == 24u) {
            ic = "smith";
            fmask = 0x01u | 0x10u;
            prio = 6u;
            st->ow_cnt_task++;
        } else if (ft == 25u) {
            ic = "blackmkt";
            fmask = 0x01u | 0x10u;
            prio = 6u;
            st->ow_cnt_task++;
        } else if (ft == 26u) {
            ic = "stonecircle";
            fmask = 0x01u | 0x10u;
            prio = 6u;
            st->ow_cnt_task++;
        } else if (ft == 27u) {
            ic = "cemetery";
            fmask = 0x01u | 0x10u;
            prio = 6u;
            st->ow_cnt_task++;
        } else {
            continue;
        }

        OwPin *p = push_ow_pin(st, sx, sy, OWPIN_FACILITY, 60.0f);
        if (!p) continue;
        p->priority = prio;
        p->fac_type = ft;
        p->can_ft = (uint8_t)can_ft;
        p->unlocked = (uint8_t)d2;
        p->needs_del = (uint8_t)needs_del;
        p->cur_del = (uint8_t)(cur_del < 16u ? cur_del : 15u);
        p->max_del = max_del;
        p->filter_mask = fmask;
        p->dim = (uint8_t)((!d2 && is_ft_fac_type(ft)) ? 1u : 0u);
        p->tid = (int16_t)tid;
        snprintf(p->icon, sizeof(p->icon), "%s", ic);
        uo_town_name(st, (int)tid, p->title, sizeof(p->title));
        const char *cat = uo_fac_type_name(st, ft, ic_id);
        if (needs_del) {
            snprintf(p->subtitle, sizeof(p->subtitle), "%s · Delivery %u/%u · Fast Travel Ready",
                     cat, (unsigned)cur_del, (unsigned)max_del);
        } else if (max_del > 0 && d2) {
            snprintf(p->subtitle, sizeof(p->subtitle), "%s · Restored · Fast Travel Ready", cat);
        } else if (can_ft) {
            snprintf(p->subtitle, sizeof(p->subtitle), "%s · Unlocked · Fast Travel Ready", cat);
        } else if (is_ft_fac_type(ft)) {
            snprintf(p->subtitle, sizeof(p->subtitle), "%s · Unliberated (Liberate to Fast Travel)", cat);
        } else {
            snprintf(p->subtitle, sizeof(p->subtitle), "%s · Overworld Landmark", cat);
        }
    }

    /* 2. Repairable Bridges (+0x348) & Active Map Task Events (+0x2A0, vis!=0) */
    static const uint32_t TVEC_OFFS[2] = {0x348u, 0x2A0u};
    for (int v = 0; v < 2; ++v) {
        uint64_t br0 = ru64(h, sym_mgr + TVEC_OFFS[v]), br1 = ru64(h, sym_mgr + TVEC_OFFS[v] + 8u);
        int nbr = (br1 >= br0 && (br1 - br0) < 0x20000ULL) ? (int)((br1 - br0) / 0x20u) : 0;
        for (int i = 0; i < nbr; ++i) {
            uint64_t sym = ru64(h, br0 + (uint64_t)i * 0x20u + 8u);
            if (!sym) continue;
            uint8_t vis = 0;
            if (!rmem(h, sym + 0x148Bu, &vis, 1) || !vis) continue;
            int okx = 0, oky = 0;
            float sx = rf32(h, sym + 0xB0u, &okx), sy = rf32(h, sym + 0xB8u, &oky);
            if (!okx || !oky) continue;
            OwPin *p = push_ow_pin(st, sx, sy, OWPIN_TASK, 140.0f);
            if (!p) continue;
            p->priority = 7u;
            p->filter_mask = (uint8_t)(v == 0 ? 0x10u : (0x01u | 0x10u));
            snprintf(p->icon, sizeof(p->icon), "%s", v == 0 ? "bridge" : "quest_npc");
            snprintf(p->title, sizeof(p->title), "%s", v == 0 ? "Repairable Bridge" : "Overworld Task / Event");
            snprintf(p->subtitle, sizeof(p->subtitle), "%s",
                     v == 0 ? "Bridge · Bring materials to repair" : "Field Task · Approach on Overworld");
            st->ow_cnt_task++;
        }
    }

    /* 3. Active Stage Battles (+0x270) & Active Overworld Quest NPCs (+0x258) */
    static const uint32_t QVEC_OFFS[2] = {0x270u, 0x258u};
    for (int v = 0; v < 2; ++v) {
        uint64_t q0 = ru64(h, sym_mgr + QVEC_OFFS[v]), q1 = ru64(h, sym_mgr + QVEC_OFFS[v] + 8u);
        int nq = (q1 >= q0 && (q1 - q0) < 0x10000ULL) ? (int)((q1 - q0) / 0x20u) : 0;
        for (int i = 0; i < nq; ++i) {
            uint64_t sym = ru64(h, q0 + (uint64_t)i * 0x20u + 8u);
            if (!sym) continue;
            uint8_t vis = 0;
            if (!rmem(h, sym + 0x148Bu, &vis, 1) || !vis) continue;
            int okx = 0, oky = 0;
            float sx = rf32(h, sym + 0xB0u, &okx), sy = rf32(h, sym + 0xB8u, &oky);
            if (!okx || !oky) continue;
            int32_t qid = (int32_t)ru32(h, sym + 0x14E8u);
            if (qid > 0 && qid < MAX_QUESTS) {
                st->quest_has_pos[qid] = 1u;
                st->quest_wx[qid] = sx;
                st->quest_wy[qid] = sy;
            }
            int is_pin = (qid > 0 && qid == st->pinned_quest_id);
            OwPin *p = push_ow_pin(st, sx, sy, is_pin ? OWPIN_PINNED_QUEST : OWPIN_QUEST, 110.0f);
            if (!p) continue;
            p->priority = is_pin ? 0u : 1u;
            p->filter_mask = 0x01u | 0x08u;
            p->qid = (int16_t)(qid > 0 && qid < MAX_QUESTS ? qid : 0);
            snprintf(p->icon, sizeof(p->icon), "%s",
                     is_pin ? "pinned_quest" : (v == 0 ? "quest" : "quest_npc"));
            if (p->qid > 0) uo_quest_title(st, p->qid, p->title, sizeof(p->title));
            else snprintf(p->title, sizeof(p->title), "%s", v == 0 ? "Stage Battle" : "Overworld Quest");
            snprintf(p->subtitle, sizeof(p->subtitle), "%s",
                     is_pin ? "Pinned Active Quest · Tap Warp or Unpin"
                            : (v == 0 ? "Active Battle Quest · Tap to Pin or Warp Nearby"
                                      : "Active Overworld Quest · Tap to Pin or Warp Nearby"));
            st->ow_cnt_quest++;
        }
    }

    /* 4. Global Active Quest Destination Pins in SAVE_BUF (+0x3EC180 / +0x3F4180 / +0x3F5180) */
    for (int i = 0; i < 64; ++i) {
        uint8_t ch = 0;
        if (!rmem(h, save_buf + SAVE_QMARK_NAMES + (uint64_t)i * 0x40u, &ch, 1) || ch == 0) continue;
        int32_t qid = (int32_t)ru32(h, save_buf + SAVE_QMARK_QID + (uint64_t)i * 4u);
        if (qid <= 0 || qid >= MAX_QUESTS || st->quest_status[qid] != 2u) continue;
        int okx = 0, oky = 0;
        float qx = rf32(h, save_buf + SAVE_QMARK_POS + (uint64_t)i * 8u, &okx);
        float qy = rf32(h, save_buf + SAVE_QMARK_POS + (uint64_t)i * 8u + 4u, &oky);
        if (!okx || !oky) continue;
        if (!st->quest_has_pos[qid]) {
            st->quest_has_pos[qid] = 1u;
            st->quest_wx[qid] = qx;
            st->quest_wy[qid] = qy;
        }
        int is_pin = (qid == st->pinned_quest_id);
        OwPin *p = push_ow_pin(st, qx, qy, is_pin ? OWPIN_PINNED_QUEST : OWPIN_QUEST, 110.0f);
        if (!p) continue;
        p->priority = is_pin ? 0u : 1u;
        p->filter_mask = 0x01u | 0x08u;
        p->qid = (int16_t)qid;
        snprintf(p->icon, sizeof(p->icon), "%s", is_pin ? "pinned_quest" : "quest");
        uo_quest_title(st, qid, p->title, sizeof(p->title));
        snprintf(p->subtitle, sizeof(p->subtitle), "%s · %s",
                 is_pin ? "Pinned Quest" : "Active Quest",
                 uo_region_name(st, st->quests[qid].region < 6 ? st->quests[qid].region : 5));
        st->ow_cnt_quest++;
    }

    /* 5. Visible Collectibles, Treasure Spots & Gatherables (+0x300 digs, +0x2B8 pickups, +0x210 mats) */
    static const uint32_t CVEC_OFFS[3] = {0x300u, 0x2B8u, 0x210u};
    for (int v = 0; v < 3; ++v) {
        uint64_t c0 = ru64(h, sym_mgr + CVEC_OFFS[v]), c1 = ru64(h, sym_mgr + CVEC_OFFS[v] + 8u);
        int nc = (c1 >= c0 && (c1 - c0) < 0x20000ULL) ? (int)((c1 - c0) / 0x20u) : 0;
        for (int i = 0; i < nc; ++i) {
            uint64_t sym = ru64(h, c0 + (uint64_t)i * 0x20u + 8u);
            if (!sym) continue;
            uint8_t vis = 0;
            if (!rmem(h, sym + 0x148Bu, &vis, 1) || !vis) continue;
            int okx = 0, oky = 0;
            float sx = rf32(h, sym + 0xB0u, &okx), sy = rf32(h, sym + 0xB8u, &oky);
            if (!okx || !oky) continue;
            if (v > 0 && st->has_pos) {
                float dx = sx - st->pos_x, dy = sy - st->pos_y;
                if (dx * dx + dy * dy > 6500.0f * 6500.0f) continue;
            }
            OwPin *p = push_ow_pin(st, sx, sy, OWPIN_COLLECT, 120.0f);
            if (!p) continue;
            p->priority = (uint8_t)(v == 0 ? 6u : 9u);
            p->filter_mask = 0x10u; /* Shown in Tasks & Loot tab */
            snprintf(p->icon, sizeof(p->icon), "collect");
            snprintf(p->title, sizeof(p->title), "%s",
                     v == 0 ? "Treasure Dig Spot" : (v == 1 ? "Overworld Collectible" : "Gatherable Resource"));
            snprintf(p->subtitle, sizeof(p->subtitle), "Tasks & Loot · Pick up on Overworld");
            st->ow_cnt_col++;
        }
    }
}

/* Execute verified pure-memory Fast Travel (exact 0x205ff0 FieldMgr::WarpToPosition writes).
 * Strictly gated to Overworld free-roam and legally discovered+liberated facilities. */
static int perform_fast_travel(UoState *st, const EdenDsmodHostApi *h, uint64_t fmgr, int tid) {
    if (!st || !h || !h->write_memory || !fmgr || st->in_stage) return 0;
    if (tid <= 0 || tid >= MAX_TOWN_DEFS) return 0;
    uint8_t ft = st->town_defs[tid].fac_type;
    if (!is_ft_fac_type(ft)) return 0;
    float tx = st->town_defs[tid].x;
    float tz = st->town_defs[tid].y;
    if (!isfinite(tx) || !isfinite(tz) || (fabsf(tx) < 1.0f && fabsf(tz) < 1.0f)) return 0;

    /* Live check: facility must be discovered (b0) AND liberated/unlocked (b2) */
    uint64_t b0[8] = {0}, b2[8] = {0};
    if (!rmem(h, fmgr + 0xC0u + 0x1008u, b0, sizeof(b0))) return 0;
    if (!rmem(h, fmgr + 0xC0u + 0x1088u, b2, sizeof(b2))) return 0;
    if (!bit512(b0, (uint32_t)tid) || !bit512(b2, (uint32_t)tid)) return 0;

    uint64_t cam = ru64(h, fmgr + FIELD_CAM_PTR);
    uint64_t sym_mgr = ru64(h, fmgr + FIELD_SYM_MGR_PTR);
    uint64_t player = sym_mgr ? ru64(h, sym_mgr + 0x3F8u) : 0;
    if (!cam || !player) return 0;

    /* Safety: refuse warp during loading transitions when player hasn't spawned yet */
    int okx = 0, okz = 0;
    float curx = rf32(h, player + 0xB0u, &okx);
    float curz = rf32(h, player + 0xB8u, &okz);
    if (!okx || !okz || (fabsf(curx) < 1.0f && fabsf(curz) < 1.0f)) return 0;

    float vec4[4] = {tx, 0.0f, tz, 1.0f};
    uint32_t zero32 = 0u;
    uint64_t zero64 = 0ULL;
    if (!h->write_memory(h->userdata, fmgr + FIELD_PLAYER_POS, vec4, sizeof(vec4))) return 0;
    h->write_memory(h->userdata, player + 0xB0u, vec4, sizeof(vec4));
    h->write_memory(h->userdata, cam + 0x118u, &zero32, sizeof(zero32));
    h->write_memory(h->userdata, cam + 0x384u, &zero64, sizeof(zero64));
    h->write_memory(h->userdata, cam + 0xB0u, &tx, sizeof(tx));
    h->write_memory(h->userdata, cam + 0xC0u, &tx, sizeof(tx));
    h->write_memory(h->userdata, cam + 0xB8u, &tz, sizeof(tz));
    h->write_memory(h->userdata, cam + 0xC8u, &tz, sizeof(tz));

    st->pos_x = tx;
    st->pos_y = tz;
    st->has_pos = 1;
    st->current_region = infer_region_from_pos(tx, tz);
    st->sel_pin_active = 0;
    char nm[48];
    uo_town_name(st, tid, nm, sizeof(nm));
    snprintf(st->ft_toast, sizeof(st->ft_toast), "Warped to %s!", nm);
    st->ft_toast_ticks = 210;
    return 1;
}

/* ---------- live state sampling ---------- */
static void sample_heavy(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf) {
    /* 1. Inventory scan (Honors=3, Coliseum=4, Divine Shards=5, full live bag) */
    st->honors = 0;
    st->coliseum_coins = 0;
    st->divine_shards = 0;
    st->item_types = 0;
    st->equip_count = 0;
    st->bag_count = 0;
    uint8_t iblk[20 * 64];
    for (int base = 0; base < 3800; base += 64) {
        int n = (3800 - base < 64) ? (3800 - base) : 64;
        if (!rmem(h, save_buf + SAVE_ITEMS + (uint64_t)base * 20u, iblk, (size_t)n * 20u)) break;
        int done = 0;
        for (int k = 0; k < n; ++k) {
            uint32_t iid = 0, uid = 0;
            uint16_t cnt = 0;
            int32_t owner = -1;
            memcpy(&iid, iblk + k * 20 + 0, 4);
            memcpy(&uid, iblk + k * 20 + 4, 4);
            memcpy(&cnt, iblk + k * 20 + 8, 2);
            uint8_t eq_slot = iblk[k * 20 + 11];
            memcpy(&owner, iblk + k * 20 + 12, 4);
            if (uid == 0) { done = 1; break; }
            if (iid == 3) st->honors = cnt;
            else if (iid == 4) st->coliseum_coins = cnt;
            else if (iid == 5) st->divine_shards = cnt;
            if (cnt > 0) st->item_types++;
            else st->equip_count++;

            if (st->bag_count < MAX_BAG_ITEMS && iid > 0 && iid < MAX_ITEM_DEFS) {
                LiveBagItem *bi = &st->bag[st->bag_count++];
                bi->save_slot = (uint16_t)(base + k);
                bi->iid = (uint16_t)iid;
                bi->uid = uid;
                bi->count = cnt;
                bi->equip_slot = eq_slot;
                bi->owner_cid = owner;
            }
        }
        if (done) break;
    }

    /* 2. Characters scan (SAVE_BUF + 0x2AF40, stride 464) */
    uint32_t raw_cnt = ru32(h, save_buf + SAVE_CHARA_COUNT);
    if (raw_cnt > 500) raw_cnt = 500;
    st->char_count = 0;
    st->promotable_count = 0;
    memset(st->hero_recruited, 0, sizeof(st->hero_recruited));
    memset(st->region_visited, 0, sizeof(st->region_visited));
    st->region_visited[UO_REG_CORNIA] = 1;

    uint8_t cbuf[464];
    for (uint32_t i = 0; i < raw_cnt && st->char_count < MAX_CHARS; ++i) {
        if (!rmem(h, save_buf + SAVE_CHARAS + (uint64_t)i * 464u, cbuf, sizeof(cbuf))) break;
        uint32_t cid = 0, form = 0, exp = 0;
        uint16_t nid = 0, lv = 0;
        memcpy(&cid, cbuf + 0, 4);
        if (cid == 0xFFFFFFFFu) break;
        uint8_t status = cbuf[460];
        if (status & (1u << 5)) continue; /* inactive / removed */

        memcpy(&form, cbuf + 4, 4);
        memcpy(&nid, cbuf + 52, 2);
        memcpy(&exp, cbuf + 56, 4);
        memcpy(&lv, cbuf + 60, 2);

        LiveChar *c = &st->chars[st->char_count++];
        memset(c, 0, sizeof(*c));
        c->save_idx = (uint16_t)i;
        c->cid = cid;
        c->form_id = form;
        c->grid_pos = cbuf[32];
        c->cls = cbuf[40];
        c->name_id = nid;
        c->exp = exp;
        c->lv = lv;
        c->status = status;
        c->squad_idx = 0xFF;

        uint32_t dew = 0;
        for (int d = 0; d < 10; ++d) dew += cbuf[64 + d];
        c->dew_sum = (uint8_t)(dew > 255 ? 255 : dew);

        uint8_t eqc = 0;
        int ap_bonus = 0, pp_bonus = 0;
        for (int e = 0; e < 4; ++e) {
            uint32_t eqv = 0;
            memcpy(&eqv, cbuf + 76 + e * 4, 4);
            c->equip_uid[e] = eqv;
            if (eqv != 0) {
                eqc++;
                for (int bi = 0; bi < st->bag_count; ++bi) {
                    if (st->bag[bi].uid == eqv) {
                        uint16_t iid = st->bag[bi].iid;
                        if (iid < MAX_ITEM_DEFS) {
                            ap_bonus += st->items[iid].add_ap;
                            pp_bonus += st->items[iid].add_pp;
                        }
                        break;
                    }
                }
            }
        }
        c->eq_count = eqc;

        /* 8 visible tactic rows at UcChara + 0x5C (stride 16) + flag at +0x15C */
        for (int t = 0; t < 8; ++t) {
            const uint8_t *tp = cbuf + 0x5C + t * 16;
            memcpy(&c->tactics[t].cond1,      tp + 0x00, 2);
            memcpy(&c->tactics[t].cond2,      tp + 0x02, 2);
            memcpy(&c->tactics[t].skill_slot, tp + 0x04, 4);
            memcpy(&c->tactics[t].unk_08,     tp + 0x08, 2);
            memcpy(&c->tactics[t].pad_0a,     tp + 0x0A, 2);
            memcpy(&c->tactics[t].flags_0c,   tp + 0x0C, 4);
        }
        memcpy(&c->tactics_flag, cbuf + 0x15C, 4);

        if (c->cls < 80) {
            ClassMeta cm = st->classes[c->cls];
            c->stam = cm.stam ? cm.stam : 6;
            c->f50 = cm.f50;
            c->f51 = cm.f51;
            c->promoted = (uint8_t)(cm.f50 & 1u);
            c->can_promote = (uint8_t)((!c->promoted) && ((cm.f51 & 0x40u) != 0));
        } else {
            c->stam = 6;
        }
        int tot_ap = (c->promoted ? 2 : 1) + ap_bonus;
        int tot_pp = (c->promoted ? 2 : 1) + pp_bonus;
        if (tot_ap < 1) tot_ap = 1;
        if (tot_ap > 4) tot_ap = 4;
        if (tot_pp < 1) tot_pp = 1;
        if (tot_pp > 4) tot_pp = 4;
        c->ap = (uint8_t)tot_ap;
        c->pp = (uint8_t)tot_pp;
        if (c->can_promote) st->promotable_count++;

        const UoHeroInfo *hi = uo_find_hero(nid);
        char fb[40];
        if (hi) {
            snprintf(c->name, sizeof(c->name), "%s", uo_hero_name(st, nid, fb, sizeof(fb)));
            int idx = (int)(hi - UO_HEROES);
            if (idx >= 0 && idx < UO_HERO_COUNT) {
                st->hero_recruited[idx] = 1;
                if (hi->region < 6) st->region_visited[hi->region] = 1;
            }
        } else if (nid == 0 || (status & 0x10u)) {
            snprintf(c->name, sizeof(c->name), "Merc (%s)", uo_cls_name(st, c->cls, fb, sizeof(fb)));
        } else {
            snprintf(c->name, sizeof(c->name), "%s", uo_hero_name(st, nid, fb, sizeof(fb)));
        }
    }

    st->unique_recruited_count = 0;
    for (int i = 0; i < UO_HERO_COUNT; ++i) {
        if (st->hero_recruited[i]) st->unique_recruited_count++;
    }

    /* 3. Squads scan (SAVE_BUF + 0x10D870, stride 1720, 10 squads) */
    st->active_squad_count = 0;
    uint8_t sbuf[48];
    for (int s = 0; s < MAX_SQUADS; ++s) {
        LiveSquad *sq = &st->squads[s];
        memset(sq, 0, sizeof(*sq));
        sq->leader_char_idx = -1;
        for (int k = 0; k < 6; ++k) sq->slot_char_idx[k] = -1;

        if (!rmem(h, save_buf + SAVE_SQUADS + (uint64_t)s * 1720u, sbuf, sizeof(sbuf))) continue;
        uint32_t sid = 0, valid = 0;
        memcpy(&sid, sbuf + 0x00, 4);
        memcpy(&valid, sbuf + 0x20, 4);
        sq->squad_id = sid;
        sq->valid = (uint8_t)(valid == 1 ? 1 : 0);
        sq->max_slots = sbuf[0x2A];
        if (sq->max_slots > 6) sq->max_slots = 5;

        int lv_sum = 0;
        for (int k = 0; k < 6; ++k) {
            uint32_t mcid = 0;
            memcpy(&mcid, sbuf + 0x04 + k * 4, 4);
            if (mcid == 0xFFFFFFFFu) continue;
            for (int ci = 0; ci < st->char_count; ++ci) {
                if (st->chars[ci].cid == mcid) {
                    sq->slot_char_idx[k] = (int16_t)ci;
                    sq->member_count++;
                    lv_sum += st->chars[ci].lv;
                    st->chars[ci].squad_idx = (uint8_t)s;
                    if (st->chars[ci].status & 1u) sq->leader_char_idx = (int16_t)ci;
                    break;
                }
            }
        }
        if (sq->member_count > 0) {
            sq->avg_lv = lv_sum / sq->member_count;
            if (sq->leader_char_idx < 0) {
                for (int k = 0; k < 6; ++k) {
                    if (sq->slot_char_idx[k] >= 0) { sq->leader_char_idx = sq->slot_char_idx[k]; break; }
                }
            }
            st->active_squad_count++;
        }
    }

    /* 4. Bonds scan (SAVE_BUF + 0x1B5830, stride 1316, max 164 chars) */
    st->bond_count = 0;
    st->ready_conv_count = 0;
    uint8_t bbuf[1316];
    for (int idx = 0; idx < 164; ++idx) {
        if (!rmem(h, save_buf + SAVE_BONDS + (uint64_t)idx * 1316u, bbuf, sizeof(bbuf))) break;
        uint32_t cid_a = 0;
        memcpy(&cid_a, bbuf, 4);
        if (cid_a == 0xFFFFFFFFu) break;

        int ia = -1;
        for (int ci = 0; ci < st->char_count; ++ci) {
            if (st->chars[ci].cid == cid_a) { ia = ci; break; }
        }
        if (ia < 0) continue;

        for (int k = 0; k < 164; ++k) {
            uint32_t cid_b = 0;
            uint16_t pts = 0, wmask = 0;
            memcpy(&cid_b, bbuf + 4 + k * 8, 4);
            if (cid_b == 0xFFFFFFFFu) break;
            if (cid_b <= cid_a) continue; /* deduplicate symmetric pairs (A,B) == (B,A) */
            memcpy(&pts, bbuf + 4 + k * 8 + 4, 2);
            memcpy(&wmask, bbuf + 4 + k * 8 + 6, 2);
            if (pts == 0 && wmask == 0) continue;

            int ib = -1;
            for (int ci = 0; ci < st->char_count; ++ci) {
                if (st->chars[ci].cid == cid_b) { ib = ci; break; }
            }
            if (ib < 0) continue;

            uint8_t lv = 0;
            if (pts >= 900) lv = 3;
            else if (pts >= 400) lv = 2;
            else if (pts >= 100) lv = 1;

            st->chars[ia].rapport_hearts += lv;
            st->chars[ib].rapport_hearts += lv;

            /* Count intra-squad rapport links */
            if (st->chars[ia].squad_idx < MAX_SQUADS &&
                st->chars[ia].squad_idx == st->chars[ib].squad_idx && lv > 0) {
                st->squads[st->chars[ia].squad_idx].rapport_links++;
            }

            if (st->bond_count >= MAX_BOND_PAIRS) continue;

            BondPair *bp = &st->bonds[st->bond_count++];
            memset(bp, 0, sizeof(*bp));
            bp->idx_a = (int16_t)ia;
            bp->idx_b = (int16_t)ib;
            bp->pts = pts;
            bp->watched = wmask;
            bp->lv = lv;

            /* Cross-reference game's own RapportConv table for exact conv count & map coords */
            uint16_t na = st->chars[ia].name_id;
            uint16_t nb = st->chars[ib].name_id;
            uint8_t conv_mask = 0;
            float cx[4] = {0}, cy[4] = {0};
            for (int c = 0; c < st->conv_count; ++c) {
                const RapportConvDef *cd = &st->convs[c];
                if ((cd->name_a == na && cd->name_b == nb) || (cd->name_a == nb && cd->name_b == na)) {
                    if (cd->conv_lv >= 1 && cd->conv_lv <= 3) {
                        conv_mask |= (uint8_t)(1u << (cd->conv_lv - 1));
                        if (cd->conv_lv > bp->max_convs) bp->max_convs = cd->conv_lv;
                        cx[cd->conv_lv] = cd->pos_x;
                        cy[cd->conv_lv] = cd->pos_y;
                    }
                }
            }
            /* Check if any unlocked conversation (<= lv) exists & has not been watched yet */
            for (uint8_t clv = 1; clv <= lv && clv <= 3; ++clv) {
                uint8_t bit = (uint8_t)(1u << (clv - 1));
                if ((conv_mask & bit) && !(wmask & bit)) {
                    bp->ready_conv = clv;
                    bp->conv_x = cx[clv];
                    bp->conv_y = cy[clv];
                    bp->has_conv_pos = (cx[clv] != 0.0f || cy[clv] != 0.0f) ? 1 : 0;
                    st->ready_conv_count++;
                    break;
                }
            }
            if (pts < 100) bp->pts_to_next = (uint16_t)(100 - pts);
            else if (pts < 400) bp->pts_to_next = (uint16_t)(400 - pts);
            else if (pts < 900) bp->pts_to_next = (uint16_t)(900 - pts);
            else bp->pts_to_next = 0;
        }
    }

    /* 5. Quests scan (SAVE_BUF + 0x422980) */
    uint32_t qst[MAX_QUESTS];
    memset(qst, 0, sizeof(qst));
    st->active_quest_count = 0;
    st->completed_quest_count = 0;
    if (rmem(h, save_buf + SAVE_QUEST_STATUS, qst, sizeof(qst))) {
        for (int i = 1; i < MAX_QUESTS; ++i) {
            st->quest_status[i] = (uint8_t)(qst[i] <= 4 ? qst[i] : 0);
            if (st->quest_status[i] == 2) st->active_quest_count++;
            else if (st->quest_status[i] == 3) {
                st->completed_quest_count++;
                if (st->quests[i].region < 6) st->region_visited[st->quests[i].region] = 1;
            }
        }
    }
    st->pinned_quest_id = ri32(h, save_buf + SAVE_PINNED_QUEST);
}

/* ---------- Live Save-Safe Editors & Optimizers (Pure Memory Writes, NCE-Compatible) ---------- */
static void set_edit_toast(UoState *st, const char *fmt, ...) {
    if (!st || !fmt) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(st->edit_toast, sizeof(st->edit_toast), fmt, ap);
    va_end(ap);
    st->edit_toast_ticks = 240;
}

static int find_bag_by_uid(const UoState *st, uint32_t uid) {
    if (!st || uid == 0) return -1;
    for (int i = 0; i < st->bag_count; ++i) {
        if (st->bag[i].uid == uid) return i;
    }
    return -1;
}

static int find_char_by_cid(const UoState *st, uint32_t cid) {
    if (!st || cid == 0xFFFFFFFFu) return -1;
    for (int i = 0; i < st->char_count; ++i) {
        if (st->chars[i].cid == cid) return i;
    }
    return -1;
}

/* Resolve TacticRow.skill_slot to real SkillDef ID (exact 0x22770 TacticRow::ResolveSkill logic) */
static uint16_t resolve_tactic_skill_id(const UoState *st, const LiveChar *c, uint32_t skill_slot) {
    if (!st || !c || skill_slot == 0) return 0u;
    if (skill_slot >= 3u && skill_slot <= 6u) {
        if (c->cls < 80u) return st->classes[c->cls].act_sid[skill_slot - 3u];
        return 0u;
    }
    if (skill_slot >= 7u && skill_slot <= 10u) {
        if (c->cls < 80u) return st->classes[c->cls].pas_sid[skill_slot - 7u];
        return 0u;
    }
    if (skill_slot > 10u && skill_slot < MAX_SKILL_DEFS) {
        return (uint16_t)skill_slot;
    }
    return 0u;
}

/* Gather all unlocked class skills (slots 3..10) + equipped item skills (direct skill_id > 10). */
static int collect_hero_skills(const UoState *st, const LiveChar *c,
                               uint32_t *out_slots, uint16_t *out_sids, int max_n) {
    if (!st || !c || c->cls >= 80u) return 0;
    const ClassMeta *cm = &st->classes[c->cls];
    int n = 0;
    for (int k = 0; k < 4 && n < max_n; ++k) {
        if (cm->act_sid[k] > 0 && (cm->act_lv[k] == 0 || c->lv >= cm->act_lv[k])) {
            out_slots[n] = (uint32_t)(3 + k);
            out_sids[n] = cm->act_sid[k];
            n++;
        }
    }
    for (int k = 0; k < 4 && n < max_n; ++k) {
        if (cm->pas_sid[k] > 0 && (cm->pas_lv[k] == 0 || c->lv >= cm->pas_lv[k])) {
            out_slots[n] = (uint32_t)(7 + k);
            out_sids[n] = cm->pas_sid[k];
            n++;
        }
    }
    for (int e = 0; e < 4 && n < max_n; ++e) {
        int bi = find_bag_by_uid(st, c->equip_uid[e]);
        if (bi < 0) continue;
        uint16_t gsk = st->items[st->bag[bi].iid].granted_sk;
        if (gsk <= 10u || gsk >= MAX_SKILL_DEFS) continue;
        int dup = 0;
        for (int j = 0; j < n; ++j) {
            if (out_sids[j] == gsk) { dup = 1; break; }
        }
        if (!dup) {
            out_slots[n] = (uint32_t)gsk;
            out_sids[n] = gsk;
            n++;
        }
    }
    return n;
}

static int hero_has_custom_tactics(const LiveChar *c) {
    if (!c) return 0;
    for (int i = 0; i < 8; ++i) {
        if (c->tactics[i].skill_slot != 0u) return 1;
    }
    return 0;
}

static void clear_tactic_row(TacticRow *r) {
    r->cond1 = 0;
    r->cond2 = 0;
    r->skill_slot = 0u;
    r->unk_08 = 0xFFFFu;
    r->pad_0a = 0u;
    r->flags_0c = 0u;
}

static int write_chara_tactics(const EdenDsmodHostApi *h, uint64_t save_buf, LiveChar *c) {
    if (!h || !h->write_memory || !save_buf || !c) return 0;
    uint64_t caddr = save_buf + SAVE_CHARAS + (uint64_t)c->save_idx * 464u;
    int any = 0;
    /* Host write_memory caps single calls at 64 bytes; write each 16-byte row cleanly */
    for (int i = 0; i < 8; ++i) {
        uint8_t row[16];
        if (c->tactics[i].skill_slot != 0u) any = 1;
        memcpy(row + 0x00, &c->tactics[i].cond1, 2);
        memcpy(row + 0x02, &c->tactics[i].cond2, 2);
        memcpy(row + 0x04, &c->tactics[i].skill_slot, 4);
        memcpy(row + 0x08, &c->tactics[i].unk_08, 2);
        memcpy(row + 0x0A, &c->tactics[i].pad_0a, 2);
        memcpy(row + 0x0C, &c->tactics[i].flags_0c, 4);
        if (!h->write_memory(h->userdata, caddr + 0x5Cu + (uint64_t)i * 16u, row, sizeof(row))) return 0;
    }
    /* Exact 0x35cc7c..0x35cc94 rule: clear +0x15C bit 0 when custom tactics exist, set if empty */
    if (any) c->tactics_flag &= ~1u;
    else     c->tactics_flag |= 1u;
    h->write_memory(h->userdata, caddr + 0x15Cu, &c->tactics_flag, sizeof(c->tactics_flag));
    return 1;
}

static void seed_tactics_if_empty(const UoState *st, LiveChar *c) {
    if (!st || !c || hero_has_custom_tactics(c)) return;
    uint32_t slots[12];
    uint16_t sids[12];
    int n = collect_hero_skills(st, c, slots, sids, 8);
    for (int i = 0; i < 8; ++i) clear_tactic_row(&c->tactics[i]);
    for (int i = 0; i < n && i < 8; ++i) {
        c->tactics[i].skill_slot = slots[i];
        c->tactics[i].unk_08 = 0xFFFFu;
    }
}

/* Pure-memory Unequip (exact 0x2cbc20 UcChara::UnequipSlot writes + equip-skill cleanup) */
static int do_unequip_slot(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf,
                           int ci, int slot) {
    if (!st || !h || !h->write_memory || ci < 0 || ci >= st->char_count || slot < 0 || slot >= 4) return 0;
    LiveChar *c = &st->chars[ci];
    uint32_t uid = c->equip_uid[slot];
    if (uid == 0u) return 0;

    uint16_t removed_sk = 0u;
    int bi = find_bag_by_uid(st, uid);
    if (bi >= 0) {
        removed_sk = st->items[st->bag[bi].iid].granted_sk;
    }

    uint64_t caddr = save_buf + SAVE_CHARAS + (uint64_t)c->save_idx * 464u;
    uint32_t zero32 = 0u;
    if (!h->write_memory(h->userdata, caddr + 0x4Cu + (uint64_t)slot * 4u, &zero32, 4)) return 0;
    c->equip_uid[slot] = 0u;

    if (bi >= 0) {
        uint64_t iaddr = save_buf + SAVE_ITEMS + (uint64_t)st->bag[bi].save_slot * 20u;
        uint8_t sb = (uint8_t)slot;
        int32_t neg1 = -1;
        h->write_memory(h->userdata, iaddr + 0x0Bu, &sb, 1);
        h->write_memory(h->userdata, iaddr + 0x0Cu, &neg1, 4);
        st->bag[bi].equip_slot = sb;
        st->bag[bi].owner_cid = -1;
    }

    /* Clean up tactic row referencing a removed equipment skill if no other slot grants it */
    if (removed_sk > 10u && hero_has_custom_tactics(c)) {
        int still_has = 0;
        for (int e = 0; e < 4; ++e) {
            int obi = find_bag_by_uid(st, c->equip_uid[e]);
            if (obi >= 0 && st->items[st->bag[obi].iid].granted_sk == removed_sk) {
                still_has = 1;
                break;
            }
        }
        if (!still_has) {
            int changed = 0;
            for (int r = 0; r < 8; ++r) {
                if (c->tactics[r].skill_slot == (uint32_t)removed_sk) {
                    for (int k = r; k < 7; ++k) c->tactics[k] = c->tactics[k + 1];
                    clear_tactic_row(&c->tactics[7]);
                    changed = 1;
                    r--;
                }
            }
            if (changed) write_chara_tactics(h, save_buf, c);
        }
    }
    return 1;
}

/* Pure-memory Equip (exact 0x2cbc20 + 0x2cbb10 UcChara::Equip writes) */
static int do_equip_item(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf,
                         int ci, int slot, int bi) {
    if (!st || !h || !h->write_memory || ci < 0 || ci >= st->char_count) return 0;
    if (slot < 0 || slot >= 4 || bi < 0 || bi >= st->bag_count) return 0;
    LiveChar *c = &st->chars[ci];
    if (c->cls >= 80u) return 0;
    LiveBagItem *b = &st->bag[bi];
    if (b->count > 0u || b->owner_cid != -1 || b->uid == 0u) return 0;

    uint8_t want_cat = uo_class_slot_cat(&st->classes[c->cls], slot);
    if (want_cat == 0u || st->items[b->iid].cat != want_cat) return 0;

    if (c->equip_uid[slot] != 0u) {
        if (c->equip_uid[slot] == b->uid) return 1;
        do_unequip_slot(st, h, save_buf, ci, slot);
    }

    uint64_t caddr = save_buf + SAVE_CHARAS + (uint64_t)c->save_idx * 464u;
    uint64_t iaddr = save_buf + SAVE_ITEMS + (uint64_t)b->save_slot * 20u;
    uint32_t uid = b->uid;
    uint8_t sb = (uint8_t)slot;
    int32_t owner = (int32_t)c->cid;

    if (!h->write_memory(h->userdata, caddr + 0x4Cu + (uint64_t)slot * 4u, &uid, 4)) return 0;
    h->write_memory(h->userdata, iaddr + 0x0Bu, &sb, 1);
    h->write_memory(h->userdata, iaddr + 0x0Cu, &owner, 4);
    c->equip_uid[slot] = uid;
    b->equip_slot = sb;
    b->owner_cid = owner;

    /* If hero uses custom tactics and item grants a skill, append to first empty row */
    uint16_t gsk = st->items[b->iid].granted_sk;
    if (gsk > 10u && gsk < MAX_SKILL_DEFS && hero_has_custom_tactics(c)) {
        int exists = 0, empty_r = -1;
        for (int r = 0; r < 8; ++r) {
            if (c->tactics[r].skill_slot == (uint32_t)gsk) exists = 1;
            else if (c->tactics[r].skill_slot == 0u && empty_r < 0) empty_r = r;
        }
        if (!exists && empty_r >= 0) {
            clear_tactic_row(&c->tactics[empty_r]);
            c->tactics[empty_r].skill_slot = (uint32_t)gsk;
            write_chara_tactics(h, save_buf, c);
        }
    }
    return 1;
}

/* Role-aware Equipment Scorer for Optimize Gear */
static float score_item_for_hero(const UoState *st, const LiveChar *c, uint16_t iid) {
    if (!st || !c || iid == 0u || iid >= MAX_ITEM_DEFS) return -1e9f;
    const ItemDef *d = &st->items[iid];

    int is_healer = ((c->f51 & 0x10u) != 0);
    int is_caster = ((c->f51 & 0x01u) != 0 && !is_healer);
    int is_scout  = ((c->f50 & 0x40u) != 0);
    int is_tank   = ((c->f50 & 0x20u) != 0 || c->cls == 1 || c->cls == 2 ||
                     c->cls == 3 || c->cls == 4 || c->cls == 13 || c->cls == 14 ||
                     c->cls == 15 || c->cls == 16 || c->cls == 61);

    float patk = (float)d->add_patk + (float)d->add_all + (float)d->patk_pct * 0.45f;
    float matk = (float)d->add_matk + (float)d->add_all + (float)d->matk_pct * 0.45f;
    float pdef = (float)d->add_pdef + (float)d->add_all;
    float mdef = (float)d->add_mdef + (float)d->add_all;
    float grd  = (float)d->add_grd;
    if (d->cat >= 18u && d->cat <= 22u) {
        patk += (float)d->p18_a;
        matk += (float)d->p18_b;
    } else if (d->cat == 23u || d->cat == 24u) {
        pdef += (float)d->p18_a;
        grd  += (float)d->p18_b;
    } else if (d->cat == 25u) {
        pdef += (float)d->p18_a;
        mdef += (float)d->p18_b;
    }

    float sc = 0.0f;
    /* AP and PP are the highest-leverage stats in Unicorn Overlord */
    sc += (float)d->add_ap * (is_healer ? 95.0f : 135.0f);
    sc += (float)d->add_pp * (is_healer ? 145.0f : 115.0f);
    sc += (float)d->add_all * 10.0f;
    sc += (float)d->has_imm * 10.0f;
    if (d->granted_sk > 10u) sc += 16.0f;
    sc += (float)d->exp_pct * 0.15f;

    if (is_healer) {
        sc += matk * 5.0f + mdef * 3.0f + (float)d->add_init * 2.5f +
              (float)d->add_hp * 1.8f + pdef * 1.5f;
    } else if (is_caster) {
        sc += matk * 6.5f + (float)d->add_init * 3.2f + (float)d->add_crit * 1.6f +
              (float)d->add_acc * 1.4f + mdef * 1.8f + (float)d->add_hp * 0.9f;
    } else if (is_scout) {
        sc += (float)d->add_eva * 4.8f + (float)d->add_init * 4.2f + patk * 3.5f +
              (float)d->add_crit * 1.8f + (float)d->add_acc * 1.2f + (float)d->add_hp * 0.8f;
    } else if (is_tank) {
        sc += pdef * 5.5f + grd * 1.3f + (float)d->add_geff * 0.7f +
              (float)d->add_hp * 2.4f + mdef * 3.0f + patk * 3.2f +
              (float)d->add_init * 1.0f;
    } else {
        /* Physical DPS / Cavalry / Flier / Archer */
        sc += patk * 6.0f + (float)d->add_init * 2.6f + (float)d->add_crit * 1.8f +
              (float)d->add_acc * 1.3f + pdef * 1.6f + (float)d->add_hp * 1.2f +
              grd * 0.4f + matk * 1.0f;
    }
    return sc;
}

static int op_optimize_hero_gear(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf, int ci) {
    if (!st || ci < 0 || ci >= st->char_count) return 0;
    LiveChar *c = &st->chars[ci];
    if (c->cls >= 80u) return 0;
    const ClassMeta *cm = &st->classes[c->cls];
    int changed = 0;

    for (int slot = 0; slot < 4; ++slot) {
        uint8_t want_cat = uo_class_slot_cat(cm, slot);
        if (want_cat == 0u) continue;

        int cur_bi = find_bag_by_uid(st, c->equip_uid[slot]);
        float best_sc = (cur_bi >= 0) ? score_item_for_hero(st, c, st->bag[cur_bi].iid) : -1e8f;
        int best_bi = cur_bi;

        for (int bi = 0; bi < st->bag_count; ++bi) {
            const LiveBagItem *b = &st->bag[bi];
            if (b->count > 0u || b->owner_cid != -1 || b->uid == 0u) continue;
            if (st->items[b->iid].cat != want_cat) continue;
            float sc = score_item_for_hero(st, c, b->iid);
            /* Slight preference to avoid duplicate identical accessory IDs on same hero */
            if (want_cat == 25u) {
                for (int os = 0; os < slot; ++os) {
                    int obi = find_bag_by_uid(st, c->equip_uid[os]);
                    if (obi >= 0 && st->bag[obi].iid == b->iid) { sc -= 2.0f; break; }
                }
            }
            if (sc > best_sc + 0.25f) {
                best_sc = sc;
                best_bi = bi;
            }
        }
        if (best_bi >= 0 && best_bi != cur_bi) {
            if (do_equip_item(st, h, save_buf, ci, slot, best_bi)) changed++;
        }
    }
    return changed;
}

static int op_optimize_squad_gear(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf, int sq_idx) {
    if (!st || sq_idx < 0 || sq_idx >= MAX_SQUADS) return 0;
    const LiveSquad *sq = &st->squads[sq_idx];
    int total = 0;
    for (int k = 0; k < 6; ++k) {
        int ci = sq->slot_char_idx[k];
        if (ci >= 0 && ci < st->char_count) {
            total += op_optimize_hero_gear(st, h, save_buf, ci);
        }
    }
    return total;
}

/* Curated context-aware Tactic Condition pools (verified UcFactorList.fms IDs) */
static const int16_t TAC_CONDS_ATK[] = {
    0,   /* None */
    13,  /* Lowest HP */
    15,  /* Lowest % HP */
    12,  /* Highest HP */
    1,   /* Prioritize Front Row */
    2,   /* Prioritize Back Row */
    3,   /* Front Row */
    4,   /* Back Row */
    5,   /* Full Column */
    6,   /* Row with Most Combatants */
    8,   /* Row with 2+ Combatants */
    55,  /* Prioritize Cavalry */
    56,  /* Prioritize Flying */
    57,  /* Prioritize Armored */
    58,  /* Prioritize Scout */
    60,  /* Prioritize Caster */
    65,  /* Cavalry */
    66,  /* Flying */
    67,  /* Armored */
    68,  /* Scout */
    70,  /* Caster */
    32,  /* Prioritize Buffed */
    34,  /* Buffed */
    138, /* Own AP >= 2 */
    153, /* First Action */
};

static const int16_t TAC_CONDS_SUP[] = {
    0,   /* None */
    18,  /* Target HP < 75% */
    17,  /* Target HP < 50% */
    16,  /* Target HP < 25% */
    23,  /* Target HP < 100% */
    15,  /* Lowest % HP */
    26,  /* Average HP < 75% */
    25,  /* Average HP < 50% */
    35,  /* Debuffed */
    36,  /* Afflicted */
    1,   /* Prioritize Front Row */
    2,   /* Prioritize Back Row */
    3,   /* Front Row */
    4,   /* Back Row */
    74,  /* Physically Attacked */
    75,  /* Magically Attacked */
    84,  /* Attacked by Archer */
    146, /* Own PP >= 2 */
    181, /* Highest Phys ATK */
    182, /* Highest Mag ATK */
    149, /* User */
};

static int op_optimize_hero_tactics(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf, int ci) {
    if (!st || ci < 0 || ci >= st->char_count) return 0;
    LiveChar *c = &st->chars[ci];
    uint32_t slots[12];
    uint16_t sids[12];
    int n = collect_hero_skills(st, c, slots, sids, 12);
    if (n <= 0) return 0;

    typedef struct TacPlan {
        int prio;
        uint32_t slot;
        int16_t c1;
        int16_t c2;
    } TacPlan;
    TacPlan plans[16];
    int pc = 0;

    int is_archer = ((c->f50 & 0x80u) != 0);
    int is_cav    = ((c->f50 & 0x08u) != 0);
    int is_fly    = ((c->f50 & 0x10u) != 0);
    uint32_t fallback_act_slot = 0u;
    int fallback_act_is_heal = 0;
    int fallback_best_score = -1;

    for (int i = 0; i < n && pc < 14; ++i) {
        uint16_t sid = sids[i];
        const SkillDef *sd = (sid < MAX_SKILL_DEFS) ? &st->skills[sid] : 0;
        if (!sd) continue;

        int is_active = (sd->ap > 0u || (slots[i] >= 3u && slots[i] <= 6u));
        int16_t c1 = 0, c2 = 0;
        int prio = 50;

        if (is_active) {
            if (sd->eff_tag == 7u || sd->kind == 3u) {
                /* Heal skill */
                if (sd->tgt_scope == 5u || sd->tgt_scope == 6u) {
                    c1 = 26; /* Average HP < 75% */
                    c2 = 15; /* Lowest % HP */
                    prio = 95;
                } else {
                    c1 = 18; /* Target HP < 75% */
                    c2 = 15; /* Lowest % HP */
                    prio = 90;
                }
                if (sd->ap <= 1u && fallback_best_score < 5) {
                    fallback_best_score = 5;
                    fallback_act_slot = slots[i];
                    fallback_act_is_heal = 1;
                }
            } else if (sd->eff_tag == 1u) {
                /* Anti-Cavalry (e.g. Cavalry Slayer) */
                c1 = 65; /* Cavalry */
                c2 = 13; /* Lowest HP */
                prio = 92;
            } else if (sd->eff_tag == 2u) {
                /* Anti-Flying (e.g. Javelin) */
                c1 = 66; /* Flying */
                c2 = 13; /* Lowest HP */
                prio = 92;
            } else if (sd->eff_tag == 3u) {
                /* Anti-Armor / Magic Attack */
                c1 = 57; /* Prioritize Armored */
                c2 = 13; /* Lowest HP */
                prio = (sd->ap >= 2u) ? 84 : 78;
                if (sd->ap <= 1u && fallback_best_score < 20) {
                    fallback_best_score = 20;
                    fallback_act_slot = slots[i];
                    fallback_act_is_heal = 0;
                }
            } else if (sd->tgt_scope == 6u) {
                /* Row attack */
                c1 = 8; /* Row with 2+ Combatants */
                c2 = 6; /* Row with Most Combatants */
                prio = 88;
            } else if (sd->tgt_scope == 7u) {
                /* Column attack (Wild Rush, Long Thrust) */
                c1 = 5; /* Full Column */
                c2 = 0;
                prio = 87;
            } else if (sd->tgt_scope == 5u) {
                /* Full board AoE */
                c1 = 89; /* 2 or More Enemies */
                c2 = 0;
                prio = 89;
            } else if (sd->kind == 1u) {
                /* Standard single-target attack */
                if (is_archer)      { c1 = 56; c2 = 13; } /* Prioritize Flying + Lowest HP */
                else if (is_fly)    { c1 = 55; c2 = 13; } /* Prioritize Cavalry + Lowest HP */
                else if (is_cav)    { c1 = 54; c2 = 13; } /* Prioritize Infantry + Lowest HP */
                else                { c1 = 13; c2 = 0;  } /* Lowest HP focus-fire */
                prio = (sd->ap >= 2u) ? 80 : 70;
                int fsc = (sd->ap <= 1u ? 30 : 10) + (int)sd->phys_pot / 10;
                if (fsc > fallback_best_score) {
                    fallback_best_score = fsc;
                    fallback_act_slot = slots[i];
                    fallback_act_is_heal = 0;
                }
            } else {
                /* Utility / debuff / buff active */
                c1 = (sd->tgt_side == 1u) ? 32 : 1;
                c2 = 0;
                prio = 75;
            }
        } else {
            /* Passive skills (sorted below Active rows for clean readability, game evaluates separately!) */
            if (sd->eff_tag == 6u) {
                /* Evade */
                c1 = 0; c2 = 0; prio = 48;
            } else if (sd->eff_tag == 8u) {
                /* Magick Barrier */
                c1 = 75; /* Magically Attacked */
                c2 = 0;  prio = 47;
            } else if (sd->eff_tag == 4u) {
                /* Cover (Heavy Cover, Arrow Cover, Luminous Cover) */
                c1 = 2; /* Prioritize Back Row */
                c2 = 0; prio = 45;
            } else if (sd->eff_tag == 5u) {
                /* Guard (Noble Guard, Quick Guard, Holy Guard) */
                c1 = 74; /* Physically Attacked */
                c2 = 0;  prio = 42;
            } else if (sd->eff_tag == 7u || sd->kind == 3u) {
                /* Passive Heal (Quick Heal, First Aid) */
                c1 = 18; /* Target HP < 75% */
                c2 = 15; /* Lowest % HP */
                prio = 46;
            } else if (sd->eff_tag == 9u) {
                /* Eagle Eye / Truestrike */
                c1 = 58; /* Prioritize Scout */
                c2 = 0;  prio = 44;
            } else if (sd->kind == 1u) {
                /* Pursuit / Counter attack */
                c1 = 13; /* Lowest HP */
                c2 = 0;  prio = 36;
            } else if (sd->tgt_side == 4u || sd->tgt_side == 5u || sd->tgt_side == 6u) {
                /* Ally offensive/defensive passive buff (Keen Call, Magick Conferral, Rapid Order) */
                c1 = (sd->tgt_scope == 5u || sd->tgt_scope == 6u) ? 0 : 181; /* Highest Phys ATK */
                c2 = 0;  prio = 38;
            } else {
                c1 = 0; c2 = 0; prio = 34;
            }
        }

        plans[pc].prio = prio;
        plans[pc].slot = slots[i];
        plans[pc].c1 = c1;
        plans[pc].c2 = c2;
        pc++;
    }

    /* Sort plans descending by priority */
    for (int i = 1; i < pc; ++i) {
        TacPlan key = plans[i];
        int j = i - 1;
        while (j >= 0 && plans[j].prio < key.prio) {
            plans[j + 1] = plans[j];
            j--;
        }
        plans[j + 1] = key;
    }

    /* Add an unconditional fallback row for conditional-only active skills if room remains */
    if (fallback_act_slot != 0u && pc < 8) {
        int has_uncond = 0;
        for (int i = 0; i < pc; ++i) {
            if (plans[i].slot == fallback_act_slot && (plans[i].c1 == 0 || plans[i].c1 == 13 ||
                plans[i].c1 == 54 || plans[i].c1 == 55 || plans[i].c1 == 56 || plans[i].c1 == 57)) {
                has_uncond = 1;
                break;
            }
        }
        if (!has_uncond) {
            /* Insert fallback right after active skills (prio 60) */
            int ins = pc;
            for (int i = 0; i < pc; ++i) {
                if (plans[i].prio < 60) { ins = i; break; }
            }
            for (int j = pc; j > ins; --j) plans[j] = plans[j - 1];
            plans[ins].prio = 60;
            plans[ins].slot = fallback_act_slot;
            plans[ins].c1 = fallback_act_is_heal ? 23 : 13;
            plans[ins].c2 = fallback_act_is_heal ? 15 : 0;
            pc++;
        }
    }

    if (pc > 8) pc = 8;
    for (int r = 0; r < 8; ++r) clear_tactic_row(&c->tactics[r]);
    for (int r = 0; r < pc; ++r) {
        c->tactics[r].cond1 = plans[r].c1;
        c->tactics[r].cond2 = plans[r].c2;
        c->tactics[r].skill_slot = plans[r].slot;
        c->tactics[r].unk_08 = 0xFFFFu;
        c->tactics[r].flags_0c = 0u;
    }
    return write_chara_tactics(h, save_buf, c) ? pc : 0;
}

/* Squad Organization Helpers & Optimizers (exact 0x2d8838 / 0x2d8978 / 0x2d8e24 writes) */
static int squad_is_editable(const LiveSquad *sq) {
    return (sq && sq->valid && sq->squad_id != 0xFFFFFFFFu && sq->max_slots >= 2u);
}

static int write_squad_slot(const EdenDsmodHostApi *h, uint64_t save_buf, int sq_idx, int slot, int32_t cid) {
    uint64_t saddr = save_buf + SAVE_SQUADS + (uint64_t)sq_idx * 1720u + 0x04u + (uint64_t)slot * 4u;
    return h->write_memory(h->userdata, saddr, &cid, 4) != 0;
}

static int write_chara_placement(const EdenDsmodHostApi *h, uint64_t save_buf, LiveChar *c,
                                 uint32_t form_id, uint8_t grid_pos) {
    uint64_t caddr = save_buf + SAVE_CHARAS + (uint64_t)c->save_idx * 464u;
    if (!h->write_memory(h->userdata, caddr + 0x04u, &form_id, 4)) return 0;
    if (!h->write_memory(h->userdata, caddr + 0x20u, &grid_pos, 1)) return 0;
    c->form_id = form_id;
    c->grid_pos = grid_pos;
    return 1;
}

static int write_chara_leader_bit(const EdenDsmodHostApi *h, uint64_t save_buf, LiveChar *c, int is_ldr) {
    uint64_t caddr = save_buf + SAVE_CHARAS + (uint64_t)c->save_idx * 464u + 0x1CCu;
    uint32_t st32 = ru32(h, caddr);
    if (is_ldr) st32 |= 1u;
    else        st32 &= ~1u;
    if (!h->write_memory(h->userdata, caddr, &st32, 4)) return 0;
    c->status = (uint8_t)(st32 & 0xFFu);
    return 1;
}

static int op_squad_set_leader(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf, int sq_idx, int slot) {
    if (!st || !h || !h->write_memory || sq_idx < 0 || sq_idx >= MAX_SQUADS || slot < 0 || slot >= 6) return 0;
    LiveSquad *sq = &st->squads[sq_idx];
    if (!squad_is_editable(sq)) return 0;
    int new_ci = sq->slot_char_idx[slot];
    if (new_ci < 0 || new_ci >= st->char_count) return 0;
    for (int k = 0; k < 6; ++k) {
        int ci = sq->slot_char_idx[k];
        if (ci >= 0 && ci < st->char_count) {
            write_chara_leader_bit(h, save_buf, &st->chars[ci], (ci == new_ci) ? 1 : 0);
        }
    }
    sq->leader_char_idx = (int16_t)new_ci;
    return 1;
}

static int op_squad_swap_slots(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf,
                               int sq_idx, int sa, int sb) {
    if (!st || !h || !h->write_memory || sq_idx < 0 || sq_idx >= MAX_SQUADS) return 0;
    if (sa < 0 || sa >= 6 || sb < 0 || sb >= 6 || sa == sb) return 0;
    LiveSquad *sq = &st->squads[sq_idx];
    if (!squad_is_editable(sq)) return 0;
    int ca = sq->slot_char_idx[sa];
    int cb = sq->slot_char_idx[sb];
    if (ca < 0 && cb < 0) return 0;

    int32_t cid_a = (ca >= 0) ? (int32_t)st->chars[ca].cid : -1;
    int32_t cid_b = (cb >= 0) ? (int32_t)st->chars[cb].cid : -1;
    write_squad_slot(h, save_buf, sq_idx, sa, cid_b);
    write_squad_slot(h, save_buf, sq_idx, sb, cid_a);
    if (ca >= 0) write_chara_placement(h, save_buf, &st->chars[ca], sq->squad_id, (uint8_t)sb);
    if (cb >= 0) write_chara_placement(h, save_buf, &st->chars[cb], sq->squad_id, (uint8_t)sa);
    sq->slot_char_idx[sa] = (int16_t)cb;
    sq->slot_char_idx[sb] = (int16_t)ca;
    return 1;
}

static int op_squad_remove_slot(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf, int sq_idx, int slot) {
    if (!st || !h || !h->write_memory || sq_idx < 0 || sq_idx >= MAX_SQUADS || slot < 0 || slot >= 6) return 0;
    LiveSquad *sq = &st->squads[sq_idx];
    if (!squad_is_editable(sq) || sq->member_count <= 1u) return 0;
    int ci = sq->slot_char_idx[slot];
    if (ci < 0 || ci >= st->char_count) return 0;

    int was_leader = (ci == sq->leader_char_idx);
    write_squad_slot(h, save_buf, sq_idx, slot, -1);
    write_chara_placement(h, save_buf, &st->chars[ci], 0xFFFFFFFFu, 0xFFu);
    write_chara_leader_bit(h, save_buf, &st->chars[ci], 0);
    st->chars[ci].squad_idx = 0xFFu;
    sq->slot_char_idx[slot] = -1;
    sq->member_count--;

    if (was_leader) {
        for (int k = 0; k < 6; ++k) {
            if (sq->slot_char_idx[k] >= 0) {
                op_squad_set_leader(st, h, save_buf, sq_idx, k);
                break;
            }
        }
    }
    return 1;
}

static int op_squad_add_bench(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf,
                              int sq_idx, int slot, int ci) {
    if (!st || !h || !h->write_memory || sq_idx < 0 || sq_idx >= MAX_SQUADS || slot < 0 || slot >= 6) return 0;
    if (ci < 0 || ci >= st->char_count) return 0;
    LiveSquad *sq = &st->squads[sq_idx];
    LiveChar *c = &st->chars[ci];
    if (!squad_is_editable(sq) || sq->slot_char_idx[slot] >= 0) return 0;
    if (sq->member_count >= sq->max_slots) return 0;
    if (c->squad_idx < MAX_SQUADS) return 0; /* must be benched */

    write_squad_slot(h, save_buf, sq_idx, slot, (int32_t)c->cid);
    write_chara_placement(h, save_buf, c, sq->squad_id, (uint8_t)slot);
    write_chara_leader_bit(h, save_buf, c, (sq->member_count == 0u) ? 1 : 0);
    c->squad_idx = (uint8_t)sq_idx;
    sq->slot_char_idx[slot] = (int16_t)ci;
    sq->member_count++;
    if (sq->leader_char_idx < 0) sq->leader_char_idx = (int16_t)ci;
    return 1;
}

static int frontline_durability_score(const LiveChar *c) {
    if (!c) return -100;
    int sc = 0;
    if (c->f50 & 0x20u) sc += 105; /* Armored / Hoplite */
    if (c->cls == 1 || c->cls == 2 || c->cls == 3 || c->cls == 4 || c->cls == 61) sc += 92; /* Lord/Fighter/Paladin */
    if (c->f50 & 0x40u) sc += 88; /* Scout / Thief evade frontline */
    if (c->cls == 15 || c->cls == 16) sc += 82; /* Gladiator / Berserker HP sponge */
    if (c->cls == 25 || c->cls == 26 || c->cls == 27 || c->cls == 28) sc += 44; /* Cavalry Knights */
    if (c->f50 & 0x10u) sc += 62; /* Flier dodge frontline */
    if (c->f50 & 0x08u) sc += 28; /* Cavalry trait */
    if (c->f50 & 0x80u) sc -= 85; /* Archer -> Back */
    if (c->f51 & 0x10u) sc -= 95; /* Healer -> Back */
    if (c->f51 & 0x01u) sc -= 80; /* Caster -> Back */
    if (c->cls == 5 || c->cls == 6) sc -= 30; /* Soldier prefers backline support */
    sc += (int)c->lv / 3;
    return sc;
}

static int leader_utility_score(const UoState *st, const LiveChar *c) {
    if (!st || !c) return -100;
    int sc = (int)c->lv;
    if (c->name_id == 2u) sc += 200; /* Keep Alain as leader of his own unit */
    if (c->f50 & 0x10u) sc += 55;    /* Flying mobility */
    if (c->f50 & 0x08u) sc += 50;    /* Cavalry road speed */
    if (c->cls < 80u) sc += (int)(st->classes[c->cls].mobility * 0.15f);
    if ((c->f50 & 0x80u) || (c->f51 & 0x10u) || (c->f51 & 0x20u)) sc += 25; /* Ranged/Magic/Heal Assist */
    return sc;
}

static int op_optimize_squad_arrange(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf, int sq_idx) {
    if (!st || !h || !h->write_memory || sq_idx < 0 || sq_idx >= MAX_SQUADS) return 0;
    LiveSquad *sq = &st->squads[sq_idx];
    if (!squad_is_editable(sq) || sq->member_count == 0u) return 0;

    int members[6], mc = 0;
    for (int k = 0; k < 6; ++k) {
        if (sq->slot_char_idx[k] >= 0 && sq->slot_char_idx[k] < st->char_count) {
            members[mc++] = sq->slot_char_idx[k];
        }
    }
    if (mc == 0) return 0;

    /* Sort members descending by frontline durability score */
    for (int i = 1; i < mc; ++i) {
        int key = members[i];
        int ksc = frontline_durability_score(&st->chars[key]);
        int j = i - 1;
        while (j >= 0 && frontline_durability_score(&st->chars[members[j]]) < ksc) {
            members[j + 1] = members[j];
            j--;
        }
        members[j + 1] = key;
    }

    int front_n = (mc <= 2) ? 1 : 2;
    if (mc >= 5 && frontline_durability_score(&st->chars[members[2]]) >= 60) front_n = 3;
    if (front_n > mc) front_n = mc;
    int back_n = mc - front_n;

    int new_slots[6] = {-1, -1, -1, -1, -1, -1};
    static const int F_POS1[1] = {1};
    static const int F_POS2[2] = {0, 2};
    static const int F_POS3[3] = {0, 1, 2};
    static const int B_POS1[1] = {4};
    static const int B_POS2[2] = {3, 5};
    static const int B_POS3[3] = {3, 4, 5};

    const int *fp = (front_n == 1) ? F_POS1 : ((front_n == 2) ? F_POS2 : F_POS3);
    const int *bp = (back_n == 1)  ? B_POS1 : ((back_n == 2)  ? B_POS2 : B_POS3);
    for (int i = 0; i < front_n; ++i) new_slots[fp[i]] = members[i];
    for (int i = 0; i < back_n; ++i)  new_slots[bp[i]] = members[front_n + i];

    int best_ldr_slot = -1, best_ldr_sc = -9999;
    for (int k = 0; k < 6; ++k) {
        int ci = new_slots[k];
        sq->slot_char_idx[k] = (int16_t)ci;
        write_squad_slot(h, save_buf, sq_idx, k, (ci >= 0) ? (int32_t)st->chars[ci].cid : -1);
        if (ci >= 0) {
            write_chara_placement(h, save_buf, &st->chars[ci], sq->squad_id, (uint8_t)k);
            int lsc = leader_utility_score(st, &st->chars[ci]);
            if (lsc > best_ldr_sc) { best_ldr_sc = lsc; best_ldr_slot = k; }
        }
    }
    if (best_ldr_slot >= 0) {
        op_squad_set_leader(st, h, save_buf, sq_idx, best_ldr_slot);
    }
    return 1;
}

static int op_optimize_squad_full(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf, int sq_idx) {
    if (!st || !h || !h->write_memory || sq_idx < 0 || sq_idx >= MAX_SQUADS) return 0;
    LiveSquad *sq = &st->squads[sq_idx];
    if (!squad_is_editable(sq)) return 0;

    int added = 0;
    while (sq->member_count < sq->max_slots) {
        /* Inspect what roles the squad currently has */
        int has_front = 0, has_heal = 0, has_mag = 0, has_arch = 0, lv_sum = 0, mc = 0;
        for (int k = 0; k < 6; ++k) {
            int ci = sq->slot_char_idx[k];
            if (ci < 0 || ci >= st->char_count) continue;
            const LiveChar *m = &st->chars[ci];
            mc++; lv_sum += (int)m->lv;
            if (frontline_durability_score(m) >= 60) has_front++;
            if ((m->f51 & 0x10u) || m->cls == 5 || m->cls == 6 || m->cls == 27 || m->cls == 28 || m->cls == 61) has_heal = 1;
            if ((m->f51 & 0x20u) || m->cls == 17 || m->cls == 18 || m->cls == 7 || m->cls == 8) has_mag = 1;
            if ((m->f50 & 0x80u) || m->cls == 9 || m->cls == 10) has_arch = 1;
        }
        int avg_lv = mc > 0 ? (lv_sum / mc) : 8;

        int best_ci = -1, best_sc = -9999;
        for (int i = 0; i < st->char_count; ++i) {
            const LiveChar *cand = &st->chars[i];
            if (cand->squad_idx < MAX_SQUADS) continue; /* only bench allies */
            int sc = (int)cand->lv * 2;
            int diff = (int)cand->lv - avg_lv;
            if (diff < 0) diff = -diff;
            sc += (diff < 12) ? (24 - diff * 2) : 0;

            int fdur = frontline_durability_score(cand);
            if (has_front == 0 && fdur >= 60) sc += 75;
            else if (has_front < 2 && sq->max_slots >= 4 && fdur >= 60) sc += 30;
            if (!has_heal && ((cand->f51 & 0x10u) || cand->cls == 5 || cand->cls == 6 || cand->cls == 27 || cand->cls == 28)) sc += 60;
            if (!has_mag && ((cand->f51 & 0x20u) || cand->cls == 17 || cand->cls == 18 || cand->cls == 7 || cand->cls == 8)) sc += 42;
            if (!has_arch && ((cand->f50 & 0x80u) || cand->cls == 9 || cand->cls == 10)) sc += 35;

            /* Bonus for existing Rapport bonds with current squad members */
            for (int b = 0; b < st->bond_count; ++b) {
                int other = -1;
                if (st->bonds[b].idx_a == i) other = st->bonds[b].idx_b;
                else if (st->bonds[b].idx_b == i) other = st->bonds[b].idx_a;
                if (other >= 0 && st->chars[other].squad_idx == (uint8_t)sq_idx) {
                    sc += 18 + (int)st->bonds[b].lv * 10;
                }
            }
            if (sc > best_sc) { best_sc = sc; best_ci = i; }
        }
        if (best_ci < 0) break;

        int free_slot = -1;
        for (int k = 0; k < 6; ++k) {
            if (sq->slot_char_idx[k] < 0) { free_slot = k; break; }
        }
        if (free_slot < 0) break;
        if (!op_squad_add_bench(st, h, save_buf, sq_idx, free_slot, best_ci)) break;
        added++;
    }
    op_optimize_squad_arrange(st, h, save_buf, sq_idx);
    return added;
}

static int execute_pending_op(UoState *st, const EdenDsmodHostApi *h, uint64_t save_buf) {
    if (!st || st->pending_op == UO_OP_NONE) return 0;
    int op = st->pending_op, a = st->pending_a, b = st->pending_b, c = st->pending_c;
    st->pending_op = UO_OP_NONE;
    if (!h || !h->write_memory || !save_buf || !st->in_game) return 0;
    if (st->in_stage) {
        set_edit_toast(st, "Exit Stage Battle to Overworld to edit gear, tactics, or squads.");
        return 0;
    }

    char fb[48];
    switch (op) {
    case UO_OP_EQUIP:
        if (do_equip_item(st, h, save_buf, a, b, c)) {
            set_edit_toast(st, "Equipped %s on %s!",
                           uo_item_name(st, st->bag[c].iid, fb, sizeof(fb)), st->chars[a].name);
            return 1;
        }
        set_edit_toast(st, "Cannot equip that item in slot %d.", b + 1);
        return 0;

    case UO_OP_UNEQUIP:
        if (do_unequip_slot(st, h, save_buf, a, b)) {
            set_edit_toast(st, "Unequipped slot %d on %s.", b + 1, st->chars[a].name);
            return 1;
        }
        return 0;

    case UO_OP_OPT_HERO_GEAR: {
        int chg = op_optimize_hero_gear(st, h, save_buf, a);
        if (a >= 0 && a < st->char_count) {
            if (chg > 0) set_edit_toast(st, "Optimized %s's gear (%d slot%s upgraded)!", st->chars[a].name, chg, chg == 1 ? "" : "s");
            else set_edit_toast(st, "%s already has optimal available gear.", st->chars[a].name);
        }
        return chg > 0;
    }

    case UO_OP_OPT_SQUAD_GEAR: {
        int chg = op_optimize_squad_gear(st, h, save_buf, a);
        if (chg > 0) set_edit_toast(st, "Optimized Unit %d gear (%d upgrade%s)!", a + 1, chg, chg == 1 ? "" : "s");
        else set_edit_toast(st, "Unit %d already has optimal available gear.", a + 1);
        return chg > 0;
    }

    case UO_OP_OPT_ALL_GEAR: {
        int chg = 0;
        for (int s = 0; s < MAX_SQUADS; ++s) {
            if (st->squads[s].member_count > 0) chg += op_optimize_squad_gear(st, h, save_buf, s);
        }
        if (chg > 0) set_edit_toast(st, "Optimized all active squads' gear (%d upgrades)!", chg);
        else set_edit_toast(st, "All active squads already have optimal available gear.");
        return chg > 0;
    }

    case UO_OP_TAC_MOVE:
        if (a >= 0 && a < st->char_count && b >= 0 && b < 8) {
            int nb = b + c;
            if (nb >= 0 && nb < 8) {
                LiveChar *ch = &st->chars[a];
                seed_tactics_if_empty(st, ch);
                TacticRow tmp = ch->tactics[b];
                ch->tactics[b] = ch->tactics[nb];
                ch->tactics[nb] = tmp;
                if (write_chara_tactics(h, save_buf, ch)) {
                    st->tac_sel_row = nb;
                    st->tac_page = (nb >= 4) ? 1 : 0;
                    set_edit_toast(st, "Moved %s tactic #%d -> #%d.", ch->name, b + 1, nb + 1);
                    return 1;
                }
            }
        }
        return 0;

    case UO_OP_TAC_TOGGLE:
        if (a >= 0 && a < st->char_count && b >= 0 && b < 8) {
            LiveChar *ch = &st->chars[a];
            seed_tactics_if_empty(st, ch);
            if (ch->tactics[b].skill_slot != 0u) {
                ch->tactics[b].flags_0c ^= 1u;
                if (write_chara_tactics(h, save_buf, ch)) {
                    set_edit_toast(st, "Tactic #%d %s.", b + 1, (ch->tactics[b].flags_0c & 1u) ? "DISABLED" : "ENABLED");
                    return 1;
                }
            }
        }
        return 0;

    case UO_OP_TAC_CYCLE_SKILL:
        if (a >= 0 && a < st->char_count && b >= 0 && b < 8) {
            LiveChar *ch = &st->chars[a];
            seed_tactics_if_empty(st, ch);
            uint32_t slots[12];
            uint16_t sids[12];
            int n = collect_hero_skills(st, ch, slots, sids, 12);
            if (n > 0) {
                int cur = -1;
                for (int i = 0; i < n; ++i) {
                    if (slots[i] == ch->tactics[b].skill_slot) { cur = i; break; }
                }
                int nxt = (cur + 1) % n;
                ch->tactics[b].skill_slot = slots[nxt];
                ch->tactics[b].unk_08 = 0xFFFFu;
                ch->tactics[b].flags_0c &= ~3u;
                if (write_chara_tactics(h, save_buf, ch)) {
                    set_edit_toast(st, "Row #%d skill -> %s", b + 1, uo_skill_name(st, sids[nxt], fb, sizeof(fb)));
                    return 1;
                }
            }
        }
        return 0;

    case UO_OP_TAC_CYCLE_COND:
        if (a >= 0 && a < st->char_count && b >= 0 && b < 8) {
            LiveChar *ch = &st->chars[a];
            seed_tactics_if_empty(st, ch);
            if (ch->tactics[b].skill_slot != 0u) {
                uint16_t sid = resolve_tactic_skill_id(st, ch, ch->tactics[b].skill_slot);
                int use_sup = 0;
                if (sid < MAX_SKILL_DEFS) {
                    const SkillDef *sd = &st->skills[sid];
                    if (sd->kind == 3u || sd->kind == 4u || sd->tgt_side >= 4u) use_sup = 1;
                }
                const int16_t *pool = use_sup ? TAC_CONDS_SUP : TAC_CONDS_ATK;
                int plen = use_sup ? (int)(sizeof(TAC_CONDS_SUP) / sizeof(TAC_CONDS_SUP[0]))
                                   : (int)(sizeof(TAC_CONDS_ATK) / sizeof(TAC_CONDS_ATK[0]));
                int16_t *fld = (c == 0) ? &ch->tactics[b].cond1 : &ch->tactics[b].cond2;
                int idx = -1;
                for (int i = 0; i < plen; ++i) {
                    if (pool[i] == *fld) { idx = i; break; }
                }
                *fld = pool[(idx + 1) % plen];
                if (write_chara_tactics(h, save_buf, ch)) {
                    set_edit_toast(st, "Row #%d Cond %d -> %s", b + 1, c + 1, uo_factor_name(st, *fld, fb, sizeof(fb)));
                    return 1;
                }
            }
        }
        return 0;

    case UO_OP_TAC_CLEAR:
        if (a >= 0 && a < st->char_count && b >= 0 && b < 8) {
            LiveChar *ch = &st->chars[a];
            seed_tactics_if_empty(st, ch);
            clear_tactic_row(&ch->tactics[b]);
            if (write_chara_tactics(h, save_buf, ch)) {
                set_edit_toast(st, "Cleared %s tactic #%d.", ch->name, b + 1);
                return 1;
            }
        }
        return 0;

    case UO_OP_OPT_HERO_TAC: {
        int rows = op_optimize_hero_tactics(st, h, save_buf, a);
        if (rows > 0 && a >= 0 && a < st->char_count) {
            set_edit_toast(st, "Optimized %s's tactics (%d smart rows)!", st->chars[a].name, rows);
            return 1;
        }
        return 0;
    }

    case UO_OP_SQ_SWAP:
        if (op_squad_swap_slots(st, h, save_buf, a, b, c)) {
            st->sq_sel_slot = c;
            st->sq_swap_mode = 0;
            set_edit_toast(st, "Moved/swapped Unit %d slot %d <-> %d!", a + 1, b + 1, c + 1);
            return 1;
        }
        return 0;

    case UO_OP_SQ_LEADER:
        if (op_squad_set_leader(st, h, save_buf, a, b)) {
            int lci = st->squads[a].slot_char_idx[b];
            set_edit_toast(st, "Unit %d Leader -> %s!", a + 1, (lci >= 0) ? st->chars[lci].name : "Ally");
            return 1;
        }
        return 0;

    case UO_OP_SQ_REMOVE:
        if (op_squad_remove_slot(st, h, save_buf, a, b)) {
            set_edit_toast(st, "Moved slot %d ally to Bench.", b + 1);
            return 1;
        }
        set_edit_toast(st, "Cannot remove last remaining member of Unit %d.", a + 1);
        return 0;

    case UO_OP_SQ_ADD_BENCH:
        if (op_squad_add_bench(st, h, save_buf, a, b, c)) {
            st->sq_bench_mode = 0;
            set_edit_toast(st, "Added %s to Unit %d!", st->chars[c].name, a + 1);
            return 1;
        }
        set_edit_toast(st, "Unit %d is full or unformed.", a + 1);
        return 0;

    case UO_OP_OPT_SQ_ARRANGE:
        if (op_optimize_squad_arrange(st, h, save_buf, a)) {
            set_edit_toast(st, "Optimized Unit %d Front/Back & Leader!", a + 1);
            return 1;
        }
        return 0;

    case UO_OP_OPT_SQ_FULL: {
        int added = op_optimize_squad_full(st, h, save_buf, a);
        if (added > 0) set_edit_toast(st, "Auto-built Unit %d (+%d bench, arranged & leader set)!", a + 1, added);
        else set_edit_toast(st, "Optimized Unit %d arrangement & leader!", a + 1);
        return 1;
    }

    default:
        return 0;
    }
}

static void publish_squad_page(UoState *st, const EdenDsmodHostApi *h) {
    if (st->sel_squad < 0 || st->sel_squad >= MAX_SQUADS) st->sel_squad = 0;
    if (st->sq_sel_slot < 0 || st->sq_sel_slot >= 6) st->sq_sel_slot = 0;
    const LiveSquad *sq = &st->squads[st->sel_squad];

    pub_i(h, "sq.sel", st->sel_squad);
    pub_i(h, "sq.view", st->squad_view);
    int v0 = (st->squad_view == 0);
    int editable = (!st->in_stage && squad_is_editable(sq)) ? 1 : 0;
    int sel_ci = sq->slot_char_idx[st->sq_sel_slot];
    int sel_occ = (sel_ci >= 0 && sel_ci < st->char_count) ? 1 : 0;
    if (!v0 || !editable || sel_occ || sq->member_count >= sq->max_slots) st->sq_bench_mode = 0;
    int show_bench = (v0 && st->sq_bench_mode) ? 1 : 0;
    int show_adv   = (v0 && !show_bench) ? 1 : 0;

    pub_i(h, "sq.v0", v0);
    pub_i(h, "sq.can_edit", (v0 && editable) ? 1 : 0);
    pub_i(h, "sq.show_bench", show_bench);
    pub_i(h, "sq.show_adv", show_adv);
    pub_i(h, "sq.swap_mode", (v0 && st->sq_swap_mode) ? 1 : 0);
    pub_i(h, "sq.slot_occ", (v0 && editable && sel_occ) ? 1 : 0);
    pub_i(h, "sq.slot_can_rem", (v0 && editable && sel_occ && sq->member_count > 1u) ? 1 : 0);
    pub_i(h, "sq.slot_can_add", (v0 && editable && !sel_occ && sq->member_count < sq->max_slots) ? 1 : 0);
    pub_s(h, "sq.swap_lbl", st->sq_swap_mode ? "Tap Target!" : "Swap Pos");

    for (int s = 0; s < MAX_SQUADS; ++s) {
        char k[32];
        snprintf(k, sizeof(k), "sq.tab%d", s);
        if (st->squads[s].member_count > 0)
            pub_sf(h, k, "U%d:%d", s + 1, st->squads[s].member_count);
        else
            pub_sf(h, k, "U%d", s + 1);

        snprintf(k, sizeof(k), "sq.active%d", s);
        pub_i(h, k, st->squads[s].member_count > 0 ? 1 : 0);
        snprintf(k, sizeof(k), "sq.sel%d", s);
        pub_i(h, k, s == st->sel_squad ? 1 : 0);
    }

    if (sq->member_count == 0) {
        pub_sf(h, "sq.title", "Unit %d - Empty (Max %d)", st->sel_squad + 1, sq->max_slots);
        pub_s(h, "sq.meta", squad_is_editable(sq) ? "Tap a slot -> +Bench to assign allies." : "Form this unit in the in-game Unit Menu first.");
    } else {
        char cfb[36];
        const char *lname = (sq->leader_char_idx >= 0) ? st->chars[sq->leader_char_idx].name : "None";
        const char *lcls = (sq->leader_char_idx >= 0) ? uo_cls_name(st, st->chars[sq->leader_char_idx].cls, cfb, sizeof(cfb)) : "";
        pub_sf(h, "sq.title", "Unit %d  ·  %d/%d Allies  ·  Avg Lv %d",
               st->sel_squad + 1, sq->member_count, sq->max_slots ? sq->max_slots : 5, sq->avg_lv);
        if (st->edit_toast_ticks > 0 && st->edit_toast[0]) {
            pub_s(h, "sq.meta", st->edit_toast);
        } else if (st->sq_swap_mode) {
            pub_sf(h, "sq.meta", "SWAP MODE: Tap any of the 6 grid slots to swap with Slot %d", st->sq_sel_slot + 1);
        } else {
            pub_sf(h, "sq.meta", "Leader: %s (%s)  ·  Rapport Links: %d  ·  Tap slot to edit",
                   lname, lcls, sq->rapport_links);
        }
    }

    int has_front_tank = 0, has_healer = 0, has_anti_armor = 0, has_anti_flier = 0, front_cnt = 0;
    int leader_cav = 0, leader_fly = 0, leader_assist = 0;

    for (int k = 0; k < 6; ++k) {
        char kn[32], kc[32], ks[32], kr[32], kf[32], ki[32], ksh[32], ksl[32];
        snprintf(kn, sizeof(kn), "sq.slot%d.name", k);
        snprintf(kc, sizeof(kc), "sq.slot%d.cls", k);
        snprintf(ks, sizeof(ks), "sq.slot%d.stat", k);
        snprintf(kr, sizeof(kr), "sq.slot%d.role", k);
        snprintf(kf, sizeof(kf), "sq.slot%d.filled", k);
        snprintf(ki, sizeof(ki), "sq.slot%d.img", k);
        snprintf(ksh, sizeof(ksh), "sq.slot%d.show_img", k);
        snprintf(ksl, sizeof(ksl), "sq.slot%d.sel", k);
        pub_i(h, ksl, (v0 && k == st->sq_sel_slot) ? 1 : 0);

        int ci = sq->slot_char_idx[k];
        if (ci < 0 || ci >= st->char_count) {
            pub_s(h, kn, (k < 3) ? "Empty Front" : "Empty Back");
            pub_s(h, kc, (editable && sq->member_count < sq->max_slots) ? "Tap +Bench" : "");
            pub_s(h, ks, "");
            pub_s(h, kr, "");
            pub_i(h, kf, 0);
            pub_portrait(st, h, ki, ksh, 0, 0);
            continue;
        }
        const LiveChar *c = &st->chars[ci];
        int is_leader = (ci == sq->leader_char_idx);
        pub_i(h, kf, 1);
        char cfb2[36];
        pub_portrait(st, h, ki, ksh, c->name_id, v0);
        pub_sf(h, kn, "%s%s", is_leader ? "* " : "", c->name);
        pub_sf(h, kc, "%s%s", uo_cls_name(st, c->cls, cfb2, sizeof(cfb2)), c->promoted ? " +" : "");
        pub_sf(h, ks, "Lv %u  ·  %uAP/%uPP  ·  Gear %u",
               (unsigned)c->lv, (unsigned)c->ap, (unsigned)c->pp, (unsigned)c->eq_count);
        pub_s(h, kr, uo_class_role(c->cls, c->f50, c->f51));

        if (k < 3) {
            front_cnt++;
            if ((c->f50 & 0x20u) || (c->f50 & 0x40u) || (c->f50 & 0x10u) ||
                c->cls == 1 || c->cls == 2 || c->cls == 15 || c->cls == 16 || c->cls == 61)
                has_front_tank = 1;
        }
        if ((c->f51 & 0x10u) || c->cls == 5 || c->cls == 6 || c->cls == 27 || c->cls == 28 || c->cls == 61)
            has_healer = 1;
        if ((c->f51 & 0x20u) || c->cls == 17 || c->cls == 18 || c->cls == 7 || c->cls == 8 || c->cls == 29 || c->cls == 30)
            has_anti_armor = 1;
        if ((c->f50 & 0x80u) || c->cls == 9 || c->cls == 10 || (c->f51 & 0x20u))
            has_anti_flier = 1;

        if (is_leader) {
            if (c->f50 & 0x08u) leader_cav = 1;
            if (c->f50 & 0x10u) leader_fly = 1;
            if ((c->f50 & 0x80u) || (c->f51 & 0x10u) || (c->f51 & 0x20u)) leader_assist = 1;
        }
    }

    /* Slot Action Status summary */
    if (!editable) {
        pub_s(h, "sq.slot_info", st->in_stage ? "In Stage Battle: editing locked until Overworld" : "Form unit in-game first to edit");
    } else if (sel_occ) {
        char cfb3[36];
        const LiveChar *sc = &st->chars[sel_ci];
        pub_sf(h, "sq.slot_info", "Slot %d (%s): %s · %s Lv %u",
               st->sq_sel_slot + 1, st->sq_sel_slot < 3 ? "Front" : "Back",
               sc->name, uo_cls_name(st, sc->cls, cfb3, sizeof(cfb3)), (unsigned)sc->lv);
    } else {
        pub_sf(h, "sq.slot_info", "Slot %d (%s): Empty  (%d/%d used)",
               st->sq_sel_slot + 1, st->sq_sel_slot < 3 ? "Front" : "Back",
               (int)sq->member_count, (int)(sq->max_slots ? sq->max_slots : 5));
    }

    /* Bench Picker rows (shown when sq.show_bench == 1) */
    int blist[MAX_CHARS], bn = 0;
    for (int i = 0; i < st->char_count; ++i) {
        if (st->chars[i].squad_idx >= MAX_SQUADS) blist[bn++] = i;
    }
    int bpages = (bn + BENCH_PICK_ROWS - 1) / BENCH_PICK_ROWS;
    if (bpages < 1) bpages = 1;
    if (st->sq_bench_page >= bpages) st->sq_bench_page = bpages - 1;
    if (st->sq_bench_page < 0) st->sq_bench_page = 0;
    pub_sf(h, "sq.bench_hdr", "Pick Bench Ally for Unit %d Slot %d  ·  Page %d/%d (%d Bench)",
           st->sel_squad + 1, st->sq_sel_slot + 1, st->sq_bench_page + 1, bpages, bn);
    for (int r = 0; r < BENCH_PICK_ROWS; ++r) {
        st->sq_bench_row_ci[r] = -1;
        char kl[28], kr[28], ki[28], kh[28];
        snprintf(kl, sizeof(kl), "sq.b%d.l", r);
        snprintf(kr, sizeof(kr), "sq.b%d.r", r);
        snprintf(ki, sizeof(ki), "sq.b%d.img", r);
        snprintf(kh, sizeof(kh), "sq.b%d.has_img", r);
        int idx = st->sq_bench_page * BENCH_PICK_ROWS + r;
        if (show_bench && idx < bn) {
            int ci = blist[idx];
            st->sq_bench_row_ci[r] = ci;
            const LiveChar *bc = &st->chars[ci];
            char cfb4[36];
            pub_portrait(st, h, ki, kh, bc->name_id, 1);
            pub_sf(h, kl, "%s  ·  %s  ·  Lv %u", bc->name, uo_cls_name(st, bc->cls, cfb4, sizeof(cfb4)), (unsigned)bc->lv);
            pub_sf(h, kr, "%s · %uAP/%uPP", uo_class_role(bc->cls, bc->f50, bc->f51), (unsigned)bc->ap, (unsigned)bc->pp);
        } else {
            pub_portrait(st, h, ki, kh, 0, 0);
            pub_s(h, kl, (r == 0 && bn == 0) ? "No allies on Bench" : "");
            pub_s(h, kr, "");
        }
    }

    if (!st->show_tips) {
        pub_s(h, "sq.adv0", "Guide tips hidden - enable in Settings.");
        pub_s(h, "sq.adv1", "");
        pub_s(h, "sq.adv2", "");
        pub_s(h, "sq.adv3", "");
    } else if (sq->member_count == 0) {
        pub_s(h, "sq.adv0", "Tip: Put Armored, Scout, or Lord in front; casters & healers in back.");
        pub_s(h, "sq.adv1", "Tip: Cavalry or Flying leaders grant much higher map mobility.");
        pub_s(h, "sq.adv2", "Tip: Pair allies in the same squad to build Rapport together.");
        pub_s(h, "sq.adv3", "");
    } else {
        if (front_cnt == 0)
            pub_s(h, "sq.adv0", "Warn: No frontline - tap Opt Grid or move a tank forward.");
        else if (!has_front_tank)
            pub_s(h, "sq.adv0", "Warn: Fragile front - try Hoplite, Fighter, Thief, or Lord.");
        else
            pub_s(h, "sq.adv0", "OK: Solid frontline protection and evasion.");

        if (!has_healer)
            pub_s(h, "sq.adv1", "Warn: No healer - add Cleric, Soldier, Priestess, or First Aid.");
        else
            pub_s(h, "sq.adv1", "OK: Squad has healing and sustain support.");

        if (!has_anti_armor && !has_anti_flier)
            pub_s(h, "sq.adv2", "Warn: Weak vs Armor & Fliers - add Magic/Breaker or Archer.");
        else if (!has_anti_armor)
            pub_s(h, "sq.adv2", "Warn: Weak vs Armored - pair Wizard, Witch, Warrior, or Viking.");
        else if (!has_anti_flier)
            pub_s(h, "sq.adv2", "Warn: Weak vs Fliers/Scouts - add Hunter or Truestrike.");
        else
            pub_s(h, "sq.adv2", "OK: Balanced coverage vs armored and flying foes.");

        if (leader_fly)
            pub_s(h, "sq.adv3", "Leader: Flying - ignores terrain. Watch out for archers.");
        else if (leader_cav)
            pub_s(h, "sq.adv3", "Leader: Cavalry - 2x road speed, strong vs infantry.");
        else if (leader_assist)
            pub_s(h, "sq.adv3", "Leader: Assist - supports nearby fights with ranged or healing.");
        else
            pub_s(h, "sq.adv3", "Tip: Tap Opt Grid to auto-arrange Front/Back & best Leader.");
    }
}

/* Pick the highest-level recruited bench ally matching a needed counter/role. */
static int find_best_bench_ally(const UoState *st, int role_kind) {
    /* role_kind: 0=Magic/Breaker(vs Armor), 1=Archer(vs Flier/Scout),
     * 2=Flier/Soldier(vs Cav), 3=Healer, 4=Front Tank/Scout, 5=Cavalry */
    int best = -1;
    int best_lv = -1;
    for (int i = 0; i < st->char_count; ++i) {
        const LiveChar *c = &st->chars[i];
        if (c->squad_idx < MAX_SQUADS) continue; /* only bench allies */
        int match = 0;
        if (role_kind == 0) {
            match = ((c->f51 & 0x20u) != 0) || c->cls == 17 || c->cls == 18 || c->cls == 29 || c->cls == 30;
        } else if (role_kind == 1) {
            match = ((c->f50 & 0x80u) != 0) || c->cls == 9 || c->cls == 10;
        } else if (role_kind == 2) {
            match = ((c->f50 & 0x10u) != 0) || c->cls == 5 || c->cls == 6;
        } else if (role_kind == 3) {
            match = ((c->f51 & 0x10u) != 0) || c->cls == 5 || c->cls == 6 || c->cls == 27 || c->cls == 28;
        } else if (role_kind == 4) {
            match = ((c->f50 & 0x20u) != 0) || ((c->f50 & 0x40u) != 0) ||
                    c->cls == 1 || c->cls == 2 || c->cls == 3 || c->cls == 4 || c->cls == 15 || c->cls == 16;
        } else if (role_kind == 5) {
            match = ((c->f50 & 0x08u) != 0);
        } else if (role_kind == 6) {
            /* Anti-magic: Radiant/Sainted Knight, Featherstaff/Shield, or Scout */
            match = (c->cls == 27 || c->cls == 28 || c->cls == 51 || c->cls == 52 || ((c->f50 & 0x40u) != 0));
        }
        if (match && (int)c->lv > best_lv) {
            best_lv = (int)c->lv;
            best = i;
        }
    }
    return best;
}

static void publish_battle_matchup(UoState *st, const EdenDsmodHostApi *h) {
    int show_m = (st->battle_view == 1);
    pub_i(h, "bat.v0", show_m ? 0 : 1);
    pub_i(h, "bat.v1", show_m ? 1 : 0);
    pub_i(h, "bat.show_ow_mini", (!st->in_stage && !show_m) ? 1 : 0);
    pub_i(h, "bat.show_bat_mini", (st->in_stage && !show_m) ? 1 : 0);

    const StageEnemyProfile *ep = &st->enemy_prof;
    int has_en = (st->in_stage && ep->soldiers > 0);
    int en_avg = has_en ? ((ep->lv_sum + ep->soldiers / 2) / ep->soldiers) : 0;

    if (has_en) {
        struct { const char *tag; int cnt; } th[7] = {
            {"Armored", ep->armor}, {"Cav", ep->cav}, {"Flier", ep->fly},
            {"Archer", ep->arch}, {"Scout", ep->scout}, {"Magic", ep->mag}, {"Healer", ep->heal}
        };
        for (int i = 0; i < 6; ++i) {
            for (int j = i + 1; j < 7; ++j) {
                if (th[j].cnt > th[i].cnt) {
                    const char *tt = th[i].tag; int tc = th[i].cnt;
                    th[i].tag = th[j].tag; th[i].cnt = th[j].cnt;
                    th[j].tag = tt; th[j].cnt = tc;
                }
            }
        }
        if (th[0].cnt > 0)
            pub_sf(h, "bat.en_summary", "%d Enemy Units  ·  Avg Lv %d  ·  Top: %s (%d)",
                   ep->squads, en_avg, th[0].tag, th[0].cnt);
        else
            pub_sf(h, "bat.en_summary", "%d Enemy Units (%d)  ·  Avg Lv %d",
                   ep->squads, ep->soldiers, en_avg);

        pub_sf(h, "bat.en_line0", "Stage Enemies: %d Squads (%d Soldiers)  ·  Avg Lv %d (Lv %d-%d)",
               ep->squads, ep->soldiers, en_avg, ep->lv_min, ep->lv_max);

        char tline[180];
        size_t pos = (size_t)snprintf(tline, sizeof(tline), "Enemy Threats: ");
        int added = 0;
        for (int i = 0; i < 7 && added < 5; ++i) {
            if (th[i].cnt <= 0) continue;
            pos += (size_t)snprintf(tline + pos, (pos < sizeof(tline)) ? sizeof(tline) - pos : 0,
                                    "%s%d %s", added ? "  ·  " : "", th[i].cnt, th[i].tag);
            added++;
        }
        if (!added) snprintf(tline, sizeof(tline), "Enemy Threats: %d Infantry Soldiers", ep->inf);
        pub_s(h, "bat.en_line1", tline);
    } else {
        pub_s(h, "bat.en_summary", "Overworld Preview  ·  Enter Stage for live enemies");
        pub_s(h, "bat.en_line0", "Stage Enemies: Not in a Stage Battle (showing Squad Readiness)");
        pub_s(h, "bat.en_line1", "Enter any battle to score your squads against that stage's live enemy classes.");
    }

    if (st->sel_squad < 0 || st->sel_squad >= MAX_SQUADS) st->sel_squad = 0;
    const LiveSquad *sq = &st->squads[st->sel_squad];

    if (sq->member_count == 0) {
        pub_portrait(st, h, "bat.m_img", "bat.m_has_img", 0, 0);
        pub_sf(h, "bat.m_title", "Unit %d - Empty Squad (Max %d Slots)", st->sel_squad + 1, sq->max_slots ? sq->max_slots : 5);
        pub_s(h, "bat.m_roles", "Tap another squad U1-U10 above, or form this unit in Unit Formations.");
        pub_s(h, "bat.m_meta", "No soldiers assigned.");
        pub_s(h, "bat.m_verdict_txt", "EMPTY");
        pub_i(h, "bat.m_v_good", 0);
        pub_i(h, "bat.m_v_ok", 0);
        pub_i(h, "bat.m_v_even", show_m ? 1 : 0);
        pub_i(h, "bat.m_v_risk", 0);
        pub_s(h, "bat.m_sug0", "Assign a tank or evasive unit in Front Row + damage/healer in Back Row.");
        pub_s(h, "bat.m_sug1", "");
        pub_s(h, "bat.m_sug2", "");
        pub_s(h, "bat.m_sug3", "");
        return;
    }

    const LiveChar *ldr = (sq->leader_char_idx >= 0 && sq->leader_char_idx < st->char_count)
                          ? &st->chars[sq->leader_char_idx] : 0;
    char lcfb[36];
    const char *lcls = ldr ? uo_cls_name(st, ldr->cls, lcfb, sizeof(lcfb)) : "";
    pub_portrait(st, h, "bat.m_img", "bat.m_has_img", ldr ? ldr->name_id : 0u, show_m);
    pub_sf(h, "bat.m_title", "U%d: %s  ·  %d/%d Allies  ·  Avg Lv %d",
           st->sel_squad + 1, ldr ? ldr->name : "Unit",
           sq->member_count, sq->max_slots ? sq->max_slots : 5, sq->avg_lv);

    int front_cnt = 0, front_tank = 0;
    int has_armor = 0, has_cav = 0, has_fly = 0, has_arch = 0, has_mag = 0, has_heal = 0, has_anti_cav = 0, has_anti_mag = 0;
    int ci_mag = -1, ci_arch = -1, ci_fly = -1, ci_cav = -1, ci_heal = -1;
    int bad_front_ci = -1, back_tank_ci = -1;

    char fbuf[120], bbuf[120];
    size_t fp = 0, bp = 0;
    fbuf[0] = '\0'; bbuf[0] = '\0';

    for (int k = 0; k < 6; ++k) {
        int ci = sq->slot_char_idx[k];
        if (ci < 0 || ci >= st->char_count) continue;
        const LiveChar *c = &st->chars[ci];
        int is_armor = (c->f50 & 0x20u) != 0;
        int is_fly   = (c->f50 & 0x10u) != 0;
        int is_cav   = (c->f50 & 0x08u) != 0;
        int is_arch  = (c->f50 & 0x80u) != 0;
        int is_scout = (c->f50 & 0x40u) != 0;
        int is_mag   = (c->f51 & 0x20u) != 0;
        int is_heal  = (c->f51 & 0x10u) != 0;
        int is_brk   = (c->cls == 17 || c->cls == 18 || c->cls == 29 || c->cls == 30);
        int is_tanky = is_armor || is_scout || is_fly || c->cls == 1 || c->cls == 2 ||
                       c->cls == 3 || c->cls == 4 || c->cls == 15 || c->cls == 16 || c->cls == 61;
        int is_squishy = (is_mag || is_arch || is_heal) && !is_armor && !is_fly;

        if (k < 3) {
            front_cnt++;
            if (is_tanky) front_tank = 1;
            if (is_squishy && bad_front_ci < 0) bad_front_ci = ci;
            fp += (size_t)snprintf(fbuf + fp, (fp < sizeof(fbuf)) ? sizeof(fbuf) - fp : 0,
                                   "%s%s", fp ? ", " : "", c->name);
        } else {
            if ((is_armor || is_scout) && back_tank_ci < 0) back_tank_ci = ci;
            bp += (size_t)snprintf(bbuf + bp, (bp < sizeof(bbuf)) ? sizeof(bbuf) - bp : 0,
                                   "%s%s", bp ? ", " : "", c->name);
        }
        if (is_armor) has_armor++;
        if (is_cav)   { has_cav++; if (ci_cav < 0) ci_cav = ci; }
        if (is_fly)   { has_fly++; if (ci_fly < 0) ci_fly = ci; has_anti_cav = 1; }
        if (c->cls == 5 || c->cls == 6) { has_anti_cav = 1; if (ci_fly < 0) ci_fly = ci; }
        if (is_arch || c->cls == 9 || c->cls == 10) { has_arch++; if (ci_arch < 0) ci_arch = ci; }
        if (is_mag || is_brk) { has_mag++; if (ci_mag < 0) ci_mag = ci; }
        if (is_heal || c->cls == 5 || c->cls == 6 || c->cls == 27 || c->cls == 28) {
            has_heal++; if (ci_heal < 0) ci_heal = ci;
        }
        if (c->cls == 27 || c->cls == 28 || c->cls == 51 || c->cls == 52 || is_scout) {
            has_anti_mag++;
        }
    }
    pub_sf(h, "bat.m_roles", "Front: %s  ·  Back: %s",
           fbuf[0] ? fbuf : "None", bbuf[0] ? bbuf : "None");

    int lv_diff = has_en ? (sq->avg_lv - en_avg) : 0;
    if (has_en)
        pub_sf(h, "bat.m_meta", "Lv vs Stage: %+d  ·  Leader: %s  ·  Stamina %u  ·  Rapport Links %d",
               lv_diff, lcls, ldr ? (unsigned)ldr->stam : 6u, sq->rapport_links);
    else
        pub_sf(h, "bat.m_meta", "Leader: %s  ·  Stamina %u  ·  Rapport Links %d",
               lcls, ldr ? (unsigned)ldr->stam : 6u, sq->rapport_links);

    int score = 0;
    if (front_tank) score += 2; else score -= 3;
    if (has_heal)   score += 1; else score -= 1;
    if (bad_front_ci >= 0) score -= 2;

    if (has_en) {
        if (lv_diff >= 2) score += 3;
        else if (lv_diff >= 0) score += 1;
        else if (lv_diff <= -3) score -= 4;
        else score -= 2;

        if (ep->armor >= 2) score += has_mag ? 2 : -2;
        if (ep->fly >= 2)   score += has_arch ? 2 : -2;
        if (ep->cav >= 2)   score += has_anti_cav ? 2 : -1;
        if (ep->inf >= 4 && has_cav) score += 2;
        if (ep->scout >= 2 && has_arch) score += 1;

        if (has_fly && ep->arch >= 2) score -= 2;
        if (has_armor && ep->mag >= 2) score -= 2;
        if (has_cav && ep->fly >= 2) score -= 2;
    } else {
        if (has_mag) score += 1;
        if (has_arch) score += 1;
    }

    int v_good = (score >= 4);
    int v_ok   = (!v_good && score >= 1);
    int v_even = (!v_good && !v_ok && score >= -1);
    int v_risk = (score < -1);
    pub_i(h, "bat.m_v_good", (show_m && v_good) ? 1 : 0);
    pub_i(h, "bat.m_v_ok",   (show_m && v_ok)   ? 1 : 0);
    pub_i(h, "bat.m_v_even", (show_m && v_even) ? 1 : 0);
    pub_i(h, "bat.m_v_risk", (show_m && v_risk) ? 1 : 0);
    pub_s(h, "bat.m_verdict_txt",
          v_good ? "STRONG MATCHUP" : (v_ok ? "GOOD MATCHUP" : (v_even ? "EVEN MATCHUP" : "RISKY MATCHUP")));

    if (has_en) {
        char s0[160];
        size_t p0 = (size_t)snprintf(s0, sizeof(s0), "Strengths: ");
        int cnt0 = 0;
        if (ep->armor > 0 && ci_mag >= 0) {
            p0 += (size_t)snprintf(s0 + p0, (p0 < sizeof(s0)) ? sizeof(s0) - p0 : 0,
                                   "%s%s breaks %d Armored", cnt0 ? " · " : "", st->chars[ci_mag].name, ep->armor);
            cnt0++;
        }
        if ((ep->fly > 0 || ep->scout > 0) && ci_arch >= 0) {
            p0 += (size_t)snprintf(s0 + p0, (p0 < sizeof(s0)) ? sizeof(s0) - p0 : 0,
                                   "%s%s counters %d Fliers/Scouts", cnt0 ? " · " : "", st->chars[ci_arch].name, ep->fly + ep->scout);
            cnt0++;
        }
        if (ep->cav > 0 && ci_fly >= 0) {
            p0 += (size_t)snprintf(s0 + p0, (p0 < sizeof(s0)) ? sizeof(s0) - p0 : 0,
                                   "%s%s counters %d Cav", cnt0 ? " · " : "", st->chars[ci_fly].name, ep->cav);
            cnt0++;
        }
        if (ep->inf >= 3 && ci_cav >= 0 && cnt0 < 2) {
            p0 += (size_t)snprintf(s0 + p0, (p0 < sizeof(s0)) ? sizeof(s0) - p0 : 0,
                                   "%s%s 2x vs Infantry", cnt0 ? " · " : "", st->chars[ci_cav].name);
            cnt0++;
        }
        if (!cnt0) {
            if (front_tank && has_heal) snprintf(s0, sizeof(s0), "Strengths: Durable frontline + sustain (%s).", st->chars[ci_heal].name);
            else if (front_tank) snprintf(s0, sizeof(s0), "Strengths: Solid frontline; steady neutral matchup vs stage.");
            else snprintf(s0, sizeof(s0), "Strengths: No hard class counters vs this stage's enemies.");
        }
        pub_s(h, "bat.m_sug0", s0);
    } else {
        if (front_tank && has_heal)
            pub_sf(h, "bat.m_sug0", "Strengths: Solid frontline + sustain (%s) with %d/%d slots.",
                   ci_heal >= 0 ? st->chars[ci_heal].name : "Healer", sq->member_count, sq->max_slots ? sq->max_slots : 5);
        else
            pub_sf(h, "bat.m_sug0", "Strengths: %s magic/armor break, %s anti-flier coverage.",
                   has_mag ? "Has" : "Needs", has_arch ? "has" : "needs");
    }

    if (has_en) {
        char s1[160];
        size_t p1 = (size_t)snprintf(s1, sizeof(s1), "Watch Out: ");
        int cnt1 = 0;
        if (lv_diff <= -2) {
            p1 += (size_t)snprintf(s1 + p1, (p1 < sizeof(s1)) ? sizeof(s1) - p1 : 0,
                                   "Underleveled (%d vs Lv %d)", sq->avg_lv, en_avg);
            cnt1++;
        }
        if (has_fly && ep->arch > 0) {
            p1 += (size_t)snprintf(s1 + p1, (p1 < sizeof(s1)) ? sizeof(s1) - p1 : 0,
                                   "%s%d Enemy Archers (2x vs Flier)", cnt1 ? " · " : "", ep->arch);
            cnt1++;
        }
        if (has_armor && ep->mag > 0) {
            p1 += (size_t)snprintf(s1 + p1, (p1 < sizeof(s1)) ? sizeof(s1) - p1 : 0,
                                   "%s%d Enemy Mages (shred Armor)", cnt1 ? " · " : "", ep->mag);
            cnt1++;
        }
        if (has_cav && ep->fly > 0) {
            p1 += (size_t)snprintf(s1 + p1, (p1 < sizeof(s1)) ? sizeof(s1) - p1 : 0,
                                   "%s%d Enemy Fliers (2x vs Cav)", cnt1 ? " · " : "", ep->fly);
            cnt1++;
        }
        if (ep->armor >= 2 && !has_mag && cnt1 < 2) {
            p1 += (size_t)snprintf(s1 + p1, (p1 < sizeof(s1)) ? sizeof(s1) - p1 : 0,
                                   "%s%d Armored (no Magic/Breaker)", cnt1 ? " · " : "", ep->armor);
            cnt1++;
        }
        if (ep->fly >= 2 && !has_arch && cnt1 < 2) {
            p1 += (size_t)snprintf(s1 + p1, (p1 < sizeof(s1)) ? sizeof(s1) - p1 : 0,
                                   "%s%d Fliers (no Archer/Truestrike)", cnt1 ? " · " : "", ep->fly);
            cnt1++;
        }
        if (!cnt1) snprintf(s1, sizeof(s1), "Watch Out: No major hard counters against this unit on the map.");
        pub_s(h, "bat.m_sug1", s1);
    } else {
        if (!front_tank) pub_s(h, "bat.m_sug1", "Watch Out: Fragile Front Row - add a Tank or Evade unit up front.");
        else if (!has_heal) pub_s(h, "bat.m_sug1", "Watch Out: No healer in squad - watch chip damage over multiple fights.");
        else pub_s(h, "bat.m_sug1", "Watch Out: Enter a Stage Battle to check enemy class counters live.");
    }

    if (bad_front_ci >= 0) {
        char cfb[36];
        const LiveChar *bc = &st->chars[bad_front_ci];
        if (back_tank_ci >= 0) {
            pub_sf(h, "bat.m_sug2", "Arrangement: Swap %s (%s) to Back and %s to Front Row.",
                   bc->name, uo_cls_name(st, bc->cls, cfb, sizeof(cfb)), st->chars[back_tank_ci].name);
        } else {
            pub_sf(h, "bat.m_sug2", "Arrangement: Move %s (%s) from Front to Back Row for safety.",
                   bc->name, uo_cls_name(st, bc->cls, cfb, sizeof(cfb)));
        }
    } else if (!front_tank && back_tank_ci >= 0) {
        char cfb[36];
        const LiveChar *bt = &st->chars[back_tank_ci];
        pub_sf(h, "bat.m_sug2", "Arrangement: Move %s (%s) into Front Row to shield backliners.",
               bt->name, uo_cls_name(st, bt->cls, cfb, sizeof(cfb)));
    } else if (front_cnt == 0) {
        pub_s(h, "bat.m_sug2", "Arrangement: Front Row is empty - move 1-2 sturdy units forward.");
    } else if (sq->member_count < (sq->max_slots ? sq->max_slots : 5)) {
        pub_sf(h, "bat.m_sug2", "Arrangement: %d open slot(s) - fill with a counter before deploying.",
               (sq->max_slots ? sq->max_slots : 5) - sq->member_count);
    } else {
        pub_s(h, "bat.m_sug2", "Arrangement: Front/Back positioning looks solid for this formation.");
    }

    int need_role = -1;
    const char *need_why = "";
    if (!front_tank) { need_role = 4; need_why = "to anchor Front Row"; }
    else if (has_en && ep->mag >= 4 && !has_anti_mag) { need_role = 6; need_why = "for anti-magic defense vs Stage Mages"; }
    else if (has_en && ep->armor >= 2 && !has_mag) { need_role = 0; need_why = "to break Stage Armored"; }
    else if (has_en && (ep->fly >= 2 || ep->scout >= 2) && !has_arch) { need_role = 1; need_why = "to counter Stage Fliers/Scouts"; }
    else if (has_en && ep->cav >= 2 && !has_anti_cav) { need_role = 2; need_why = "to counter Stage Cavalry"; }
    else if (!has_heal) { need_role = 3; need_why = "for healing sustain"; }
    else if (has_en && ep->inf >= 4 && !has_cav) { need_role = 5; need_why = "for 2x vs Stage Infantry"; }
    else if (!has_mag) { need_role = 0; need_why = "for armor-breaking coverage"; }

    if (need_role >= 0) {
        int bi = find_best_bench_ally(st, need_role);
        if (bi >= 0) {
            char cfb[36];
            const LiveChar *ba = &st->chars[bi];
            pub_sf(h, "bat.m_sug3", "Bench Swap: Add %s (%s, Lv %u) %s.",
                   ba->name, uo_cls_name(st, ba->cls, cfb, sizeof(cfb)), (unsigned)ba->lv, need_why);
        } else {
            pub_sf(h, "bat.m_sug3", "Roster Tip: Consider shifting a counter from another unit %s.", need_why);
        }
    } else {
        pub_s(h, "bat.m_sug3", "Deploy Ready: Well-rounded squad with no obvious gaps for this stage.");
    }
}

static void publish_battle_page(UoState *st, const EdenDsmodHostApi *h) {
    publish_battle_matchup(st, h);
    int show_v0 = (st->battle_view == 0);
    if (st->in_stage) {
        char clk[24];
        format_stage_clock(st, clk, sizeof(clk));
        pub_s(h, "bat.banner", "Stage Battle - Live Telemetry");
        pub_sf(h, "bat.valor_txt", "%u / 10", (unsigned)st->valor_pts);
        pub_sf(h, "bat.gauge_txt", "Gauge %u%%", (unsigned)st->valor_gauge);
        pub_s(h, "bat.timer_txt", clk);
        pub_sf(h, "bat.units_txt", "%d Ally  vs  %d Enemy", st->stage_player_units, st->stage_enemy_units);

        int n = st->stage_unit_count;
        int pages = (n + BATTLE_ROWS - 1) / BATTLE_ROWS;
        if (pages < 1) pages = 1;
        if (st->battle_page >= pages) st->battle_page = pages - 1;
        if (st->battle_page < 0) st->battle_page = 0;
        pub_sf(h, "bat.page_txt", "Units %d/%d (%d)", st->battle_page + 1, pages, n);

        for (int r = 0; r < BATTLE_ROWS; ++r) {
            char kn[28], khp[28], kmax[28], kht[28], kst[28], ksh[28], ki[28], khi[28];
            snprintf(kn, sizeof(kn), "bat.u%d.name", r);
            snprintf(khp, sizeof(khp), "bat.u%d.hp", r);
            snprintf(kmax, sizeof(kmax), "bat.u%d.hp_max", r);
            snprintf(kht, sizeof(kht), "bat.u%d.hp_txt", r);
            snprintf(kst, sizeof(kst), "bat.u%d.stam", r);
            snprintf(ksh, sizeof(ksh), "bat.u%d.show", r);
            snprintf(ki, sizeof(ki), "bat.u%d.img", r);
            snprintf(khi, sizeof(khi), "bat.u%d.has_img", r);

            int idx = st->battle_page * BATTLE_ROWS + r;
            if (idx < n) {
                const StageUnit *u = &st->stage_units[idx];
                uint32_t mhp = u->max_hp ? u->max_hp : 100u;
                uint32_t chp = (u->hp <= mhp) ? u->hp : mhp;
                int pct = (int)((chp * 100u) / mhp);
                pub_i(h, ksh, show_v0 ? 1 : 0);
                pub_portrait(st, h, ki, khi, u->leader_name_id, show_v0);
                pub_s(h, kn, u->name);
                pub_i(h, khp, (int64_t)chp);
                pub_i(h, kmax, (int64_t)mhp);
                pub_sf(h, kht, "%u / %u HP (%d%%)", (unsigned)chp, (unsigned)mhp, pct);
                if (u->stamina == 0)
                    pub_s(h, kst, "0 STAM - REST!");
                else if (u->stamina > 0)
                    pub_sf(h, kst, "Stam %d/%d", (int)u->stamina, (int)(u->max_stamina > 0 ? u->max_stamina : 6));
                else
                    pub_s(h, kst, "Deployed");
            } else {
                pub_i(h, ksh, 0);
                pub_portrait(st, h, ki, khi, 0, 0);
                pub_s(h, kn, (r == 0 && n == 0) ? "Deploy squads from your Command Post" : "");
                pub_i(h, khp, 0);
                pub_i(h, kmax, 100);
                pub_s(h, kht, "");
                pub_s(h, kst, "");
            }
        }
    } else {
        pub_s(h, "bat.banner", "Overworld - Ready Squads Preview");
        pub_s(h, "bat.valor_txt", "-- / 10");
        pub_s(h, "bat.gauge_txt", "Enter a stage");
        pub_sf(h, "bat.timer_txt", "%02d:%02d", st->clock_hour, st->clock_min);
        pub_sf(h, "bat.units_txt", "%d Squads Ready", st->active_squad_count);

        int active_ids[MAX_SQUADS], n = 0;
        for (int s = 0; s < MAX_SQUADS; ++s) {
            if (st->squads[s].member_count > 0) active_ids[n++] = s;
        }
        int pages = (n + BATTLE_ROWS - 1) / BATTLE_ROWS;
        if (pages < 1) pages = 1;
        if (st->battle_page >= pages) st->battle_page = pages - 1;
        if (st->battle_page < 0) st->battle_page = 0;
        pub_sf(h, "bat.page_txt", "Squads %d/%d", st->battle_page + 1, pages);

        for (int r = 0; r < BATTLE_ROWS; ++r) {
            char kn[28], khp[28], kmax[28], kht[28], kst[28], ksh[28], ki[28], khi[28];
            snprintf(kn, sizeof(kn), "bat.u%d.name", r);
            snprintf(khp, sizeof(khp), "bat.u%d.hp", r);
            snprintf(kmax, sizeof(kmax), "bat.u%d.hp_max", r);
            snprintf(kht, sizeof(kht), "bat.u%d.hp_txt", r);
            snprintf(kst, sizeof(kst), "bat.u%d.stam", r);
            snprintf(ksh, sizeof(ksh), "bat.u%d.show", r);
            snprintf(ki, sizeof(ki), "bat.u%d.img", r);
            snprintf(khi, sizeof(khi), "bat.u%d.has_img", r);

            int idx = st->battle_page * BATTLE_ROWS + r;
            if (idx < n) {
                int s = active_ids[idx];
                const LiveSquad *sq = &st->squads[s];
                const LiveChar *ldr = (sq->leader_char_idx >= 0) ? &st->chars[sq->leader_char_idx] : 0;
                pub_i(h, ksh, show_v0 ? 1 : 0);
                pub_portrait(st, h, ki, khi, ldr ? ldr->name_id : 0u, show_v0);
                pub_sf(h, kn, "U%d: %s", s + 1, ldr ? ldr->name : "Unit");
                pub_i(h, khp, 100);
                pub_i(h, kmax, 100);
                pub_sf(h, kht, "%d/%d Allies  ·  Avg Lv %d", sq->member_count, sq->max_slots ? sq->max_slots : 5, sq->avg_lv);
                pub_sf(h, kst, "Stam %u", ldr ? (unsigned)ldr->stam : 6u);
            } else {
                pub_i(h, ksh, 0);
                pub_portrait(st, h, ki, khi, 0, 0);
                pub_s(h, kn, "");
                pub_i(h, khp, 0);
                pub_i(h, kmax, 100);
                pub_s(h, kht, "");
                pub_s(h, kst, "");
            }
        }
    }

    if (st->show_tips) {
        pub_s(h, "bat.tip0", "Counters: Cavalry > Infantry  ·  Fliers > Cavalry  ·  Archers > Fliers  ·  Magic/Breakers > Armored");
        pub_s(h, "bat.tip1", "Valor: Royal Order (2x EXP+Gold), Hastened Call, Rescue, Heal  ·  Forts restore +2 Stam");
    } else {
        pub_s(h, "bat.tip0", "Guide tips hidden - enable in Settings.");
        pub_s(h, "bat.tip1", "");
    }
}

static void world_to_minimap(const UoState *st, float wx, float wy, float *out_x, float *out_y) {
    float px, py;
    if (st->has_map_xform && st->map_sx > 0.0f && st->map_sy > 0.0f &&
        st->map_w > 0 && st->map_h > 0) {
        /* Stage 1 (0x225694): world coords -> WorldMapMgr [0..map_w, 0..map_h] */
        float wx_m = (wx - st->map_ox) * 0.03125f * st->map_sx;
        float wy_m = (wy - st->map_oy) * 0.03125f * st->map_sy;
        /* Stage 2 (0x3f0f9c): WorldMapMgr -> Minimap_BG.ftx (1920x1080) with pad params 3788/3789 */
        px = wx_m * ((1920.0f + st->map_pad_x) / (float)st->map_w) - 0.5f * st->map_pad_x;
        py = wy_m * ((1080.0f + st->map_pad_y) / (float)st->map_h) - 0.5f * st->map_pad_y;
    } else {
        /* Fallback proportional mapping before WorldMapMgr finishes loading */
        px = (wx + 42000.0f) * (1920.0f / 72000.0f);
        py = (wy + 16000.0f) * (1080.0f / 40000.0f);
    }
    if (px < 0.0f) px = 0.0f;
    if (px > 1920.0f) px = 1920.0f;
    if (py < 0.0f) py = 0.0f;
    if (py > 1080.0f) py = 1080.0f;
    /* Flip Y for Eden Duo map widget (top edge = larger Y = 1080) */
    *out_x = px;
    *out_y = 1080.0f - py;
}

static void pub_bat_pin_group(const UoState *st, const EdenDsmodHostApi *h,
                              const char *prefix, const MapPin *arr, int cnt, int max_slots, int show,
                              float bx0, float by0, float bw, float bh) {
    int n = show ? cnt : 0;
    if (n > max_slots) n = max_slots;
    for (int i = 0; i < n; ++i) {
        float mx = 0.0f, my = 0.0f;
        world_to_minimap(st, arr[i].x, arr[i].y, &mx, &my);
        float nx = (mx - bx0) / bw * 1000.0f;
        float ny = (my - by0) / bh * 600.0f;
        char kx[32], ky[32], ks[32];
        snprintf(kx, sizeof(kx), "map.%s%d.x", prefix, i);
        snprintf(ky, sizeof(ky), "map.%s%d.y", prefix, i);
        snprintf(ks, sizeof(ks), "map.%s%d.show", prefix, i);
        pub_f(h, kx, (double)nx);
        pub_f(h, ky, (double)ny);
        pub_i(h, ks, 1);
    }
    for (int i = n; i < max_slots; ++i) {
        char ks[32];
        snprintf(ks, sizeof(ks), "map.%s%d.show", prefix, i);
        pub_i(h, ks, 0);
    }
}

static int ow_pin_same(const OwPin *a, const OwPin *b) {
    if (!a || !b || a->kind != b->kind) return 0;
    if (a->kind == OWPIN_FACILITY) return a->tid > 0 && a->tid == b->tid;
    if (a->kind == OWPIN_QUEST || a->kind == OWPIN_PINNED_QUEST) {
        if (a->qid > 0 && b->qid > 0) return a->qid == b->qid;
    }
    return (fabsf(a->wx - b->wx) < 80.0f && fabsf(a->wy - b->wy) < 80.0f);
}

static void publish_map_page(UoState *st, const EdenDsmodHostApi *h) {
    pub_i(h, "not_in_stage", st->in_stage ? 0 : 1);
    /* Real in-game icons decoded live from RomFS (Unicorn.CPK) */
    pub_s(h, "map.pin_ally",  "module:uo/icon/bat_ally");
    pub_s(h, "map.pin_enemy", "module:uo/icon/bat_enemy");
    pub_s(h, "map.pin_col",   "module:uo/icon/collect");
    pub_s(h, "map.pin_bhqa",  "module:uo/icon/bat_hq_ally");
    pub_s(h, "map.pin_bhqe",  "module:uo/icon/bat_hq_enemy");
    pub_s(h, "map.pin_bba",   "module:uo/icon/bat_base_ally");
    pub_s(h, "map.pin_bbe",   "module:uo/icon/bat_base_enemy");

    for (int f = 0; f < 6; ++f) {
        char kf[16];
        snprintf(kf, sizeof(kf), "map.f%d", f);
        pub_i(h, kf, st->map_filter == f ? 1 : 0);
    }

    /* Overworld player marker + live auto-follow view_rect in Minimap_BG.ftx (1920x1080) coords */
    float ow_px = 960.0f, ow_py = 540.0f;
    if (st->has_pos) {
        world_to_minimap(st, st->pos_x, st->pos_y, &ow_px, &ow_py);
    }
    pub_f(h, "map.px", (double)ow_px);
    pub_f(h, "map.py", (double)ow_py);
    pub_i(h, "map.zoom_gen", st->map_zoom_gen > 0 ? st->map_zoom_gen : 1);
    {
        static const float OW_ZOOM_HW[5] = {960.0f, 520.0f, 300.0f, 180.0f, 105.0f};
        int zl = st->map_zoom;
        if (zl < 0) zl = 0;
        if (zl > 4) zl = 4;
        float hw = OW_ZOOM_HW[zl];
        float hh = (zl == 0) ? 540.0f : (hw * 0.60f);
        float cx = ow_px, cy = ow_py;
        if (cx < hw) cx = hw;
        if (cx > 1920.0f - hw) cx = 1920.0f - hw;
        if (cy < hh) cy = hh;
        if (cy > 1080.0f - hh) cy = 1080.0f - hh;
        pub_f(h, "map.ow_x0", (double)(cx - hw));
        pub_f(h, "map.ow_y0", (double)(cy - hh));
        pub_f(h, "map.ow_x1", (double)(cx + hw));
        pub_f(h, "map.ow_y1", (double)(cy + hh));
    }

    /* Build unified clickable Overworld pin list (up to MAX_OW_PINS = 112) sorted by priority */
    int f = st->map_filter;
    uint8_t fbit = (uint8_t)(1u << (f >= 0 && f < 6 ? f : 0));
    OwPin cand[MAX_OW_POOL + 24];
    int ccnt = 0;
    int rpins = 0;

    if (!st->in_stage) {
        for (int i = 0; i < st->ow_pool_cnt && ccnt < MAX_OW_POOL; ++i) {
            if (st->ow_pool[i].filter_mask & fbit) {
                cand[ccnt++] = st->ow_pool[i];
            }
        }
        /* Include Ready Rapport conversations (for All & Rapport filters) */
        if (f == 0 || f == 5) {
            for (int i = 0; i < st->bond_count && rpins < 24 && ccnt < MAX_OW_POOL + 24; ++i) {
                const BondPair *bp = &st->bonds[i];
                if (bp->ready_conv == 0 || !bp->has_conv_pos) continue;
                OwPin *rp = &cand[ccnt++];
                memset(rp, 0, sizeof(*rp));
                rp->wx = bp->conv_x;
                rp->wy = bp->conv_y;
                rp->kind = OWPIN_RAPPORT;
                rp->priority = 2u;
                rp->filter_mask = 0x01u | 0x20u;
                snprintf(rp->icon, sizeof(rp->icon), "rapport");
                snprintf(rp->title, sizeof(rp->title), "%s & %s",
                         st->chars[bp->idx_a].name, st->chars[bp->idx_b].name);
                snprintf(rp->subtitle, sizeof(rp->subtitle), "Rapport Conv %u Ready · Tap Warp Nearby",
                         (unsigned)bp->ready_conv);
                rpins++;
            }
        }
    }

    /* Insertion sort by priority (ascending) so highest-value pins are always kept & drawn on top */
    for (int i = 1; i < ccnt; ++i) {
        OwPin key = cand[i];
        int j = i - 1;
        while (j >= 0 && cand[j].priority > key.priority) {
            cand[j + 1] = cand[j];
            j--;
        }
        cand[j + 1] = key;
    }

    int vis_n = ccnt < MAX_OW_PINS ? ccnt : MAX_OW_PINS;
    st->vis_pin_cnt = vis_n;
    /* Draw lower-priority pins first so high-priority pins (quests, deliveries, rapport) paint on top */
    for (int i = 0; i < vis_n; ++i) {
        st->vis_pins[i] = cand[vis_n - 1 - i];
    }

    int sel_slot = -1;
    for (int i = 0; i < vis_n; ++i) {
        const OwPin *p = &st->vis_pins[i];
        float mx = 0.0f, my = 0.0f;
        world_to_minimap(st, p->wx, p->wy, &mx, &my);
        int is_sel = (st->sel_pin_active && ow_pin_same(p, &st->sel_pin));
        if (is_sel) {
            sel_slot = i;
            st->sel_pin = *p; /* keep live status fresh */
        }
        char kx[28], ky[28], ks[28], ki[28], kd[28], kf[28];
        snprintf(kx, sizeof(kx), "map.p%d.x", i);
        snprintf(ky, sizeof(ky), "map.p%d.y", i);
        snprintf(ks, sizeof(ks), "map.p%d.show", i);
        snprintf(ki, sizeof(ki), "map.p%d.ic", i);
        snprintf(kd, sizeof(kd), "map.p%d.dim", i);
        snprintf(kf, sizeof(kf), "map.p%d.fr", i);
        pub_f(h, kx, (double)mx);
        pub_f(h, ky, (double)my);
        pub_i(h, ks, 1);
        pub_sf(h, ki, "module:uo/icon/%s", p->icon);
        pub_i(h, kd, p->dim ? 1 : 0);
        pub_i(h, kf, is_sel ? (int64_t)0xFFFFD85Au : 0);
    }
    for (int i = vis_n; i < MAX_OW_PINS; ++i) {
        char ks[28];
        snprintf(ks, sizeof(ks), "map.p%d.show", i);
        pub_i(h, ks, 0);
    }
    (void)sel_slot;

    /* Selected Pin Detail Card (bottom overlay on Overworld Map) */
    if (!st->in_stage && st->sel_pin_active) {
        const OwPin *sp = &st->sel_pin;
        int ft_tid = 0;
        int direct_ft = 0;
        if (sp->kind == OWPIN_FACILITY && sp->can_ft && sp->tid > 0) {
            ft_tid = sp->tid;
            direct_ft = 1;
        } else if (sp->kind != OWPIN_FACILITY || !is_ft_fac_type(sp->fac_type)) {
            ft_tid = find_nearest_ft_tid(st, sp->wx, sp->wy, 0);
        }
        pub_i(h, "map.sel_show", 1);
        pub_sf(h, "map.sel_ic", "module:uo/icon/%s", sp->icon[0] ? sp->icon : "town");
        pub_s(h, "map.sel_title", sp->title);
        if (ft_tid > 0 && !direct_ft) {
            char near_nm[48];
            uo_town_name(st, ft_tid, near_nm, sizeof(near_nm));
            pub_sf(h, "map.sel_sub", "%s · Nearest FT: %s", sp->subtitle, near_nm);
        } else if (st->has_pos) {
            float dx = sp->wx - st->pos_x, dy = sp->wy - st->pos_y;
            int dm = (int)(hypotf(dx, dy) / 10.0f);
            pub_sf(h, "map.sel_sub", "%s (%s %dm)", sp->subtitle, compass_dir(dx, dy), dm);
        } else {
            pub_s(h, "map.sel_sub", sp->subtitle);
        }
        pub_i(h, "map.sel_can_ft", ft_tid > 0 ? 1 : 0);
        pub_s(h, "map.sel_ft_lbl", direct_ft ? "Fast Travel" : "Warp Near");
        int can_pin = ((sp->kind == OWPIN_QUEST || sp->kind == OWPIN_PINNED_QUEST) &&
                       sp->qid > 0 && sp->qid < MAX_QUESTS && st->quest_status[sp->qid] == 2u);
        pub_i(h, "map.sel_can_pin", can_pin ? 1 : 0);
        pub_s(h, "map.sel_pin_lbl", (can_pin && sp->qid == st->pinned_quest_id) ? "Unpin" : "Pin Quest");
    } else {
        pub_i(h, "map.sel_show", 0);
        pub_i(h, "map.sel_can_ft", 0);
        pub_i(h, "map.sel_can_pin", 0);
    }

    /* Live Stage Battle Map: HD dynamically cropped 5:3 battle terrain [0..1000, 0..600] */
    float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
    int any_pt = 0;

    if (st->in_stage) {
        const MapPin *groups[6] = {st->bat_hq_a, st->bat_hq_e, st->bat_base_a, st->bat_base_e, st->bat_struct, st->bat_col};
        const int gcnts[6] = {st->bat_hq_a_cnt, st->bat_hq_e_cnt, st->bat_base_a_cnt, st->bat_base_e_cnt, st->bat_struct_cnt, st->bat_col_cnt};
        for (int g = 0; g < 6; ++g) {
            for (int i = 0; i < gcnts[g]; ++i) {
                float mx = 0.0f, my = 0.0f;
                world_to_minimap(st, groups[g][i].x, groups[g][i].y, &mx, &my);
                if (mx < minx) minx = mx;
                if (mx > maxx) maxx = mx;
                if (my < miny) miny = my;
                if (my > maxy) maxy = my;
                any_pt = 1;
            }
        }
        for (int i = 0; i < st->stage_unit_count && i < MAX_STAGE_UNITS; ++i) {
            if (!st->stage_units[i].has_pos) continue;
            float mx = 0.0f, my = 0.0f;
            world_to_minimap(st, st->stage_units[i].x, st->stage_units[i].y, &mx, &my);
            if (mx < minx) minx = mx;
            if (mx > maxx) maxx = mx;
            if (my < miny) miny = my;
            if (my > maxy) maxy = my;
            any_pt = 1;
        }
        for (int i = 0; i < st->stage_enemy_count && i < MAX_STAGE_ENEMIES; ++i) {
            float mx = 0.0f, my = 0.0f;
            world_to_minimap(st, st->stage_enemies[i].x, st->stage_enemies[i].y, &mx, &my);
            if (mx < minx) minx = mx;
            if (mx > maxx) maxx = mx;
            if (my < miny) miny = my;
            if (my > maxy) maxy = my;
            any_pt = 1;
        }
    }

    /* Compute 5:3 aspect-matched, 8px-quantized battle crop rect in Minimap_BG coords */
    float bx0 = 860.0f, by0 = 480.0f, bx1 = 1060.0f, by1 = 600.0f;
    if (any_pt) {
        float cx = 0.5f * (minx + maxx), cy = 0.5f * (miny + maxy);
        float hw = 0.5f * (maxx - minx) * 1.24f;
        float hh = 0.5f * (maxy - miny) * 1.24f;
        if (hw < 42.0f) hw = 42.0f;
        if (hh < 25.2f) hh = 25.2f;
        /* Match exact 1000:600 (5:3) aspect ratio so zero distortion occurs */
        if (hw / hh < (1000.0f / 600.0f)) hw = hh * (1000.0f / 600.0f);
        else hh = hw * (600.0f / 1000.0f);
        if (hw > 960.0f) { hw = 960.0f; hh = 540.0f; }
        if (hh > 540.0f) { hh = 540.0f; hw = 900.0f; }
        if (cx - hw < 0.0f) cx = hw;
        if (cx + hw > 1920.0f) cx = 1920.0f - hw;
        if (cy - hh < 0.0f) cy = hh;
        if (cy + hh > 1080.0f) cy = 1080.0f - hh;
        /* Quantize bounds to 8px steps so the HD battle crop image key stays cache-stable */
        int qx0 = ((int)floorf((cx - hw) / 8.0f)) * 8;
        int qy0 = ((int)floorf((cy - hh) / 8.0f)) * 8;
        int qx1 = ((int)ceilf((cx + hw) / 8.0f)) * 8;
        int qy1 = ((int)ceilf((cy + hh) / 8.0f)) * 8;
        if (qx0 < 0) qx0 = 0;
        if (qy0 < 0) qy0 = 0;
        if (qx1 > 1920) qx1 = 1920;
        if (qy1 > 1080) qy1 = 1080;
        if (qx1 <= qx0 + 16) qx1 = qx0 + 80;
        if (qy1 <= qy0 + 16) qy1 = qy0 + 48;
        bx0 = (float)qx0; by0 = (float)qy0; bx1 = (float)qx1; by1 = (float)qy1;
    } else if (st->has_pos) {
        float mx = 960.0f, my = 540.0f;
        world_to_minimap(st, st->pos_x, st->pos_y, &mx, &my);
        int qx0 = ((int)floorf((mx - 100.0f) / 8.0f)) * 8;
        int qy0 = ((int)floorf((my - 60.0f) / 8.0f)) * 8;
        if (qx0 < 0) qx0 = 0;
        if (qy0 < 0) qy0 = 0;
        if (qx0 > 1720) qx0 = 1720;
        if (qy0 > 960) qy0 = 960;
        bx0 = (float)qx0; by0 = (float)qy0; bx1 = bx0 + 200.0f; by1 = by0 + 120.0f;
    }
    float bw = bx1 - bx0;
    float bh = by1 - by0;
    pub_sf(h, "map.bat_img", "module:uo/bat_bg/%d_%d_%d_%d",
           (int)bx0, (int)by0, (int)bx1, (int)by1);

    pub_bat_pin_group(st, h, "bhqa", st->bat_hq_a,   st->bat_hq_a_cnt,   MAX_BAT_HQ,   st->in_stage, bx0, by0, bw, bh);
    pub_bat_pin_group(st, h, "bhqe", st->bat_hq_e,   st->bat_hq_e_cnt,   MAX_BAT_HQ,   st->in_stage, bx0, by0, bw, bh);
    pub_bat_pin_group(st, h, "bba",  st->bat_base_a, st->bat_base_a_cnt, MAX_BAT_BASE, st->in_stage, bx0, by0, bw, bh);
    pub_bat_pin_group(st, h, "bbe",  st->bat_base_e, st->bat_base_e_cnt, MAX_BAT_BASE, st->in_stage, bx0, by0, bw, bh);
    pub_bat_pin_group(st, h, "bcol", st->bat_col,    st->bat_col_cnt,    MAX_BAT_COL,  st->in_stage, bx0, by0, bw, bh);

    /* Battle structures with distinct real icons (Watchtower, Catapult, Camp, Barricade) */
    int bst_n = st->in_stage ? st->bat_struct_cnt : 0;
    if (bst_n > MAX_BAT_STRUCT) bst_n = MAX_BAT_STRUCT;
    for (int i = 0; i < bst_n; ++i) {
        float mx = 0.0f, my = 0.0f;
        world_to_minimap(st, st->bat_struct[i].x, st->bat_struct[i].y, &mx, &my);
        char kx[28], ky[28], ks[28], ki[28];
        snprintf(kx, sizeof(kx), "map.bst%d.x", i);
        snprintf(ky, sizeof(ky), "map.bst%d.y", i);
        snprintf(ks, sizeof(ks), "map.bst%d.show", i);
        snprintf(ki, sizeof(ki), "map.bst%d.ic", i);
        pub_f(h, kx, (double)((mx - bx0) / bw * 1000.0f));
        pub_f(h, ky, (double)((my - by0) / bh * 600.0f));
        pub_i(h, ks, 1);
        const char *bic = "bat_watchtower";
        if (st->bat_struct[i].subkind == 1u) bic = "bat_catapult";
        else if (st->bat_struct[i].subkind == 2u) bic = "bat_camp";
        else if (st->bat_struct[i].subkind == 3u) bic = "checkpoint";
        pub_sf(h, ki, "module:uo/icon/%s", bic);
    }
    for (int i = bst_n; i < MAX_BAT_STRUCT; ++i) {
        char ks[28];
        snprintf(ks, sizeof(ks), "map.bst%d.show", i);
        pub_i(h, ks, 0);
    }

    int au_shown = 0;
    for (int i = 0; i < st->stage_unit_count && au_shown < MAX_STAGE_UNITS; ++i) {
        const StageUnit *u = &st->stage_units[i];
        if (!u->has_pos) continue;
        float mx = 0.0f, my = 0.0f;
        world_to_minimap(st, u->x, u->y, &mx, &my);
        char kx[28], ky[28], ks[28], kh[28], km[28];
        snprintf(kx, sizeof(kx), "map.au%d.x", au_shown);
        snprintf(ky, sizeof(ky), "map.au%d.y", au_shown);
        snprintf(ks, sizeof(ks), "map.au%d.show", au_shown);
        snprintf(kh, sizeof(kh), "map.au%d.hp", au_shown);
        snprintf(km, sizeof(km), "map.au%d.hp_max", au_shown);
        pub_f(h, kx, (double)((mx - bx0) / bw * 1000.0f));
        pub_f(h, ky, (double)((my - by0) / bh * 600.0f));
        pub_i(h, ks, 1);
        pub_i(h, kh, (int64_t)u->hp);
        pub_i(h, km, (int64_t)(u->max_hp ? u->max_hp : 100u));
        au_shown++;
    }
    for (int i = au_shown; i < MAX_STAGE_UNITS; ++i) {
        char ks[28];
        snprintf(ks, sizeof(ks), "map.au%d.show", i);
        pub_i(h, ks, 0);
    }

    int eu_shown = 0;
    for (int i = 0; i < st->stage_enemy_count && eu_shown < MAX_STAGE_ENEMIES; ++i) {
        const StageEnemy *e = &st->stage_enemies[i];
        float mx = 0.0f, my = 0.0f;
        world_to_minimap(st, e->x, e->y, &mx, &my);
        char kx[28], ky[28], ks[28], kh[28], km[28], ki[28];
        snprintf(kx, sizeof(kx), "map.eu%d.x", eu_shown);
        snprintf(ky, sizeof(ky), "map.eu%d.y", eu_shown);
        snprintf(ks, sizeof(ks), "map.eu%d.show", eu_shown);
        snprintf(kh, sizeof(kh), "map.eu%d.hp", eu_shown);
        snprintf(km, sizeof(km), "map.eu%d.hp_max", eu_shown);
        snprintf(ki, sizeof(ki), "map.eu%d.ic", eu_shown);
        pub_f(h, kx, (double)((mx - bx0) / bw * 1000.0f));
        pub_f(h, ky, (double)((my - by0) / bh * 600.0f));
        pub_i(h, ks, 1);
        pub_i(h, kh, (int64_t)e->hp);
        pub_i(h, km, (int64_t)(e->max_hp ? e->max_hp : 100u));
        pub_s(h, ki, e->is_boss ? "module:uo/icon/bat_boss" : "module:uo/icon/bat_enemy");
        eu_shown++;
    }
    for (int i = eu_shown; i < MAX_STAGE_ENEMIES; ++i) {
        char ks[28];
        snprintf(ks, sizeof(ks), "map.eu%d.show", i);
        pub_i(h, ks, 0);
    }

    if (st->in_stage) {
        int bases = st->bat_hq_a_cnt + st->bat_hq_e_cnt + st->bat_base_a_cnt + st->bat_base_e_cnt;
        pub_sf(h, "map.title", "Live Stage Battle  ·  %d Ally vs %d Enemy  ·  %d Bases  ·  %d Loot",
               au_shown, eu_shown, bases, st->bat_col_cnt);
        pub_sf(h, "map.sub", "Medal/Target = HQ · Shield/Fort = Base · Bow/Catapult = Siege (%d) · Chest = Loot (%d)",
               st->bat_struct_cnt, st->bat_col_cnt);
    } else {
        static const char *const FNAME[6] = {"All", "Deliveries", "Towns & Forts", "Quests", "Tasks & Loot", "Rapport"};
        static const char *const ZNAME[5] = {"Full", "Wide", "Med", "Close", "Near"};
        int zl = st->map_zoom;
        if (zl < 0) zl = 0;
        if (zl > 4) zl = 4;
        pub_sf(h, "map.title", "%s  ·  %s  ·  Zoom: %s  ·  %d Quests",
               uo_region_name(st, st->current_region), FNAME[st->map_filter % 6],
               ZNAME[zl], st->ow_cnt_quest);
        if (st->ft_toast_ticks > 0 && st->ft_toast[0]) {
            pub_s(h, "map.sub", st->ft_toast);
        } else if (st->map_filter == 1) {
            pub_sf(h, "map.sub", "Tap any amber-badged Town/Harbor/City (%d) to inspect & Fast Travel", st->ow_cnt_del);
        } else if (st->map_filter == 2) {
            pub_sf(h, "map.sub", "Tap any Town/Harbor/City/Fort (%d) to inspect or Fast Travel",
                   st->ow_cnt_del + st->ow_cnt_town + st->ow_cnt_fort);
        } else if (st->map_filter == 3) {
            pub_sf(h, "map.sub", "Tap any Quest (%d) to Pin in-game or Warp to nearest town", st->ow_cnt_quest);
        } else if (st->map_filter == 4) {
            pub_sf(h, "map.sub", "Quarries · Shrines · Cemeteries · Ruins · Bridges (%d) · Chests (%d)",
                   st->ow_cnt_task, st->ow_cnt_col);
        } else if (st->map_filter == 5) {
            pub_sf(h, "map.sub", "Tap any Heart (%d Ready Rapport) to Warp to nearest unlocked town", rpins);
        } else {
            pub_sf(h, "map.sub", "Tap any icon to inspect & Fast Travel · %d Deliveries · %d Landmarks · %d Rapport",
                   st->ow_cnt_del, st->ow_cnt_task, rpins);
        }
    }
}

static void publish_gear_workbench(UoState *st, const EdenDsmodHostApi *h, int show) {
    if (st->edit_char_idx < 0 || st->edit_char_idx >= st->char_count) st->edit_char_idx = 0;
    if (st->gear_sel_slot < 0 || st->gear_sel_slot >= 4) st->gear_sel_slot = 0;
    if (!show || st->char_count == 0) {
        pub_portrait(st, h, "gear.img", "gear.has_img", 0, 0);
        for (int s = 0; s < 4; ++s) {
            char ks[24];
            snprintf(ks, sizeof(ks), "gear.s%d.sel", s);
            pub_i(h, ks, 0);
        }
        pub_i(h, "gear.can_unequip", 0);
        pub_i(h, "gear.can_edit", 0);
        return;
    }

    const LiveChar *c = &st->chars[st->edit_char_idx];
    const ClassMeta *cm = (c->cls < 80u) ? &st->classes[c->cls] : 0;
    int can_edit = (!st->in_stage && st->in_game) ? 1 : 0;
    pub_i(h, "gear.can_edit", can_edit);
    pub_portrait(st, h, "gear.img", "gear.has_img", c->name_id, 1);

    char cfb[36];
    pub_sf(h, "gear.hero", "%s  ·  %s  ·  Lv %u  ·  %uAP / %uPP",
           c->name, uo_cls_name(st, c->cls, cfb, sizeof(cfb)), (unsigned)c->lv, (unsigned)c->ap, (unsigned)c->pp);
    if (st->edit_toast_ticks > 0 && st->edit_toast[0]) {
        pub_s(h, "gear.sub", st->edit_toast);
    } else {
        pub_sf(h, "gear.sub", "Role: %s  ·  %s  ·  Tap a slot below to equip/unequip",
               uo_class_role(c->cls, c->f50, c->f51),
               (c->squad_idx < MAX_SQUADS) ? "In Active Squad" : "On Bench");
    }

    /* 4 Equipment Slots */
    for (int s = 0; s < 4; ++s) {
        char kt[24], kn[24], ks[24], ksel[24];
        snprintf(kt, sizeof(kt), "gear.s%d.lbl", s);
        snprintf(kn, sizeof(kn), "gear.s%d.name", s);
        snprintf(ks, sizeof(ks), "gear.s%d.stat", s);
        snprintf(ksel, sizeof(ksel), "gear.s%d.sel", s);
        pub_i(h, ksel, (s == st->gear_sel_slot) ? 1 : 0);

        uint8_t want_cat = uo_class_slot_cat(cm, s);
        if (want_cat == 0u) {
            pub_sf(h, kt, "Slot %d · Locked", s + 1);
            pub_s(h, kn, "Promote to Unlock");
            pub_s(h, ks, "Requires Promotion");
            continue;
        }
        pub_sf(h, kt, "Slot %d · %s", s + 1, uo_cat_label(want_cat));
        int bi = find_bag_by_uid(st, c->equip_uid[s]);
        if (bi >= 0) {
            char ifb[36], sbuf[64];
            uo_format_item_stats(st, st->bag[bi].iid, sbuf, sizeof(sbuf));
            pub_s(h, kn, uo_item_name(st, st->bag[bi].iid, ifb, sizeof(ifb)));
            pub_s(h, ks, sbuf);
        } else {
            pub_s(h, kn, "(Empty)");
            pub_s(h, ks, "Tap an item below to equip");
        }
    }

    /* Compatible Unequipped Bag Items for selected slot, sorted by role score */
    uint8_t sel_cat = uo_class_slot_cat(cm, st->gear_sel_slot);
    pub_i(h, "gear.can_unequip", (can_edit && sel_cat != 0u && c->equip_uid[st->gear_sel_slot] != 0u) ? 1 : 0);

    int cand[MAX_BAG_ITEMS], cn = 0;
    if (sel_cat != 0u) {
        for (int bi = 0; bi < st->bag_count; ++bi) {
            const LiveBagItem *b = &st->bag[bi];
            if (b->count > 0u || b->owner_cid != -1 || b->uid == 0u) continue;
            if (st->items[b->iid].cat != sel_cat) continue;
            cand[cn++] = bi;
        }
        /* Sort descending by score for this hero so best upgrades appear on page 1 */
        for (int i = 1; i < cn; ++i) {
            int key = cand[i];
            float ksc = score_item_for_hero(st, c, st->bag[key].iid);
            int j = i - 1;
            while (j >= 0 && score_item_for_hero(st, c, st->bag[cand[j]].iid) < ksc) {
                cand[j + 1] = cand[j];
                j--;
            }
            cand[j + 1] = key;
        }
    }

    int pages = (cn + GEAR_BAG_ROWS - 1) / GEAR_BAG_ROWS;
    if (pages < 1) pages = 1;
    if (st->gear_bag_page >= pages) st->gear_bag_page = pages - 1;
    if (st->gear_bag_page < 0) st->gear_bag_page = 0;
    if (sel_cat == 0u) {
        pub_s(h, "gear.bag_hdr", "Slot 4 unlocks upon class promotion");
    } else {
        pub_sf(h, "gear.bag_hdr", "Compatible %s in Bag (%d) · Sorted Best First · Page %d/%d",
               uo_cat_plural(sel_cat), cn, st->gear_bag_page + 1, pages);
    }

    for (int r = 0; r < GEAR_BAG_ROWS; ++r) {
        st->gear_row_bag[r] = -1;
        char kl[24], kr[24];
        snprintf(kl, sizeof(kl), "gear.b%d.l", r);
        snprintf(kr, sizeof(kr), "gear.b%d.r", r);
        int idx = st->gear_bag_page * GEAR_BAG_ROWS + r;
        if (idx < cn) {
            int bi = cand[idx];
            st->gear_row_bag[r] = bi;
            char ifb[36], sbuf[64];
            uo_format_item_stats(st, st->bag[bi].iid, sbuf, sizeof(sbuf));
            pub_s(h, kl, uo_item_name(st, st->bag[bi].iid, ifb, sizeof(ifb)));
            pub_s(h, kr, sbuf);
        } else {
            pub_s(h, kl, (r == 0 && cn == 0) ? (sel_cat ? "No unequipped compatible gear in bag" : "") : "");
            pub_s(h, kr, "");
        }
    }
}

static void publish_tactics_workbench(UoState *st, const EdenDsmodHostApi *h, int show) {
    if (st->edit_char_idx < 0 || st->edit_char_idx >= st->char_count) st->edit_char_idx = 0;
    if (st->tac_sel_row < 0 || st->tac_sel_row >= 8) st->tac_sel_row = 0;
    if (st->tac_page < 0 || st->tac_page > 1) st->tac_page = 0;
    if (!show || st->char_count == 0) {
        pub_portrait(st, h, "tac.img", "tac.has_img", 0, 0);
        for (int r = 0; r < TAC_PAGE_ROWS; ++r) {
            char ks[24];
            snprintf(ks, sizeof(ks), "tac.r%d.sel", r);
            pub_i(h, ks, 0);
        }
        pub_i(h, "tac.can_edit", 0);
        return;
    }

    const LiveChar *c = &st->chars[st->edit_char_idx];
    int can_edit = (!st->in_stage && st->in_game) ? 1 : 0;
    pub_i(h, "tac.can_edit", can_edit);
    pub_portrait(st, h, "tac.img", "tac.has_img", c->name_id, 1);

    char cfb[36];
    pub_sf(h, "tac.hero", "%s  ·  %s  ·  Lv %u  ·  %uAP / %uPP",
           c->name, uo_cls_name(st, c->cls, cfb, sizeof(cfb)), (unsigned)c->lv, (unsigned)c->ap, (unsigned)c->pp);
    if (st->edit_toast_ticks > 0 && st->edit_toast[0]) {
        pub_s(h, "tac.sub", st->edit_toast);
    } else {
        pub_sf(h, "tac.sub", "%s  ·  Viewing Slots %d-%d  ·  Tap row to edit",
               hero_has_custom_tactics(c) ? "Custom Tactics Active" : "Default AI (Edit or Optimize to Customize)",
               st->tac_page * 4 + 1, st->tac_page * 4 + 4);
    }

    /* Learned Skills Summary Strip (Active + Passive + Equip skills) */
    uint32_t sslots[12];
    uint16_t ssids[12];
    int sn = collect_hero_skills(st, c, sslots, ssids, 12);
    char sline[180];
    size_t sp = (size_t)snprintf(sline, sizeof(sline), "Skills: ");
    for (int i = 0; i < sn && sp + 20 < sizeof(sline); ++i) {
        char sfb[32];
        const SkillDef *sd = (ssids[i] < MAX_SKILL_DEFS) ? &st->skills[ssids[i]] : 0;
        const char *tag = (sd && sd->ap > 0) ? "A" : "P";
        int cost = (sd && sd->ap > 0) ? (int)sd->ap : (sd ? (int)sd->pp : 1);
        sp += (size_t)snprintf(sline + sp, sizeof(sline) - sp, "%s[%d%s] %s",
                               i ? " · " : "", cost, tag, uo_skill_name(st, ssids[i], sfb, sizeof(sfb)));
    }
    if (sn == 0) snprintf(sline, sizeof(sline), "Skills: None loaded yet");
    pub_s(h, "tac.skills", sline);
    pub_s(h, "tac.pg_lbl", st->tac_page == 0 ? "Rows 5-8 >" : "< Rows 1-4");

    /* Preview rows: if hero still uses default AI (all rows empty), display unlocked skills as preview */
    int has_custom = hero_has_custom_tactics(c);
    for (int r = 0; r < TAC_PAGE_ROWS; ++r) {
        int slot_r = st->tac_page * 4 + r;
        char kl[24], kc[24], kst[24], ksel[24];
        snprintf(kl, sizeof(kl), "tac.r%d.l", r);
        snprintf(kc, sizeof(kc), "tac.r%d.c", r);
        snprintf(kst, sizeof(kst), "tac.r%d.st", r);
        snprintf(ksel, sizeof(ksel), "tac.r%d.sel", r);
        pub_i(h, ksel, (slot_r == st->tac_sel_row) ? 1 : 0);

        TacticRow tr;
        if (has_custom) {
            tr = c->tactics[slot_r];
        } else {
            clear_tactic_row(&tr);
            if (slot_r < sn) tr.skill_slot = sslots[slot_r];
        }

        if (tr.skill_slot == 0u) {
            pub_sf(h, kl, "#%d  (Empty Slot)", slot_r + 1);
            pub_s(h, kc, "Tap Skill to assign");
            pub_s(h, kst, "---");
        } else {
            uint16_t sid = resolve_tactic_skill_id(st, c, tr.skill_slot);
            char sfb[32], f1[36], f2[36];
            const SkillDef *sd = (sid < MAX_SKILL_DEFS) ? &st->skills[sid] : 0;
            const char *ap_tag = (sd && sd->ap > 0) ? "AP" : "PP";
            int cost = (sd && sd->ap > 0) ? (int)sd->ap : (sd ? (int)sd->pp : 1);
            pub_sf(h, kl, "#%d  [%d%s] %s", slot_r + 1, cost, ap_tag, uo_skill_name(st, sid, sfb, sizeof(sfb)));
            if (tr.cond1 > 0 && tr.cond2 > 0) {
                pub_sf(h, kc, "1: %s  ·  2: %s",
                       uo_factor_name(st, tr.cond1, f1, sizeof(f1)),
                       uo_factor_name(st, tr.cond2, f2, sizeof(f2)));
            } else if (tr.cond1 > 0) {
                pub_sf(h, kc, "1: %s", uo_factor_name(st, tr.cond1, f1, sizeof(f1)));
            } else if (tr.cond2 > 0) {
                pub_sf(h, kc, "2: %s", uo_factor_name(st, tr.cond2, f2, sizeof(f2)));
            } else {
                pub_s(h, kc, "Always (No Condition)");
            }
            pub_s(h, kst, (tr.flags_0c & 1u) ? "OFF" : (has_custom ? "ON" : "DEF"));
        }
    }
}

static void publish_inventory_workbench(UoState *st, const EdenDsmodHostApi *h, int show) {
    if (st->inv_cat < 0 || st->inv_cat > 3) st->inv_cat = 0;
    if (st->inv_sel_row < 0 || st->inv_sel_row >= INV_ROWS) st->inv_sel_row = 0;
    for (int f = 0; f < 4; ++f) {
        char kf[16];
        snprintf(kf, sizeof(kf), "inv.c%d", f);
        pub_i(h, kf, (show && st->inv_cat == f) ? 1 : 0);
    }
    if (!show) {
        pub_i(h, "inv.can_equip", 0);
        return;
    }

    int list[MAX_BAG_ITEMS], n = 0;
    for (int bi = 0; bi < st->bag_count; ++bi) {
        const LiveBagItem *b = &st->bag[bi];
        uint8_t cat = st->items[b->iid].cat;
        if (st->inv_cat == 0 && !(b->count == 0u && cat >= 18u && cat <= 22u)) continue;
        if (st->inv_cat == 1 && !(b->count == 0u && (cat == 23u || cat == 24u))) continue;
        if (st->inv_cat == 2 && !(b->count == 0u && cat == 25u)) continue;
        if (st->inv_cat == 3 && !(b->count > 0u)) continue;
        list[n++] = bi;
    }

    /* Sort unequipped gear first, then by iid descending (higher tier first) */
    for (int i = 1; i < n; ++i) {
        int key = list[i];
        const LiveBagItem *kb = &st->bag[key];
        int k_free = (kb->count == 0u && kb->owner_cid == -1) ? 1 : 0;
        int j = i - 1;
        while (j >= 0) {
            const LiveBagItem *jb = &st->bag[list[j]];
            int j_free = (jb->count == 0u && jb->owner_cid == -1) ? 1 : 0;
            if (j_free > k_free || (j_free == k_free && jb->iid >= kb->iid)) break;
            list[j + 1] = list[j];
            j--;
        }
        list[j + 1] = key;
    }

    int pages = (n + INV_ROWS - 1) / INV_ROWS;
    if (pages < 1) pages = 1;
    if (st->inv_page >= pages) st->inv_page = pages - 1;
    if (st->inv_page < 0) st->inv_page = 0;

    if (st->edit_toast_ticks > 0 && st->edit_toast[0]) {
        pub_s(h, "inv.summary", st->edit_toast);
    } else {
        pub_sf(h, "inv.summary", "Bag: %d Gear  ·  %d Stacks  ·  Category: %d items",
               st->equip_count, st->item_types, n);
    }
    pub_sf(h, "inv.page_txt", "Page %d/%d", st->inv_page + 1, pages);

    for (int r = 0; r < INV_ROWS; ++r) {
        st->inv_row_bag[r] = -1;
        char kl[24], kr[24], ksel[24];
        snprintf(kl, sizeof(kl), "inv.r%d.l", r);
        snprintf(kr, sizeof(kr), "inv.r%d.r", r);
        snprintf(ksel, sizeof(ksel), "inv.r%d.sel", r);
        pub_i(h, ksel, (r == st->inv_sel_row) ? 1 : 0);
        int idx = st->inv_page * INV_ROWS + r;
        if (idx < n) {
            int bi = list[idx];
            st->inv_row_bag[r] = bi;
            const LiveBagItem *b = &st->bag[bi];
            char ifb[36], sbuf[64];
            const char *nm = uo_item_name(st, b->iid, ifb, sizeof(ifb));
            if (b->count > 0u) {
                pub_sf(h, kl, "%s%s", (r == st->inv_sel_row) ? "> " : "  ", nm);
                pub_sf(h, kr, "x%u", (unsigned)b->count);
            } else {
                uo_format_item_stats(st, b->iid, sbuf, sizeof(sbuf));
                int oci = (b->owner_cid >= 0) ? find_char_by_cid(st, (uint32_t)b->owner_cid) : -1;
                pub_sf(h, kl, "%s%s  (%s)", (r == st->inv_sel_row) ? "> " : "  ", nm,
                       (oci >= 0) ? st->chars[oci].name : "In Bag");
                pub_s(h, kr, sbuf);
            }
        } else {
            pub_s(h, kl, (r == 0 && n == 0) ? "No items in this category" : "");
            pub_s(h, kr, "");
        }
    }

    /* Footer: Quick-Equip selected unequipped item onto active hero if compatible */
    int sel_bi = st->inv_row_bag[st->inv_sel_row];
    int can_eq = 0;
    if (sel_bi >= 0 && st->char_count > 0 && !st->in_stage) {
        if (st->edit_char_idx < 0 || st->edit_char_idx >= st->char_count) st->edit_char_idx = 0;
        const LiveChar *hc = &st->chars[st->edit_char_idx];
        const LiveBagItem *sb = &st->bag[sel_bi];
        if (sb->count == 0u && sb->owner_cid == -1 && hc->cls < 80u) {
            uint8_t icat = st->items[sb->iid].cat;
            for (int s = 0; s < 4; ++s) {
                if (uo_class_slot_cat(&st->classes[hc->cls], s) == icat) { can_eq = 1; break; }
            }
        }
        char ifb[36], sbuf[64];
        uo_format_item_stats(st, sb->iid, sbuf, sizeof(sbuf));
        pub_sf(h, "inv.detail", "%s  ·  %s", uo_item_name(st, sb->iid, ifb, sizeof(ifb)), sbuf);
        pub_sf(h, "inv.eq_lbl", "Equip %s", hc->name);
    } else {
        pub_s(h, "inv.detail", "Select any unequipped gear to equip, or tap Opt All Squads");
        pub_s(h, "inv.eq_lbl", "Equip");
    }
    pub_i(h, "inv.can_equip", can_eq);
}

static void publish_allies_page(UoState *st, const EdenDsmodHostApi *h) {
    if (st->ally_mode < 0 || st->ally_mode > 3) st->ally_mode = 0;
    if (st->edit_char_idx < 0 || st->edit_char_idx >= st->char_count) st->edit_char_idx = 0;
    for (int m = 0; m < 4; ++m) {
        char km[16];
        snprintf(km, sizeof(km), "ally.m%d", m);
        pub_i(h, km, st->ally_mode == m ? 1 : 0);
    }

    publish_gear_workbench(st, h, st->ally_mode == 1);
    publish_tactics_workbench(st, h, st->ally_mode == 2);
    publish_inventory_workbench(st, h, st->ally_mode == 3);

    int show_roster = (st->ally_mode == 0);
    pub_i(h, "ally.filter", st->ally_filter);
    for (int f = 0; f < 4; ++f) {
        char kf[16];
        snprintf(kf, sizeof(kf), "ally.f%d", f);
        pub_i(h, kf, (show_roster && st->ally_filter == f) ? 1 : 0);
    }
    pub_sf(h, "ally.summary", "Recruited: %d Total  ·  %d/%d Unique  ·  Promotable: %d",
           st->char_count, st->unique_recruited_count, UO_HERO_COUNT, st->promotable_count);

    if (!show_roster) {
        for (int r = 0; r < ALLY_ROWS; ++r) {
            char ki[32], kh[32];
            snprintf(ki, sizeof(ki), "ally.r%d.img", r);
            snprintf(kh, sizeof(kh), "ally.r%d.has_img", r);
            pub_portrait(st, h, ki, kh, 0, 0);
        }
        pub_portrait(st, h, "ally.detail_img", "ally.detail_has_img", 0, 0);
        return;
    }

    if (st->ally_filter == 3) {
        int list[UO_HERO_COUNT], n = 0;
        for (int i = 0; i < UO_HERO_COUNT; ++i) {
            if (!st->hero_recruited[i]) list[n++] = i;
        }
        int pages = (n + ALLY_ROWS - 1) / ALLY_ROWS;
        if (pages < 1) pages = 1;
        if (st->ally_page >= pages) st->ally_page = pages - 1;
        if (st->ally_page < 0) st->ally_page = 0;
        pub_sf(h, "ally.page_txt", "Page %d/%d  ·  %d Left", st->ally_page + 1, pages, n);

        if (st->hide_spoilers) {
            for (int r = 0; r < ALLY_ROWS; ++r) {
                char kl[32], kr[32], ki[32], kh[32];
                snprintf(kl, sizeof(kl), "ally.r%d.l", r);
                snprintf(kr, sizeof(kr), "ally.r%d.r", r);
                snprintf(ki, sizeof(ki), "ally.r%d.img", r);
                snprintf(kh, sizeof(kh), "ally.r%d.has_img", r);
                pub_portrait(st, h, ki, kh, 0, 0);
                int idx = st->ally_page * ALLY_ROWS + r;
                if (idx < n) {
                    const UoHeroInfo *hi = &UO_HEROES[list[idx]];
                    const char *reg = st->region_visited[hi->region] ? uo_region_name(st, hi->region) : "Locked Region";
                    pub_sf(h, kl, "Hidden Ally · %s%s", reg, hi->missable ? " (Missable)" : "");
                    pub_s(h, kr, "Spoiler Hidden");
                } else {
                    pub_s(h, kl, "");
                    pub_s(h, kr, "");
                }
            }
            pub_portrait(st, h, "ally.detail_img", "ally.detail_has_img", 0, 0);
            pub_s(h, "ally.detail_title", "Spoiler Shield Active");
            pub_s(h, "ally.detail_body",
                  "Tap Spoilers in the header or Settings to reveal names & recruit steps. Tip: spare defeated foes and talk to named units with your leader.");
            return;
        }

        if (st->ally_sel_row < 0 || st->ally_sel_row >= ALLY_ROWS) st->ally_sel_row = 0;
        for (int r = 0; r < ALLY_ROWS; ++r) {
            char kl[32], kr[32], ki[32], kh[32];
            snprintf(kl, sizeof(kl), "ally.r%d.l", r);
            snprintf(kr, sizeof(kr), "ally.r%d.r", r);
            snprintf(ki, sizeof(ki), "ally.r%d.img", r);
            snprintf(kh, sizeof(kh), "ally.r%d.has_img", r);
            int idx = st->ally_page * ALLY_ROWS + r;
            if (idx < n) {
                const UoHeroInfo *hi = &UO_HEROES[list[idx]];
                char hfb[40];
                pub_portrait(st, h, ki, kh, hi->name_id, 1);
                pub_sf(h, kl, "%s%s  ·  %s", (r == st->ally_sel_row) ? "> " : "  ",
                       uo_hero_name(st, hi->name_id, hfb, sizeof(hfb)), uo_region_name(st, hi->region));
                pub_s(h, kr, hi->missable ? "MISSABLE" : "Recruitable");
            } else {
                pub_portrait(st, h, ki, kh, 0, 0);
                pub_s(h, kl, "");
                pub_s(h, kr, "");
            }
        }
        int sel_idx = st->ally_page * ALLY_ROWS + st->ally_sel_row;
        if (sel_idx < n) {
            const UoHeroInfo *hi = &UO_HEROES[list[sel_idx]];
            char hfb[40], hint[160];
            uo_format_recruit_hint(st, hi, hint, sizeof(hint));
            pub_portrait(st, h, "ally.detail_img", "ally.detail_has_img", hi->name_id, 1);
            pub_sf(h, "ally.detail_title", "%s  ·  %s%s",
                   uo_hero_name(st, hi->name_id, hfb, sizeof(hfb)), uo_region_name(st, hi->region),
                   hi->missable ? " (MISSABLE)" : "");
            pub_s(h, "ally.detail_body", hint);
        } else {
            pub_portrait(st, h, "ally.detail_img", "ally.detail_has_img", 0, 0);
            pub_s(h, "ally.detail_title", "All 62 Unique Allies Recruited");
            pub_s(h, "ally.detail_body", "Liberation Army roster complete!");
        }
        return;
    }

    int list[MAX_CHARS], n = 0;
    for (int i = 0; i < st->char_count; ++i) {
        const LiveChar *c = &st->chars[i];
        if (st->ally_filter == 1 && c->squad_idx < MAX_SQUADS) continue;
        if (st->ally_filter == 2 && !c->can_promote) continue;
        list[n++] = i;
    }
    int pages = (n + ALLY_ROWS - 1) / ALLY_ROWS;
    if (pages < 1) pages = 1;
    if (st->ally_page >= pages) st->ally_page = pages - 1;
    if (st->ally_page < 0) st->ally_page = 0;
    pub_sf(h, "ally.page_txt", "Page %d/%d  ·  %d Allies", st->ally_page + 1, pages, n);

    if (st->ally_sel_row < 0 || st->ally_sel_row >= ALLY_ROWS) st->ally_sel_row = 0;
    for (int r = 0; r < ALLY_ROWS; ++r) {
        char kl[32], kr[32], ki[32], kh[32];
        snprintf(kl, sizeof(kl), "ally.r%d.l", r);
        snprintf(kr, sizeof(kr), "ally.r%d.r", r);
        snprintf(ki, sizeof(ki), "ally.r%d.img", r);
        snprintf(kh, sizeof(kh), "ally.r%d.has_img", r);
        int idx = st->ally_page * ALLY_ROWS + r;
        if (idx < n) {
            const LiveChar *c = &st->chars[list[idx]];
            pub_portrait(st, h, ki, kh, c->name_id, 1);
            char sqt[20];
            if (c->squad_idx < MAX_SQUADS)
                snprintf(sqt, sizeof(sqt), "U%d %s", c->squad_idx + 1, (c->grid_pos < 3) ? "Front" : "Back");
            else
                snprintf(sqt, sizeof(sqt), "Bench");
            char cfb[36];
            pub_sf(h, kl, "%s%s  ·  %s  ·  Lv %u",
                   (r == st->ally_sel_row) ? "> " : "  ", c->name, uo_cls_name(st, c->cls, cfb, sizeof(cfb)), (unsigned)c->lv);
            pub_sf(h, kr, "%s · %s", sqt, c->promoted ? "Promo" : (c->can_promote ? "Can Promo" : "Unique"));
        } else {
            pub_portrait(st, h, ki, kh, 0, 0);
            pub_s(h, kl, "");
            pub_s(h, kr, "");
        }
    }

    int sel_idx = st->ally_page * ALLY_ROWS + st->ally_sel_row;
    if (sel_idx < n) {
        st->edit_char_idx = list[sel_idx]; /* Keep Gear & Tactics hero synced with Roster selection */
        const LiveChar *c = &st->chars[list[sel_idx]];
        pub_portrait(st, h, "ally.detail_img", "ally.detail_has_img", c->name_id, 1);
        int best_b = -1, best_ready = -1;
        for (int b = 0; b < st->bond_count; ++b) {
            if (st->bonds[b].idx_a == list[sel_idx] || st->bonds[b].idx_b == list[sel_idx]) {
                if (st->bonds[b].ready_conv && best_ready < 0) best_ready = b;
                if (best_b < 0 || st->bonds[b].pts > st->bonds[best_b].pts) best_b = b;
            }
        }
        char cfb3[36];
        pub_sf(h, "ally.detail_title", "%s  ·  %s (%s)  ·  Lv %u  ·  %uAP/%uPP",
               c->name, uo_cls_name(st, c->cls, cfb3, sizeof(cfb3)), uo_class_role(c->cls, c->f50, c->f51),
               (unsigned)c->lv, (unsigned)c->ap, (unsigned)c->pp);
        if (best_ready >= 0) {
            int partner = (st->bonds[best_ready].idx_a == list[sel_idx]) ? st->bonds[best_ready].idx_b : st->bonds[best_ready].idx_a;
            pub_sf(h, "ally.detail_body",
                   "Next Rapport: Watch Conv %u with %s. Dew +%u, Gear %u/4. %s",
                   (unsigned)st->bonds[best_ready].ready_conv, st->chars[partner].name,
                   (unsigned)c->dew_sum, (unsigned)c->eq_count,
                   c->can_promote ? (st->renown_rank >= 3 ? "Ready to promote at Fort." : "Promote at Renown B.") : "Promoted.");
        } else if (best_b >= 0) {
            int partner = (st->bonds[best_b].idx_a == list[sel_idx]) ? st->bonds[best_b].idx_b : st->bonds[best_b].idx_a;
            pub_sf(h, "ally.detail_body",
                   "Top Bond: %s (Lv %u, %u pts). Dew +%u, Gear %u/4. %s",
                   st->chars[partner].name, (unsigned)st->bonds[best_b].lv, (unsigned)st->bonds[best_b].pts,
                   (unsigned)c->dew_sum, (unsigned)c->eq_count,
                   c->can_promote ? (st->renown_rank >= 3 ? "Ready to promote at Fort." : "Promote at Renown B.") : "Promoted.");
        } else {
            pub_sf(h, "ally.detail_body",
                   "No Rapport yet - pair in a squad or dine at a tavern. Gear %u/4, Dew +%u.",
                   (unsigned)c->eq_count, (unsigned)c->dew_sum);
        }
    } else {
        pub_portrait(st, h, "ally.detail_img", "ally.detail_has_img", 0, 0);
        pub_s(h, "ally.detail_title", "No Allies Match Filter");
        pub_s(h, "ally.detail_body", "");
    }
}

static void publish_rapport_page(UoState *st, const EdenDsmodHostApi *h) {
    pub_i(h, "rap.filter", st->rapport_filter);
    for (int f = 0; f < 3; ++f) {
        char kf[16];
        snprintf(kf, sizeof(kf), "rap.f%d", f);
        pub_i(h, kf, st->rapport_filter == f ? 1 : 0);
    }
    pub_sf(h, "rap.summary", "Ready Convs: %d  ·  Active Bonds: %d  ·  Lv1: 100 / Lv2: 400 / Lv3: 900",
           st->ready_conv_count, st->bond_count);

    int list[MAX_BOND_PAIRS], n = 0;
    for (int i = 0; i < st->bond_count; ++i) {
        const BondPair *b = &st->bonds[i];
        if (st->rapport_filter == 0 && b->ready_conv == 0) continue;
        if (st->rapport_filter == 1 && (b->pts_to_next == 0 || b->ready_conv != 0)) continue;
        list[n++] = i;
    }

    for (int i = 1; i < n; ++i) {
        int key = list[i];
        int j = i - 1;
        while (j >= 0) {
            const BondPair *a = &st->bonds[list[j]];
            const BondPair *b = &st->bonds[key];
            int swap = 0;
            if (st->rapport_filter == 1) swap = (b->pts_to_next < a->pts_to_next);
            else if (st->rapport_filter == 0) swap = (b->pts > a->pts);
            else swap = ((b->ready_conv > a->ready_conv) || (b->ready_conv == a->ready_conv && b->pts > a->pts));
            if (!swap) break;
            list[j + 1] = list[j];
            j--;
        }
        list[j + 1] = key;
    }

    int pages = (n + RAPPORT_ROWS - 1) / RAPPORT_ROWS;
    if (pages < 1) pages = 1;
    if (st->rapport_page >= pages) st->rapport_page = pages - 1;
    if (st->rapport_page < 0) st->rapport_page = 0;
    pub_sf(h, "rap.page_txt", "Page %d/%d  ·  %d Pairs", st->rapport_page + 1, pages, n);

    for (int r = 0; r < RAPPORT_ROWS; ++r) {
        st->rap_row_ft_tid[r] = 0;
        char kl[32], kr[32], kia[32], kha[32], kib[32], khb[32], kft[32];
        snprintf(kl, sizeof(kl), "rap.r%d.l", r);
        snprintf(kr, sizeof(kr), "rap.r%d.r", r);
        snprintf(kia, sizeof(kia), "rap.r%d.img_a", r);
        snprintf(kha, sizeof(kha), "rap.r%d.has_a", r);
        snprintf(kib, sizeof(kib), "rap.r%d.img_b", r);
        snprintf(khb, sizeof(khb), "rap.r%d.has_b", r);
        snprintf(kft, sizeof(kft), "rap.r%d.can_ft", r);
        int idx = st->rapport_page * RAPPORT_ROWS + r;
        if (idx >= n) {
            pub_portrait(st, h, kia, kha, 0, 0);
            pub_portrait(st, h, kib, khb, 0, 0);
            pub_s(h, kl, (r == 0 && n == 0) ? "None yet - fight together or share tavern meals." : "");
            pub_s(h, kr, "");
            pub_i(h, kft, 0);
            continue;
        }
        const BondPair *b = &st->bonds[list[idx]];
        pub_portrait(st, h, kia, kha, st->chars[b->idx_a].name_id, 1);
        pub_portrait(st, h, kib, khb, st->chars[b->idx_b].name_id, 1);
        const char *na = st->chars[b->idx_a].name;
        const char *nb = st->chars[b->idx_b].name;
        pub_sf(h, kl, "%s + %s  ·  Lv %u (%u pts)", na, nb, (unsigned)b->lv, (unsigned)b->pts);

        int ft_tid = 0;
        if (b->ready_conv > 0 && b->has_conv_pos && !st->in_stage) {
            ft_tid = find_nearest_ft_tid(st, b->conv_x, b->conv_y, 0);
        }
        st->rap_row_ft_tid[r] = ft_tid;
        pub_i(h, kft, ft_tid > 0 ? 1 : 0);

        if (b->ready_conv > 0) {
            if (b->has_conv_pos && st->has_pos && (!st->hide_spoilers || st->show_rapport_locs)) {
                float dx = b->conv_x - st->pos_x;
                float dy = b->conv_y - st->pos_y;
                int dist = (int)(sqrtf(dx * dx + dy * dy) / 10.0f);
                pub_sf(h, kr, "Conv %u (%s %dm)", (unsigned)b->ready_conv, compass_dir(dx, dy), dist);
            } else {
                pub_sf(h, kr, "Watch Conv %u", (unsigned)b->ready_conv);
            }
        } else if (b->pts_to_next > 0) {
            const char *how = (b->pts_to_next <= 60) ? "1 Tavern Meal"
                            : (b->pts_to_next <= 150) ? "Tavern / Gift"
                            : "Squad + Tavern";
            pub_sf(h, kr, "+%u pts · %s", (unsigned)b->pts_to_next, how);
        } else {
            pub_s(h, kr, "Max Rapport (Lv 3)");
        }
    }

    if (st->show_tips) {
        pub_s(h, "rap.tip",
              "Fastest Rapport: Share tavern meals (+60..+120 pts for the whole squad), battle in the same squad (+10..+20), or gift at guarded towns.");
    } else {
        pub_s(h, "rap.tip", "Guide tips hidden - enable in Settings.");
    }
}

static void publish_quests_page(UoState *st, const EdenDsmodHostApi *h) {
    pub_i(h, "q.filter", st->quest_filter);
    for (int f = 0; f < 4; ++f) {
        char kf[16];
        snprintf(kf, sizeof(kf), "q.f%d", f);
        pub_i(h, kf, st->quest_filter == f ? 1 : 0);
    }
    pub_sf(h, "q.summary", "Active: %d  ·  Done: %d  ·  Region: %s",
           st->active_quest_count, st->completed_quest_count, uo_region_name(st, st->current_region));

    if (st->pinned_quest_id > 0 && st->pinned_quest_id < MAX_QUESTS) {
        char hname[64];
        uo_quest_title(st, st->pinned_quest_id, hname, sizeof(hname));
        pub_sf(h, "q.pinned", "Pinned: %s (%s)  ·  Tap any active row to switch", hname,
               uo_region_name(st, st->quests[st->pinned_quest_id].region));
    } else {
        pub_s(h, "q.pinned", "Pinned Quest: None  ·  Tap any active quest below to pin in-game");
    }
    for (int r = 0; r < QUEST_ROWS; ++r) {
        st->q_row_qid[r] = 0;
        st->q_row_ft_tid[r] = 0;
        char kft[24];
        snprintf(kft, sizeof(kft), "q.r%d.can_ft", r);
        pub_i(h, kft, 0);
    }

    if (st->quest_filter == 2) {
        pub_s(h, "q.page_txt", "Regional Progress");
        for (int reg = 0; reg < 5; ++reg) {
            char kl[32], kr[32];
            snprintf(kl, sizeof(kl), "q.r%d.l", reg);
            snprintf(kr, sizeof(kr), "q.r%d.r", reg);
            int act = 0, done = 0, tot = 0;
            for (int i = 1; i < MAX_QUESTS; ++i) {
                if (st->quests[i].id == 0 || st->quests[i].region != reg) continue;
                tot++;
                if (st->quest_status[i] == 2) act++;
                else if (st->quest_status[i] == 3) done++;
            }
            if (st->hide_spoilers && !st->region_visited[reg]) {
                pub_sf(h, kl, "Region %d (Unvisited)", reg + 1);
                pub_s(h, kr, "Spoiler Hidden");
            } else {
                pub_sf(h, kl, "%s", uo_region_name(st, reg));
                pub_sf(h, kr, "Done %d/%d  ·  Active %d", done, tot, act);
            }
        }
        for (int r = 5; r < QUEST_ROWS; ++r) {
            char kl[32], kr[32];
            snprintf(kl, sizeof(kl), "q.r%d.l", r);
            snprintf(kr, sizeof(kr), "q.r%d.r", r);
            pub_s(h, kl, "");
            pub_s(h, kr, "");
        }
        return;
    }

    if (st->quest_filter == 3) {
        pub_s(h, "q.page_txt", st->hide_spoilers ? "Spoiler-Free Checklist" : "Missables Checklist");
        static const char *const SAFE_TIPS[6][2] = {
            {"1. Post-Battle Choices", "Spare or accept named commanders"},
            {"2. Station Town Guards", "Rebuild towns & assign passive guards"},
            {"3. Quarry Mining", "Farm treasure maps, gold, and honors"},
            {"4. Divine Shards", "Trade ground shards for rare gear"},
            {"5. Timed Stage Bonuses", "Save green allies before boss falls"},
            {"6. Renown Rank B", "1,750 Renown unlocks promotions"},
        };
        if (st->hide_spoilers) {
            for (int r = 0; r < QUEST_ROWS; ++r) {
                char kl[32], kr[32];
                snprintf(kl, sizeof(kl), "q.r%d.l", r);
                snprintf(kr, sizeof(kr), "q.r%d.r", r);
                pub_s(h, kl, SAFE_TIPS[r][0]);
                pub_s(h, kr, SAFE_TIPS[r][1]);
            }
        } else {
            char a[40], b[40], c[40];
            pub_sf(h, "q.r0.l", "1. %s & %s", uo_hero_name(st, 130, a, sizeof(a)), uo_hero_name(st, 131, b, sizeof(b)));
            pub_sf(h, "q.r0.r", "Spare both in %s for %s", uo_region_name(st, UO_REG_CORNIA), uo_region_name(st, UO_REG_ELHEIM));
            pub_sf(h, "q.r1.l", "2. %s & %s", uo_hero_name(st, 21, a, sizeof(a)), uo_hero_name(st, 23, b, sizeof(b)));
            pub_sf(h, "q.r1.r", "Recruit %s, deliver Divine Shards", uo_hero_name(st, 23, b, sizeof(b)));
            pub_sf(h, "q.r2.l", "3. %s & %s", uo_hero_name(st, 60, a, sizeof(a)), uo_hero_name(st, 61, b, sizeof(b)));
            pub_sf(h, "q.r2.r", "%s duels %s, then accept", uo_hero_name(st, 2, c, sizeof(c)), uo_hero_name(st, 60, a, sizeof(a)));
            pub_sf(h, "q.r3.l", "4. %s & %s", uo_hero_name(st, 79, a, sizeof(a)), uo_hero_name(st, 85, b, sizeof(b)));
            pub_sf(h, "q.r3.r", "%s talks to %s, then %s", uo_hero_name(st, 78, c, sizeof(c)), uo_hero_name(st, 79, a, sizeof(a)), uo_hero_name(st, 85, b, sizeof(b)));
            pub_sf(h, "q.r4.l", "5. %s (%s)", uo_hero_name(st, 84, a, sizeof(a)), uo_region_name(st, UO_REG_DRAKENHOLD));
            pub_sf(h, "q.r4.r", "%s talks to %s in battle", uo_hero_name(st, 78, c, sizeof(c)), uo_hero_name(st, 84, a, sizeof(a)));
            pub_sf(h, "q.r5.l", "6. %s & %s", uo_hero_name(st, 43, a, sizeof(a)), uo_hero_name(st, 46, b, sizeof(b)));
            pub_sf(h, "q.r5.r", "%s -> %s, then %s -> %s", uo_hero_name(st, 27, c, sizeof(c)), uo_hero_name(st, 43, a, sizeof(a)), uo_hero_name(st, 43, a, sizeof(a)), uo_hero_name(st, 46, b, sizeof(b)));
        }
        return;
    }

    int want = (st->quest_filter == 0) ? 2 : 3;
    int list[MAX_QUESTS], n = 0;
    for (int i = 1; i < MAX_QUESTS; ++i) {
        if (st->quest_status[i] == want) list[n++] = i;
    }
    int pages = (n + QUEST_ROWS - 1) / QUEST_ROWS;
    if (pages < 1) pages = 1;
    if (st->quest_page >= pages) st->quest_page = pages - 1;
    if (st->quest_page < 0) st->quest_page = 0;
    pub_sf(h, "q.page_txt", "Page %d/%d  ·  %d Quests", st->quest_page + 1, pages, n);

    static const char *const QTYPE_TAG[5] = {"Main", "Side", "World", "Lib", "Map"};
    for (int r = 0; r < QUEST_ROWS; ++r) {
        char kl[32], kr[32];
        snprintf(kl, sizeof(kl), "q.r%d.l", r);
        snprintf(kr, sizeof(kr), "q.r%d.r", r);
        int idx = st->quest_page * QUEST_ROWS + r;
        if (idx >= n) {
            pub_s(h, kl, "");
            pub_s(h, kr, "");
            continue;
        }
        int qid = list[idx];
        if (want == 2) {
            st->q_row_qid[r] = qid;
            if (!st->in_stage && st->quest_has_pos[qid]) {
                int ft_tid = find_nearest_ft_tid(st, st->quest_wx[qid], st->quest_wy[qid], 0);
                if (ft_tid > 0) {
                    st->q_row_ft_tid[r] = ft_tid;
                    char kft[24];
                    snprintf(kft, sizeof(kft), "q.r%d.can_ft", r);
                    pub_i(h, kft, 1);
                }
            }
        }
        const QuestDef *qd = &st->quests[qid];
        char hname[64];
        uo_quest_title(st, qid, hname, sizeof(hname));

        int is_pin = (qid == st->pinned_quest_id);
        if (st->hide_spoilers && qd->region < 5 && !st->region_visited[qd->region] && want == 2) {
            pub_sf(h, kl, "%s%s: %s", is_pin ? "* " : "", QTYPE_TAG[qd->qtype % 5], hname);
            pub_s(h, kr, is_pin ? "PINNED" : "New Region");
        } else {
            pub_sf(h, kl, "%s%s: %s", is_pin ? "* " : "",
                   QTYPE_TAG[qd->qtype % 5], hname);
            if (is_pin)
                pub_sf(h, kr, "PINNED · %s", uo_region_name(st, qd->region < 6 ? qd->region : 5));
            else
                pub_s(h, kr, uo_region_name(st, qd->region < 6 ? qd->region : 5));
        }
    }
}

static void publish_guide_page(UoState *st, const EdenDsmodHostApi *h) {
    pub_i(h, "g.tab", st->guide_tab);
    for (int f = 0; f < 4; ++f) {
        char kf[16];
        snprintf(kf, sizeof(kf), "g.t%d", f);
        pub_i(h, kf, st->guide_tab == f ? 1 : 0);
    }
    static const char *const TITLES[4] = {
        "Economy, Honors & Renown Milestones",
        "Class Counter Matrix (2x Damage)",
        "Tactics & Priority Programming",
        "Valor Skills, Stamina & Town Guards"
    };
    pub_s(h, "g.title", TITLES[st->guide_tab & 3]);

    if (st->guide_tab == 0) {
        char gbuf[24];
        format_num(st->gold, gbuf, sizeof(gbuf));
        pub_sf(h, "g.r0", "Gold: %s G  ·  Honors: %u  ·  Shards: %u  ·  Coliseum: %u",
               gbuf, (unsigned)st->honors, (unsigned)st->divine_shards, (unsigned)st->coliseum_coins);
        pub_sf(h, "g.r1", "Inventory: %d Consumable Stacks  ·  %d Weapons & Gear",
               st->item_types, st->equip_count);
        pub_sf(h, "g.r2", "Renown: %u (Rank %s) - %s",
               (unsigned)st->fame, UO_RANK_LETTER[st->renown_rank], UO_RANK_UNLOCK[st->renown_rank]);
        pub_s(h, "g.r3", "Squad Slots: 3rd = 30 Honors, 4th = 50, 5th = 200 at Rank A.");
        pub_s(h, "g.r4", "Promotion at Rank B: 25-50 Honors grants +1 base AP & +1 base PP.");
        pub_s(h, "g.r5", "Tip: Save 200 Honors before Rank A to unlock 5-unit squads right away.");
    } else if (st->guide_tab == 1) {
        pub_s(h, "g.r0", "Cavalry: 2x vs Infantry  ·  Weak to Fliers (2x) and Soldiers.");
        pub_s(h, "g.r1", "Fliers: 2x vs Cavalry + 50% ground evade  ·  Weak to Archers (2x).");
        pub_s(h, "g.r2", "Archers: 2x vs Fliers + Truestrike vs Scouts  ·  Weak to Armor.");
        pub_s(h, "g.r3", "Magic / Breaker: Shreds Armored tanks  ·  Weak to Radiant & Scouts.");
        pub_s(h, "g.r4", "Armored: Walls physical & archers  ·  Weak to Magic & Breakers.");
        pub_s(h, "g.r5", "Scouts: Evade slow hitters + steal PP  ·  Weak to Truestrike.");
    } else if (st->guide_tab == 2) {
        pub_s(h, "g.r0", "1. Top-to-bottom: Units run the first matching tactic they can afford.");
        pub_s(h, "g.r1", "2. Focus fire: Target Lowest HP to eliminate enemy AP early.");
        pub_s(h, "g.r2", "3. Counter rules: Set Flying for Archers, Armored for Mages.");
        pub_s(h, "g.r3", "4. PP priority: Place Cover, Evade, and Heal above luxury buffs.");
        pub_s(h, "g.r4", "5. Initiative: Let Witch, Shaman, and Thief act before main hitters.");
        pub_s(h, "g.r5", "6. Battle preview: Swap front/back slots to flip close losses to wins.");
    } else {
        pub_s(h, "g.r0", "Valor (0-10): Gained from kills & bases; spend on deploys & skills.");
        pub_s(h, "g.r1", "Top skills: Royal Order (2x EXP+Gold), Hastened Call, Rescue.");
        pub_s(h, "g.r2", "Stamina: 0 Stamina cannot initiate. Garrison forts for +2/tick.");
        pub_s(h, "g.r3", "Resting: Recovers stamina on the field, but cannot guard if hit.");
        pub_s(h, "g.r4", "Town Guards: Station any spare ally after rebuild for free mats.");
        pub_s(h, "g.r5", "Assists: Keep an Archer, Mage, or Cleric leader nearby for support.");
    }
}

static int check_ui_class(const EdenDsmodHostApi *h, uint64_t ui_ptr, const char *expected) {
    if (!ui_ptr || !expected) return 0;
    uint64_t nptr = ru64(h, ui_ptr + 0x8u);
    if (nptr < 0x10000000ULL) return 0;
    char buf[24];
    memset(buf, 0, sizeof(buf));
    size_t elen = strlen(expected);
    if (elen >= sizeof(buf)) elen = sizeof(buf) - 1;
    if (!rmem(h, nptr, buf, elen)) return 0;
    return memcmp(buf, expected, elen) == 0;
}

static void sync_ui_flag_bits(const EdenDsmodHostApi *h, uint64_t ui_ptr,
                              const char *expected_cls, uint32_t offset, uint8_t mask,
                              int want_hide, uint64_t *tracked_ptr) {
    if (!h || !h->write_memory) return;
    if (!ui_ptr || !check_ui_class(h, ui_ptr, expected_cls)) {
        if (*tracked_ptr && *tracked_ptr != ui_ptr) *tracked_ptr = 0;
        return;
    }
    uint8_t fl = 0;
    if (!rmem(h, ui_ptr + (uint64_t)offset, &fl, 1)) return;
    if (want_hide) {
        if ((fl & mask) == 0) {
            uint8_t nw = (uint8_t)(fl | mask);
            if (h->write_memory(h->userdata, ui_ptr + (uint64_t)offset, &nw, 1)) {
                *tracked_ptr = ui_ptr;
            }
        } else if (*tracked_ptr == ui_ptr && (fl & mask) != mask) {
            uint8_t nw = (uint8_t)(fl | mask);
            h->write_memory(h->userdata, ui_ptr + (uint64_t)offset, &nw, 1);
        }
        /* Already hidden and not by us: do not claim ownership. */
    } else if (*tracked_ptr == ui_ptr) {
        uint8_t nw = (uint8_t)(fl & (uint8_t)~mask);
        h->write_memory(h->userdata, ui_ptr + (uint64_t)offset, &nw, 1);
        *tracked_ptr = 0;
    }
}

static void sync_ui_minimap_hide(const EdenDsmodHostApi *h, uint64_t ui_ptr,
                                 const char *expected_cls, uint32_t form_off, int want_hide,
                                 uint64_t *tracked_task_ptr, uint64_t *tracked_form_ptr) {
    /* Hide at BOTH layers:
     * 1. CUIForm hide mask 0x3c at +0x3d0 (or +0x7b0 on UcUI_WorldInfo): the exact 3 flags
     *    UcUI_WorldInfo::Hide() sets at 0x3eb0fc..0x3eb124, untouched between transitions.
     * 2. CTask secondary draw-hide bit 0x02 at +0x410 (checked at 0x54eebc), untouched by
     *    the game's HUD SetVisible() loop. */
    sync_ui_flag_bits(h, ui_ptr, expected_cls, form_off, 0x3Cu, want_hide, tracked_form_ptr);
    sync_ui_flag_bits(h, ui_ptr, expected_cls, 0x410u,   0x02u, want_hide, tracked_task_ptr);
}

static void sync_questinfo_top_corner(UoState *st, const EdenDsmodHostApi *h,
                                      int64_t reloc, int want_move) {
    if (!st || !h || !h->write_memory) return;
    if (want_move) {
        uint64_t qi_ptr = ru64(h, data_addr(h, OFF_FL_QUESTINFO_PTR, reloc));
        if (!qi_ptr || !check_ui_class(h, qi_ptr, "UcUI_FlQuestInfo")) return;
        uint64_t pmgr = ru64(h, data_addr(h, OFF_PARAM_MGR_PTR, reloc));
        uint64_t ptbl = pmgr ? ru64(h, pmgr + 0x8u) : 0;
        if (!ptbl) return;
        uint64_t paddr = ptbl + (uint64_t)PARAM_FL_QI_Y * 4u;
        int ok = 0;
        float cur_y = rf32(h, paddr, &ok);
        if (!ok || !isfinite(cur_y)) return;
        if (!st->qi_moved) {
            /* Default ParamMgr[0x10B4] is -305.0 (below minimap); guard against bogus reads. */
            if (cur_y < -450.0f || cur_y > 0.0f) return;
            st->qi_orig_y = cur_y;
            st->qi_param_addr = paddr;
            st->qi_ptr_saved = qi_ptr;
        }
        /* Shift UcUI_FlQuestInfo smoothly up by 190px (-305 -> -495, 45px below top edge).
         * UcUI_FlQuestInfo::Update (0x3f1b30) reads ParamMgr[0x10B4] every frame, so updating
         * both the param slot and live +0x214 moves the ZR objective banner with zero flicker. */
        float target_y = st->qi_orig_y - 190.0f;
        if (target_y < -510.0f) target_y = -510.0f;
        if (fabsf(cur_y - target_y) > 0.5f) {
            if (h->write_memory(h->userdata, paddr, &target_y, sizeof(target_y))) {
                st->qi_moved = 1;
                st->qi_param_addr = paddr;
                st->qi_ptr_saved = qi_ptr;
            }
        } else if (!st->qi_moved) {
            st->qi_moved = 1;
        }
        h->write_memory(h->userdata, qi_ptr + 0x214u, &target_y, sizeof(target_y));
    } else if (st->qi_moved) {
        if (st->qi_param_addr) {
            h->write_memory(h->userdata, st->qi_param_addr, &st->qi_orig_y, sizeof(st->qi_orig_y));
        }
        if (st->qi_ptr_saved && check_ui_class(h, st->qi_ptr_saved, "UcUI_FlQuestInfo")) {
            h->write_memory(h->userdata, st->qi_ptr_saved + 0x214u, &st->qi_orig_y, sizeof(st->qi_orig_y));
        }
        st->qi_moved = 0;
        st->qi_param_addr = 0;
        st->qi_ptr_saved = 0;
    }
}

static void restore_top_hud(UoState *st, const EdenDsmodHostApi *host) {
    if (!st || !host) return;
    sync_ui_minimap_hide(host, st->fl_hidden_ptr  ? st->fl_hidden_ptr  : st->fl_form_ptr,  "UcUI_FlMiniMap", 0x3D0u, 0, &st->fl_hidden_ptr,  &st->fl_form_ptr);
    sync_ui_minimap_hide(host, st->clk_hidden_ptr ? st->clk_hidden_ptr : st->clk_form_ptr, "UcUI_FlClock",   0x3D0u, 0, &st->clk_hidden_ptr, &st->clk_form_ptr);
    sync_ui_minimap_hide(host, st->wi_hidden_ptr  ? st->wi_hidden_ptr  : st->wi_form_ptr,  "UcUI_WorldInfo", 0x7B0u, 0, &st->wi_hidden_ptr,  &st->wi_form_ptr);
    sync_ui_minimap_hide(host, st->st_hidden_ptr  ? st->st_hidden_ptr  : st->st_form_ptr,  "UcUI_StMiniMap", 0x3D0u, 0, &st->st_hidden_ptr,  &st->st_form_ptr);
    sync_questinfo_top_corner(st, host, 0, 0);
}

static void apply_top_minimap_hide(UoState *st, const EdenDsmodHostApi *h,
                                   int64_t reloc, uint64_t smgr) {
    const char *pg = h->get_text ? h->get_text(h->userdata, "__page") : 0;
    int on_map = (pg && strcmp(pg, "map") == 0);
    int on_battle = (pg && strcmp(pg, "battle") == 0);
    int want_hide = 0;
    if (st->hide_top_minimap == 1) want_hide = on_map;
    else if (st->hide_top_minimap == 2) want_hide = (on_map || on_battle);

    /* Overworld minimap: [main + 0x3914D28] -> UcUI_FlMiniMap.
     * Its parent (+0x68) is UcUI_WorldInfo, which holds direct pointers to
     * UcUI_FlMiniMap (+0x448) and UcUI_FlClock (+0x468, wooden frame + clock dial). */
    uint64_t fl_ptr = ru64(h, data_addr(h, OFF_FL_MINIMAP_PTR, reloc));
    uint64_t wi_ptr = (fl_ptr && check_ui_class(h, fl_ptr, "UcUI_FlMiniMap")) ? ru64(h, fl_ptr + 0x68u) : 0;
    uint64_t clk_ptr = 0;
    if (wi_ptr && check_ui_class(h, wi_ptr, "UcUI_WorldInfo")) {
        uint64_t direct_clk = ru64(h, wi_ptr + 0x468u);
        if (direct_clk && check_ui_class(h, direct_clk, "UcUI_FlClock")) {
            clk_ptr = direct_clk;
        } else {
            uint64_t sib = ru64(h, wi_ptr + 0x70u);
            for (int k = 0; sib && k < 12; ++k) {
                if (check_ui_class(h, sib, "UcUI_FlClock")) { clk_ptr = sib; break; }
                sib = ru64(h, sib + 0x88u);
            }
        }
    }
    sync_ui_minimap_hide(h, fl_ptr,  "UcUI_FlMiniMap", 0x3D0u, want_hide, &st->fl_hidden_ptr,  &st->fl_form_ptr);
    sync_ui_minimap_hide(h, clk_ptr, "UcUI_FlClock",   0x3D0u, want_hide, &st->clk_hidden_ptr, &st->clk_form_ptr);
    sync_ui_minimap_hide(h, wi_ptr,  "UcUI_WorldInfo", 0x7B0u, want_hide, &st->wi_hidden_ptr,  &st->wi_form_ptr);

    /* While Overworld minimap is hidden, shift UcUI_FlQuestInfo (ZR objective HUD) up
     * into the top-right corner; restore it immediately when minimap returns or in battle. */
    int ow_hidden = (st->fl_hidden_ptr != 0 || st->fl_form_ptr != 0);
    sync_questinfo_top_corner(st, h, reloc, (want_hide && !st->in_stage && ow_hidden) ? 1 : 0);

    /* Stage battle minimap: [[STAGE_MGR + 0xBE0] + 0x468] -> UcUI_StMiniMap */
    uint64_t st_ptr = 0;
    if (smgr) {
        uint64_t cockpit = ru64(h, smgr + 0xBE0u);
        if (cockpit) st_ptr = ru64(h, cockpit + 0x468u);
    }
    sync_ui_minimap_hide(h, st_ptr, "UcUI_StMiniMap", 0x3D0u, want_hide, &st->st_hidden_ptr, &st->st_form_ptr);
}

/* ---------- ABI callbacks ---------- */
static EdenDsmodBool uo_supports_build(const char *build_hex) {
    if (!build_hex) return 0;
    return (strncmp(build_hex, UO_BUILD_SHORT, 16) == 0) ? 1 : 0;
}

static void *uo_create(const EdenDsmodHostApi *host, const char *config_json) {
    (void)host;
    (void)config_json;
    UoState *st = (UoState *)calloc(1, sizeof(UoState));
    if (!st) return 0;
    st->hide_spoilers = 1;
    st->show_tips = 1;
    st->show_rapport_locs = 0;
    st->auto_battle = 1;
    st->map_zoom = 2; /* Medium zoom default (0=Full, 1=Wide, 2=Med, 3=Close, 4=Near) */
    st->map_zoom_gen = 1;
    st->pinned_quest_id = -1;
    load_fms_strings(st, host);
    return st;
}

static void uo_destroy(void *inst) {
    free(inst);
}

static void uo_sample(void *inst, const EdenDsmodHostApi *h) {
    UoState *st = (UoState *)inst;
    if (!st || !h) return;
    st->ticks_since_sample = 0;

    /* Read persisted user settings / spoiler shield flags */
    st->hide_spoilers = (int)h->get_i64(h->userdata, "@flag:hide_spoilers", 1);
    st->show_tips = (int)h->get_i64(h->userdata, "@flag:show_tips", 1);
    st->show_rapport_locs = (int)h->get_i64(h->userdata, "@flag:show_rapport_locs", 0);
    st->auto_battle = (int)h->get_i64(h->userdata, "@flag:auto_battle", 1);
    st->hide_top_minimap = (int)h->get_i64(h->userdata, "@flag:hide_top_minimap", 0);

    int64_t reloc = h->get_i64(h->userdata, "__relocation_delta", 0);

    /* Fast-path pointers */
    uint64_t save_mgr = ru64(h, data_addr(h, OFF_SAVE_MGR_PTR, reloc));
    uint64_t save_buf = save_mgr ? ru64(h, save_mgr + 0xF8u) : 0;

    if (!save_buf) {
        restore_top_hud(st, h);
        st->in_game = 0;
        pub_i(h, "in_game", 0);
        pub_i(h, "battle_auto", 0);
        pub_s(h, "hdr.status", "Waiting for save to load...");
        return;
    }

    if (!st->tables_loaded) load_static_tables(st, h, reloc);

    /* Require a loaded save (title screen initializes UCSD magic with 0 characters) */
    uint32_t magic = ru32(h, save_buf + 4);
    uint32_t gold = ru32(h, save_buf + SAVE_GOLD);
    uint32_t fame = ru32(h, save_buf + SAVE_FAME);
    uint32_t char_cnt = ru32(h, save_buf + SAVE_CHARA_COUNT);
    if (char_cnt == 0 || char_cnt > 500u || (magic != 0x44534355u && gold == 0 && fame == 0)) {
        restore_top_hud(st, h);
        st->in_game = 0;
        pub_i(h, "in_game", 0);
        pub_i(h, "battle_auto", 0);
        pub_s(h, "hdr.status", "Title Screen - Load a Save");
        return;
    }

    st->in_game = 1;
    st->gold = gold;
    st->fame = fame;
    st->renown_rank = uo_renown_rank(fame);

    /* Overworld Field Manager */
    uint64_t fmgr = ru64(h, data_addr(h, OFF_FIELD_MGR_PTR, reloc));
    if (fmgr) {
        st->clock_frames = ru64(h, fmgr + FIELD_CLOCK_FRAMES);
        st->clock_hour = (int)((st->clock_frames / 216000ULL) % 24ULL);
        st->clock_min = (int)((st->clock_frames / 3600ULL) % 60ULL);
        st->is_night = (st->clock_hour >= 18 || st->clock_hour < 6) ? 1 : 0;
        st->in_stage = (ru64(h, fmgr + FIELD_IN_STAGE_PTR) != 0) ? 1 : 0;

        uint64_t sym_mgr = ru64(h, fmgr + FIELD_SYM_MGR_PTR);
        uint64_t player_sym = sym_mgr ? ru64(h, sym_mgr + 0x3F8u) : 0;
        if (player_sym) {
            int okx = 0, oky = 0;
            float px = rf32(h, player_sym + 0xB0u, &okx);
            float py = rf32(h, player_sym + 0xB8u, &oky);
            if (okx && oky && isfinite(px) && isfinite(py)) {
                st->has_pos = 1;
                st->pos_x = px;
                st->pos_y = py;
                st->current_region = infer_region_from_pos(px, py);
            }
        }

        /* Live world-to-Minimap_BG.ftx transform (exact game formula @ 0x225694 + 0x3f0f9c) */
        uint64_t fbounds = ru64(h, fmgr + 0xAE30u);
        uint64_t wmap = ru64(h, data_addr(h, OFF_WORLD_MAP_PTR, reloc));
        if (fbounds && wmap) {
            int ok1 = 0, ok2 = 0, ok3 = 0, ok4 = 0;
            float ox = rf32(h, fbounds + 0x1F0u, &ok1);
            float oy = rf32(h, fbounds + 0x1F8u, &ok2);
            int32_t mw = ri32(h, wmap + 0x2C10Cu);
            int32_t mh = ri32(h, wmap + 0x2C110u);
            float sx = rf32(h, wmap + 0x2C118u, &ok3);
            float sy = rf32(h, wmap + 0x2C11Cu, &ok4);
            float pad_x = 0.0f, pad_y = 0.0f;
            uint64_t pmgr = ru64(h, data_addr(h, OFF_PARAM_MGR_PTR, reloc));
            uint64_t ptbl = pmgr ? ru64(h, pmgr + 0x8u) : 0;
            if (ptbl) {
                int okp1 = 0, okp2 = 0;
                float p1 = rf32(h, ptbl + 3788u * 4u, &okp1);
                float p2 = rf32(h, ptbl + 3789u * 4u, &okp2);
                if (okp1 && okp2 && isfinite(p1) && isfinite(p2) &&
                    fabsf(p1) < 2000.0f && fabsf(p2) < 2000.0f) {
                    pad_x = p1;
                    pad_y = p2;
                }
            }
            if (ok1 && ok2 && ok3 && ok4 && isfinite(ox) && isfinite(oy) &&
                isfinite(sx) && isfinite(sy) && sx > 0.0f && sy > 0.0f &&
                mw >= 256 && mw <= 8192 && mh >= 256 && mh <= 8192) {
                st->has_map_xform = 1;
                st->map_ox = ox;
                st->map_oy = oy;
                st->map_sx = sx;
                st->map_sy = sy;
                st->map_pad_x = pad_x;
                st->map_pad_y = pad_y;
                st->map_w = mw;
                st->map_h = mh;
            }
        }
    }

    /* Stage Battle Manager */
    uint64_t smgr = ru64(h, data_addr(h, OFF_STAGE_MGR_PTR, reloc));
    st->stage_unit_count = 0;
    st->stage_enemy_count = 0;
    st->bat_hq_a_cnt = 0;
    st->bat_hq_e_cnt = 0;
    st->bat_base_a_cnt = 0;
    st->bat_base_e_cnt = 0;
    st->bat_struct_cnt = 0;
    st->bat_col_cnt = 0;
    if (smgr) {
        st->in_stage = 1;
        st->valor_gauge = ru32(h, smgr + STAGE_VALOR_GAUGE);
        st->valor_pts = ru32(h, smgr + STAGE_VALOR_PTS);
        if (st->valor_pts > 10) st->valor_pts = 10;
        if (st->valor_gauge > 100) st->valor_gauge = 100;
        st->stage_timer_frames = ru64(h, smgr + STAGE_TIMER_FRAMES);
        st->stage_elapsed_real = ru64(h, smgr + STAGE_ELAPSED_REAL);
        st->stage_clock_frames = ru64(h, smgr + STAGE_CLOCK_FRAMES);
        if (st->cached_smgr_ptr != smgr || st->stage_limit_mins == 0) {
            uint32_t lm = resolve_stage_limit_mins(st, h, smgr);
            if (lm > 0) {
                st->stage_limit_mins = lm;
                st->cached_smgr_ptr = smgr;
            }
        }

        uint64_t umgr = ru64(h, smgr + STAGE_UNIT_MGR_PTR);
        if (umgr) {
            uint64_t p0 = ru64(h, umgr + 0x2E0u), p1 = ru64(h, umgr + 0x2E8u);
            uint64_t e0 = ru64(h, umgr + 0x328u), e1 = ru64(h, umgr + 0x330u);
            st->stage_player_units = (p1 >= p0 && (p1 - p0) < 0x10000ULL) ? (int)((p1 - p0) >> 5) : 0;
            st->stage_enemy_units = (e1 >= e0 && (e1 - e0) < 0x10000ULL) ? (int)((e1 - e0) >> 5) : 0;

            int lim = st->stage_player_units;
            if (lim > MAX_STAGE_UNITS) lim = MAX_STAGE_UNITS;
            for (int i = 0; i < lim; ++i) {
                uint64_t uptr = ru64(h, p0 + (uint64_t)i * 0x20u + 0x8u);
                if (!uptr) continue;
                StageUnit *su = &st->stage_units[st->stage_unit_count];
                memset(su, 0, sizeof(*su));
                su->hp = ru32(h, uptr + 0x14B0u);
                su->max_hp = ru32(h, uptr + 0x14B4u);
                su->state = ru32(h, uptr + 0x7A8u);
                su->stamina = -1;
                su->max_stamina = 6;

                int okx = 0, oky = 0;
                float ux = rf32(h, uptr + 0x680u, &okx);
                float uy = rf32(h, uptr + 0x688u, &oky);
                if (okx && oky && isfinite(ux) && isfinite(uy) && fabsf(ux) < 50000.0f && fabsf(uy) < 50000.0f) {
                    su->x = ux;
                    su->y = uy;
                    su->has_pos = 1;
                }

                /* Scan embedded 6-slot squad at uptr + 0xDD8 (slot base +0x778, stride 0xF78) */
                const char *ldr_name = 0;
                uint64_t sub = uptr + 0xDD8u;
                for (int s = 0; s < 6; ++s) {
                    uint64_t slot = sub + 0x778u + (uint64_t)s * 0xF78u;
                    uint32_t sstat = ru32(h, slot + 0x1CCu);
                    if (sstat & 1u) {
                        int16_t stam = ri16(h, slot + 0x1C8u);
                        if (stam >= 0 && stam <= 20) su->stamina = stam;
                        uint32_t cid = ru32(h, slot + 0x00u);
                        uint16_t nid = (uint16_t)ru32(h, slot + 0x34u);
                        su->leader_name_id = nid;
                        for (int ci = 0; ci < st->char_count; ++ci) {
                            if (st->chars[ci].cid == cid) {
                                ldr_name = st->chars[ci].name;
                                if (!su->leader_name_id) su->leader_name_id = st->chars[ci].name_id;
                                su->max_stamina = (int16_t)(st->chars[ci].stam ? st->chars[ci].stam : 6);
                                break;
                            }
                        }
                        if (!ldr_name && nid > 0 && nid < MAX_CHARA_IMGS && st->chara_names[nid][0]) {
                            ldr_name = st->chara_names[nid];
                        }
                        break;
                    }
                }
                if (ldr_name) {
                    snprintf(su->name, sizeof(su->name), "U%d: %s", st->stage_unit_count + 1, ldr_name);
                } else {
                    char raw[28];
                    memset(raw, 0, sizeof(raw));
                    if (rmem(h, uptr + 0x754u, raw, 24) && raw[0] >= 0x20 && raw[0] < 0x7F) {
                        raw[24] = '\0';
                        snprintf(su->name, sizeof(su->name), "U%d: %s", st->stage_unit_count + 1, raw);
                    } else {
                        snprintf(su->name, sizeof(su->name), "Deployed Unit %d", st->stage_unit_count + 1);
                    }
                }
                st->stage_unit_count++;
            }

            /* Scan deployed enemy squads for live Battle Map & Matchup Advisor */
            memset(&st->enemy_prof, 0, sizeof(st->enemy_prof));
            st->enemy_prof.lv_min = 99;
            int elim = st->stage_enemy_units;
            if (elim > MAX_STAGE_ENEMIES) elim = MAX_STAGE_ENEMIES;
            for (int i = 0; i < elim; ++i) {
                uint64_t uptr = ru64(h, e0 + (uint64_t)i * 0x20u + 0x8u);
                if (!uptr) continue;
                uint32_t ehp = ru32(h, uptr + 0x14B0u);
                uint32_t emax = ru32(h, uptr + 0x14B4u);
                if (emax > 0 && ehp == 0) continue; /* defeated */

                /* Read 6 embedded UcChara slots (uptr + 0xDD8 + 0x778 + s * 0xF78) for enemy class profile */
                int sq_soldiers = 0;
                uint64_t esub = uptr + 0xDD8u;
                for (int s = 0; s < 6; ++s) {
                    uint64_t eslot = esub + 0x778u + (uint64_t)s * 0xF78u;
                    uint8_t ec[64];
                    if (!rmem(h, eslot, ec, sizeof(ec))) continue;
                    uint32_t ecid = 0;
                    uint16_t elv = 0;
                    memcpy(&ecid, ec + 0, 4);
                    memcpy(&elv, ec + 60, 2);
                    uint8_t ecls = ec[40];
                    if (ecid == 0 || ecls == 0 || ecls >= 80 || elv == 0 || elv > 99) continue;
                    sq_soldiers++;
                    st->enemy_prof.soldiers++;
                    st->enemy_prof.lv_sum += (int)elv;
                    if ((int)elv < st->enemy_prof.lv_min) st->enemy_prof.lv_min = (int)elv;
                    if ((int)elv > st->enemy_prof.lv_max) st->enemy_prof.lv_max = (int)elv;
                    st->enemy_prof.class_cnt[ecls]++;
                    ClassMeta cm = st->classes[ecls];
                    if (cm.f50 & 0x20u) st->enemy_prof.armor++;
                    if (cm.f50 & 0x08u) st->enemy_prof.cav++;
                    if (cm.f50 & 0x10u) st->enemy_prof.fly++;
                    if (cm.f50 & 0x80u) st->enemy_prof.arch++;
                    if (cm.f50 & 0x40u) st->enemy_prof.scout++;
                    if (cm.f51 & 0x20u) st->enemy_prof.mag++;
                    if (cm.f51 & 0x10u) st->enemy_prof.heal++;
                    if (!(cm.f50 & 0x08u) && !(cm.f50 & 0x10u)) st->enemy_prof.inf++;
                }
                if (sq_soldiers > 0) st->enemy_prof.squads++;

                int okx = 0, oky = 0;
                float ex = rf32(h, uptr + 0x680u, &okx);
                float ey = rf32(h, uptr + 0x688u, &oky);
                if (!okx || !oky || !isfinite(ex) || !isfinite(ey) || fabsf(ex) > 50000.0f || fabsf(ey) > 50000.0f)
                    continue;
                StageEnemy *se = &st->stage_enemies[st->stage_enemy_count++];
                se->hp = ehp;
                se->max_hp = emax ? emax : 100u;
                se->x = ex;
                se->y = ey;
            }
            if (st->enemy_prof.soldiers == 0) st->enemy_prof.lv_min = 0;

            /* Scan ALL Stage Battle objects ([umgr + 0x1D8]..[umgr + 0x1E0], UcUI_StMiniMap @ 0x3fb0ac)
             * for Command Posts, Garrisons/Towns/Forts, Watchtowers/Bridges/Barricades, and Collectibles! */
            uint64_t o0 = ru64(h, umgr + 0x1D8u), o1 = ru64(h, umgr + 0x1E0u);
            int no = (o1 >= o0 && (o1 - o0) < 0x40000ULL) ? (int)((o1 - o0) / 0x20u) : 0;
            for (int i = 0; i < no && i < 256; ++i) {
                uint64_t obj = ru64(h, o0 + (uint64_t)i * 0x20u + 8u);
                if (!obj) continue;
                uint8_t d0 = 0;
                if (rmem(h, obj + 0x8D0u, &d0, 1) && ((d0 >> 2) & 1u)) continue; /* hidden */
                uint32_t kind = ru32(h, obj + 0x794u);
                if (kind < 2u || kind > 4u) continue;
                int okx = 0, oky = 0;
                float ox = rf32(h, obj + 0x680u, &okx);
                float oy = rf32(h, obj + 0x688u, &oky);
                if (!okx || !oky || !isfinite(ox) || !isfinite(oy) || fabsf(ox) > 50000.0f || fabsf(oy) > 50000.0f)
                    continue;

                if (kind == 2u) {
                    /* Garrison / Command Post / Town / Fort / Watchtower / Bridge / Siege Weapon */
                    uint32_t fac = ru32(h, obj + 0x798u); /* 1=Player, 2=Ally, 3/4=Enemy, 0=Neutral */
                    uint8_t f920 = 0;
                    rmem(h, obj + 0x920u, &f920, 1);
                    int is_hq = (f920 & 1u) != 0;
                    if (fac == 1u || fac == 2u) {
                        if (is_hq) add_mappin_r(st->bat_hq_a, &st->bat_hq_a_cnt, MAX_BAT_HQ, ox, oy, 20.0f);
                        else add_mappin_r(st->bat_base_a, &st->bat_base_a_cnt, MAX_BAT_BASE, ox, oy, 25.0f);
                    } else if (fac == 3u || fac == 4u) {
                        if (is_hq) add_mappin_r(st->bat_hq_e, &st->bat_hq_e_cnt, MAX_BAT_HQ, ox, oy, 20.0f);
                        else add_mappin_r(st->bat_base_e, &st->bat_base_e_cnt, MAX_BAT_BASE, ox, oy, 25.0f);
                    } else {
                        uint32_t gsub = ru32(h, obj + 0x928u);
                        uint8_t sk = (gsub == 1u) ? 1u : ((gsub == 3u) ? 2u : 0u);
                        add_mappin_sub(st->bat_struct, &st->bat_struct_cnt, MAX_BAT_STRUCT, ox, oy, 25.0f, sk);
                    }
                } else if (kind == 3u) {
                    /* Stage Collectibles / Items / Treasure Chests */
                    uint32_t itype = ru32(h, obj + 0x9A0u);
                    if (itype == 1u || itype == 2u || itype == 4u) {
                        add_mappin_r(st->bat_col, &st->bat_col_cnt, MAX_BAT_COL, ox, oy, 20.0f);
                    }
                } else if (kind == 4u) {
                    /* Barricades / Gimmicks / Obstacles / Traps */
                    uint32_t gsub = ru32(h, obj + 0x928u);
                    if (gsub != 2u) {
                        add_mappin_sub(st->bat_struct, &st->bat_struct_cnt, MAX_BAT_STRUCT, ox, oy, 25.0f, 3u);
                    }
                }
            }

            /* Flag only the single closest enemy squad guarding each Enemy Command Post as Stage Boss */
            for (int i = 0; i < st->stage_enemy_count; ++i) st->stage_enemies[i].is_boss = 0u;
            for (int hq = 0; hq < st->bat_hq_e_cnt; ++hq) {
                int best_i = -1;
                float best_d2 = 360.0f * 360.0f;
                for (int i = 0; i < st->stage_enemy_count; ++i) {
                    float dx = st->stage_enemies[i].x - st->bat_hq_e[hq].x;
                    float dy = st->stage_enemies[i].y - st->bat_hq_e[hq].y;
                    float d2 = dx * dx + dy * dy;
                    if (d2 < best_d2) {
                        best_d2 = d2;
                        best_i = i;
                    }
                }
                if (best_i >= 0) st->stage_enemies[best_i].is_boss = 1u;
            }
        }
    } else {
        st->valor_pts = 0;
        st->valor_gauge = 0;
        st->stage_timer_frames = 0;
        st->stage_clock_frames = 0;
        st->stage_elapsed_real = 0;
        st->stage_limit_mins = 0;
        st->cached_smgr_ptr = 0;
        st->stage_player_units = 0;
        st->stage_enemy_units = 0;
    }

    /* Apply any queued Active Pinned Quest change directly to SAVE_BUF + 0x4231A0 */
    int force_heavy = 0;
    if (st->pending_pin_write && h->write_memory) {
        int32_t new_qid = st->pending_pin_qid;
        if (new_qid == -1 || (new_qid > 0 && new_qid < MAX_QUESTS && st->quest_status[new_qid] == 2u)) {
            if (h->write_memory(h->userdata, save_buf + SAVE_PINNED_QUEST, &new_qid, sizeof(new_qid))) {
                st->pinned_quest_id = new_qid;
                force_heavy = 1;
            }
        }
        st->pending_pin_write = 0;
    }

    /* Execute any queued Overworld Fast Travel warp (verified 0x205ff0 state write) */
    if (st->pending_ft_write && h->write_memory) {
        if (!st->in_stage && fmgr) {
            if (perform_fast_travel(st, h, fmgr, (int)st->pending_ft_tid)) {
                force_heavy = 1;
            }
        }
        st->pending_ft_write = 0;
        st->pending_ft_tid = 0;
    }
    if (st->ft_toast_ticks > 0) st->ft_toast_ticks--;

    /* Execute any queued Inventory / Gear / Tactics / Squad live memory edit */
    if (st->pending_op != UO_OP_NONE) {
        if (execute_pending_op(st, h, save_buf)) {
            force_heavy = 1;
        }
    }
    if (st->edit_toast_ticks > 0) st->edit_toast_ticks--;

    /* Heavy table scan throttled to 4 Hz (every 15 ticks) */
    uint64_t tick = h->get_tick ? h->get_tick(h->userdata) : (st->last_heavy_tick + 15);
    if (force_heavy || st->last_heavy_tick == 0 || tick >= st->last_heavy_tick + 15 || tick < st->last_heavy_tick) {
        sample_heavy(st, h, save_buf);
        sample_overworld_pins(st, h, save_buf, fmgr);
        st->last_heavy_tick = tick;
    }

    /* ---------- Publish Header & Overview ---------- */
    pub_i(h, "in_game", 1);
    pub_i(h, "in_stage", st->in_stage);
    pub_i(h, "battle_auto", (st->in_stage && st->auto_battle) ? 1 : 0);
    pub_i(h, "gold", (int64_t)st->gold);
    pub_i(h, "honors", (int64_t)st->honors);
    pub_i(h, "fame", (int64_t)st->fame);
    pub_i(h, "shards", (int64_t)st->divine_shards);
    pub_i(h, "coliseum", (int64_t)st->coliseum_coins);
    pub_i(h, "valor", (int64_t)st->valor_pts);
    pub_i(h, "valor_gauge", (int64_t)st->valor_gauge);
    pub_i(h, "ready_convs", (int64_t)st->ready_conv_count);
    pub_i(h, "promotable", (int64_t)st->promotable_count);
    pub_i(h, "active_quests", (int64_t)st->active_quest_count);
    pub_i(h, "recruited_unique", (int64_t)st->unique_recruited_count);

    char gstr[24];
    format_num(st->gold, gstr, sizeof(gstr));
    pub_sf(h, "hdr.gold", "%s G", gstr);
    pub_sf(h, "hdr.honors", "%u", (unsigned)st->honors);
    pub_sf(h, "hdr.renown", "%s · %u", UO_RANK_LETTER[st->renown_rank], (unsigned)st->fame);
    pub_sf(h, "hdr.shards", "%u", (unsigned)st->divine_shards);
    pub_s(h, "hdr.spoiler_pill", st->hide_spoilers ? "Spoilers: Off" : "Spoilers: On");

    if (st->in_stage) {
        char clk[24];
        format_stage_clock(st, clk, sizeof(clk));
        pub_sf(h, "hdr.status", "Stage Battle  ·  Valor %u/10 (%u%%)  ·  Time %s  ·  %d Ally vs %d Enemy",
               (unsigned)st->valor_pts, (unsigned)st->valor_gauge, clk,
               st->stage_player_units, st->stage_enemy_units);
        pub_sf(h, "ov.mode_title", "Live Stage Battle  ·  Valor %u/10", (unsigned)st->valor_pts);
        pub_sf(h, "ov.mode_sub", "Gauge %u%%  ·  Time %s  ·  Units: %d Ally vs %d Enemy",
               (unsigned)st->valor_gauge, clk, st->stage_player_units, st->stage_enemy_units);
    } else {
        if (st->has_pos) {
            pub_sf(h, "hdr.status", "%s  ·  %02d:%02d %s  ·  Pos (%.0f, %.0f)",
                   uo_region_name(st, st->current_region), st->clock_hour, st->clock_min,
                   st->is_night ? "Night" : "Day", (double)st->pos_x, (double)st->pos_y);
            pub_sf(h, "ov.mode_title", "Overworld: %s  ·  %02d:%02d %s",
                   uo_region_name(st, st->current_region), st->clock_hour, st->clock_min,
                   st->is_night ? "Night" : "Day");
            pub_sf(h, "ov.mode_sub", "Pos (%.0f, %.0f)  ·  %d Active Squads  ·  %d/%d Unique Allies",
                   (double)st->pos_x, (double)st->pos_y, st->active_squad_count,
                   st->unique_recruited_count, UO_HERO_COUNT);
        } else {
            pub_sf(h, "hdr.status", "%s  ·  %02d:%02d %s",
                   uo_region_name(st, st->current_region), st->clock_hour, st->clock_min,
                   st->is_night ? "Night" : "Day");
            pub_sf(h, "ov.mode_title", "Overworld: %s  ·  %02d:%02d %s",
                   uo_region_name(st, st->current_region), st->clock_hour, st->clock_min,
                   st->is_night ? "Night" : "Day");
            pub_sf(h, "ov.mode_sub", "%d Active Squads  ·  %d Total Allies (%d Unique)",
                   st->active_squad_count, st->char_count, st->unique_recruited_count);
        }
    }

    /* Overview protagonist / squad 1 leader portrait */
    {
        uint16_t ov_nid = 2u; /* Alain */
        if (st->squads[0].leader_char_idx >= 0 && st->squads[0].leader_char_idx < st->char_count) {
            uint16_t lnid = st->chars[st->squads[0].leader_char_idx].name_id;
            if (lnid > 0 && lnid < MAX_CHARA_IMGS && st->chara_img[lnid][0]) ov_nid = lnid;
        }
        pub_portrait(st, h, "ov.img", "ov.has_img", ov_nid, 1);
    }

    /* Renown progress bar 0..100 */
    uint32_t rprev = UO_RANK_PREV[st->renown_rank];
    uint32_t rnext = UO_RANK_NEXT[st->renown_rank];
    int rpct = 100;
    if (st->renown_rank < 5 && rnext > rprev) {
        rpct = (int)(((st->fame - rprev) * 100u) / (rnext - rprev));
        if (rpct < 0) rpct = 0;
        if (rpct > 100) rpct = 100;
    }
    pub_i(h, "ov.renown_pct", rpct);
    pub_sf(h, "ov.renown_txt", "Rank %s (%u/%u)  ·  %s",
           UO_RANK_LETTER[st->renown_rank], (unsigned)st->fame, (unsigned)rnext,
           UO_RANK_UNLOCK[st->renown_rank]);

    /* Overview Next Steps */
    if (st->ready_conv_count > 0)
        pub_sf(h, "ov.next0", "Rapport: %d conversations ready on map - open Rapport tab.", st->ready_conv_count);
    else
        pub_s(h, "ov.next0", "Rapport: None waiting - dine at taverns or battle in squads.");

    if (st->renown_rank >= 3 && st->promotable_count > 0)
        pub_sf(h, "ov.next1", "Promote: %d allies ready at Fort (%u Honors available).",
               st->promotable_count, (unsigned)st->honors);
    else
        pub_sf(h, "ov.next1", "Promote: %u Renown to Rank B (unlocks +1 AP / +1 PP).",
               (st->fame < 1750u) ? (unsigned)(1750u - st->fame) : 0u);

    if (st->pinned_quest_id > 0 && st->pinned_quest_id < MAX_QUESTS) {
        char qt[64];
        uo_quest_title(st, st->pinned_quest_id, qt, sizeof(qt));
        pub_sf(h, "ov.next2", "Quests: %d Active  ·  %d Done  ·  Pinned: %s",
               st->active_quest_count, st->completed_quest_count, qt);
    } else {
        pub_sf(h, "ov.next2", "Quests: %d Active  ·  %d Completed  ·  No Pinned Quest",
               st->active_quest_count, st->completed_quest_count);
    }
    pub_sf(h, "ov.next3", "Roster: %d/%d Unique Allies  ·  %d Items, %d Gear Pieces",
           st->unique_recruited_count, UO_HERO_COUNT, st->item_types, st->equip_count);

    /* Optionally hide top-screen minimap while bottom-screen map is open */
    apply_top_minimap_hide(st, h, reloc, smgr);

    /* Publish all sub-pages */
    publish_map_page(st, h);
    publish_battle_page(st, h);
    publish_squad_page(st, h);
    publish_allies_page(st, h);
    publish_rapport_page(st, h);
    publish_quests_page(st, h);
    publish_guide_page(st, h);
}

static void uo_tick(void *inst, const EdenDsmodHostApi *host) {
    /* Only restore the top-screen minimap and quest HUD when the second screen is actually off.
     * Query __aux_present first (1 while active, 0 when hidden) so hosts that throttle sample()
     * relative to tick() never unhide the minimap mid-frame and cause flickering. */
    UoState *st = (UoState *)inst;
    if (!st || !host) return;
    int64_t aux_present = host->get_i64 ? host->get_i64(host->userdata, "__aux_present", -1) : -1;
    if (aux_present > 0) {
        st->ticks_since_sample = 0;
        return;
    }
    if (aux_present == 0) {
        if (st->fl_hidden_ptr || st->clk_hidden_ptr || st->wi_hidden_ptr || st->st_hidden_ptr ||
            st->fl_form_ptr || st->clk_form_ptr || st->wi_form_ptr || st->st_form_ptr ||
            st->qi_moved) {
            restore_top_hud(st, host);
        }
        return;
    }
    /* Fallback for older hosts without __aux_present: wait 60 ticks (~1s) with no sample. */
    if (++st->ticks_since_sample == 60) {
        restore_top_hud(st, host);
    }
}

/* ---------- Action extension ---------- */
static void uo_ext_configure(void *inst, const EdenDsmodHostExtensions *ext) {
    (void)inst;
    (void)ext;
}

/* ---------- Thread-safe RomFS Asset Cache (HD Map + 34 Real In-Game Map Icons) ---------- */
typedef struct UoIconSpec {
    const char *name;
    uint8_t sheet_id;
    uint16_t rx, ry, rw, rh;
    uint32_t tint_rgb;
    uint32_t badge_rgb;
} UoIconSpec;

typedef struct UoSheetSpec {
    const char *fname;
    int tex_idx;
} UoSheetSpec;

enum {
    UO_SHEET_FIELD_1 = 0,
    UO_SHEET_FIELD_2 = 1,
    UO_SHEET_FIELD_5 = 2,
    UO_SHEET_FIELD_14 = 3,
    UO_SHEET_IFACE_0 = 4,
    UO_SHEET_IFACE_5 = 5,
    UO_SHEET_IFACE_17 = 6,
    UO_SHEET_BAT_0 = 7,
    UO_SHEET_BAT_1 = 8,
    UO_SHEET_COUNT = 9,
};

static const UoSheetSpec UO_ICON_SHEETS[UO_SHEET_COUNT] = {
    {"Interface_Field.ftx",     1},  /* 0: Treasure Chest */
    {"Interface_Field.ftx",     2},  /* 1: Pink Rapport Heart */
    {"Interface_Field.ftx",     5},  /* 2: Gold Town/City/Fort/Quarry/Smith/BlackMkt/Quests */
    {"Interface_Field.ftx",    14},  /* 3: Alain's Blue-Gem Compass Dagger */
    {"Interface.ftx",           0},  /* 4: Coliseum/Harbor Anchor/Crossed Swords/Gold Star */
    {"Interface.ftx",           5},  /* 5: Battle HQ/Squads/Boss/Shield */
    {"Interface.ftx",          17},  /* 6: Cathedral/Gate/Sanctuary/Ruins/Cemetery/Bridge/Camp/etc */
    {"Interface_Battle_00.ftx", 0},  /* 7: Watchtower Crossbow */
    {"Interface_Battle_00.ftx", 1},  /* 8: Siege Catapult */
};

static const UoIconSpec UO_ICON_SPECS[] = {
    /* Overworld Settlements & Hubs */
    {"town",           UO_SHEET_FIELD_5,  111,  329,  77,  82, 0x000000u, 0x000000u},
    {"town_del",       UO_SHEET_FIELD_5,  111,  329,  77,  82, 0x000000u, 0xFFAA28u},
    {"city",           UO_SHEET_FIELD_5,  784,  289,  81,  85, 0x000000u, 0x000000u},
    {"city_del",       UO_SHEET_FIELD_5,  784,  289,  81,  85, 0x000000u, 0xFFAA28u},
    {"harbor",         UO_SHEET_IFACE_0, 1609,  979, 106, 126, 0x000000u, 0x000000u},
    {"harbor_del",     UO_SHEET_IFACE_0, 1609,  979, 106, 126, 0x000000u, 0xFFAA28u},
    {"fort",           UO_SHEET_FIELD_5,  784,  384,  57,  82, 0x000000u, 0x000000u},
    {"coliseum",       UO_SHEET_IFACE_0,    4, 1210, 136, 135, 0x000000u, 0x000000u},
    {"cathedral",      UO_SHEET_IFACE_17, 636,    1,  24,  18, 0xFFE28Au, 0x000000u},
    /* Overworld Landmarks & Services (all previously missing/merged icons!) */
    {"ruins",          UO_SHEET_IFACE_17, 588,  360,  28,  27, 0xC8BFA8u, 0x000000u},
    {"quarry",         UO_SHEET_FIELD_5,  884,  146,  78,  88, 0x000000u, 0x000000u},
    {"gate",           UO_SHEET_IFACE_17, 515,    4,  29,  32, 0xE6B87Au, 0x000000u},
    {"checkpoint",     UO_SHEET_IFACE_17, 470,  107,  36,  31, 0xF0A854u, 0x000000u},
    {"bridge",         UO_SHEET_IFACE_17, 499,  407,  27,  31, 0xE4C684u, 0x000000u},
    {"sanctuary",      UO_SHEET_IFACE_17, 470,   63,  33,  36, 0x7AE8A8u, 0x000000u},
    {"carving",        UO_SHEET_IFACE_17, 450,  240,  36,  35, 0x70D8FFu, 0x000000u},
    {"monument",       UO_SHEET_IFACE_17, 636,    1,  24,  18, 0x8CE8FFu, 0x000000u},
    {"smith",          UO_SHEET_FIELD_5,  495,  283,  82,  68, 0x000000u, 0x000000u},
    {"blackmkt",       UO_SHEET_FIELD_5,  392,  283,  92, 101, 0x000000u, 0x000000u},
    {"stonecircle",    UO_SHEET_IFACE_17, 450,  240,  36,  35, 0xC694FFu, 0x000000u},
    {"cemetery",       UO_SHEET_IFACE_17, 619,  335,  19,  18, 0xC4CCE8u, 0x000000u},
    /* Overworld Quests, Rapport, Collectibles & Player */
    {"quest",          UO_SHEET_IFACE_0,  271, 1148, 121, 124, 0x000000u, 0x000000u},
    {"quest_npc",      UO_SHEET_FIELD_5,  246,  318,  37,  53, 0x000000u, 0x000000u},
    {"pinned_quest",   UO_SHEET_IFACE_0,  471, 1348,  59,  52, 0x000000u, 0x000000u},
    {"rapport",        UO_SHEET_FIELD_2,  105,  129,  36,  31, 0x000000u, 0x000000u},
    {"collect",        UO_SHEET_FIELD_1,    2,    2,  39,  37, 0x000000u, 0x000000u},
    {"player",         UO_SHEET_FIELD_14, 169,    4,  88, 141, 0x000000u, 0x000000u},
    /* Stage Battle Icons */
    {"bat_hq_ally",    UO_SHEET_IFACE_5,  708,  514,  38,  64, 0x000000u, 0x000000u},
    {"bat_hq_enemy",   UO_SHEET_IFACE_5,  702,  450,  43,  37, 0x000000u, 0x000000u},
    {"bat_base_ally",  UO_SHEET_IFACE_5,  342,  576,  39,  40, 0x000000u, 0x000000u},
    {"bat_base_enemy", UO_SHEET_IFACE_17, 584,  282,  25,  27, 0xFF6666u, 0x000000u},
    {"bat_watchtower", UO_SHEET_BAT_0,    103,  142,  35,  44, 0x000000u, 0x000000u},
    {"bat_catapult",   UO_SHEET_BAT_1,      3,    1,  45,  38, 0x000000u, 0x000000u},
    {"bat_camp",       UO_SHEET_IFACE_17, 499,  332,  29,  38, 0xFFB058u, 0x000000u},
    {"bat_ally",       UO_SHEET_IFACE_5,   62,  568,  52,  48, 0x000000u, 0x000000u},
    {"bat_enemy",      UO_SHEET_IFACE_5,    4,  620,  36,  44, 0x000000u, 0x000000u},
    {"bat_boss",       UO_SHEET_IFACE_5,  744,  576,  42,  34, 0x000000u, 0x000000u},
};

#define UO_ICON_COUNT ((int)(sizeof(UO_ICON_SPECS) / sizeof(UO_ICON_SPECS[0])))
#define UO_ICON_SIZE  64u

static volatile int g_asset_lock = 0;
static uint8_t *g_minimap_rgba = 0;
static uint32_t g_minimap_w = 0, g_minimap_h = 0;
static uint8_t *g_icon_rgba[UO_ICON_COUNT];
static uint8_t g_sheet_done[UO_SHEET_COUNT];

static void uo_asset_lock(void) {
    while (__sync_lock_test_and_set(&g_asset_lock, 1)) {
        /* spin briefly */
    }
}
static void uo_asset_unlock(void) {
    __sync_lock_release(&g_asset_lock);
}

static int uo_ensure_minimap_cached(const EdenDsmodHostApi *host) {
    if (g_minimap_rgba && g_minimap_w > 0 && g_minimap_h > 0) return 1;
    uint32_t w = 0, ht = 0;
    uint8_t *rgba = 0;
    if (!uo_load_cpk_ftx_rgba(host, "Unicorn.CPK", "GUI", "Minimap_BG.ftx", &w, &ht, &rgba)) return 0;
    g_minimap_rgba = rgba;
    g_minimap_w = w;
    g_minimap_h = ht;
    return 1;
}

static int uo_find_icon_idx(const char *name) {
    for (int i = 0; i < UO_ICON_COUNT; ++i) {
        if (strcmp(UO_ICON_SPECS[i].name, name) == 0) return i;
    }
    return -1;
}

static EdenDsmodBool uo_load_image(void *inst, const EdenDsmodHostApi *host, const char *key,
                                   void *receiver, EdenDsmodImageSink sink) {
    (void)inst;
    if (!host || !key || !sink) return 0;
    const char *sub = (strncmp(key, "module:", 7) == 0) ? (key + 7) : key;

    if (strcmp(sub, "uo/minimap_bg") == 0 || strcmp(sub, "uo/ow_map_hd") == 0) {
        int want_hd = (strcmp(sub, "uo/ow_map_hd") == 0);
        uint32_t sw = 0, sh = 0;
        uint8_t *copy = 0;
        uo_asset_lock();
        if (uo_ensure_minimap_cached(host)) {
            sw = g_minimap_w;
            sh = g_minimap_h;
            if (!want_hd) {
                copy = (uint8_t *)malloc((size_t)sw * sh * 4u);
                if (copy) memcpy(copy, g_minimap_rgba, (size_t)sw * sh * 4u);
            } else {
                copy = uo_crop_upscale_sharpen_rgba(g_minimap_rgba, sw, sh,
                                                    0.0f, 0.0f, (float)sw, (float)sh,
                                                    2560u, 1440u, 0.65f, 0);
                sw = 2560u;
                sh = 1440u;
            }
        }
        uo_asset_unlock();
        if (copy) {
            sink(receiver, sw, sh, copy, (size_t)sw * sh * 4u);
            free(copy);
            return 1;
        }
        return 0;
    } else if (strncmp(sub, "uo/bat_bg/", 10) == 0) {
        int bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;
        if (sscanf(sub + 10, "%d_%d_%d_%d", &bx0, &by0, &bx1, &by1) != 4) return 0;
        if (bx0 < 0) bx0 = 0;
        if (by0 < 0) by0 = 0;
        if (bx1 > 1920) bx1 = 1920;
        if (by1 > 1080) by1 = 1080;
        if (bx1 <= bx0 + 8 || by1 <= by0 + 8) return 0;

        /* Map Y is flipped (top edge = 1080, bottom edge = 0) -> top-down image Y */
        float img_y0 = 1080.0f - (float)by1;
        float img_y1 = 1080.0f - (float)by0;
        uint8_t *tile = 0;
        uo_asset_lock();
        if (uo_ensure_minimap_cached(host)) {
            float sx0 = (float)bx0 * ((float)g_minimap_w / 1920.0f);
            float sx1 = (float)bx1 * ((float)g_minimap_w / 1920.0f);
            float sy0 = img_y0 * ((float)g_minimap_h / 1080.0f);
            float sy1 = img_y1 * ((float)g_minimap_h / 1080.0f);
            tile = uo_crop_upscale_sharpen_rgba(g_minimap_rgba, g_minimap_w, g_minimap_h,
                                                sx0, sy0, sx1, sy1,
                                                1000u, 600u, 0.85f, 1);
        }
        uo_asset_unlock();
        if (tile) {
            sink(receiver, 1000u, 600u, tile, (size_t)1000u * 600u * 4u);
            free(tile);
            return 1;
        }
        return 0;
    } else if (strncmp(sub, "uo/icon/", 8) == 0) {
        int idx = uo_find_icon_idx(sub + 8);
        if (idx < 0) return 0;
        uint8_t *out = 0;
        uo_asset_lock();
        uint8_t sid = UO_ICON_SPECS[idx].sheet_id;
        if (!g_sheet_done[sid]) {
            g_sheet_done[sid] = 1u;
            uint32_t sw = 0, sh = 0;
            uint8_t *sheet = 0;
            if (uo_load_cpk_ftx_tex_rgba(host, "Unicorn.CPK", "GUI",
                                         UO_ICON_SHEETS[sid].fname, UO_ICON_SHEETS[sid].tex_idx,
                                         &sw, &sh, &sheet)) {
                /* Pre-crop every icon belonging to this sheet, then free the big sheet immediately */
                for (int k = 0; k < UO_ICON_COUNT; ++k) {
                    if (UO_ICON_SPECS[k].sheet_id != sid || g_icon_rgba[k]) continue;
                    g_icon_rgba[k] = uo_crop_icon_square_rgba(
                        sheet, sw, sh,
                        UO_ICON_SPECS[k].rx, UO_ICON_SPECS[k].ry,
                        UO_ICON_SPECS[k].rw, UO_ICON_SPECS[k].rh,
                        UO_ICON_SIZE, UO_ICON_SPECS[k].tint_rgb, UO_ICON_SPECS[k].badge_rgb);
                }
                free(sheet);
            }
        }
        if (g_icon_rgba[idx]) {
            size_t bsz = (size_t)UO_ICON_SIZE * UO_ICON_SIZE * 4u;
            out = (uint8_t *)malloc(bsz);
            if (out) memcpy(out, g_icon_rgba[idx], bsz);
        }
        uo_asset_unlock();
        if (out) {
            sink(receiver, UO_ICON_SIZE, UO_ICON_SIZE, out, (size_t)UO_ICON_SIZE * UO_ICON_SIZE * 4u);
            free(out);
            return 1;
        }
        return 0;
    } else if (strncmp(sub, "uo/portrait/", 12) == 0) {
        uint32_t w = 0, ht = 0;
        uint8_t *rgba = 0;
        if (uo_load_cpk_portrait_rgba(host, sub + 12, &w, &ht, &rgba)) {
            sink(receiver, w, ht, rgba, (size_t)w * ht * 4u);
            free(rgba);
            return 1;
        }
    }
    return 0;
}

static EdenDsmodBool uo_on_action(void *inst, const char *action, int64_t arg) {
    UoState *st = (UoState *)inst;
    if (!st || !action) return 0;

    if (strcmp(action, "squad_select") == 0) {
        if (arg >= 0 && arg < MAX_SQUADS) {
            st->sel_squad = (int)arg;
            st->sq_swap_mode = 0;
            st->sq_bench_mode = 0;
            return 1;
        }
    } else if (strcmp(action, "squad_view_toggle") == 0) {
        st->squad_view = st->squad_view ? 0 : 1;
        st->sq_swap_mode = 0;
        st->sq_bench_mode = 0;
        return 1;
    } else if (strcmp(action, "squad_view") == 0) {
        st->squad_view = (arg != 0) ? 1 : 0;
        return 1;
    } else if (strcmp(action, "sq_slot_tap") == 0) {
        if (arg >= 0 && arg < 6) {
            int s = (int)arg;
            if (st->sq_swap_mode && s != st->sq_sel_slot) {
                st->pending_op = UO_OP_SQ_SWAP;
                st->pending_a = st->sel_squad;
                st->pending_b = st->sq_sel_slot;
                st->pending_c = s;
                st->sq_swap_mode = 0;
                return 1;
            }
            st->sq_sel_slot = s;
            st->sq_swap_mode = 0;
            st->sq_bench_mode = 0;
            int ci = st->squads[st->sel_squad].slot_char_idx[s];
            if (ci >= 0 && ci < st->char_count) {
                st->edit_char_idx = ci;
                st->gear_bag_page = 0;
                st->tac_page = 0;
                st->tac_sel_row = 0;
            }
            return 1;
        }
    } else if (strcmp(action, "sq_swap_toggle") == 0) {
        st->sq_swap_mode = st->sq_swap_mode ? 0 : 1;
        st->sq_bench_mode = 0;
        return 1;
    } else if (strcmp(action, "sq_make_leader") == 0) {
        st->pending_op = UO_OP_SQ_LEADER;
        st->pending_a = st->sel_squad;
        st->pending_b = st->sq_sel_slot;
        return 1;
    } else if (strcmp(action, "sq_remove") == 0) {
        st->pending_op = UO_OP_SQ_REMOVE;
        st->pending_a = st->sel_squad;
        st->pending_b = st->sq_sel_slot;
        return 1;
    } else if (strcmp(action, "sq_bench_open") == 0) {
        st->sq_bench_mode = st->sq_bench_mode ? 0 : 1;
        st->sq_bench_page = 0;
        st->sq_swap_mode = 0;
        return 1;
    } else if (strcmp(action, "sq_bench_page") == 0) {
        st->sq_bench_page += (int)arg;
        if (st->sq_bench_page < 0) st->sq_bench_page = 0;
        return 1;
    } else if (strcmp(action, "sq_bench_pick") == 0) {
        if (arg >= 0 && arg < BENCH_PICK_ROWS) {
            int ci = st->sq_bench_row_ci[(int)arg];
            if (ci >= 0) {
                st->pending_op = UO_OP_SQ_ADD_BENCH;
                st->pending_a = st->sel_squad;
                st->pending_b = st->sq_sel_slot;
                st->pending_c = ci;
                return 1;
            }
        }
        return 0;
    } else if (strcmp(action, "sq_opt_grid") == 0) {
        st->pending_op = UO_OP_OPT_SQ_ARRANGE;
        st->pending_a = st->sel_squad;
        return 1;
    } else if (strcmp(action, "sq_opt_full") == 0) {
        st->pending_op = UO_OP_OPT_SQ_FULL;
        st->pending_a = st->sel_squad;
        return 1;
    } else if (strcmp(action, "sq_opt_gear") == 0) {
        st->pending_op = UO_OP_OPT_SQUAD_GEAR;
        st->pending_a = st->sel_squad;
        return 1;
    } else if (strcmp(action, "sq_edit_hero") == 0) {
        const LiveSquad *sq = &st->squads[st->sel_squad];
        int ci = (st->sq_sel_slot >= 0 && st->sq_sel_slot < 6) ? sq->slot_char_idx[st->sq_sel_slot] : -1;
        if (ci >= 0 && ci < st->char_count) {
            st->edit_char_idx = ci;
            st->ally_mode = (arg == 2) ? 2 : 1;
            st->gear_sel_slot = 0;
            st->gear_bag_page = 0;
            st->tac_page = 0;
            st->tac_sel_row = 0;
            return 1;
        }
        return 0;
    } else if (strcmp(action, "ally_mode") == 0) {
        if (arg >= 0 && arg <= 3) {
            st->ally_mode = (int)arg;
            st->gear_bag_page = 0;
            return 1;
        }
    } else if (strcmp(action, "hero_step") == 0) {
        if (st->char_count > 0) {
            st->edit_char_idx = (st->edit_char_idx + (int)arg + st->char_count) % st->char_count;
            st->gear_bag_page = 0;
            st->tac_page = 0;
            st->tac_sel_row = 0;
            return 1;
        }
    } else if (strcmp(action, "gear_slot") == 0) {
        if (arg >= 0 && arg < 4) {
            st->gear_sel_slot = (int)arg;
            st->gear_bag_page = 0;
            return 1;
        }
    } else if (strcmp(action, "gear_bag_page") == 0) {
        st->gear_bag_page += (int)arg;
        if (st->gear_bag_page < 0) st->gear_bag_page = 0;
        return 1;
    } else if (strcmp(action, "gear_equip_row") == 0) {
        if (arg >= 0 && arg < GEAR_BAG_ROWS) {
            int bi = st->gear_row_bag[(int)arg];
            if (bi >= 0) {
                st->pending_op = UO_OP_EQUIP;
                st->pending_a = st->edit_char_idx;
                st->pending_b = st->gear_sel_slot;
                st->pending_c = bi;
                return 1;
            }
        }
        return 0;
    } else if (strcmp(action, "gear_unequip") == 0) {
        st->pending_op = UO_OP_UNEQUIP;
        st->pending_a = st->edit_char_idx;
        st->pending_b = st->gear_sel_slot;
        return 1;
    } else if (strcmp(action, "gear_opt_hero") == 0) {
        st->pending_op = UO_OP_OPT_HERO_GEAR;
        st->pending_a = st->edit_char_idx;
        return 1;
    } else if (strcmp(action, "tac_row_sel") == 0) {
        if (arg >= 0 && arg < TAC_PAGE_ROWS) {
            st->tac_sel_row = st->tac_page * 4 + (int)arg;
            return 1;
        }
    } else if (strcmp(action, "tac_page_toggle") == 0) {
        st->tac_page = st->tac_page ? 0 : 1;
        st->tac_sel_row = st->tac_page * 4;
        return 1;
    } else if (strcmp(action, "tac_move") == 0) {
        st->pending_op = UO_OP_TAC_MOVE;
        st->pending_a = st->edit_char_idx;
        st->pending_b = st->tac_sel_row;
        st->pending_c = (arg < 0) ? -1 : 1;
        return 1;
    } else if (strcmp(action, "tac_toggle") == 0) {
        st->pending_op = UO_OP_TAC_TOGGLE;
        st->pending_a = st->edit_char_idx;
        st->pending_b = st->tac_sel_row;
        return 1;
    } else if (strcmp(action, "tac_skill") == 0) {
        st->pending_op = UO_OP_TAC_CYCLE_SKILL;
        st->pending_a = st->edit_char_idx;
        st->pending_b = st->tac_sel_row;
        return 1;
    } else if (strcmp(action, "tac_cond") == 0) {
        st->pending_op = UO_OP_TAC_CYCLE_COND;
        st->pending_a = st->edit_char_idx;
        st->pending_b = st->tac_sel_row;
        st->pending_c = (arg != 0) ? 1 : 0;
        return 1;
    } else if (strcmp(action, "tac_clear") == 0) {
        st->pending_op = UO_OP_TAC_CLEAR;
        st->pending_a = st->edit_char_idx;
        st->pending_b = st->tac_sel_row;
        return 1;
    } else if (strcmp(action, "tac_opt_hero") == 0) {
        st->pending_op = UO_OP_OPT_HERO_TAC;
        st->pending_a = st->edit_char_idx;
        return 1;
    } else if (strcmp(action, "inv_cat") == 0) {
        if (arg >= 0 && arg <= 3) {
            st->inv_cat = (int)arg;
            st->inv_page = 0;
            st->inv_sel_row = 0;
            return 1;
        }
    } else if (strcmp(action, "inv_page") == 0) {
        st->inv_page += (int)arg;
        if (st->inv_page < 0) st->inv_page = 0;
        st->inv_sel_row = 0;
        return 1;
    } else if (strcmp(action, "inv_sel") == 0) {
        if (arg >= 0 && arg < INV_ROWS) {
            st->inv_sel_row = (int)arg;
            return 1;
        }
    } else if (strcmp(action, "inv_equip_sel") == 0) {
        int bi = st->inv_row_bag[st->inv_sel_row];
        if (bi >= 0 && st->edit_char_idx >= 0 && st->edit_char_idx < st->char_count) {
            const LiveChar *hc = &st->chars[st->edit_char_idx];
            if (hc->cls < 80u) {
                uint8_t icat = st->items[st->bag[bi].iid].cat;
                int pick_slot = -1;
                for (int s = 0; s < 4; ++s) {
                    if (uo_class_slot_cat(&st->classes[hc->cls], s) == icat) {
                        if (hc->equip_uid[s] == 0u) { pick_slot = s; break; }
                        if (pick_slot < 0) pick_slot = s;
                    }
                }
                if (pick_slot >= 0) {
                    st->pending_op = UO_OP_EQUIP;
                    st->pending_a = st->edit_char_idx;
                    st->pending_b = pick_slot;
                    st->pending_c = bi;
                    return 1;
                }
            }
        }
        return 0;
    } else if (strcmp(action, "inv_opt_all") == 0) {
        st->pending_op = UO_OP_OPT_ALL_GEAR;
        return 1;
    } else if (strcmp(action, "ally_filter") == 0) {
        if (arg >= 0 && arg <= 3) { st->ally_filter = (int)arg; st->ally_page = 0; st->ally_sel_row = 0; return 1; }
    } else if (strcmp(action, "ally_page") == 0) {
        st->ally_page += (int)arg;
        if (st->ally_page < 0) st->ally_page = 0;
        st->ally_sel_row = 0;
        return 1;
    } else if (strcmp(action, "ally_select") == 0) {
        if (arg >= 0 && arg < ALLY_ROWS) { st->ally_sel_row = (int)arg; return 1; }
    } else if (strcmp(action, "rapport_filter") == 0) {
        if (arg >= 0 && arg <= 2) { st->rapport_filter = (int)arg; st->rapport_page = 0; return 1; }
    } else if (strcmp(action, "rapport_page") == 0) {
        st->rapport_page += (int)arg;
        if (st->rapport_page < 0) st->rapport_page = 0;
        return 1;
    } else if (strcmp(action, "quest_filter") == 0) {
        if (arg >= 0 && arg <= 3) { st->quest_filter = (int)arg; st->quest_page = 0; return 1; }
    } else if (strcmp(action, "quest_page") == 0) {
        st->quest_page += (int)arg;
        if (st->quest_page < 0) st->quest_page = 0;
        return 1;
    } else if (strcmp(action, "quest_pin") == 0) {
        if (arg < 0) {
            st->pending_pin_qid = -1;
            st->pending_pin_write = 1;
            return 1;
        }
        if (st->quest_filter == 0 && arg >= 0 && arg < QUEST_ROWS) {
            int qid = st->q_row_qid[(int)arg];
            if (qid > 0 && qid < MAX_QUESTS) {
                st->pending_pin_qid = (qid == st->pinned_quest_id) ? -1 : qid;
                st->pending_pin_write = 1;
                return 1;
            }
        }
        return 0;
    } else if (strcmp(action, "map_filter") == 0) {
        if (arg >= 0 && arg <= 5) {
            st->map_filter = (int)arg;
            st->sel_pin_active = 0;
            return 1;
        }
    } else if (strcmp(action, "map_zoom") == 0) {
        int nz = st->map_zoom + (int)arg;
        if (nz < 0) nz = 0;
        if (nz > 4) nz = 4;
        if (nz != st->map_zoom) {
            st->map_zoom = nz;
            st->map_zoom_gen++;
        }
        return 1;
    } else if (strcmp(action, "map_pin_tap") == 0) {
        if (arg >= 0 && arg < st->vis_pin_cnt) {
            const OwPin *tapped = &st->vis_pins[(int)arg];
            if (st->sel_pin_active && ow_pin_same(tapped, &st->sel_pin)) {
                st->sel_pin_active = 0;
            } else {
                st->sel_pin = *tapped;
                st->sel_pin_active = 1;
            }
            return 1;
        }
        return 0;
    } else if (strcmp(action, "map_bg_tap") == 0 || strcmp(action, "map_sel_close") == 0) {
        st->sel_pin_active = 0;
        return 1;
    } else if (strcmp(action, "map_sel_ft") == 0) {
        if (!st->sel_pin_active || st->in_stage) return 0;
        int target_tid = 0;
        if (st->sel_pin.kind == OWPIN_FACILITY && st->sel_pin.can_ft && st->sel_pin.tid > 0) {
            target_tid = st->sel_pin.tid;
        } else if (st->sel_pin.kind != OWPIN_FACILITY || !is_ft_fac_type(st->sel_pin.fac_type)) {
            target_tid = find_nearest_ft_tid(st, st->sel_pin.wx, st->sel_pin.wy, 0);
        }
        if (target_tid > 0) {
            st->pending_ft_tid = (int16_t)target_tid;
            st->pending_ft_write = 1;
            return 1;
        }
        return 0;
    } else if (strcmp(action, "map_sel_pin_q") == 0) {
        if (!st->sel_pin_active) return 0;
        if ((st->sel_pin.kind == OWPIN_QUEST || st->sel_pin.kind == OWPIN_PINNED_QUEST) &&
            st->sel_pin.qid > 0 && st->sel_pin.qid < MAX_QUESTS) {
            st->pending_pin_qid = (st->sel_pin.qid == st->pinned_quest_id) ? -1 : st->sel_pin.qid;
            st->pending_pin_write = 1;
            return 1;
        }
        return 0;
    } else if (strcmp(action, "quest_ft") == 0) {
        if (!st->in_stage && st->quest_filter == 0 && arg >= 0 && arg < QUEST_ROWS) {
            int tid = st->q_row_ft_tid[(int)arg];
            if (tid > 0) {
                st->pending_ft_tid = (int16_t)tid;
                st->pending_ft_write = 1;
                return 1;
            }
        }
        return 0;
    } else if (strcmp(action, "rapport_ft") == 0) {
        if (!st->in_stage && arg >= 0 && arg < RAPPORT_ROWS) {
            int tid = st->rap_row_ft_tid[(int)arg];
            if (tid > 0) {
                st->pending_ft_tid = (int16_t)tid;
                st->pending_ft_write = 1;
                return 1;
            }
        }
        return 0;
    } else if (strcmp(action, "guide_tab") == 0) {
        if (arg >= 0 && arg <= 3) { st->guide_tab = (int)arg; return 1; }
    } else if (strcmp(action, "battle_page") == 0) {
        st->battle_page += (int)arg;
        if (st->battle_page < 0) st->battle_page = 0;
        return 1;
    } else if (strcmp(action, "battle_view") == 0) {
        st->battle_view = (arg != 0) ? 1 : 0;
        return 1;
    }
    return 0;
}

static const EdenDsmodModuleApi UO_MODULE_API = {
    .abi_version = EDEN_DSMOD_MODULE_ABI_VERSION,
    .struct_size = sizeof(EdenDsmodModuleApi),
    .reserved = 0,
    .abi_hash = EDEN_DSMOD_MODULE_ABI_HASH,
    .title_id = UO_TITLE_ID,
    .name = "Unicorn Overlord Companion",
    .capabilities = EDEN_DSMOD_CAP_WRITE_MEMORY | EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_TICK_WHEN_HIDDEN,
    .supports_build = uo_supports_build,
    .create = uo_create,
    .destroy = uo_destroy,
    .sample = uo_sample,
    .tick = uo_tick,
};

static const EdenDsmodModuleExtensions UO_EXT_API = {
    .version = EDEN_DSMOD_EXT_VERSION,
    .struct_size = sizeof(EdenDsmodModuleExtensions),
    .abi_hash = EDEN_DSMOD_EXT_HASH,
    .configure = uo_ext_configure,
    .on_action = uo_on_action,
    .load_image = uo_load_image,
};

EXPORT const EdenDsmodModuleApi *eden_dsmod_get_module(uint32_t host_abi_version, uint64_t host_abi_hash) {
    if (host_abi_version != EDEN_DSMOD_MODULE_ABI_VERSION || host_abi_hash != EDEN_DSMOD_MODULE_ABI_HASH) {
        return 0;
    }
    return &UO_MODULE_API;
}

EXPORT const EdenDsmodModuleExtensions *eden_dsmod_get_extensions(uint32_t version, uint64_t abi_hash) {
    if (version != EDEN_DSMOD_EXT_VERSION || abi_hash != EDEN_DSMOD_EXT_HASH) {
        return 0;
    }
    return &UO_EXT_API;
}
