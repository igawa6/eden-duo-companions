// SPDX-License-Identifier: GPL-3.0-or-later
//
// DRAGON QUEST XI S guest helper -- format-2 load-plan code.
// Title 01006C300E9F0000, update 1.0.3 (v196608), main build 1719AABFA5EAE42B.
//
// What the companion does by touch: fast travel (the game's Zoom spell) from its world map, using an item of the bags on a
// companion, changing what a companion wears, and opening the game's own screen for skill points. The game's own code does it all
// and its own rules decide; the helper only asks them, on the game thread, and starts what was asked for when all of them say yes.
//
// Hooked site: AJackFieldPlayerController::Tick (main+0x7d0f40), entry instruction `str d12, [sp, #-0x90]!` (fc170fec).
// Live in: x0 (the controller) and s0 (DeltaTime). The helper keeps both, works in its own frame and leaves by running the
// overwritten instruction and branching to main+0x7d0f44 ("reproduce and resume", native/helper/README.md). The battle
// controller's Tick (main+0x7c61e0) calls this one too, so a battle is told by the controller's own Tick slot.
//
// What is asked for all of them, in this order (the first "no" is the answer's reason):
//   * not a battle's controller; it is the local player's; the game data is there (none at the title or while loading);
//   * no menu open: the HUD's menu stack is empty (what the game's menu button looks at first);
//   * the player conditions (EJackGamePlayerCondition): input, move input, movement;
//   * main+0x7ce6d0: may the main menu be opened now? All of it is done from that menu, so its rule is theirs.
// Then for fast travel:
//   * the condition of Zoom itself (RuraDisabled);
//   * main+0xe27500: has the hero learned Zoom? (only with the hero in the list it reads: it does not check that itself);
//   * the place: its row in DT_Rura (table 0x39f), found by the name of its open flag, and that flag's value: 1 can be
//     travelled to, 2 is listed but closed by the story, 0 is not found yet. The same test as the game's own Zoom list.
// Then main+0xb770e0, what the Zoom list calls for the chosen row, with the arguments of the game's own RuraJump command
// (purpose 1 Zoom, no bag, the hero). It handles a low ceiling and the like itself, as when the spell is cast by hand.
// And for an item:
//   * the item manager is there and not locked; the bag still holds that item, that many of it, at that place;
//   * main+0xde55e0, what the item menu asks about an item (it makes a small UObject, which the game's garbage collector takes
//     away again): used in the field, on one's own side, used up by it, and without a scripted event of its own (seeds, a
//     chimaera wing and key items have one: those stay with the menu);
//   * main+0xde9db0, the menu's test of a companion for an item, for everyone who is with the hero now: may it be used on them?
// Then main+0xa3a9f0, what the item menu calls for the chosen name: it works out the effect, starts it, counts the use and
// takes one from the bag. True: it was used; false, and nothing is taken: it would have no effect (HP is full already).
// For a piece of gear and a place on the body (1 hand, 2 other hand, 3 head, 4 body, 5 and 6 accessories):
//   * the companion is with the hero, the bag still holds that piece at that place, and nobody wears it;
//   * main+0xa3baa0: may this companion wear it at all? And a game started without armour allows none;
//   * main+0xa3bbb0: may it go there? It also lists what would come off for it (a shield for a two-handed sword);
//   * if it lies in another bag: main+0xa39930, is there room in the companion's own? The game wears things from that one only.
// The answer holds what the companion's values would be then, by the game's own sum (main+0x981750) over a made-up list.
// To put it on, as the menu does: the piece goes to the companion's own bag (main+0xa39830), is put on there (main+0xa3c180), and
// what it replaces goes to the equipment bag. It is moved first, so that whatever may fail leaves the old piece on. To take one off:
// main+0xa38da0. Then main+0xde1eb0 shows it on the companion's figure.
// For the skill points: somebody has some, and main+0xdae4e0 says that a menu may open. Then the steps of the game's menu button
// (main+0x7ce9c0), only with the skill screen (26) in place of the main menu (4); its last part is the game's own code, entered
// where the open menu was found. Left with B, that screen shows the party's status bar, for the main menu it thinks to be on: once
// no menu has been open for a moment, it is taken away again.
//
// Mailbox (keep in sync with native/modules/dq11_helper.h):
.text
.global dq11_guest_helper_entry

