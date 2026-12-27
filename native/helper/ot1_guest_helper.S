// SPDX-License-Identifier: GPL-3.0-or-later
//
// OCTOPATH TRAVELER guest helper -- written into main by the package's `patches` (67DACC049CEEE858.json).
// Title 010057D006492000, update 1.0.5 (v327680), main build 67DACC049CEEE858.
//
// Runs a short list of the game's own script functions for the companion, on the game thread. What the companion does by touch is a
// list of questions the game answers itself (may the menu be opened now? is the item in the bag? would it do anything?), then the
// calls the game's own menu makes. The first answer that is not the wanted one ends the list, so nothing after a "no" is ever run.
// The helper knows nothing of the game's rules or data: the module (native/modules/ot1_touch.cpp) writes the list.
//
// Hooked site: UGameEngine::Tick (main+0x16b650c), entry instruction `sub sp, sp, #0xb0`. Once a frame, on the game thread, before the
// world ticks: no script is running then. Live in: x0 (the engine), s0 (DeltaSeconds), w1 (bIdleMode). The helper keeps them, works in
// its own frame and leaves by running the overwritten instruction and branching to main+0x16b6510.
//
// A step, 0x40 bytes: an object, one of its functions, where in the mailbox the function's parameters are, and what to look at after
// the call. Before a call both the object and the function must still be in the engine's object array at the place the module found
// them: a script that was unloaded meanwhile ends the list. A function is run by the object's own ProcessEvent (vtable +0x200).
//
// Where it lives: not in a load plan's own memory. With this game Peanuts Native 0.2.3 has none to give within reach of main (its
// modules take 123 MB, the search ends at 120). The code stands over the end of a function of main that nothing calls or names, and is
// entered at its last word, that function's own `ret`: a host may write the hook although it could not write the code yet, and then a
// tick is only skipped. The functions before and after stay whole. The mailbox is 2 KiB between the end of main's data and its bss,
// which starts on a page of its own. tools/octopath-traveler/build_helper_patch.py checks all of it.
//
// Mailbox (keep in sync with native/modules/ot1_touch.cpp):
.text
.global ot1_guest_helper_entry
.equ MB_MAGIC,     0x000
.equ MB_HEARTBEAT, 0x004
.equ MB_REQ_SEQ,   0x008
.equ MB_REQ_STEPS, 0x00C
.equ MB_REQ_EPOCH, 0x010
.equ MB_EPOCH,     0x014
.equ MB_RES_SEQ,   0x020
.equ MB_RES_CODE,  0x024
.equ MB_RES_STEP,  0x028   // the step that ended the list, or how many there were
.equ MB_RES_VALUE, 0x02C   // what that step found
.equ MB_STEPS,     0x040
.equ ST_OBJECT,    0x00
.equ ST_FUNCTION,  0x08
.equ ST_OBJECT_AT, 0x10    // their places in the object array
.equ ST_FUNC_AT,   0x14
.equ ST_PARAMS,    0x18    // offset in the mailbox
.equ ST_LOOK,      0x1C    // offset in the mailbox of the word to look at after the call,
.equ ST_MASK,      0x20    // its bits (0: nothing to look at),
.equ ST_WANT,      0x24    // what they must be,
.equ ST_UNLESS,    0x28    // or with 1 here, what they must not be
.equ ST_FROM,      0x2C    // before the call, words copied inside the mailbox: an answer handed on as a parameter
.equ ST_TO,        0x30
.equ ST_WORDS,     0x34
.equ STEP_SIZE,    0x40
.equ MAX_STEPS,    16
.equ MAX_WORDS,    64
.equ MB_MASK,      0x7FC   // offsets stay inside the mailbox, on a word
.equ R_OK, 0
.equ R_BAD_LIST, 2
.equ R_STALE_EPOCH, 3
.equ R_UNLOADED, 4
.equ R_REFUSED, 5
.equ OA_ITEMS, 0x10        // the object array: 0x18 bytes an item, the object first
.equ OA_COUNT, 0x1C
.equ VT_PROCESS_EVENT, 0x200
.equ FRAME, 0x70
start:
    stp  x29, x30, [sp, #-FRAME]!
    mov  x29, sp
    stp  x19, x20, [sp, #0x10]
    stp  x21, x22, [sp, #0x20]
    stp  x23, x24, [sp, #0x30]
    stp  x25, x26, [sp, #0x40]
    stp  x0,  x1,  [sp, #0x50]
    str  d0, [sp, #0x60]
    adrp x19, ot1_mailbox_base
    add  x19, x19, :lo12:ot1_mailbox_base
    ldr  w9, [x19, #MB_MAGIC]
    movz w10, #0x544F
    movk w10, #0x3131, lsl #16      // 'OT11'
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
    mov  w23, wzr                   // the step
    mov  w25, wzr                   // what it found
    mov  w24, #R_STALE_EPOCH
    ldr  w12, [x19, #MB_REQ_EPOCH]
    add  x9, x19, #MB_EPOCH
    ldar w13, [x9]
    cbz  w13, answer
    cmp  w12, w13
    b.ne answer
    mov  w24, #R_BAD_LIST
    ldr  w22, [x19, #MB_REQ_STEPS]
    cbz  w22, answer
    cmp  w22, #MAX_STEPS
    b.hi answer
    add  x21, x19, #MB_STEPS
step:
    // both still where they were?
    mov  w24, #R_UNLOADED
    adrp x9, ot1_objects
    add  x9, x9, :lo12:ot1_objects
    ldr  x10, [x9, #OA_ITEMS]
    cbz  x10, answer
    ldr  w11, [x9, #OA_COUNT]
    mov  w12, #0x18
    ldp  x26, x13, [x21, #ST_OBJECT]
    cbz  x26, answer
    cbz  x13, answer
    ldp  w14, w15, [x21, #ST_OBJECT_AT]
    cmp  w14, w11
    b.hs answer
    cmp  w15, w11
    b.hs answer
    umaddl x14, w14, w12, x10
    umaddl x15, w15, w12, x10
    ldr  x14, [x14]
    ldr  x15, [x15]
    cmp  x14, x26
    b.ne answer
    cmp  x15, x13
    b.ne answer
    // hand an earlier answer on
    ldr  w9, [x21, #ST_WORDS]
    cbz  w9, 2f
    mov  w24, #R_BAD_LIST
    cmp  w9, #MAX_WORDS
    b.hi answer
    ldp  w10, w11, [x21, #ST_FROM]
    and  w10, w10, #MB_MASK
    and  w11, w11, #MB_MASK
1:  ldr  w12, [x19, x10]
    str  w12, [x19, x11]
    add  w10, w10, #4
    and  w10, w10, #MB_MASK
    add  w11, w11, #4
    and  w11, w11, #MB_MASK
    subs w9, w9, #1
    b.ne 1b
2:  ldr  w9, [x21, #ST_PARAMS]
    and  w9, w9, #MB_MASK
    add  x2, x19, x9
    mov  x0, x26
    mov  x1, x13
    ldr  x8, [x26]
    ldr  x8, [x8, #VT_PROCESS_EVENT]
    blr  x8
    ldp  w9, w10, [x21, #ST_LOOK]
    cbz  w10, next
    and  w9, w9, #MB_MASK
    ldr  w9, [x19, x9]
    and  w25, w9, w10
    ldp  w11, w12, [x21, #ST_WANT]
    cmp  w25, w11
    cset w9, eq
    cmp  w9, w12                    // the same, unless it must not be
    mov  w24, #R_REFUSED
    b.eq answer
next:
    add  x21, x21, #STEP_SIZE
    add  w23, w23, #1
    cmp  w23, w22
    b.lo step
    mov  w24, #R_OK
answer:
    str  w24, [x19, #MB_RES_CODE]
    str  w23, [x19, #MB_RES_STEP]
    str  w25, [x19, #MB_RES_VALUE]
    add  x9, x19, #MB_RES_SEQ
    stlr w20, [x9]
done:
    ldr  d0, [sp, #0x60]
    ldp  x0,  x1,  [sp, #0x50]
    ldp  x25, x26, [sp, #0x40]
    ldp  x23, x24, [sp, #0x30]
    ldp  x21, x22, [sp, #0x20]
    ldp  x19, x20, [sp, #0x10]
    ldp  x29, x30, [sp], #FRAME
    sub  sp, sp, #0xb0              // the instruction the hook replaced
    b    ot1_resume
ot1_guest_helper_entry:             // the last word
    b    start
