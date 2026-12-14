/* Game-thread half of the Peanuts Native companion. Only stock game actions mutate game state. */
#include "touch_abi.h"

__asm__(
    ".section .text.entry,\"ax\"\n"
    ".global touch_entry\n"
    "touch_entry:\n"
    " stp x29,x30,[sp,#-80]!\n"
    " stp x0,x1,[sp,#16]\n"
    " stp x2,x3,[sp,#32]\n"
    " stp x4,x5,[sp,#48]\n"
    " stp x6,x7,[sp,#64]\n"
    " mov x29,sp\n"
    ".global touch_mailbox\n"
    "touch_mailbox:\n"
    " .word 0x90000001\n"
    " .word 0x91000021\n"
    ".global touch_main\n"
    "touch_main:\n"
    " .word 0x90000002\n"
    " .word 0x91000042\n"
    " bl touch_tick\n"
    " ldp x6,x7,[sp,#64]\n"
    " ldp x4,x5,[sp,#48]\n"
    " ldp x2,x3,[sp,#32]\n"
    " ldp x0,x1,[sp,#16]\n"
    " ldp x29,x30,[sp],#80\n"
    " .word 0x3941c808\n" /* RPGCamera.LateUpdate: ldrb w8, [x0, #0x72] */
    ".global touch_resume\n"
    "touch_resume:\n"
    " .word 0x14000000\n"
    ".text\n"
);

static uintptr_t link(uintptr_t base, unsigned offset) {
    return base ? *(const uintptr_t *)(base + offset) : 0;
}

static int i32(uintptr_t base, unsigned offset) {
    return base ? *(const int *)(base + offset) : 0;
}

static int flag(uintptr_t base, unsigned offset) {
    return base && *(const uint8_t *)(base + offset);
}

static int class_is(uintptr_t object, const char *name) {
    const char *actual = (const char *)link(link(object, 0), 0x10);
    if (!actual) return 0;
    for (; *name; ++name, ++actual)
        if (*actual != *name) return 0;
    return !*actual;
}

static uintptr_t manager(uintptr_t main, unsigned slot) {
    uintptr_t klass = link(link(main, slot), 0x20);
    uintptr_t generic = link(link(klass, 0xc0), 0);
    return link(link(generic, 0xb8), 0x10);
}

static int position_of(uintptr_t array_list, uintptr_t key) {
    int count = i32(array_list, 0x18);
    uintptr_t array = link(array_list, 0x10);
    if (!key || count < 1 || count > 32 || i32(array, 0x18) < count) return -1;
    for (int i = 0; i < count; ++i)
        if (key == link(array, 0x20 + (unsigned)i * 8)) return i;
    return -1;
}

typedef struct GearSheet { int32_t value[GearStats]; } GearSheet;

static int gear_bonuses(uintptr_t main, uintptr_t item, unsigned slot, int class_type,
                        GearSheet *sheet, int *description_safe) {
    *description_safe = 0;
    if (!item) return 0;
    if (slot == TouchWeapon) {
        sheet->value[2] = i32(item, 0x98);
        sheet->value[4] = i32(item, 0x9c);
    } else if (slot == TouchArmor) {
        sheet->value[3] = i32(item, 0x90);
        sheet->value[5] = i32(item, 0x94);
    }
    uintptr_t list = link(link(item, 0x80), 0x10);
    if (!list) return 0;
    unsigned count = (unsigned)i32(list, 0x18);
    if (!count) { *description_safe = 1; return 0; }
    uintptr_t array = link(list, 0x10);
    if (count > 64 || (unsigned)i32(array, 0x18) < count) return GearSpecialEffects;
    // This is the same generic component lookup the game's trinket description uses.
    ((void (*)(uintptr_t))(main + 0x483e50))(main + 0x65cf748);
    uintptr_t info = link(main, 0x65cf748);
    if (!info || (info & 7)) return GearSpecialEffects;
    int effects = 0;
    *description_safe = 1;
    for (unsigned i = 0; i < count; ++i) {
        uintptr_t prefab = link(array, 0x20 + i * 8);
        if (!link(prefab, 0x10)) { *description_safe = 0; effects = GearSpecialEffects; continue; }
        uintptr_t modifier = ((uintptr_t (*)(uintptr_t, uintptr_t))(main + 0x1dea8c0))(prefab, info);
        if (!modifier) *description_safe = 0;
        if (!class_is(modifier, "PlayerAddStatModifier")) {
            effects = GearSpecialEffects;
            continue;
        }
        int stat = i32(modifier, 0x40), amount = i32(modifier, 0x44);
        if (!(i32(modifier, 0x48) & class_type)) continue;
        if (stat < 0 || stat > 6 || stat == 2 || amount < -9999 || amount > 9999) {
            effects = GearSpecialEffects;
            continue;
        }
        sheet->value[stat > 2 ? stat - 1 : stat] += amount;
    }
    return effects;
}

