// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
//
// FINAL FANTASY VI (Pixel Remaster) guest helper -- format-2 load-plan code.
// Title 0100AA001415E000, update v458752, main build E77331AA7883B5886F853491D38D61EF.
//
// One job: while the companion's "Hide battle menu on top" option is on, keep the game's own
// battle menu windows invisible on the first screen. Nothing else is touched: no gameplay value,
// no save data, no input. The windows keep running (they take input, move their cursors, open and
// close as always); they are only drawn at a scale too small to see.
//
// Hooked site: MainGame.LateUpdate(), RVA 0x1B14E90, entry instruction
// `stp x29, x30, [sp, #-0x40]!` (bytes fd7bbca9). The load plan replaces that one instruction with
// `b ff6_guest_helper_entry`; the helper re-executes it first ("reproduce and resume", the Belmont
// and Monster Sanctuary pattern, native/helper/README.md), works in its own disposable frame below
// it and branches back to 0x1B14E94. MainGame.LateUpdate runs once per frame on Unity's main
// thread after every Update and after the Animator evaluation, so the scale it writes is the
// scale the frame is drawn with.
//
// Windows held (what the prefab of the game's KeyInput battle UI says they are; see
// native/helper/FF6-HELPER.md and the research notes). Each is a Component of the window's root
// GameObject, so its Transform is the window itself:
//   k  window                          reached from
//   0  command_select_window           BattleInfomationController.commandSelectController  +0x40
//   1  item_info_window                BattleInfomationController.itemSelectController     +0x50
//   2  target_info_window (header)     BattleInfomationController.targetInfomationController +0x58
//   3  ability_info_window (magic...)  BattleInfomationController.abilityController        +0x70
//   4  equip_select_window             BattleInfomationController.equipInfomationConroller +0x78
//   5  key help bar (idle state)       BattleInfomationController.iconController           +0x80
//   6  command_message_window          BattleMenuController.messageController              +0x28
//   7  command_input_window (Sabin)    BattleMenuController.commandInputController         +0x38
// Not held: the party HP/ATB window and the enemy name window (and their target-select twins), the
// Setzer slot window, the pause menu and every result screen.
//
// Hold = option on (mailbox bit 0) and the module's lease (a heartbeat value it renews every
// sample) not run out. Otherwise, and whenever the helper holds a window, it gives the window the
// scale the game last wrote -- but only if the transform is still at the helper's own mark. A
// window that is gone (Unity-destroyed) or replaced by a new one is forgotten, never touched.
// Calls into the game only happen on live objects (UnityEngine.Object.m_CachedPtr != 0): a
// destroyed one would make get_transform throw, and a managed exception cannot unwind through
// this code.

.text
.global ff6_guest_helper_entry

// ---- mailbox offsets (keep in sync with native/modules/ff6_helper_mailbox.h) ----
.equ MB_MAGIC,      0x000
.equ MB_HEARTBEAT,  0x004   // guest: +1 every MainGame.LateUpdate
.equ MB_HIDE_ON,    0x080   // module: bit 0 hide the battle menu
.equ MB_HIDE_LEASE, 0x084   // module: heartbeat value the hide holds until
.equ MB_DIAG_PASSES, 0x0A0  // guest: passes that ran with the lease fresh and the option on
.equ MB_DIAG_HELD,  0x0A4   // guest: bit k set while window k is held
.equ MB_DIAG_STATE, 0x0A8   // guest: BattleInfomationController state tag, -1 when no battle UI
.equ MB_DIAG_MENU,  0x0B0   // guest: BattleMenuController (u64, 0 when none)
.equ MB_DIAG_INFO,  0x0B8   // guest: BattleInfomationController (u64, 0 when none)
.equ MB_STATE,      0x100   // guest: 8 blocks of 0x20: held, pad, transform, game scale (3 f32)
.equ MB_STATE_STRIDE, 0x20
.equ MB_EPOCH,      0xFFC

// ---- game layout (Il2CppDumper dump of this build) ----
.equ UI_MENU,       0xA0    // BattleUIManager.keyMenu (KeyInput BattleMenuController)
.equ MENU_MESSAGE,  0x28    // BattleMenuController.messageController
.equ MENU_INFO,     0x30    // BattleMenuController.infomationController
.equ MENU_INPUT,    0x38    // BattleMenuController.commandInputController
.equ INFO_STATEMACHINE, 0x98
.equ SM_CURRENT,    0x10
.equ STATE_TAG,     0x10
.equ OBJ_CACHED_PTR, 0x10   // UnityEngine.Object.m_CachedPtr: 0 once the native object is destroyed

// The held windows' mark: (2^-20, 2^-20, 0.125). A scale the game never writes, so any other
// value on a held transform is the game's own and is what comes back. x and y are far below a
// pixel at any window size and still finite, so the layout and scroll code keeps working on a
// transform whose matrix is invertible.
.equ MARK_XY_BITS,  0x35800000
.equ MARK_Z_BITS,   0x3E000000

