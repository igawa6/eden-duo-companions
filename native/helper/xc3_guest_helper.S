// SPDX-License-Identifier: GPL-3.0-or-later
//
// Xenoblade Chronicles 3 guest helper -- format-2 load-plan code.
// Title 010074F013262000, Ver. 2.2.1, build 82D187FE9EF9BE921B8E1B1CDDF7BD28.
//
// Hooked site: the game's per-frame update, main+0x675A4, run once per frame on MainThread
// with x0-x2 live (the framework object and two context pointers). Its entry instruction
// `stp x29, x30, [sp, #-0x30]!` (fd7bbda9) is replaced with `b xc3_guest_helper_entry`.
// The helper re-executes that instruction, does its work in a separate scratch frame below
// it, restores every register it touched and resumes at main+0x675A8, so the update sees the
// stack exactly as the unpatched entry would leave it.
//
// Mailbox: native/modules/xc3_helper_mailbox.h is the source of truth for every offset and
// code below; tools/xenoblade-chronicles-3/build_helper_plan.py resolves the external symbols.

.text
.global xc3_guest_helper_entry
xc3_guest_helper_entry:
    stp  x29, x30, [sp, #-0x30]!

    sub  sp, sp, #0xE0
    stp  x0,  x1,  [sp, #0x00]
    stp  x2,  x3,  [sp, #0x10]
    stp  x4,  x5,  [sp, #0x20]
    stp  x6,  x7,  [sp, #0x30]
    stp  x8,  x30, [sp, #0x40]
    stp  x19, x20, [sp, #0x50]
    stp  x21, x22, [sp, #0x60]
    stp  x23, x24, [sp, #0x70]
    stp  x25, x26, [sp, #0x80]
    stp  x27, x28, [sp, #0x90]
    stp  d8,  d9,  [sp, #0xA0]
    stp  d10, d11, [sp, #0xB0]
    stp  d12, d13, [sp, #0xC0]
    stp  d14, d15, [sp, #0xD0]

    adrp x19, xc3_mailbox_base
    add  x19, x19, :lo12:xc3_mailbox_base

    // heartbeat (0x04): only this helper writes it.
    ldr  w9, [x19, #0x04]
    add  w9, w9, #1
    str  w9, [x19, #0x04]

    // magic (0x00) 'XC3H'; until the module seeds it, touch nothing else.
    ldr  w9, [x19, #0x00]
    movz w10, #0x4358
    movk w10, #0x4833, lsl #16
    cmp  w9, w10
    b.ne helper_done

    // req_seq (0x08) acquire, against result_seq (0x60).
    add  x9, x19, #0x08
    ldar w20, [x9]
    ldr  w21, [x19, #0x60]
    cmp  w20, w21
    b.eq helper_done

    // req_epoch (0x10) against the host epoch word (0xFFC); 0 means never seeded.
    ldr  w12, [x19, #0x10]
    add  x9, x19, #0xFFC
    ldar w13, [x9]
    cbz  w13, refuse_stale_epoch
    cmp  w12, w13
    b.ne refuse_stale_epoch

    ldr  w11, [x19, #0x0C]
    cmp  w11, #1
    b.eq op_ping
    cmp  w11, #2
    b.eq op_save
    cmp  w11, #3
    b.eq op_set_tracked
    b    refuse_bad_op

// PING: result_value = this tick's heartbeat.
op_ping:
    ldr  w9, [x19, #0x04]
    str  x9, [x19, #0x68]
    b    op_success

// SAVE: send the field's autosave manager (context[0]) the game's own autosave request event,
// {payload*, event type} with payload +8 kind 0 (request), +9 mode 0 (save the current state),
// +0xA priority 1, +0xC flags 1 (a manual request: no minimum interval). Its handler applies
// the game's can-save rules; it accepted the request when it left the idle state (+0x20 != 0).
op_save:
    ldr  x22, [x19, #0x70]
    cbz  x22, refuse_null_context
    ldr  x9, [x22]
    adrp x10, xc3_autosave_vtable
    add  x10, x10, :lo12:xc3_autosave_vtable
    cmp  x9, x10
    b.ne refuse_null_context
    ldr  w9, [x22, #0x20]
    cbnz w9, refuse_game
    // The event type id is a lazily numbered static: [GOT] -> guard byte, [GOT] -> id.
    adrp x9, xc3_autosave_event_guard
    ldr  x9, [x9, :lo12:xc3_autosave_event_guard]
    ldarb w10, [x9]
    cbz  w10, refuse_not_configured
    adrp x9, xc3_autosave_event_id
    ldr  x9, [x9, :lo12:xc3_autosave_event_id]
    ldr  w23, [x9]
    sub  sp, sp, #0x20
    stp  xzr, xzr, [sp]
    mov  w9, #0x10000
    str  w9, [sp, #0x08]
    mov  w9, #1
    str  w9, [sp, #0x0C]
    mov  x9, sp
    str  x9, [sp, #0x10]
    str  x23, [sp, #0x18]
    mov  x0, x22
    add  x1, sp, #0x10
    bl   xc3_autosave_on_event
    add  sp, sp, #0x20
    ldr  w9, [x22, #0x20]
    cbz  w9, refuse_game
    str  x9, [x19, #0x68]
    b    op_success

// SET_TRACKED: args[0] the quest id, args[1] 1 to activate it or 0 to deactivate it, through
// the routine behind the quest menu's Y (main+0x643C4C). It reads only +8 (the game context,
// [[[GameRoot]]+8]) and the u16 at +0x18 (the quest id) of the menu's quest entry, so a zeroed
// stand-in carries just those. It activates only a quest in progress (bounds-checked by id) and
// deactivates only the tracked one; the module confirms the change on the quest state.
op_set_tracked:
    ldr  x23, [x19, #0x18]
    cbz  x23, refuse_bad_argument
    lsr  x9, x23, #16
    cbnz x9, refuse_bad_argument
    ldr  x24, [x19, #0x20]
    cmp  x24, #1
    b.hi refuse_bad_argument
    adrp x9, xc3_game_root
    ldr  x9, [x9, :lo12:xc3_game_root]
    ldr  x9, [x9]
    cbz  x9, refuse_null_context
    ldr  x22, [x9, #0x08]
    cbz  x22, refuse_null_context
    sub  sp, sp, #0x20
    stp  xzr, x22, [sp]
    stp  xzr, x23, [sp, #0x10]
    mov  x0, sp
    mov  w1, w24
    bl   xc3_quest_set_active
    add  sp, sp, #0x20
    str  xzr, [x19, #0x68]
    b    op_success

refuse_not_configured: mov w0, #1; b acknowledge_refuse
refuse_bad_op:      mov w0, #2; b acknowledge_refuse
refuse_stale_epoch: mov w0, #3; b acknowledge_refuse
refuse_null_context: mov w0, #5; b acknowledge_refuse
refuse_bad_argument: mov w0, #6; b acknowledge_refuse
refuse_game:        mov w0, #7; b acknowledge_refuse

acknowledge_refuse:
    str  xzr, [x19, #0x68]
    b    acknowledge_common
op_success:
    mov  w0, #0
acknowledge_common:
    str  w0, [x19, #0x64]
    ldr  w9, [x19, #0x08]
    add  x10, x19, #0x60
    stlr w9, [x10]

helper_done:
    ldp  x0,  x1,  [sp, #0x00]
    ldp  x2,  x3,  [sp, #0x10]
    ldp  x4,  x5,  [sp, #0x20]
    ldp  x6,  x7,  [sp, #0x30]
    ldp  x8,  x30, [sp, #0x40]
    ldp  x19, x20, [sp, #0x50]
    ldp  x21, x22, [sp, #0x60]
    ldp  x23, x24, [sp, #0x70]
    ldp  x25, x26, [sp, #0x80]
    ldp  x27, x28, [sp, #0x90]
    ldp  d8,  d9,  [sp, #0xA0]
    ldp  d10, d11, [sp, #0xB0]
    ldp  d12, d13, [sp, #0xC0]
    ldp  d14, d15, [sp, #0xD0]
    add  sp, sp, #0xE0
    b    xc3_resume