static uint32_t compare_gear(TouchMailbox *box, uintptr_t main, uintptr_t stats, uintptr_t actor,
                             uintptr_t equipped, uintptr_t item, unsigned operation, int type,
                             int context, uint32_t flags) {
    GearSheet now = {{0}}, previous = {{0}}, candidate = {{0}};
    int level = i32(link(stats, context == 2 ? 0xa0 : 0x98), 0x14);
    if (level < 1 || level > 100) return TouchUnavailable;
    typedef GearSheet (*StatSheet)(uintptr_t, int, int, uintptr_t);
    now = ((StatSheet)(main + 0x2241210))(actor, type, level, 0);
    int description_safe;
    flags |= (uint32_t)gear_bonuses(main, equipped, operation, type, &previous, &description_safe);
    flags |= (uint32_t)gear_bonuses(main, item, operation, type, &candidate, &description_safe);
    box->equipped_item = equipped;
    box->gear_flags = flags;
    for (int i = 0; i < GearStats; ++i) {
        box->gear_current[i] = now.value[i];
        box->gear_old[i] = previous.value[i];
        box->gear_new[i] = candidate.value[i];
    }
    // Let the game expand the numeric placeholders in trinket descriptions.
    for (unsigned i = 0; i < GearDescription / 2; ++i) box->gear_description[i] = 0;
    if (operation >= TouchTrinket1 && description_safe) {
        uintptr_t text = ((uintptr_t (*)(uintptr_t, uintptr_t))(main + 0x22eb430))(item, 0);
        int length = i32(text, 0x10);
        if (length > GearDescription - 1) length = GearDescription - 1;
        if (length > 0) {
            const uint16_t *chars = (const uint16_t *)(text + 0x14);
            for (int i = 0; i < length; ++i)
                box->gear_description[i / 2] |= (uint32_t)chars[i] << (16 * (i % 2));
        }
    }
    return TouchCompared;
}

typedef uintptr_t (*Find)(uintptr_t, uintptr_t, uintptr_t);

static int owned_quantity(uintptr_t inventory, const TouchMailbox *box) {
    uintptr_t owned = link(link(inventory, 0x78), 0x20);
    uintptr_t records = link(owned, 0x18);
    int count = i32(owned, 0x20);
    if (!records || !link(inventory, 0x60) || !box->item || count < 1 || count > 4096 ||
        i32(records, 0x18) < count || box->inventory_index >= (uint32_t)count) return 0;
    unsigned offset = 0x20 + box->inventory_index * 24;
    return i32(records, offset) >= 0 && link(records, offset + 8) == box->item ?
        i32(records, offset + 16) : 0;
}

static int snack_revives(uintptr_t snack) {
    uintptr_t effects = link(snack, 0xe0), array = link(effects, 0x10);
    int count = i32(effects, 0x18);
    if (count < 1 || count > 64 || i32(array, 0x18) < count) return 0;
    for (int i = 0; i < count; ++i)
        if (class_is(link(link(array, 0x20 + (unsigned)i * 8), 0x10),
                     "CombatEffectItemPercentageResurrect")) return 1;
    return 0;
}

static int maximum_hp(uintptr_t main, uintptr_t actor) {
    uintptr_t klass = link(actor, 0), method = link(klass, 0x178);
    if (method < main || method - main >= 0x4421a64 || (method & 3)) return 0;
    return ((int (*)(uintptr_t, uintptr_t))method)(actor, link(klass, 0x180));
}