.equ MB_MAGIC,     0x000
.equ MB_HEARTBEAT, 0x004
.equ MB_REQ_SEQ,   0x008
.equ MB_REQ_OP,    0x00C
.equ MB_REQ_EPOCH, 0x010
.equ MB_FLAG,      0x018   // the place: the FName of its open flag
.equ MB_ITEM,      0x020   // the item: its FName,
.equ MB_BAG,       0x028   // the bag it is in (0 to 7 a companion's own, 8 the common one),
.equ MB_INDEX,     0x02C   // its place there
.equ MB_COUNT,     0x030   // and how many of it there are
.equ MB_TARGET,    0x034   // the companion to use it on, or to wear it, 0 to 7
.equ MB_SLOT,      0x038   // where to wear it, 1 to 6
.equ MB_RES_SEQ,   0x060
.equ MB_RES_CODE,  0x064
.equ MB_RES_WHY,   0x068
.equ MB_RES_WHO,   0x06C   // whom the item may be used on: a bit for each companion; gear: what comes off, a bit for each place
.equ MB_RES_REACH, 0x070   // 1: on one of them, else on everyone at once; gear: 1: may hold a second weapon
.equ MB_RES_STATS, 0x080   // gear: the values with it, eleven numbers in the order of a companion's own totals
.equ MB_TIDY,      0x100   // the helper's own: the skill screen was opened from here, and how long no menu has been open since
.equ MB_EPOCH,     0xFFC

.equ OP_CHECK, 1           // the rules only: nothing in the game changes
.equ OP_TRAVEL, 2          // the rules, then the travel
.equ OP_ITEM_CHECK, 3      // the rules only
.equ OP_ITEM_USE, 4        // the rules, then the item is used
.equ OP_GEAR_CHECK, 5      // the rules and the values; bag -1: for the place left empty
.equ OP_GEAR_ON, 6
.equ OP_GEAR_OFF, 7        // bag -1
.equ OP_SKILLS_CHECK, 8
.equ OP_SKILLS_OPEN, 9

.equ R_OK, 0
.equ R_BAD_OP, 2
.equ R_STALE_EPOCH, 3
.equ R_REFUSED, 5

.equ WHY_NOT_LOADED, 1
.equ WHY_BATTLE, 2
.equ WHY_MENU, 3
.equ WHY_BUSY, 4           // an event, a talk, a scene: the main menu could not be opened either
.equ WHY_FORBIDDEN, 5      // the game has switched Zoom off here
.equ WHY_NOT_LEARNED, 6
.equ WHY_NOT_FOUND, 7      // the place is not on the game's list yet
.equ WHY_CLOSED, 8         // on the list, closed by the story
.equ WHY_GONE, 9           // the bags have changed
.equ WHY_NOT_BY_TOUCH, 10  // it has an event of its own, or is not used up: that is left to the game's menu
.equ WHY_NO_NEED, 11       // nobody can take it now, or not the one it was meant for
.equ WHY_NO_EFFECT, 12     // the game did not use it after all
.equ WHY_NOT_HERE, 13      // not an item to use in the field, or on one's own side
.equ WHY_AWAY, 14          // that companion is not with the hero
.equ WHY_CANNOT_WEAR, 15
.equ WHY_BAG_FULL, 16      // the companion's own
.equ WHY_NO_ARMOUR, 17     // the game was started without
.equ WHY_NO_POINTS, 18

.equ VT_TICK,        0x438
.equ GI_LOCALS,      0x048 // TArray<ULocalPlayer*>
.equ LP_CONTROLLER,  0x040
.equ GI_FLAGS,       0x108
.equ GI_PLAYER,      0x128
.equ GI_ITEMS,       0x130
.equ IM_BAGS,        0x128 // 0x30 bytes each, a TArray of shared pointers first
.equ IM_LOCKED,      0x759
.equ BAGS_USED,      9     // the companions' own and the common one
.equ BAG_GEAR,       9
.equ STACK_ITEM,     0x010
.equ STACK_COUNT,    0x018
.equ STACK_SLOT,     0x020 // worn there, 0: not worn
.equ MENUS_ASKED,    0x430 // the menus' accessor
.equ INFO_EVENT,     0x068
.equ INFO_FIELD,     0x08d
.equ INFO_ENEMY,     0x0e1
.equ INFO_REACH,     0x0e2
.equ INFO_USED_UP,   0x0f3
.equ GI_CHALLENGES,  0x170
.equ CH_NO_ARMOUR,   0x04a
.equ CLASS_KIND,     0x008 // 0 to 10 weapons, 11 to 25 shields, headgear, clothes and accessories
.equ GI_MENU_START,  0x1d0
.equ MS_FLAG,        0x138
.equ GP_CONDITIONS,  0x0a0
.equ GP_MEMBERS,     0x0f0 // TArray
.equ MEMBER_ID,      0x075
.equ MEMBER_POINTS,  0x0b4
.equ MEMBER_WORN,    0x5d8
.equ MEMBER_BAG,     0x650
.equ MEMBER_JOINED,  0x651
.equ MEMBER_AWAY,    0x653
.equ COND_LIST,      0x1c8 // TArray, 0x70 bytes each, the state at +0x1b
.equ COND_COUNT,     26
.equ COND_INPUT,     (0 * 0x70 + 0x1b)
.equ COND_MOVE_IN,   (1 * 0x70 + 0x1b)
.equ COND_MOVEMENT,  (10 * 0x70 + 0x1b)
.equ COND_ZOOM,      (15 * 0x70 + 0x1b)
.equ PC_HUD,         0x420
.equ HUD_MENUS,      0x610
.equ MENUS_ROOT,     0x248
.equ MENUS_LIST,     0x380
.equ MENU_ID,        0x040
.equ MENU_SKILLS,    26
.equ TIDY_AFTER,     12    // ticks
.equ MENUS_OPEN,     0x388
.equ TABLE_RURA,     0x39f
.equ ROW_JUMP_TAG,   0x10
.equ ROW_OPEN_FLAG,  0x30
.equ GROUPS,         0x060 // the flag groups, TArray
.equ GROUP_KIND,     0x034
.equ KIND_RURA,      4
.equ VT_FLAG_VALUE,  0x270

