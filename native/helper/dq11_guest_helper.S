// SPDX-License-Identifier: GPL-3.0-or-later
//
// DRAGON QUEST XI S guest helper -- format-2 load-plan code.
// Title 01006C300E9F0000, update 1.0.3 (v196608), main build 1719AABFA5EAE42B.
//
// Fast travel (the game's Zoom spell) from the companion's world map. The game's own code does the travelling and its own
// rules decide; the helper only asks them, on the game thread, and starts the travel when all of them say yes.
//
// Hooked site: AJackFieldPlayerController::Tick (main+0x7d0f40), entry instruction `str d12, [sp, #-0x90]!` (fc170fec).
// Live in: x0 (the controller) and s0 (DeltaTime). The helper keeps both, works in its own frame and leaves by running the
// overwritten instruction and branching to main+0x7d0f44 ("reproduce and resume", native/helper/README.md). The battle
// controller's Tick (main+0x7c61e0) calls this one too, so a battle is told by the controller's own Tick slot.
//
// What is asked, in this order (the first "no" is the answer's reason):
//   * not a battle's controller; it is the local player's; the game data is there (none at the title or while loading);
//   * no menu open: the HUD's menu stack is empty (what the game's menu button looks at first);
//   * the player conditions (EJackGamePlayerCondition): input, move input, movement, and Zoom itself (RuraDisabled);
//   * main+0x7ce6d0: may the main menu be opened now? The spell is cast from that menu, so its rule is Zoom's rule;
//   * main+0xe27500: has the hero learned Zoom? (only with the hero in the list it reads: it does not check that itself);
//   * the place: its row in DT_Rura (table 0x39f), found by the name of its open flag, and that flag's value: 1 can be
//     travelled to, 2 is listed but closed by the story, 0 is not found yet. The same test as the game's own Zoom list.
// Then main+0xb770e0, what the Zoom list calls for the chosen row, with the arguments of the game's own RuraJump command
// (purpose 1 Zoom, no bag, the hero). It handles a low ceiling and the like itself, as when the spell is cast by hand.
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
.equ MB_RES_SEQ,   0x060
.equ MB_RES_CODE,  0x064
.equ MB_RES_WHY,   0x068
.equ MB_EPOCH,     0xFFC

.equ OP_CHECK, 1           // the rules only: nothing in the game changes
.equ OP_TRAVEL, 2          // the rules, then the travel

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

.equ VT_TICK,        0x438
.equ GI_LOCALS,      0x048 // TArray<ULocalPlayer*>
.equ LP_CONTROLLER,  0x040
.equ GI_FLAGS,       0x108
.equ GI_PLAYER,      0x128
.equ GP_CONDITIONS,  0x0a0
.equ GP_MEMBERS,     0x0f0 // TArray
.equ MEMBER_ID,      0x075
.equ COND_LIST,      0x1c8 // TArray, 0x70 bytes each, the state at +0x1b
.equ COND_COUNT,     26
.equ COND_INPUT,     (0 * 0x70 + 0x1b)
.equ COND_MOVE_IN,   (1 * 0x70 + 0x1b)
.equ COND_MOVEMENT,  (10 * 0x70 + 0x1b)
.equ COND_ZOOM,      (15 * 0x70 + 0x1b)
.equ HUD_MENUS,      0x610
.equ MENUS_OPEN,     0x388
.equ TABLE_RURA,     0x39f
.equ ROW_JUMP_TAG,   0x10
.equ ROW_OPEN_FLAG,  0x30
.equ GROUPS,         0x060 // the flag groups, TArray
.equ GROUP_KIND,     0x034
.equ KIND_RURA,      4
.equ VT_FLAG_VALUE,  0x270

dq11_guest_helper_entry:
    stp  x29, x30, [sp, #-0x70]!
    mov  x29, sp
    stp  x19, x20, [sp, #0x10]
    stp  x21, x22, [sp, #0x20]
    stp  x23, x24, [sp, #0x30]
    stp  x25, x26, [sp, #0x40]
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

    add  x9, x19, #MB_REQ_SEQ
    ldar w20, [x9]
    ldr  w10, [x19, #MB_RES_SEQ]
    cmp  w20, w10
    b.eq done
    str  wzr, [x19, #MB_RES_WHY]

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
    cmp  w21, #OP_TRAVEL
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
    str  x9, [sp, #0x60]
    mov  x0, x22
    add  x1, sp, #0x60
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

refuse:
    str  w25, [x19, #MB_RES_WHY]
answer:
    str  w24, [x19, #MB_RES_CODE]
    add  x9, x19, #MB_RES_SEQ
    stlr w20, [x9]
done:
    ldr  d0, [sp, #0x58]
    ldr  x0, [sp, #0x50]
    ldp  x25, x26, [sp, #0x40]
    ldp  x23, x24, [sp, #0x30]
    ldp  x21, x22, [sp, #0x20]
    ldp  x19, x20, [sp, #0x10]
    ldp  x29, x30, [sp], #0x70
    str  d12, [sp, #-0x90]!         // the overwritten instruction
    b    dq_resume
