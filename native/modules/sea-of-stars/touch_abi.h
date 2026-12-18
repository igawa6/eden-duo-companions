#ifndef SEA_STARS_TOUCH_ABI_H
#define SEA_STARS_TOUCH_ABI_H
#include <stddef.h>
#include <stdint.h>

enum { TouchWeapon = 1, TouchArmor, TouchTrinket1, TouchTrinket2, TouchGroup, TouchSwap,
       TouchSnack, TouchRelic };
enum { TouchApplied = 1, TouchChanged, TouchUnavailable, TouchIncompatible, TouchCompared,
       TouchNoBenefit };
enum { TouchPreview = 0x100, GearCanEquip = 1, GearAlreadyWorn = 2, GearSpecialEffects = 4 };
enum { TouchMailboxSize = 4096, BattleTargets = 8, VitalActors = 8, GearStats = 6, GearDescription = 96 };
enum {
    StatsManager = 0x65af740, CombatManager = 0x65af7f8,
    InventoryManager = 0x65afa08, LevelManager = 0x65afa78, PartyManager = 0x65afc78,
    RelicManager = 0x65afd10
};
typedef struct TouchMailbox {
    uint32_t frame, epoch;
    uint32_t ready, request, response, result, operation, visible_frame;
    uint64_t scene, lineup, character, item;
    uint32_t inventory_index;
    uint32_t battle_generation;
    uint64_t battle_encounter;
    struct { uint64_t target; uint32_t maximum; } enemies[BattleTargets];
    uint64_t equipped_item;
    uint32_t gear_flags;
    int32_t gear_current[GearStats], gear_old[GearStats], gear_new[GearStats];
    uint32_t gear_description[GearDescription / 2];
    uint32_t vitals_generation;
    uint64_t vitals_lineup;
    struct { uint64_t actor; uint32_t hp, mp; } vitals[VitalActors];
    struct { uint64_t atlas, palette; } appearance[BattleTargets];
} TouchMailbox;
#define TOUCH_FIELD(name) ((uint32_t)offsetof(TouchMailbox, name))
_Static_assert(sizeof(TouchMailbox) <= TouchMailboxSize, "Mailbox layout does not fit");
#endif