// The frame: 0x00 the saved registers, x0 0x50, d0 0x58, x27 0x60; 0x70 a name, 0x78 the menus, 0x80 whom; and for gear
.equ F_OLD,     0x088      // the name of what is worn there now
.equ F_WORN,    0x090      // TArray: what the companion wears
.equ F_OFF,     0x0a0      // TArray: what would come off
.equ F_LIST,    0x0b0      // TArray: the made-up list
.equ F_DUAL,    0x0c0      // TArray
.equ F_STATS,   0x0d0      // 0x50 bytes
.equ F_ENTRIES, 0x130      // {name, place}, room for 8
.equ FRAME,     0x1b0

dq11_guest_helper_entry:
    stp  x29, x30, [sp, #-FRAME]!
    mov  x29, sp
    stp  x19, x20, [sp, #0x10]
    stp  x21, x22, [sp, #0x20]
    stp  x23, x24, [sp, #0x30]
    stp  x25, x26, [sp, #0x40]
    stp  x27, x28, [sp, #0x60]
    str  x0, [sp, #0x50]
    str  d0, [sp, #0x58]

    adrp x19, dq_mailbox_base
    add  x19, x19, :lo12:dq_mailbox_base
    ldr  w9, [x19, #MB_MAGIC]
    movz w10, #0x5144
    movk w10, #0x3131, lsl #16      // 'DQ11'
    cmp  w9, w10
    b.ne done
    ldr  w9, [x19, #MB_HEARTBEAT]
    add  w9, w9, #1
    str  w9, [x19, #MB_HEARTBEAT]
    ldr  w20, [x19, #MB_TIDY]
    cbnz w20, tidy
asked:
    add  x9, x19, #MB_REQ_SEQ
    ldar w20, [x9]
    ldr  w10, [x19, #MB_RES_SEQ]
    cmp  w20, w10
    b.eq done
    str  wzr, [x19, #MB_RES_WHY]
    str  wzr, [x19, #MB_RES_WHO]
    str  wzr, [x19, #MB_RES_REACH]

    mov  w24, #R_STALE_EPOCH
    ldr  w12, [x19, #MB_REQ_EPOCH]
    add  x9, x19, #MB_EPOCH
    ldar w13, [x9]
    cbz  w13, answer
    cmp  w12, w13
    b.ne answer
    mov  w24, #R_BAD_OP
    ldr  w21, [x19, #MB_REQ_OP]
    cmp  w21, #OP_CHECK
    b.lt answer
    cmp  w21, #OP_SKILLS_OPEN
    b.gt answer

    mov  w24, #R_REFUSED
    ldr  x22, [sp, #0x50]           // the controller
    // a battle?
    mov  w25, #WHY_BATTLE
    ldr  x8, [x22]
    ldr  x8, [x8, #VT_TICK]
    adrp x9, dq_battle_tick
    add  x9, x9, :lo12:dq_battle_tick
    cmp  x8, x9
    b.eq refuse
    // the game's data, and this is the player's own controller
    mov  w25, #WHY_NOT_LOADED
    adrp x9, dq_game_instance
    add  x9, x9, :lo12:dq_game_instance
    ldr  x23, [x9]
    cbz  x23, refuse
    ldr  w9, [x23, #(GI_LOCALS + 8)]
    cmp  w9, #1
    b.lt refuse
    ldr  x9, [x23, #GI_LOCALS]
    ldr  x9, [x9]
    cbz  x9, refuse
    ldr  x9, [x9, #LP_CONTROLLER]
    cmp  x9, x22
    b.ne refuse
    ldr  x26, [x23, #GI_PLAYER]
    cbz  x26, refuse
    ldr  x9, [x26, #GP_CONDITIONS]
    cbz  x9, refuse
    ldr  w10, [x9, #(COND_LIST + 8)]
    cmp  w10, #COND_COUNT
    b.lt refuse
    // a menu?
    mov  x0, x22
    bl   dq_hud
    cbz  x0, refuse
    ldr  x9, [x0, #HUD_MENUS]
    cbz  x9, refuse
    str  x9, [sp, #0x78]
    ldr  w9, [x9, #MENUS_OPEN]
    mov  w25, #WHY_MENU
    cbnz w9, refuse
    // the player's conditions
    ldr  x9, [x26, #GP_CONDITIONS]
    ldr  x9, [x9, #COND_LIST]
    mov  w25, #WHY_BUSY
    ldrb w10, [x9, #COND_INPUT]
    cbnz w10, refuse
    ldrb w10, [x9, #COND_MOVE_IN]
    cbnz w10, refuse
    ldrb w10, [x9, #COND_MOVEMENT]
    cbnz w10, refuse
    mov  x0, x22
    bl   dq_can_open_menu
    tbz  w0, #0, refuse
    cmp  w21, #OP_SKILLS_CHECK
    b.ge skills
    cmp  w21, #OP_GEAR_CHECK
    b.ge gear
    cmp  w21, #OP_ITEM_CHECK
    b.ge item
    mov  w25, #WHY_FORBIDDEN
    ldr  x9, [x26, #GP_CONDITIONS]
    ldr  x9, [x9, #COND_LIST]
    ldrb w10, [x9, #COND_ZOOM]
    cbnz w10, refuse
    // Zoom learned? The hero (id 0) must be in the list first
    mov  w25, #WHY_NOT_LEARNED
    ldr  x9, [x26, #GP_MEMBERS]
    ldr  w10, [x26, #(GP_MEMBERS + 8)]
1:  subs w10, w10, #1
    b.lt refuse
    ldr  x11, [x9], #8
    cbz  x11, 1b
    ldrb w11, [x11, #MEMBER_ID]
    cbnz w11, 1b
    bl   dq_zoom_learned
    tbz  w0, #0, refuse

    // The place's row: every row is asked for by name (the game reads a table's rows in when they are first wanted) ...
    mov  w25, #WHY_NOT_LOADED
    mov  w0, #TABLE_RURA
    bl   dq_table
    cbz  x0, refuse
    mov  x22, x0
    mov  w26, wzr
2:  ldr  w9, [x22, #0x98]
    cmp  w26, w9
    b.ge 3f
    ldr  x9, [x22, #0x90]
    ldr  x9, [x9, w26, sxtw #3]
    str  x9, [sp, #0x70]
    mov  x0, x22
    add  x1, sp, #0x70
    bl   dq_table_want
    add  w26, w26, #1
    b    2b
    // ... then the one with this flag: the row map's elements {name, row, hash links}, 0x18 bytes, with their in-use bits
3:  mov  w25, #WHY_NOT_FOUND
    ldr  x13, [x19, #MB_FLAG]
    cbz  x13, refuse
    ldr  x9, [x22, #0x40]
    ldr  w10, [x22, #0x48]
    ldr  x11, [x22, #0x60]
    add  x12, x22, #0x50
    cmp  x11, #0
    csel x11, x12, x11, eq
    mov  w12, wzr
4:  cmp  w12, w10
    b.ge refuse
    lsr  w14, w12, #5
    ldr  w14, [x11, w14, uxtw #2]
    lsr  w14, w14, w12
    tbz  w14, #0, 5f
    ldr  x26, [x9, #8]
    cbz  x26, 5f
    ldr  x14, [x26, #ROW_OPEN_FLAG]
    cmp  x14, x13
    b.eq 6f
5:  add  x9, x9, #0x18
    add  w12, w12, #1
    b    4b
    // its flag's value, from the game's flag groups
6:  mov  w25, #WHY_NOT_LOADED
    ldr  x9, [x23, #GI_FLAGS]
    cbz  x9, refuse
    ldr  w10, [x9, #(GROUPS + 8)]
    ldr  x9, [x9, #GROUPS]
7:  subs w10, w10, #1
    b.lt refuse
    ldr  x0, [x9], #8
    cbz  x0, 7b
    ldr  w11, [x0, #GROUP_KIND]
    cmp  w11, #KIND_RURA
    b.ne 7b
    add  x1, x26, #ROW_OPEN_FLAG
    ldr  x8, [x0]
    ldr  x8, [x8, #VT_FLAG_VALUE]
    blr  x8
    mov  w25, #WHY_NOT_FOUND
    cbz  w0, refuse
    mov  w25, #WHY_CLOSED
    cmp  w0, #1
    b.ne refuse
    ldr  x2, [x26, #ROW_JUMP_TAG]
    cbz  x2, refuse

    mov  w24, #R_OK
    cmp  w21, #OP_TRAVEL
    b.ne answer
    ldr  x0, [sp, #0x50]
    mov  w1, #1
    mov  w3, #8
    mov  w4, #-1
    mov  w5, wzr
    bl   dq_travel
    b    answer

    // An item: still where the companion saw it?
item:
    mov  w25, #WHY_NOT_LOADED
    ldr  x27, [x23, #GI_ITEMS]
    cbz  x27, refuse
    mov  w25, #WHY_BUSY
    ldrb w9, [x27, #IM_LOCKED]
    cbnz w9, refuse
    mov  w25, #WHY_GONE
    ldr  w9, [x19, #MB_BAG]
    cmp  w9, #BAGS_USED
    b.hs refuse
    mov  w10, #0x30
    umaddl x9, w9, w10, x27
    ldr  w10, [x19, #MB_INDEX]
    ldr  w11, [x9, #(IM_BAGS + 8)]
    cmp  w11, #1
    b.lt refuse
    cmp  w10, w11
    b.hs refuse
    ldr  x9, [x9, #IM_BAGS]
    cbz  x9, refuse
    lsl  x10, x10, #4
    ldr  x9, [x9, x10]
    cbz  x9, refuse
    ldr  x10, [x9, #STACK_ITEM]
    ldr  x11, [x19, #MB_ITEM]
    cbz  x11, refuse
    cmp  x10, x11
    b.ne refuse
    ldr  w10, [x9, #STACK_COUNT]
    ldr  w9, [x19, #MB_COUNT]
    cmp  w10, #1
    b.lt refuse
    cmp  w10, w9
    b.ne refuse
    str  x11, [sp, #0x70]
    // what the item menu knows of it
    mov  w25, #WHY_NOT_LOADED
    ldr  x9, [sp, #0x78]
    ldr  x28, [x9, #MENUS_ASKED]
    cbz  x28, refuse
    mov  x0, x28
    add  x1, sp, #0x70
    bl   dq_item_info
    mov  w25, #WHY_NOT_HERE
    cbz  x0, refuse
    mov  x22, x0
    ldrb w9, [x22, #INFO_FIELD]
    cbz  w9, refuse
    ldrb w9, [x22, #INFO_ENEMY]
    cbnz w9, refuse
    mov  w25, #WHY_NOT_BY_TOUCH
    ldrb w9, [x22, #INFO_USED_UP]
    cbz  w9, refuse
    ldr  x9, [x22, #INFO_EVENT]
    cbnz x9, refuse
    ldrb w9, [x22, #INFO_REACH]
    str  w9, [x19, #MB_RES_REACH]
    // on whom: only those in the game's list, and with him, are asked about (its test reads through null for one it does not find)
    str  wzr, [sp, #0x80]
    mov  w27, wzr
8:  ldr  w9, [x26, #(GP_MEMBERS + 8)]
    cmp  w27, w9
    b.ge 9f
    ldr  x9, [x26, #GP_MEMBERS]
    ldr  x9, [x9, w27, sxtw #3]
    add  w27, w27, #1
    cbz  x9, 8b
    ldrb w2, [x9, #MEMBER_ID]
    cmp  w2, #7
    b.hi 8b
    ldrb w10, [x9, #MEMBER_JOINED]
    cbz  w10, 8b
    ldrb w10, [x9, #MEMBER_AWAY]
    cbnz w10, 8b
    str  w2, [sp, #0x84]
    mov  x0, x28
    mov  x1, x22
    mov  w3, wzr
    bl   dq_item_fits
    tbz  w0, #0, 8b
    ldr  w9, [sp, #0x84]
    mov  w10, #1
    lsl  w10, w10, w9
    ldr  w9, [sp, #0x80]
    orr  w9, w9, w10
    str  w9, [sp, #0x80]
    b    8b
9:  mov  w25, #WHY_NO_NEED
    ldr  w9, [sp, #0x80]
    str  w9, [x19, #MB_RES_WHO]
    cbz  w9, refuse
    mov  w24, #R_OK
    cmp  w21, #OP_ITEM_USE
    b.ne answer
    mov  w24, #R_REFUSED
    ldr  w3, [x19, #MB_TARGET]
    cmp  w3, #7
    b.hi refuse
    lsr  w9, w9, w3
    tbz  w9, #0, refuse
    ldr  x0, [x23, #GI_ITEMS]
    ldr  w1, [x19, #MB_BAG]
    ldr  w2, [x19, #MB_INDEX]
    bl   dq_item_use
    mov  w25, #WHY_NO_EFFECT
    tbz  w0, #0, refuse
    mov  w24, #R_OK
    b    answer

    // Gear. x27 the item manager, x28 the companion, x22 the piece (0: none, the place is to be empty), x26 the companion's own bag
gear:
    stp  xzr, xzr, [sp, #F_WORN]
    stp  xzr, xzr, [sp, #F_OFF]
    stp  xzr, xzr, [sp, #F_DUAL]
    str  xzr, [sp, #F_OLD]
    mov  w25, #WHY_NOT_LOADED
    ldr  x27, [x23, #GI_ITEMS]
    cbz  x27, refuse
    mov  w25, #WHY_BUSY
    ldrb w9, [x27, #IM_LOCKED]
    cbnz w9, refuse
    mov  w25, #WHY_GONE
    ldr  w9, [x19, #MB_SLOT]
    sub  w9, w9, #1
    cmp  w9, #6
    b.hs refuse
    mov  w25, #WHY_AWAY
    ldr  w11, [x19, #MB_TARGET]
    ldr  x9, [x26, #GP_MEMBERS]
    ldr  w10, [x26, #(GP_MEMBERS + 8)]
1:  subs w10, w10, #1
    b.lt refuse
    ldr  x28, [x9], #8
    cbz  x28, 1b
    ldrb w12, [x28, #MEMBER_ID]
    cmp  w12, w11
    b.ne 1b
    cmp  w11, #7
    b.hi refuse
    ldrb w12, [x28, #MEMBER_JOINED]
    cbz  w12, refuse
    ldrb w12, [x28, #MEMBER_AWAY]
    cbnz w12, refuse
    mov  w25, #WHY_NOT_LOADED
    ldrb w9, [x28, #MEMBER_BAG]
    cmp  w9, #7
    b.hi refuse
    mov  w10, #0x30
    umaddl x26, w9, w10, x27
    add  x26, x26, #IM_BAGS
    // may they hold a second weapon?
    add  x0, sp, #F_DUAL
    mov  x1, x28
    add  x2, x28, #MEMBER_WORN
    mov  w3, #0x1f
    bl   dq_gear_dual
    ldr  w9, [sp, #(F_DUAL + 8)]
    cmp  w9, #0
    cset w9, gt
    str  w9, [x19, #MB_RES_REACH]
    // what is worn, and what of it there
    add  x0, sp, #F_WORN
    mov  x1, x27
    ldr  w2, [x19, #MB_TARGET]
    bl   dq_gear_worn
    mov  x22, xzr
    ldr  x9, [sp, #F_WORN]
    ldr  w10, [sp, #(F_WORN + 8)]
    ldr  w11, [x19, #MB_SLOT]
2:  subs w10, w10, #1
    b.lt 3f
    ldr  x12, [x9], #8
    ldrb w13, [x12, #STACK_SLOT]
    cmp  w13, w11
    b.ne 2b
    ldr  x13, [x12, #STACK_ITEM]
    str  x13, [sp, #F_OLD]
    b    2b
3:  mov  w25, #WHY_GONE
    ldr  w9, [x19, #MB_BAG]
    cmn  w9, #1
    b.ne 4f
    // none in its place: the companion saw the same piece there
    cmp  w21, #OP_GEAR_ON
    b.eq gear_end
    ldr  x9, [sp, #F_OLD]
    ldr  x10, [x19, #MB_ITEM]
    cmp  x9, x10
    b.ne gear_end
    cmp  w21, #OP_GEAR_OFF
    b.ne gear_values
    cbz  x9, gear_end
    b    gear_values
    // a piece: still where the companion saw it, and not worn?
4:  cmp  w21, #OP_GEAR_OFF
    b.eq gear_end
    cmp  w9, #BAG_GEAR
    b.hi gear_end
    mov  w10, #0x30
    umaddl x9, w9, w10, x27
    ldr  w10, [x19, #MB_INDEX]
    ldr  w11, [x9, #(IM_BAGS + 8)]
    cmp  w11, #1
    b.lt gear_end
    cmp  w10, w11
    b.hs gear_end
    ldr  x9, [x9, #IM_BAGS]
    cbz  x9, gear_end
    lsl  x10, x10, #4
    ldr  x9, [x9, x10]
    cbz  x9, gear_end
    ldr  x10, [x9, #STACK_ITEM]
    ldr  x11, [x19, #MB_ITEM]
    cbz  x11, gear_end
    cmp  x10, x11
    b.ne gear_end
    ldrb w10, [x9, #STACK_SLOT]
    cbnz w10, gear_end
    mov  x22, x9
    str  x11, [sp, #0x70]
    mov  w25, #WHY_CANNOT_WEAR
    mov  x0, x27
    ldr  w1, [x19, #MB_TARGET]
    add  x2, sp, #0x70
    bl   dq_gear_may
    tbz  w0, #0, gear_end
    ldr  x9, [x23, #GI_CHALLENGES]
    cbz  x9, 5f
    ldrb w9, [x9, #CH_NO_ARMOUR]
    cbz  w9, 5f
    mov  x0, x27
    add  x1, sp, #0x70
    bl   dq_gear_class
    cbz  x0, gear_end
    ldrb w9, [x0, #CLASS_KIND]
    sub  w9, w9, #11
    cmp  w9, #15
    b.hs 5f
    mov  w25, #WHY_NO_ARMOUR
    b    gear_end
5:  mov  x0, x27
    add  x1, sp, #F_WORN
    ldr  w2, [x19, #MB_TARGET]
    ldr  w3, [x19, #MB_SLOT]
    mov  x4, x22
    add  x5, sp, #F_OFF
    bl   dq_gear_fits
    tbz  w0, #0, gear_end
    ldr  w9, [x19, #MB_BAG]
    ldrb w1, [x28, #MEMBER_BAG]
    cmp  w9, w1
    b.eq gear_values
    mov  w25, #WHY_BAG_FULL
    mov  x0, x27
    ldr  x2, [sp, #0x70]
    bl   dq_bag_room
    cmp  w0, #1
    b.lt gear_end
    // the values it would make: a list of what stays on, and the piece
gear_values:
    add  x9, sp, #F_ENTRIES
    mov  w10, wzr                   // how many
    mov  w17, wzr                   // what comes off
    ldr  x11, [sp, #F_WORN]
    ldr  w12, [sp, #(F_WORN + 8)]
    ldr  w16, [x19, #MB_SLOT]
1:  subs w12, w12, #1
    b.lt 4f
    ldr  x13, [x11], #8
    ldrb w14, [x13, #STACK_SLOT]
    cmp  w14, w16                   // its place is taken in any case
    b.eq 3f
    ldr  x15, [sp, #F_OFF]
    ldr  w0, [sp, #(F_OFF + 8)]
2:  subs w0, w0, #1
    b.lt 5f
    ldr  x1, [x15], #8
    cmp  x1, x13
    b.ne 2b
3:  mov  w0, #1
    lsl  w0, w0, w14
    orr  w17, w17, w0
    b    1b
5:  cmp  w10, #7
    b.ge 1b
    ldr  x0, [x13, #STACK_ITEM]
    stp  x0, x14, [x9], #0x10
    add  w10, w10, #1
    b    1b
4:  str  w17, [x19, #MB_RES_WHO]
    cbz  x22, 6f
    ldr  x0, [sp, #0x70]
    stp  x0, x16, [x9]
    add  w10, w10, #1
6:  add  x9, sp, #F_ENTRIES
    str  x9, [sp, #F_LIST]
    stp  w10, w10, [sp, #(F_LIST + 8)]
    add  x0, sp, #F_STATS
    mov  x1, x28
    add  x2, sp, #F_LIST
    mov  w3, wzr
    mov  w4, #1
    bl   dq_gear_values
    ldp  x9, x10, [sp, #F_STATS]
    stp  x9, x10, [x19, #MB_RES_STATS]
    ldp  x9, x10, [sp, #(F_STATS + 0x10)]
    stp  x9, x10, [x19, #(MB_RES_STATS + 0x10)]
    ldp  w9, w10, [sp, #(F_STATS + 0x20)]
    stp  w9, w10, [x19, #(MB_RES_STATS + 0x20)]
    ldr  w9, [sp, #(F_STATS + 0x28)]
    str  w9, [x19, #(MB_RES_STATS + 0x28)]
    mov  w25, wzr
gear_end:
    ldr  x0, [sp, #F_DUAL]
    bl   release
    ldr  x0, [sp, #F_WORN]
    bl   release
    ldr  x0, [sp, #F_OFF]
    bl   release
    cbnz w25, refuse
    mov  w24, #R_OK
    cmp  w21, #OP_GEAR_CHECK
    b.eq answer
    mov  w24, #R_REFUSED
    mov  w25, #WHY_NO_EFFECT
    cmp  w21, #OP_GEAR_OFF
    b.eq gear_off
    // on: to the companion's own bag, on there, and what it replaces to the gear's bag
    ldr  w2, [x19, #MB_BAG]
    ldrb w1, [x28, #MEMBER_BAG]
    cmp  w1, w2
    b.eq 7f
    mov  x0, x27
    ldr  w3, [x19, #MB_INDEX]
    mov  w4, #1
    bl   dq_bag_move
7:  mov  x0, x26                    // (a bag is put in order after a change: places are looked for again)
    ldr  x1, [sp, #0x70]
    mov  w2, wzr
    bl   find
    tbnz w0, #31, refuse
    mov  w3, w0
    mov  x0, x27
    ldr  w1, [x19, #MB_TARGET]
    ldr  w2, [x19, #MB_SLOT]
    bl   dq_gear_on
    mov  x0, x26
    ldr  x1, [sp, #0x70]
    ldr  w2, [x19, #MB_SLOT]
    bl   find
    tbnz w0, #31, refuse
    ldr  w9, [x19, #MB_BAG]
    ldrb w2, [x28, #MEMBER_BAG]
    cmp  w9, w2
    b.eq gear_show
    ldr  x1, [sp, #F_OLD]
    cbz  x1, gear_show
    mov  x0, x26
    mov  w2, wzr
    bl   find
    tbnz w0, #31, gear_show
    mov  w3, w0
    mov  x0, x27
    mov  w1, #BAG_GEAR
    ldrb w2, [x28, #MEMBER_BAG]
    mov  w4, #1
    bl   dq_bag_move
    b    gear_show
gear_off:
    mov  x0, x27
    ldr  w1, [x19, #MB_TARGET]
    ldr  w2, [x19, #MB_SLOT]
    bl   dq_gear_off
    mov  x0, x26
    ldr  x1, [sp, #F_OLD]
    ldr  w2, [x19, #MB_SLOT]
    bl   find
    tbz  w0, #31, refuse
gear_show:
    mov  w24, #R_OK
    ldr  x9, [sp, #0x78]
    ldr  x0, [x9, #MENUS_ASKED]
    cbz  x0, answer
    ldr  w1, [x19, #MB_TARGET]
    bl   dq_gear_show
    b    answer

    // The skill screen
skills:
    mov  w25, #WHY_NO_POINTS
    ldr  x9, [x26, #GP_MEMBERS]
    ldr  w10, [x26, #(GP_MEMBERS + 8)]
1:  subs w10, w10, #1
    b.lt refuse
    ldr  x11, [x9], #8
    cbz  x11, 1b
    ldrb w12, [x11, #MEMBER_JOINED]
    cbz  w12, 1b
    ldrb w12, [x11, #MEMBER_AWAY]
    cbnz w12, 1b
    ldr  w12, [x11, #MEMBER_POINTS]
    cmp  w12, #1
    b.lt 1b
    mov  w25, #WHY_BUSY
    ldr  x28, [sp, #0x78]
    ldr  x9, [x28, #MENUS_ROOT]
    cbz  x9, refuse
    ldr  x27, [x22, #PC_HUD]
    cbz  x27, refuse
    mov  x0, x27
    bl   dq_menu_may
    tbz  w0, #0, refuse
    mov  w24, #R_OK
    cmp  w21, #OP_SKILLS_OPEN
    b.ne answer
    mov  w24, #R_REFUSED
    mov  x0, x27
    mov  x1, x22
    mov  w2, wzr
    bl   dq_menu_buttons
    ldr  x9, [x23, #GI_MENU_START]
    cbz  x9, 2f
    strb wzr, [x9, #MS_FLAG]
2:  add  x0, sp, #0x70
    adr  x1, from_menu
    mov  w2, wzr
    mov  w3, #1
    mov  w4, #1
    mov  w5, #-1
    bl   dq_name
    mov  x0, x28
    mov  w1, #MENU_SKILLS
    ldr  x2, [sp, #0x70]
    mov  w3, wzr
    mov  w4, wzr
    bl   dq_menu_open
    mov  x0, x22
    bl   menu_opened                // (also when it did not open: this gives the buttons back once no menu is there)
    mov  w9, #1
    str  w9, [x19, #MB_TIDY]
    mov  w25, #WHY_NO_EFFECT
    ldr  w9, [x28, #MENUS_OPEN]
    cmp  w9, #1
    b.lt refuse
    ldr  x9, [x28, #MENUS_LIST]
    ldr  x9, [x9]
    ldr  w9, [x9, #MENU_ID]
    cmp  w9, #MENU_SKILLS
    b.ne refuse
    mov  w24, #R_OK
    b    answer

    // The rest of the game's own routine for its menu button, from where it has found the menu open: x19 the controller, in its frame
menu_opened:
    str  x21, [sp, #-0x30]!
    stp  x20, x19, [sp, #0x10]
    stp  x29, x30, [sp, #0x20]
    add  x29, sp, #0x20
    mov  x19, x0
    b    dq_menu_opened

    // The place in a bag (x0) of the thing named x1 that is worn at w2 (0: not worn), or -1
find:
    ldr  w10, [x0, #8]
    ldr  x9, [x0]
    mov  w0, wzr
1:  cmp  w0, w10
    b.ge 2f
    ldr  x11, [x9], #0x10
    cbz  x11, 3f
    ldr  x12, [x11, #STACK_ITEM]
    ldrb w13, [x11, #STACK_SLOT]
    cmp  x12, x1
    ccmp w13, w2, #0, eq
    b.eq 4f
3:  add  w0, w0, #1
    b    1b
2:  mov  w0, #-1
4:  ret

    // Gives an array of the game's back to its allocator
release:
    cbz  x0, 1f
    mov  x1, x0
    adrp x9, dq_allocator
    add  x9, x9, :lo12:dq_allocator
    ldr  x0, [x9]
    cbz  x0, 1f
    ldr  x9, [x0]
    ldr  x9, [x9, #0x28]
    br   x9
1:  ret

    // The status bar the skill screen leaves behind
tidy:
    ldr  x0, [sp, #0x50]
    bl   dq_hud
    cbz  x0, asked
    ldr  x0, [x0, #HUD_MENUS]
    cbz  x0, asked
    ldr  w9, [x0, #MENUS_OPEN]
    add  w20, w20, #1
    cmp  w9, #0
    csinc w20, w20, wzr, eq
    str  w20, [x19, #MB_TIDY]
    cmp  w20, #TIDY_AFTER
    b.lt asked
    str  wzr, [x19, #MB_TIDY]
    stp  xzr, xzr, [sp, #F_STATS]   // (a script call's frame, without a script)
    stp  xzr, xzr, [sp, #(F_STATS + 0x10)]
    stp  xzr, xzr, [sp, #(F_STATS + 0x20)]
    add  x1, sp, #F_STATS
    mov  x2, xzr
    bl   dq_hide_status
    b    asked

from_menu:
    .asciz "MainCommand"
    .balign 4

refuse:
    str  w25, [x19, #MB_RES_WHY]
answer:
    str  w24, [x19, #MB_RES_CODE]
    add  x9, x19, #MB_RES_SEQ
    stlr w20, [x9]
done:
    ldr  d0, [sp, #0x58]
    ldr  x0, [sp, #0x50]
    ldp  x27, x28, [sp, #0x60]
    ldp  x25, x26, [sp, #0x40]
    ldp  x23, x24, [sp, #0x30]
    ldp  x21, x22, [sp, #0x20]
    ldp  x19, x20, [sp, #0x10]
    ldp  x29, x30, [sp], #FRAME
    str  d12, [sp, #-0x90]!         // the overwritten instruction
    b    dq_resume