// Save everything the helper touches in a disposable 0xB0-byte frame (x29 = it).
.macro HELPER_FRAME_SAVE
    sub  sp, sp, #0xB0
    stp  x0,  x30, [sp, #0x00]
    stp  x19, x20, [sp, #0x10]
    stp  x21, x22, [sp, #0x20]
    stp  x23, x24, [sp, #0x30]
    stp  x25, x26, [sp, #0x40]
    stp  x27, x28, [sp, #0x50]
    stp  d8,  d9,  [sp, #0x60]
    stp  d10, d11, [sp, #0x70]
    stp  d12, d13, [sp, #0x80]
    stp  d14, d15, [sp, #0x90]
    stp  x29, x1,  [sp, #0xA0]
    mov  x29, sp
.endm
.macro HELPER_FRAME_RESTORE
    ldp  x29, x1,  [sp, #0xA0]
    ldp  x0,  x30, [sp, #0x00]
    ldp  x19, x20, [sp, #0x10]
    ldp  x21, x22, [sp, #0x20]
    ldp  x23, x24, [sp, #0x30]
    ldp  x25, x26, [sp, #0x40]
    ldp  x27, x28, [sp, #0x50]
    ldp  d8,  d9,  [sp, #0x60]
    ldp  d10, d11, [sp, #0x70]
    ldp  d12, d13, [sp, #0x80]
    ldp  d14, d15, [sp, #0x90]
    add  sp, sp, #0xB0
.endm

// Hold window k (component read from [base + off], 0 when the base is missing).
.macro HOLD base, off, k
    mov  x0, #0
    cbz  \base, 1f
    ldr  x0, [\base, #\off]
1:  add  x1, x19, #(MB_STATE + \k * MB_STATE_STRIDE)
    mov  w2, w26
    bl   hide_component
.endm

ff6_guest_helper_entry:
    stp  x29, x30, [sp, #-0x40]!      // the instruction the plan replaced
    HELPER_FRAME_SAVE
    adrp x19, ff6_mailbox_base
    add  x19, x19, :lo12:ff6_mailbox_base
    ldr  w9, [x19, #MB_MAGIC]
    movz w10, #0x4646
    movk w10, #0x4836, lsl #16        // 'FF6H'
    cmp  w9, w10
    b.ne helper_done
    ldr  w9, [x19, #MB_HEARTBEAT]
    add  w9, w9, #1
    str  w9, [x19, #MB_HEARTBEAT]
    bl   hide_pass
helper_done:
    HELPER_FRAME_RESTORE
    b    ff6_resume

// ---------------------------------------------------------------------------
// One pass over the eight windows.
// ---------------------------------------------------------------------------
hide_pass:
    stp  x30, x26, [sp, #-0x30]!
    stp  x27, x28, [sp, #0x10]
    str  x20, [sp, #0x20]
    // w26 = hold: option on and the lease (heartbeat value) not run out
    mov  w26, #0
    ldr  w9, [x19, #MB_HIDE_ON]
    tbz  w9, #0, 1f
    ldr  w9, [x19, #MB_HIDE_LEASE]
    ldr  w10, [x19, #MB_HEARTBEAT]
    sub  w9, w9, w10
    tbnz w9, #31, 1f
    mov  w26, #1
    ldr  w9, [x19, #MB_DIAG_PASSES]
    add  w9, w9, #1
    str  w9, [x19, #MB_DIAG_PASSES]
1:  // x28 = BattleMenuController, x27 = BattleInfomationController (0 when not there / destroyed)
    mov  x27, #0
    mov  x28, #0
    adrp x0, ff6_slot_battle_ui
    add  x0, x0, :lo12:ff6_slot_battle_ui
    bl   load_instance
    cbz  x0, 2f
    ldr  x0, [x0, #UI_MENU]
    bl   live_object
    mov  x28, x0
    cbz  x28, 2f
    ldr  x0, [x28, #MENU_INFO]
    bl   live_object
    mov  x27, x0
2:  str  x28, [x19, #MB_DIAG_MENU]
    str  x27, [x19, #MB_DIAG_INFO]
    mov  w9, #-1
    cbz  x27, 3f
    ldr  x0, [x27, #INFO_STATEMACHINE]
    bl   machine_tag
    mov  w9, w0
3:  str  w9, [x19, #MB_DIAG_STATE]
    HOLD x27, 0x40, 0
    HOLD x27, 0x50, 1
    HOLD x27, 0x58, 2
    HOLD x27, 0x70, 3
    HOLD x27, 0x78, 4
    HOLD x27, 0x80, 5
    HOLD x28, MENU_MESSAGE, 6
    HOLD x28, MENU_INPUT, 7
    // which windows are held now
    mov  w9, #0
    mov  w10, #0
    add  x11, x19, #MB_STATE
4:  ldr  w12, [x11], #MB_STATE_STRIDE
    cmp  w12, #0
    cset w12, ne
    lsl  w12, w12, w10
    orr  w9, w9, w12
    add  w10, w10, #1
    cmp  w10, #8
    b.ne 4b
    str  w9, [x19, #MB_DIAG_HELD]
    ldr  x20, [sp, #0x20]
    ldp  x27, x28, [sp, #0x10]
    ldp  x30, x26, [sp], #0x30
    ret

// x0 = component (0 allowed), x1 = its state block (+0 held, +8 transform, +0x10 the game's
// latest scale, 3 x f32), w2 = hold. See the header comment for the rules.
hide_component:
    stp  x30, x25, [sp, #-0x30]!
    stp  x26, x27, [sp, #0x10]
    str  x28, [sp, #0x20]
    mov  x25, x0
    mov  x26, x1
    mov  w27, w2
    cbz  x25, hc_gone
    ldr  x9, [x25, #OBJ_CACHED_PTR]
    cbz  x9, hc_gone
    cbz  w27, hc_release
    mov  x0, x25
    mov  x1, #0
    bl   ff6_component_get_transform
    cbz  x0, hc_out
    mov  x25, x0                                // the transform
    ldr  w9, [x26, #0]
    cbz  w9, 1f
    ldr  x10, [x26, #8]
    cmp  x10, x25
    b.eq 1f
    str  wzr, [x26, #0]                         // another object than the one held: forget it
1:  mov  x0, x25
    mov  x1, #0
    bl   ff6_transform_get_local_scale
    bl   scale_is_mark
    cbz  w0, 2f
    ldr  w9, [x26, #0]
    cbnz w9, hc_out                             // still our mark: nothing to do
    fmov s0, #1.0                               // held state lost: the windows rest at scale 1
    fmov s1, #1.0
    fmov s2, #1.0
2:  str  s0, [x26, #16]                         // the game's own latest scale: keep it, mark
    str  s1, [x26, #20]
    str  s2, [x26, #24]
    str  x25, [x26, #8]
    mov  w9, #1
    str  w9, [x26, #0]
    movz w9, #(MARK_XY_BITS >> 16), lsl #16
    fmov s0, w9
    fmov s1, w9
    movz w9, #(MARK_Z_BITS >> 16), lsl #16
    fmov s2, w9
    mov  x0, x25
    mov  x1, #0
    bl   ff6_transform_set_local_scale
    b    hc_out
hc_gone:
    str  wzr, [x26, #0]                         // missing or destroyed: nothing to give back
    b    hc_out
hc_release:
    ldr  w9, [x26, #0]
    cbz  w9, hc_out
    str  wzr, [x26, #0]
    mov  x0, x25
    mov  x1, #0
    bl   ff6_component_get_transform
    ldr  x10, [x26, #8]
    cmp  x0, x10
    b.ne hc_out                                 // a different window now
    mov  x25, x0
    mov  x1, #0
    bl   ff6_transform_get_local_scale
    bl   scale_is_mark
    cbz  w0, hc_out                             // the game set its own scale since: keep it
    ldr  s0, [x26, #16]
    ldr  s1, [x26, #20]
    ldr  s2, [x26, #24]
    mov  x0, x25
    mov  x1, #0
    bl   ff6_transform_set_local_scale
hc_out:
    ldr  x28, [sp, #0x20]
    ldp  x26, x27, [sp, #0x10]
    ldp  x30, x25, [sp], #0x30
    ret

// s0..s2 = a localScale -> w0 = 1 when it is the helper's own mark, bit exact. Leaf; keeps s0..s2.
scale_is_mark:
    fmov w9, s0
    fmov w10, s1
    cmp  w9, w10
    movz w11, #(MARK_XY_BITS >> 16), lsl #16
    ccmp w9, w11, #0, eq
    fmov w10, s2
    movz w11, #(MARK_Z_BITS >> 16), lsl #16
    ccmp w10, w11, #0, eq
    cset w0, eq
    ret

// ---------------------------------------------------------------------------
// Small helpers (local bl/ret: x30 here is our own chain, already saved).
// ---------------------------------------------------------------------------
// x0 = address of a TypeInfo slot -> x0 = static field 0 (the Instance) or 0.
load_instance:
    ldr  x9, [x0]
    cbz  x9, 1f
    tst  x9, #7                       // an uninitialised slot holds an odd metadata token
    b.ne 1f
    ldr  x9, [x9, #0xB8]
    cbz  x9, 1f
    ldr  x0, [x9]
    ret
1:  mov  x0, #0
    ret

// x0 = a managed UnityEngine.Object -> x0 unchanged when it is a 8-aligned pointer whose native
// object is alive (m_CachedPtr != 0), else 0.
live_object:
    cbz  x0, 1f
    tst  x0, #7
    b.ne 1f
    ldr  x9, [x0, #OBJ_CACHED_PTR]
    cbz  x9, 1f
    ret
1:  mov  x0, #0
    ret

// x0 = StateMachine<T>* -> w0 = CurrentState.Tag or -1.
machine_tag:
    cbz  x0, 1f
    ldr  x0, [x0, #SM_CURRENT]
    cbz  x0, 1f
    ldr  w0, [x0, #STATE_TAG]
    ret
1:  mov  w0, #-1
    ret
