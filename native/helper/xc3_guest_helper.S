// SPDX-FileCopyrightText: Copyright 2026 arlomonroe
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Xenoblade Chronicles 3 guest helper -- format-2 load-plan code.
// Title 010074F013262000, Ver. 2.2.0, build 82D187FE9EF9BE921B8E1B1CDDF7BD28.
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
    cmp  w11, #4
    b.eq op_equip_accessory
    cmp  w11, #5
    b.eq op_place_marker
    cmp  w11, #6
    b.eq op_remove_marker
    cmp  w11, #7
    b.eq op_skip_travel
    cmp  w11, #8
    b.eq op_equip_gem
    cmp  w11, #9
    b.eq op_change_class
    cmp  w11, #10
    b.eq op_set_art
    cmp  w11, #11
    b.eq op_set_skill
    cmp  w11, #12
    b.eq op_tree_acquire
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
// deactivates only the tracked one; the module confirms the change on the quest state. Refused
// outside free field control, so the game's own quest menu never shows a stale choice.
op_set_tracked:
    ldr  x23, [x19, #0x18]
    cbz  x23, refuse_bad_argument
    lsr  x9, x23, #16
    cbnz x9, refuse_bad_argument
    ldr  x24, [x19, #0x20]
    cmp  x24, #1
    b.hi refuse_bad_argument
    bl   require_free_control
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

// EQUIP_ACCESSORY: args[0] the character id, args[1] the slot (0..2), args[2] the accessory's
// index in the game's accessory inventory, or all ones to take the slot's accessory off. It goes
// through the routine behind the accessory menu's confirm (main+0x58689C: context, character,
// slot, inventory entry or null, u32* reason), which applies the game's rules -- the slot is
// unlocked, a copy of the accessory is free, the same one moves between slots instead of
// doubling -- and then the routine that menu runs on closing (main+0x310ADC), which works the
// character's stats out again. A refusal answers with the game's reason in result_value.
op_equip_accessory:
    ldr  x23, [x19, #0x18]
    sub  x9, x23, #1
    cmp  x9, #63
    b.hi refuse_bad_argument
    ldr  x24, [x19, #0x20]
    cmp  x24, #2
    b.hi refuse_bad_argument
    ldr  x25, [x19, #0x28]
    bl   require_free_control
    adrp x9, xc3_game_root
    ldr  x9, [x9, :lo12:xc3_game_root]
    ldr  x9, [x9]
    cbz  x9, refuse_null_context
    ldr  x22, [x9, #0x08]
    cbz  x22, refuse_null_context
    // Scratch: +0x00 the context (the block getter takes a pointer to it), +0x08 the reason,
    // +0x10 the stats routine's {u32 cause, u64} (zero, as the menu passes).
    sub  sp, sp, #0x20
    stp  x22, xzr, [sp]
    stp  xzr, xzr, [sp, #0x10]
    mov  x27, xzr
    cmn  x25, #1
    b.eq equip_call
    mov  w9, #1500
    cmp  x25, x9
    b.hs equip_bad_argument
    mov  x0, sp
    bl   xc3_game_block
    cbz  x0, equip_bad_argument
    mov  x9, #0xEF78
    movk x9, #0xD, lsl #16
    add  x27, x0, x9
    add  x27, x27, x25, lsl #4
    ldrh w9, [x27]
    cbz  w9, equip_bad_argument
equip_call:
    mov  x0, x22
    mov  w1, w23
    mov  w2, w24
    mov  x3, x27
    add  x4, sp, #0x08
    bl   xc3_equip_accessory
    ldr  w28, [sp, #0x08]
    tbz  w0, #0, equip_unchanged
    mov  x0, x22
    mov  w1, w23
    add  x2, sp, #0x10
    bl   xc3_character_refresh
    add  sp, sp, #0x20
    str  xzr, [x19, #0x68]
    b    op_success
equip_unchanged:
    add  sp, sp, #0x20
    str  x28, [x19, #0x68]
    cbz  w28, op_success            // already in that slot
    mov  w0, #7
    b    acknowledge_common
equip_bad_argument:
    add  sp, sp, #0x20
    b    refuse_bad_argument

// PLACE_MARKER: args[0] the region index (0..8), args[1] the floor's place in the area map's
// list for that region (0..19), args[2] / args[3] the world x / z as whole numbers. Through the
// routine both of the area map's "Place Marker" paths store with (main+0xADBD10: the menu, a
// float x / z pair, the kind). It reads only the menu's context holder (+0x10, the context at its
// +8), region (+0xD0) and floor (+0xE4), so a zeroed stand-in carries just those. The routine
// checks the slot's range itself, looks the map and floor ids up and sets that floor's one
// marker, replacing any it had (kind 0: a marker set at the cursor).
op_place_marker:
    ldr  x23, [x19, #0x18]
    cmp  x23, #8
    b.hi refuse_bad_argument
    ldr  x24, [x19, #0x20]
    cmp  x24, #19
    b.hi refuse_bad_argument
    // The game keeps both coordinates as s16.
    ldr  x25, [x19, #0x28]
    add  x9, x25, #8, lsl #12
    lsr  x9, x9, #16
    cbnz x9, refuse_bad_argument
    ldr  x27, [x19, #0x30]
    add  x9, x27, #8, lsl #12
    lsr  x9, x9, #16
    cbnz x9, refuse_bad_argument
    bl   require_free_control
    adrp x9, xc3_game_root
    ldr  x9, [x9, :lo12:xc3_game_root]
    ldr  x9, [x9]
    cbz  x9, refuse_null_context
    ldr  x22, [x9, #0x08]
    cbz  x22, refuse_null_context
    // Scratch, zeroed: +0x000 the stand-in menu, +0x100 its context holder, +0x110 x and z.
    sub  sp, sp, #0x120
    mov  x9, sp
    add  x10, sp, #0x120
marker_zero:
    stp  xzr, xzr, [x9], #0x10
    cmp  x9, x10
    b.lo marker_zero
    str  x22, [sp, #0x108]
    add  x9, sp, #0x100
    str  x9, [sp, #0x10]
    str  w23, [sp, #0xD0]
    str  w24, [sp, #0xE4]
    scvtf s0, x25
    scvtf s1, x27
    str  s0, [sp, #0x110]
    str  s1, [sp, #0x114]
    mov  x0, sp
    add  x1, sp, #0x110
    mov  w2, wzr
    bl   xc3_marker_store
    add  sp, sp, #0x120
    str  xzr, [x19, #0x68]
    b    op_success

// REMOVE_MARKER: the area map's own remove (hold Y), main+0xADBC30(menu), on a stand-in menu.
// Besides what the store reads (context holder, region, floor) it moves the map's marker sprite
// off screen ([menu+0x140] +0x140..+0x148, from the view's scale at +0x118..+0x13A) and looks
// that sprite's id ([menu+0x140] +0x270) up in a list at menu+0x101A0 / +0x101A8, which is
// left empty here; [menu+0x290], the hint it would hide, is null. Then it clears the slot.
// args[0] the region index, args[1] the floor's place in its region's list.
// Frame, 0x10480 bytes (the main thread has about 1 MB free at the hook): +0x00000 the menu,
// +0x101C0 its context holder, +0x10200 the stand-in sprite (0x280 bytes).
op_remove_marker:
    ldr  x23, [x19, #0x18]
    cmp  x23, #8
    b.hi refuse_bad_argument
    ldr  x24, [x19, #0x20]
    cmp  x24, #19
    b.hi refuse_bad_argument
    bl   require_free_control
    adrp x9, xc3_game_root
    ldr  x9, [x9, :lo12:xc3_game_root]
    ldr  x9, [x9]
    cbz  x9, refuse_null_context
    ldr  x22, [x9, #0x08]
    cbz  x22, refuse_null_context
    sub  sp, sp, #0x10, lsl #12
    sub  sp, sp, #0x480
    add  x9, sp, #0x10, lsl #12
    // the menu's first 0x2A0 bytes and everything from +0x10000 up, zeroed
    mov  x10, sp
    add  x11, sp, #0x2A0
unmark_zero_low:
    stp  xzr, xzr, [x10], #0x10
    cmp  x10, x11
    b.lo unmark_zero_low
    mov  x10, x9
    add  x11, x9, #0x480
unmark_zero_high:
    stp  xzr, xzr, [x10], #0x10
    cmp  x10, x11
    b.lo unmark_zero_high
    str  x22, [x9, #0x1C8]
    add  x10, x9, #0x1C0
    str  x10, [sp, #0x10]
    str  w23, [sp, #0xD0]
    str  w24, [sp, #0xE4]
    // a view scale of 1 and a 1 x 1 sheet, so the sprite position it works out is finite
    movz w10, #0x3F80, lsl #16
    str  w10, [sp, #0x130]
    str  w10, [sp, #0x134]
    mov  w10, #1
    strh w10, [sp, #0x138]
    strh w10, [sp, #0x13A]
    add  x10, x9, #0x200
    str  x10, [sp, #0x140]
    mov  x0, sp
    bl   xc3_marker_clear
    add  sp, sp, #0x480
    add  sp, sp, #0x10, lsl #12
    str  xzr, [x19, #0x68]
    b    op_success

// SKIP_TRAVEL: what the area map's "travel here?" Yes runs, main+0xD65F00(context, request).
// It queues the game's own map jump (fade out, load, arrive at the point), then the map tells
// the field with main+0x54FCC8(context). The request is the one the map builds: +0x00 1,
// +0x04 the map id, +0x30 the jump point's gimmick id, +0x58 1.0, +0x74 0x204, +0x90 / +0x94
// 0.5, everything else zero. Like the map, map 0x18 becomes 0x1C once main+0x59CC04 says so.
// The map only lists a location the game has marked discovered (main+0x3036F4) and whose
// condition, if it has one, holds (main+0x3029C8); both are asked here first.
// args[0] the location's row id, args[1] its map point's map id, args[2] that point's gimmick
// id, args[3] the location's condition id or 0.
op_skip_travel:
    ldr  x23, [x19, #0x18]
    sub  x9, x23, #1
    cmp  x9, #0xBB7
    b.hi refuse_bad_argument
    ldr  x24, [x19, #0x20]
    cbz  x24, refuse_bad_argument
    cmp  x24, #0xFF
    b.hi refuse_bad_argument
    ldr  x25, [x19, #0x28]
    cbz  x25, refuse_bad_argument
    lsr  x9, x25, #32
    cbnz x9, refuse_bad_argument
    ldr  x27, [x19, #0x30]
    lsr  x9, x27, #16
    cbnz x9, refuse_bad_argument
    bl   require_free_control
    adrp x9, xc3_game_root
    ldr  x9, [x9, :lo12:xc3_game_root]
    ldr  x9, [x9]
    cbz  x9, refuse_null_context
    ldr  x22, [x9, #0x08]
    cbz  x22, refuse_null_context
    mov  x0, x22
    mov  w1, w23
    bl   xc3_location_discovered
    tbz  w0, #0, refuse_game
    cbz  x27, travel_map
    sub  sp, sp, #0x10
    stp  x27, xzr, [sp]
    mov  x0, x22
    mov  x1, sp
    bl   xc3_condition
    add  sp, sp, #0x10
    tbz  w0, #0, refuse_game
travel_map:
    cmp  x24, #0x18
    b.ne travel_request
    mov  x0, x22
    bl   xc3_late_story
    tbz  w0, #0, travel_request
    mov  x24, #0x1C
travel_request:
    sub  sp, sp, #0xA0
    mov  x9, sp
    add  x10, sp, #0xA0
travel_zero:
    stp  xzr, xzr, [x9], #0x10
    cmp  x9, x10
    b.lo travel_zero
    mov  w9, #1
    str  w9, [sp, #0x00]
    str  w24, [sp, #0x04]
    str  w25, [sp, #0x30]
    movz w9, #0x3F80, lsl #16
    str  w9, [sp, #0x58]
    mov  w9, #0x204
    str  w9, [sp, #0x74]
    movz w9, #0x3F00, lsl #16
    str  w9, [sp, #0x90]
    str  w9, [sp, #0x94]
    mov  x0, x22
    mov  x1, sp
    bl   xc3_map_jump
    mov  x0, x22
    bl   xc3_travel_started
    add  sp, sp, #0xA0
    str  xzr, [x19, #0x68]
    b    op_success

// EQUIP_GEM: args[0] the character id (1..6), args[1] the gem slot (0..2), args[2] the gem's
// kind (0..19, its place in the game's crafted-gem list) or all ones to take the slot's gem out.
// The slot's gem changes through the setter the gem menu's confirm uses -- the gem list of the
// character's current class, its method at vtable +0x50 (main+0x2D5740), which refuses a slot
// the character's level has not unlocked (its own count, vtable +0x48) -- and then the routine
// the menu runs on closing (main+0x310ADC), which works the stats out again. As in the menu, a
// gem has to be crafted (its entry in the crafted list, which the gem list points to at +0x10,
// is not zero), and a gem worn in another slot trades places instead of doubling. A locked slot
// answers as the accessory routine does (reason 4).
op_equip_gem:
    ldr  x23, [x19, #0x18]
    sub  x9, x23, #1
    cmp  x9, #5
    b.hi refuse_bad_argument
    ldr  x24, [x19, #0x20]
    cmp  x24, #2
    b.hi refuse_bad_argument
    ldr  x25, [x19, #0x28]
    cmn  x25, #1
    b.eq gem_checked
    cmp  x25, #19
    b.hi refuse_bad_argument
gem_checked:
    bl   require_free_control
    adrp x9, xc3_game_root
    ldr  x9, [x9, :lo12:xc3_game_root]
    ldr  x9, [x9]
    cbz  x9, refuse_null_context
    ldr  x22, [x9, #0x08]
    cbz  x22, refuse_null_context
    // The character's classes (main+0x2FA414: +8 the current class, records of 0xC0 bytes from
    // +0x10, a record's gem list pointer at +0x10), as the gem menu finds the list.
    mov  x0, x22
    mov  w1, w23
    bl   xc3_character_classes
    cbz  x0, refuse_null_context
    ldrb w9, [x0, #8]
    sub  w9, w9, #1
    cmp  w9, #63
    b.hi refuse_null_context
    mov  w10, #0xC0
    umaddl x9, w9, w10, x0
    ldr  x26, [x9, #0x20]
    cbz  x26, refuse_null_context
    ldr  x9, [x26]
    ldr  x9, [x9, #0x48]
    mov  x0, x26
    blr  x9
    cmp  w0, w24
    b.ls gem_locked
    ldr  x9, [x26]
    ldr  x9, [x9, #0x58]
    mov  x0, x26
    mov  w1, w24
    blr  x9
    mov  w27, w0                    // what the slot holds now, -1 for nothing
    cmp  w27, w25
    b.eq gem_unchanged
    cmn  x25, #1
    b.eq gem_store
    ldr  x9, [x26, #0x10]
    cbz  x9, refuse_null_context
    ldrh w9, [x9, x25, lsl #1]
    cbz  w9, refuse_bad_argument    // not crafted
    mov  w28, wzr
gem_scan:
    cmp  w28, w24
    b.eq gem_next
    ldr  x9, [x26]
    ldr  x9, [x9, #0x58]
    mov  x0, x26
    mov  w1, w28
    blr  x9
    cmp  w0, w25
    b.ne gem_next
    ldr  x9, [x26]
    ldr  x9, [x9, #0x50]
    mov  x0, x26
    mov  w1, w28
    mov  w2, w27
    blr  x9
gem_next:
    add  w28, w28, #1
    cmp  w28, #3
    b.lo gem_scan
gem_store:
    ldr  x9, [x26]
    ldr  x9, [x9, #0x50]
    mov  x0, x26
    mov  w1, w24
    mov  w2, w25
    blr  x9
    sub  sp, sp, #0x10
    stp  xzr, xzr, [sp]
    mov  x0, x22
    mov  w1, w23
    mov  x2, sp
    bl   xc3_character_refresh
    add  sp, sp, #0x10
gem_unchanged:
    str  xzr, [x19, #0x68]
    b    op_success
gem_locked:
    mov  w9, #4
    str  x9, [x19, #0x68]
    mov  w0, #7
    b    acknowledge_common

// CHANGE_CLASS: args[0] the character id (1..6), args[1] the class id. The steps of the class
// menu's confirm (main+0x8C4F50) and of what its caller does next, without the menu's own
// pictures, sounds and tutorial: tell the listeners the kit is changing (main+0x54FB6C), store
// the class, work the stats out with cause 6 (main+0x310ADC), send the class-changed notices
// (main+0x55F47C, main+0x546F50), then take the three accessories the new class remembers out
// of its record and put each back through the accessory equip routine (main+0x58689C), which
// drops one that is now worn elsewhere. A class used for the first time (main+0x2DB7B0) gets
// the game's Auto-Build (main+0x58B6F4), its notice (main+0x54A7A0) and its mark
// (main+0x2DB738). As in the menu, only a class the character has unlocked (rank 1 and up) can
// be picked, and nothing changes while the story holds the character's class (+9 of the
// classes, the class to give back).
// The party's field models follow as they do in the game: the Characters menu, on closing
// after a class change (main+0xA07E44), and the field itself, when a character's look changes
// (main+0xD4D368), make a "load the party's models again" step (main+0xD2B250) and hand it to
// the field's step runner (main+0xD31EC0, then the runner's list, main+0xE93638), which
// swaps the models on its next turn. The field does so only while its state word has none of
// the bits 0xD48 set, and the menu only while bit 0 of the byte after it is clear; here the
// class is not changed at all unless both hold and the runner has nothing else queued.
op_change_class:
    ldr  x23, [x19, #0x18]
    sub  x9, x23, #1
    cmp  x9, #5
    b.hi refuse_bad_argument
    ldr  x24, [x19, #0x20]
    sub  x9, x24, #1
    cmp  x9, #63
    b.hi refuse_bad_argument
    bl   require_free_control
    adrp x9, xc3_game_root
    ldr  x9, [x9, :lo12:xc3_game_root]
    ldr  x9, [x9]
    cbz  x9, refuse_null_context
    ldr  x22, [x9, #0x08]
    cbz  x22, refuse_null_context
    sub  sp, sp, #0x10
    stp  x22, xzr, [sp]
    mov  x0, sp
    bl   xc3_field_state
    mov  x20, x0
    mov  x0, sp
    bl   xc3_party_models
    add  sp, sp, #0x10
    ldrh w9, [x20, #0xE8]
    mov  w10, #0xD48
    tst  w9, w10
    b.ne refuse_not_in_field
    ldrb w9, [x20, #0xEA]
    tbnz w9, #0, refuse_not_in_field
    cbz  x0, refuse_not_in_field
    ldr  x20, [x0, #0x60]           // the field's step runner
    cbz  x20, refuse_not_in_field
    ldrsw x9, [x20, #0x70]
    ldr  x10, [x20, #0x50]
    add  x9, x10, x9, lsl #5
    ldr  w9, [x9, #0x10]            // steps queued on its current level
    cbnz w9, refuse_not_in_field
    mov  x0, x22
    mov  w1, w23
    bl   xc3_character_classes
    cbz  x0, refuse_null_context
    mov  x25, x0
    ldrb w9, [x25, #9]
    cbnz w9, class_held
    sub  w9, w24, #1
    mov  w10, #0xC0
    umaddl x27, w9, w10, x25        // the class's record is at x27 + 0x10
    ldrb w9, [x27, #0x16]           // its rank
    cbz  w9, class_locked
    ldrb w9, [x25, #8]
    cmp  w9, w24
    b.eq class_done
    mov  x0, x22
    bl   xc3_kit_changing
    strb w24, [x25, #8]
    // Scratch: +0x00 the stats routine's {u32 cause, u64}, +0x10 the remembered accessories
    // (3 x {u32, u16}), +0x28 the equip routine's reason.
    sub  sp, sp, #0x30
    mov  w9, #6
    stp  x9, xzr, [sp]
    mov  x0, x22
    mov  w1, w23
    mov  x2, sp
    bl   xc3_character_refresh
    mov  x0, x22
    mov  w1, wzr
    bl   xc3_class_changed
    mov  x0, x22
    bl   xc3_party_changed
    ldur x9, [x27, #0x7A]
    ldur x10, [x27, #0x82]
    ldrh w11, [x27, #0x8A]
    stp  x9, x10, [sp, #0x10]
    strh w11, [sp, #0x20]
    stur xzr, [x27, #0x7A]
    stur xzr, [x27, #0x82]
    strh wzr, [x27, #0x8A]
    mov  w28, wzr
class_wear:
    mov  x0, x22
    bl   xc3_accessory_inventory
    add  x9, sp, #0x10
    mov  w10, #6
    umaddl x9, w28, w10, x9
    ldr  w1, [x9]
    ldrh w10, [x9, #4]
    bfi  x1, x10, #32, #16
    bl   xc3_accessory_by_handle
    cbz  x0, class_wear_next
    mov  x3, x0
    str  wzr, [sp, #0x28]
    mov  x0, x22
    mov  w1, w23
    mov  w2, w28
    add  x4, sp, #0x28
    bl   xc3_equip_accessory
class_wear_next:
    add  w28, w28, #1
    cmp  w28, #3
    b.lo class_wear
    mov  x0, x22
    mov  w1, w23
    mov  w2, w24
    bl   xc3_class_built
    tbnz w0, #0, class_built
    str  x23, [sp]
    mov  x0, x22
    mov  x1, sp
    bl   xc3_auto_build
    mov  x0, x22
    bl   xc3_auto_built
    mov  x0, x22
    mov  w1, w23
    mov  w2, w24
    mov  w3, #1
    bl   xc3_class_set_built
class_built:
    // Load the party's field models again (x20 is the field's step runner).
    mov  w0, #4
    bl   xc3_allocator
    mov  x1, x0
    mov  w0, #0xA8
    mov  w2, #0x10
    adrp x3, xc3_empty_name
    add  x3, x3, :lo12:xc3_empty_name
    mov  x4, xzr
    bl   xc3_allocate
    cbz  x0, class_reloaded
    mov  x21, x0
    bl   xc3_models_reload_new
    mov  x0, x20
    mov  x1, x21
    bl   xc3_step_attach
    ldrsw x9, [x20, #0x70]
    ldr  x10, [x20, #0x50]
    add  x26, x10, x9, lsl #5
    add  x0, x21, #8
    mov  x1, x26
    bl   xc3_list_add
    ldr  w9, [x26, #0x10]
    add  w9, w9, #1
    str  w9, [x26, #0x10]
    ldr  x9, [x21]
    ldr  x9, [x9, #0x18]
    mov  x0, x21
    blr  x9
class_reloaded:
    add  sp, sp, #0x30
class_done:
    str  xzr, [x19, #0x68]
    b    op_success
class_locked:
    mov  w9, #10
    b    kit_refused
class_held:
    mov  w9, #11
    b    kit_refused

// SET_ART: args[0] the character id (1..6), args[1] the art slot of the current class (1..6;
// 0 is the talent art), args[2] the art id or 0 to empty the slot, args[3] the art's level.
// The arts menu's confirm (main+0x786F30) is a plain store of the id and the level into the
// class's record with the kit-changing notice (main+0x54FB6C), so that is what happens here,
// with the menu's own habits around it: a locked slot (0xFFFF) stays locked, and an art that
// sits in another slot trades places with this one. The game's own counts then judge the kit
// -- the limits on the two limited kinds of art (main+0x635F4C / main+0x636254 and
// main+0x6360D0 / main+0x63656C, on the menu's kit object, main+0x63571C) -- and a kit over a
// limit is put back and refused. Last comes the stats routine the menu runs on closing.
// Which arts a slot may take is the module's part: it offers only what the game's tables
// give this character.
op_set_art:
    ldr  x23, [x19, #0x18]
    sub  x9, x23, #1
    cmp  x9, #5
    b.hi refuse_bad_argument
    ldr  x24, [x19, #0x20]
    sub  x9, x24, #1
    cmp  x9, #5
    b.hi refuse_bad_argument
    ldr  x25, [x19, #0x28]
    mov  x9, #0xFFFE
    cmp  x25, x9
    b.hi refuse_bad_argument
    ldr  x27, [x19, #0x30]
    cmp  x27, #0xFF
    b.hi refuse_bad_argument
    cmp  x25, #0
    csel x27, xzr, x27, eq
    bl   require_free_control
    adrp x9, xc3_game_root
    ldr  x9, [x9, :lo12:xc3_game_root]
    ldr  x9, [x9]
    cbz  x9, refuse_null_context
    ldr  x22, [x9, #0x08]
    cbz  x22, refuse_null_context
    mov  x0, x22
    mov  w1, w23
    bl   xc3_character_classes
    cbz  x0, refuse_null_context
    ldrb w9, [x0, #8]
    sub  w9, w9, #1
    cmp  w9, #63
    b.hi refuse_null_context
    mov  w10, #0xC0
    umaddl x28, w9, w10, x0
    add  x28, x28, #0x28            // the class's arts, 4 bytes each: u16 id, u8 level
    add  x20, x28, x24, lsl #2      // the slot
    ldrh w21, [x20]                 // what it holds now
    mov  w9, #0xFFFF
    cmp  w21, w9
    b.eq kit_slot_locked
    cmp  w21, w25
    b.eq kit_unchanged
    ldrb w26, [x20, #2]
    mov  x24, xzr                   // the slot the art comes from, if it is set already
    cbz  x25, art_store
    mov  w9, #1
art_scan:
    add  x10, x28, x9, lsl #2
    cmp  x10, x20
    b.eq art_scan_next
    ldrh w11, [x10]
    cmp  w11, w25
    b.ne art_scan_next
    mov  x24, x10
    ldrb w27, [x24, #2]
    strh w21, [x24]
    strb w26, [x24, #2]
    b    art_store
art_scan_next:
    add  w9, w9, #1
    cmp  w9, #6
    b.ls art_scan
art_store:
    strh w25, [x20]
    strb w27, [x20, #2]
    // Scratch: +0x00 the kit object, +0x60 the class id, +0x70 the stats routine's cause.
    sub  sp, sp, #0x80
    bl   kit_scratch
    mov  x0, x22
    mov  w1, w23
    bl   xc3_character_classes
    ldrb w9, [x0, #8]
    strh w9, [sp, #0x60]
    mov  x0, sp
    add  x1, sp, #0x60
    bl   xc3_dir_arts_limit
    mov  w28, w0
    mov  x0, sp
    bl   xc3_dir_arts_count
    cmp  w0, w28
    b.gt art_over
    mov  x0, sp
    add  x1, sp, #0x60
    bl   xc3_set_arts_limit
    mov  w28, w0
    mov  x0, sp
    bl   xc3_set_arts_count
    cmp  w0, w28
    b.gt art_over
    b    kit_commit
art_over:
    strh w21, [x20]
    strb w26, [x20, #2]
    cbz  x24, art_over_done
    strh w25, [x24]
    strb w27, [x24, #2]
art_over_done:
    mov  x0, sp
    bl   xc3_kit_object_done
    add  sp, sp, #0x80
    mov  w9, #8
    b    kit_refused

// SET_SKILL: args[0] the character id (1..6), args[1] the skill slot of the current class
// (4..6, the master skills), args[2] the skill id or 0 to empty the slot, args[3] its level.
// The skills menu keeps a list of its own and writes the id and the level into the class's
// record (main+0xA76A78), trading places with a slot that holds the skill already
// (main+0xA76FE8); the same store happens here. Then, as that menu does after every change
// (main+0xA73EF4), the game's kit check runs on the menu's kit object (main+0x636F7C): skills
// move the limits on the limited kinds of art, and it takes out an art the kit may no longer
// carry and fills a master art slot left empty. Last comes the stats routine.
op_set_skill:
    ldr  x23, [x19, #0x18]
    sub  x9, x23, #1
    cmp  x9, #5
    b.hi refuse_bad_argument
    ldr  x24, [x19, #0x20]
    sub  x9, x24, #4
    cmp  x9, #2
    b.hi refuse_bad_argument
    ldr  x25, [x19, #0x28]
    mov  x9, #0xFFFE
    cmp  x25, x9
    b.hi refuse_bad_argument
    ldr  x27, [x19, #0x30]
    cmp  x27, #0xFF
    b.hi refuse_bad_argument
    cmp  x25, #0
    csel x27, xzr, x27, eq
    bl   require_free_control
    adrp x9, xc3_game_root
    ldr  x9, [x9, :lo12:xc3_game_root]
    ldr  x9, [x9]
    cbz  x9, refuse_null_context
    ldr  x22, [x9, #0x08]
    cbz  x22, refuse_null_context
    mov  x0, x22
    mov  w1, w23
    bl   xc3_character_classes
    cbz  x0, refuse_null_context
    ldrb w9, [x0, #8]
    sub  w9, w9, #1
    cmp  w9, #63
    b.hi refuse_null_context
    mov  w10, #0xC0
    umaddl x28, w9, w10, x0
    add  x28, x28, #0x44            // the class's skills, 6 bytes each: u16 id, u8 level
    mov  w9, #6
    umaddl x20, w24, w9, x28        // the slot
    ldrh w21, [x20]
    mov  w9, #0xFFFF
    cmp  w21, w9
    b.eq kit_slot_locked
    cmp  w21, w25
    b.eq kit_unchanged
    ldrb w26, [x20, #2]
    cbz  x25, skill_store
    mov  w9, #4
skill_scan:
    mov  w10, #6
    umaddl x10, w9, w10, x28
    cmp  x10, x20
    b.eq skill_scan_next
    ldrh w11, [x10]
    cmp  w11, w25
    b.ne skill_scan_next
    ldrb w27, [x10, #2]
    strh w21, [x10]
    strb w26, [x10, #2]
    b    skill_store
skill_scan_next:
    add  w9, w9, #1
    cmp  w9, #6
    b.ls skill_scan
skill_store:
    strh w25, [x20]
    strb w27, [x20, #2]
    // Scratch: +0x00 the kit object, +0x60 / +0x61 the check's two answers, +0x70 the stats
    // routine's cause.
    sub  sp, sp, #0x80
    bl   kit_scratch
    mov  x0, sp
    add  x1, sp, #0x60
    add  x2, sp, #0x61
    bl   xc3_kit_check
    // fall through

// The end of an art or skill change: the kit object goes, the stats are worked out again as on
// the menu's closing, and the listeners hear of the kit.
kit_commit:
    mov  x0, sp
    bl   xc3_kit_object_done
    mov  x0, x22
    mov  w1, w23
    add  x2, sp, #0x70
    bl   xc3_character_refresh
    mov  x0, x22
    bl   xc3_kit_changing
    add  sp, sp, #0x80
kit_unchanged:
    str  xzr, [x19, #0x68]
    b    op_success
kit_slot_locked:
    mov  w9, #4
kit_refused:
    str  x9, [x19, #0x68]
    mov  w0, #7
    b    acknowledge_common

// Zeroes the 0x80 bytes of scratch at sp and builds the menus' kit object there for the
// character in x23 (main+0x63571C: object, context, character id). Uses x28.
kit_scratch:
    mov  x28, x30
    mov  x9, sp
    add  x10, sp, #0x80
kit_scratch_zero:
    stp  xzr, xzr, [x9], #0x10
    cmp  x9, x10
    b.lo kit_scratch_zero
    mov  x0, sp
    mov  x1, x22
    mov  x2, x23
    bl   xc3_kit_object
    ret  x28

// TREE_ACQUIRE: args[0] the Ouroboros form (1..6), args[1] the Soul Tree node (the tree table's
// row), args[2] its cost in SP. The data half of the Soul Tree menu's acquire (main+0xA93464
// and its caller): the node's bit is set in the form's record (main+0x2E492C), both forms of
// the pair are built again from their trees (main+0x3136D8), and the cost leaves the form's SP
// (main+0x2E490C). The menu checks the cost before it lets the node be held down; here a form
// short of SP is refused. Which node is open is the module's part, from the tree's table.
op_tree_acquire:
    ldr  x23, [x19, #0x18]
    sub  x9, x23, #1
    cmp  x9, #5
    b.hi refuse_bad_argument
    ldr  x24, [x19, #0x20]
    sub  x9, x24, #1
    cmp  x9, #63
    b.hi refuse_bad_argument
    ldr  x25, [x19, #0x28]
    mov  x9, #9999
    cmp  x25, x9
    b.hi refuse_bad_argument
    bl   require_free_control
    adrp x9, xc3_game_root
    ldr  x9, [x9, :lo12:xc3_game_root]
    ldr  x9, [x9]
    cbz  x9, refuse_null_context
    ldr  x22, [x9, #0x08]
    cbz  x22, refuse_null_context
    mov  x0, x22
    mov  w1, w23
    bl   xc3_ouroboros
    cbz  x0, refuse_null_context
    add  x27, x0, #0x19C            // the SP, then the acquired nodes
    mov  x0, x27
    mov  w1, w24
    bl   xc3_tree_has
    tbnz w0, #0, tree_done
    ldr  w9, [x27]
    cmp  w9, w25
    b.lo tree_short
    mov  x0, x27
    mov  w1, w24
    mov  w2, #1
    bl   xc3_tree_set
    sub  w28, w23, #1
    orr  w28, w28, #1
    add  w28, w28, #1               // the pair's second form
    mov  x0, x22
    sub  w1, w28, #1
    bl   xc3_form_rebuild
    mov  x0, x22
    mov  w1, w28
    bl   xc3_form_rebuild
    mov  x0, x27
    neg  w1, w25
    bl   xc3_sp_add
tree_done:
    str  xzr, [x19, #0x68]
    b    op_success
tree_short:
    mov  w9, #9
    b    kit_refused

// Returns only in free field control; otherwise the request is refused as not in field. Two of
// the game's own signals have to agree: it would let the player save (its rule, main+0xD3E8CC,
// asked of the field's autosave manager in context[0] with a manual request), which rules out a
// battle, an event and a loading screen; and the field clock (main+0xE898D0's object) is running
// with no pause reason set (+0x1B4, bit 0 the main menu; +0x1B0 the speed, zero while paused),
// which rules out the game's menus.
require_free_control:
    mov  x26, x30
    ldr  x22, [x19, #0x70]
    cbz  x22, refuse_not_in_field
    ldr  x9, [x22]
    adrp x10, xc3_autosave_vtable
    add  x10, x10, :lo12:xc3_autosave_vtable
    cmp  x9, x10
    b.ne refuse_not_in_field
    sub  sp, sp, #0x10
    stp  xzr, xzr, [sp]
    mov  w9, #0x10000
    str  w9, [sp, #0x08]
    mov  w9, #1
    str  w9, [sp, #0x0C]
    mov  x0, x22
    mov  x1, sp
    bl   xc3_autosave_can_save
    add  sp, sp, #0x10
    tbz  w0, #0, refuse_not_in_field
    adrp x9, xc3_game_root
    ldr  x9, [x9, :lo12:xc3_game_root]
    ldr  x9, [x9]
    cbz  x9, refuse_not_in_field
    ldr  x9, [x9, #0x08]
    cbz  x9, refuse_not_in_field
    sub  sp, sp, #0x10
    stp  x9, xzr, [sp]
    mov  x0, sp
    bl   xc3_field_clock
    add  sp, sp, #0x10
    cbz  x0, refuse_not_in_field
    ldrb w9, [x0, #0x1B4]
    cbnz w9, refuse_not_in_field
    ldr  w9, [x0, #0x1B0]
    cbz  w9, refuse_not_in_field
    ret  x26

refuse_not_in_field: mov w0, #4; b acknowledge_refuse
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