static int maximum_mp(uintptr_t main, uintptr_t actor) {
    return ((int (*)(uintptr_t, uintptr_t))(main + 0x1dbc3c0))(actor, 0);
}

static int snack_benefits(uintptr_t main, uintptr_t actor, uintptr_t item) {
    if (!flag(actor, 0x74)) return 0;
    int hp = i32(actor, 0x68), mp = i32(actor, 0x6c);
    if (hp <= 0) return hp == 0 && snack_revives(item);
    return ((flag(item, 0xe8) || i32(item, 0xf0) > 0) &&
            hp < maximum_hp(main, actor)) ||
           ((flag(item, 0xf4) || i32(item, 0xfc) > 0) &&
            mp < maximum_mp(main, actor));
}

static void sample_vitals(TouchMailbox *box, uintptr_t main, uintptr_t lineup, int in_battle) {
    uintptr_t stats = manager(main, StatsManager);
    uintptr_t list = link(lineup, in_battle ? 0x38 : 0x28);
    if (!i32(list, 0x18)) list = link(lineup, 0x28);
    uintptr_t array = link(list, 0x10);
    int count = i32(list, 0x18);
    if (count < 0 || count > 32 || i32(array, 0x18) < count || !link(stats, 0xc8)) count = 0;
    uint32_t generation = box->vitals_generation;
    __atomic_store_n(&box->vitals_generation, generation + 1, __ATOMIC_RELEASE);
    __atomic_store_n(&box->vitals_lineup, lineup, __ATOMIC_RELEASE);
    for (int i = 0; i < VitalActors; ++i) {
        uintptr_t key = i < count ? link(array, 0x20 + (unsigned)i * 8) : 0;
        uintptr_t actor = key ? ((Find)(main + 0x1bf5fa0))(stats, key, 0) : 0;
        int loaded = flag(actor, 0x74) && link(actor, 0x78);
        int hp = loaded ? maximum_hp(main, actor) : 0;
        int mp = loaded ? maximum_mp(main, actor) : 0;
        __atomic_store_n(&box->vitals[i].actor, actor, __ATOMIC_RELEASE);
        __atomic_store_n(&box->vitals[i].hp, hp > 0 ? (uint32_t)hp : 0, __ATOMIC_RELEASE);
        __atomic_store_n(&box->vitals[i].mp, mp > 0 ? (uint32_t)mp : 0, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&box->vitals_generation, generation + 2, __ATOMIC_RELEASE);
}

static uint32_t use_inventory(const TouchMailbox *box, uintptr_t main, uintptr_t party,
                              unsigned operation) {
    uintptr_t inventory = manager(main, InventoryManager);
    int before = owned_quantity(inventory, box);
    if (before < 1) return TouchChanged;
    uintptr_t item = ((Find)(main + 0x1bbcad0))(inventory, box->item, 0);
    if (!class_is(item, operation == TouchRelic ? "RelicItem" : "Snack") || !link(item, 0x10))
        return TouchIncompatible;
    typedef int (*CheckItem)(uintptr_t, uintptr_t);
    typedef int (*CheckKey)(uintptr_t, uintptr_t, uintptr_t);
    typedef void (*Apply)(uintptr_t, uintptr_t, uintptr_t);
    if (operation == TouchRelic) {
        uintptr_t relics = manager(main, RelicManager);
        if (!class_is(relics, "RelicManager") || !link(relics, 0x30) || flag(relics, 0x40))
            return TouchUnavailable;
        CheckKey is_enabled = (CheckKey)(main + 0x1e86020);
        int enabled = is_enabled(relics, box->item, 0) != 0;
        if ((uint64_t)enabled != box->equipped_item) return TouchChanged;
        if (!enabled && !((CheckItem)(main + 0x22ec8d0))(item, 0)) return TouchIncompatible;
        ((Apply)(main + 0x1e86310))(relics, box->item, 0);
        return !!is_enabled(relics, box->item, 0) != enabled ? TouchApplied : TouchIncompatible;
    }
    uintptr_t stats = manager(main, StatsManager);
    if (!link(stats, 0xc8) || !link(item, 0xe0) || !((CheckItem)(main + 0x267d810))(item, 0))
        return TouchIncompatible;
    Find find_actor = (Find)(main + 0x1bf5fa0);
    int benefit = 0;
    if (flag(item, 0x98)) {
        uintptr_t list = link(party, 0xe0), array = link(list, 0x10);
        int count = i32(list, 0x18);
        if (count < 1 || count > 32 || i32(array, 0x18) < count) return TouchUnavailable;
        for (int i = 0; i < count; ++i) {
            uintptr_t key = link(link(array, 0x20 + (unsigned)i * 8), 0x40);
            uintptr_t actor = key ? find_actor(stats, key, 0) : 0;
            if (!flag(actor, 0x74)) return TouchUnavailable;
            benefit |= snack_benefits(main, actor, item);
        }
    } else {
        uintptr_t actor = find_actor(stats, box->character, 0);
        if (!flag(actor, 0x74)) return TouchUnavailable;
        benefit = snack_benefits(main, actor, item);
    }
    if (!benefit) return TouchNoBenefit;
    ((Apply)(main + 0x267dac0))(item, box->character, 0);
    ((void (*)(uintptr_t, uintptr_t, int, uintptr_t))(main + 0x1bbe210))(inventory, box->item, 1, 0);
    return ((CheckKey)(main + 0x1bbce90))(inventory, box->item, 0) < before ?
        TouchApplied : TouchChanged;
}

static uint32_t equip(TouchMailbox *box, uintptr_t main, uintptr_t party, uint32_t request_operation) {
    typedef int (*Check)(uintptr_t, uintptr_t, uintptr_t);
    typedef int (*CheckInt)(uintptr_t, int, uintptr_t);
    typedef void (*Equip)(uintptr_t, uintptr_t, uintptr_t);
    typedef void (*EquipSlot)(uintptr_t, int, uintptr_t, uintptr_t);
    typedef void (*Quantity)(uintptr_t, uintptr_t, int *, uintptr_t);
    uint32_t operation = request_operation & ~TouchPreview;
    int preview = (request_operation & TouchPreview) != 0;
    uintptr_t character = box->character, item_id = box->item;
    uintptr_t inventory = manager(main, InventoryManager);
    int quantity = owned_quantity(inventory, box);
    if (quantity < 1) return TouchChanged;

    uintptr_t item = ((Find)(main + 0x1bbcad0))(inventory, item_id, 0);
    uintptr_t stats = manager(main, StatsManager);
    uintptr_t actor = link(stats, 0xc8) ? ((Find)(main + 0x1bf5fa0))(stats, character, 0) : 0;
    uintptr_t active = link(actor, 0x78);
    if (!active || link(active, 0xa8) != actor || !flag(actor, 0x74)) return TouchUnavailable;

    int type = i32(active, 0x60), context = i32(party, 0x8c);
    if ((type != 1 && type != 2) || (context != 1 && context != 2)) return TouchUnavailable;
    const char *expected = operation == TouchWeapon ? "CharacterWeapon" :
        operation == TouchArmor ? "CharacterArmor" : "CharacterTrinket";
    if (!class_is(item, expected)) return TouchIncompatible;
    int allowed = ((Check)(main + 0x22eb270))(item, character, 0) &&
        ((CheckInt)(main + 0x22eb410))(item, type, 0) &&
        ((CheckInt)(main + 0x22eb420))(item, context, 0);

    int slot = (int)operation - TouchTrinket1;
    uintptr_t equipped_list = link(active, 0xc0);
    uintptr_t equipped_array = link(equipped_list, 0x10);
    uintptr_t equipped;
    if (operation == TouchWeapon) equipped = link(active, 0xb0);
    else if (operation == TouchArmor) equipped = link(active, 0xb8);
    else if (operation == TouchGroup) {
        if (!flag(item, 0x90) || !flag(active, 0xa0)) return TouchIncompatible;
        equipped = link(active, 0xc8);
    } else {
        if (flag(item, 0x90) || slot < 0 || slot >= i32(equipped_list, 0x18) ||
            slot >= i32(equipped_array, 0x18)) return TouchIncompatible;
        equipped = link(equipped_array, 0x20 + (unsigned)slot * 8);
    }
    if (!preview && equipped != box->equipped_item) return TouchChanged;
    if (equipped == item)
        return preview ? compare_gear(box, main, stats, actor, equipped, item, operation,
                                     type, context, GearAlreadyWorn) : TouchApplied;
    int in_use = 0;
    if (allowed) ((Quantity)(main + 0x1bbcf10))(inventory, item_id, &in_use, 0);
    allowed = allowed && in_use >= 0 && in_use < quantity;
    if (preview)
        return compare_gear(box, main, stats, actor, equipped, item, operation,
                            type, context, allowed ? GearCanEquip : 0);
    if (!allowed) return TouchIncompatible;

    if (operation == TouchWeapon) ((Equip)(main + 0x259f990))(active, item, 0);
    else if (operation == TouchArmor) ((Equip)(main + 0x259faa0))(active, item, 0);
    else if (operation == TouchGroup) ((Equip)(main + 0x25a0120))(active, item, 0);
    else ((EquipSlot)(main + 0x259fd10))(active, slot, item, 0);

    uintptr_t updated = operation == TouchWeapon ? link(active, 0xb0) :
        operation == TouchArmor ? link(active, 0xb8) : operation == TouchGroup ? link(active, 0xc8) :
        link(link(link(active, 0xc0), 0x10), 0x20 + (unsigned)slot * 8);
    return updated == item ? TouchApplied : TouchIncompatible;
}

static uint64_t asset_name_hash(uintptr_t main, uintptr_t object) {
    if (!link(object, 0x10)) return 0;
    uintptr_t name = ((uintptr_t (*)(uintptr_t, uintptr_t))(main + 0x21079e0))(object, 0);
    int length = i32(name, 0x10);
    if (length < 1 || length > 128) return 0;
    const uint16_t *chars = (const uint16_t *)(name + 0x14);
    uint64_t hash = UINT64_C(14695981039346656037);
    for (int i = 0; i < length; ++i)
        hash = (hash ^ chars[i]) * UINT64_C(1099511628211);
    return hash;
}

static void sample_appearance(TouchMailbox *box, uintptr_t main, uintptr_t actor, int slot) {
    uintptr_t visual = link(link(link(actor, 0x78), 0x38), 0x18);
    uintptr_t sprite = link(actor, 0x68);
    if (!link(sprite, 0x10)) sprite = link(visual, 0x70);
    uintptr_t texture = link(sprite, 0x10) && class_is(sprite, "Sprite") ?
        ((uintptr_t (*)(uintptr_t, uintptr_t))(main + 0x211c6f0))(sprite, 0) : 0;
    __atomic_store_n(&box->appearance[slot].atlas, asset_name_hash(main, texture), __ATOMIC_RELEASE);
    __atomic_store_n(&box->appearance[slot].palette, asset_name_hash(main, link(visual, 0x3f0)),
                     __ATOMIC_RELEASE);
}

static void sample_enemies(TouchMailbox *box, uintptr_t encounter, uintptr_t main, uint32_t frame) {
    uintptr_t list = link(encounter, 0x198);
    uintptr_t array = link(list, 0x10);
    int count = i32(list, 0x18);
    if (count < 0 || count > 128 || i32(array, 0x18) < count) count = 0;
    uint32_t generation = box->battle_generation;
    int new_encounter = box->battle_encounter != encounter;
    __atomic_store_n(&box->battle_generation, generation + 1, __ATOMIC_RELEASE);
    __atomic_store_n(&box->battle_encounter, encounter, __ATOMIC_RELEASE);
    int entry = 0;
    for (int i = 0; i < BattleTargets; ++i) {
        uintptr_t target = 0;
        for (; entry < count; ++entry) {
            uintptr_t candidate = link(array, 0x20 + (unsigned)entry * 8);
            uintptr_t owner = link(candidate, 0x80);
            if (owner && (link(candidate, 0x40) || link(owner, 0x108)) && i32(candidate, 0x9c) >= 0) {
                target = candidate;
                ++entry;
                break;
            }
        }
        uintptr_t data = link(target, 0x40);
        uintptr_t klass = link(target, 0);
        uintptr_t actor = link(target, 0x80);
        int maximum = 0;
        // CombatTarget.GetMaxHP is virtual slot 9. Pass the IL2CPP method info from that slot.
        int valid_data = data ? link(data, 0x30) == target && class_is(data, "EnemyCombatTargetData") :
            link(actor, 0x108) != 0;
        if (actor && valid_data && flag(target, 0x8b)) {
            uintptr_t method = link(klass, 0x1c8);
            if (method >= main && method - main < 0x4421a64 && (method & 3) == 0) {
                typedef int (*MaxHP)(uintptr_t, uintptr_t);
                maximum = ((MaxHP)method)(target, link(klass, 0x1d0));
            }
            if (new_encounter || target != box->enemies[i].target || !box->appearance[i].atlas || frame % 60 == 0)
                sample_appearance(box, main, actor, i);
        } else {
            __atomic_store_n(&box->appearance[i].atlas, 0, __ATOMIC_RELEASE);
            __atomic_store_n(&box->appearance[i].palette, 0, __ATOMIC_RELEASE);
        }
        __atomic_store_n(&box->enemies[i].target, target, __ATOMIC_RELEASE);
        __atomic_store_n(&box->enemies[i].maximum, maximum > 0 ? (uint32_t)maximum : 0, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&box->battle_generation, generation + 2, __ATOMIC_RELEASE);
}

void touch_tick(uintptr_t camera, TouchMailbox *box, uintptr_t main) {
    uintptr_t level = manager(main, LevelManager);
    uintptr_t combat = manager(main, CombatManager);
    uintptr_t encounter = link(combat, 0x140);
    if (!level || (link(level, 0x40) != camera && !encounter)) return;
    uintptr_t party = manager(main, PartyManager);
    uintptr_t scene = link(level, 0xe0);
    uintptr_t lineup = link(party, 0x98);
    uintptr_t leader = link(party, 0xb0);
    uintptr_t machine = link(leader, 0x90);
    uintptr_t player_state = link(machine, 0x58);
    int ready = scene && lineup && combat && link(party, 0xe8) && !flag(level, 0x78) &&
        !flag(party, 0x108) && !encounter && !link(machine, 0x50) &&
        (class_is(player_state, "PlayerDefaultState") || class_is(player_state, "PlayerWorldMapState"));
    __atomic_store_n(&box->ready, ready, __ATOMIC_RELEASE);
    uint32_t frame = box->frame + 1;
    __atomic_store_n(&box->frame, frame, __ATOMIC_RELEASE);
    if (lineup && (!box->vitals_generation || box->vitals_lineup != lineup || frame % 12 == 0))
        sample_vitals(box, main, lineup, encounter != 0);
    if (flag(encounter, 0x1e0) && (box->battle_encounter != encounter || frame % 6 == 0))
        sample_enemies(box, encounter, main, frame);
    uint32_t request = __atomic_load_n(&box->request, __ATOMIC_ACQUIRE);
    if (!request || request == box->response) return;
    uint32_t operation = __atomic_load_n(&box->operation, __ATOMIC_ACQUIRE);
    uintptr_t members = link(lineup, 0x28);
    uint32_t result = TouchUnavailable;
    int first = position_of(members, box->character);
    if (ready && frame - box->visible_frame <= 30 && box->scene == scene && box->lineup == lineup &&
        (first >= 0 || operation == TouchRelic)) {
        int second = operation == TouchSwap ? position_of(members, box->item) : -1;
        if (second >= 0 && first != second) {
            typedef void (*Swap)(uintptr_t, uintptr_t, uintptr_t, int, uintptr_t);
            ((Swap)(main + 0x1e7f2a0))(party, box->character, box->item, 1, 0);
            members = link(link(party, 0x98), 0x28);
            result = position_of(members, box->character) == second &&
                position_of(members, box->item) == first ? TouchApplied : TouchChanged;
        } else if (operation == TouchSnack || operation == TouchRelic) {
            result = use_inventory(box, main, party, operation);
        } else if ((operation & ~TouchPreview) >= TouchWeapon &&
                   (operation & ~TouchPreview) <= TouchGroup) {
            result = equip(box, main, party, operation);
        }
    }
    __atomic_store_n(&box->result, result, __ATOMIC_RELEASE);
    __atomic_store_n(&box->response, request, __ATOMIC_RELEASE);
}
