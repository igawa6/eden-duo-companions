// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The load plan's guest code (build 1.0.1): the drift system's Tick and Update thunk call mlb_hook in place of Update itself
// (main+0x890284). It runs the module's request from the mailbox with the game's own functions, then the update.
// Mailbox: +0x00 request (the module's count), +0x04 done (the last request run), +0x08 command, +0x0c result (1 done,
// 2 refused), +0x10 a current's label (FName) or a widget, +0x18 a world point (3 floats), an opacity or a speed rate,
// +0x28 updates run. Sounds have their own request and done (+0x30, +0x34): the AkComponent at +0x38 posts the event named by the
// FString at +0x40 (its UTF-16 text further on), the playing id lands at +0x50. Calls too (+0x100, +0x104): +0x108 says how
// many, each from +0x110 an object, a function and its parameters (3 addresses), run in turn by UObject::ProcessEvent.
// The drift system ticks only where the island ship sails: UObject::ProcessEvent's first instruction jumps to mlb_event,
// which serves the sounds and calls too when the function it is given is one of those at +0xe0, +0xe8, +0xf0 (the UI
// manager's and the brothers' ReceiveTick, every frame) and counts those runs at +0xf8.
// Hard Mode: the damage formula's last factor, the target's GetEmergencyGuardDamageRate (main+0x34fd8d4, called only from
// there), comes back through mlb_guard, which multiplies it by +0x4ec when the target is a brother and by +0x4f0 when it
// is an enemy: a target of class +0x4e0 (BattleCharaBase_C, or a class under it; 0 leaves the damage alone) is a brother
// when the int at +0x4e8 in it (CharaParam.BPMax) is above 0. Hits are counted at +0x4f4 (brothers) and +0x4f8 (enemies).
// main_<offset> and mailbox are relocated by the loader (tools/gen_load_plan.py).

    .text
    .p2align 2
    .globl mlb_hook
mlb_hook:
    sub     sp, sp, #0x70
    stp     x29, x30, [sp, #0x60]
    add     x29, sp, #0x60
    stp     x23, x24, [sp, #0x50]
    stp     x21, x22, [sp, #0x40]
    stp     x19, x20, [sp, #0x30]
    str     s0, [sp, #0x2c]
    mov     x19, x0
    adrp    x20, mailbox
    add     x20, x20, :lo12:mailbox
    ldr     w8, [x20, #0x28]
    add     w8, w8, #1
    str     w8, [x20, #0x28]
    ldar    w21, [x20]
    ldr     w8, [x20, #0x4]
    cmp     w21, w8
    b.eq    .Lsound
    mov     w8, #2
    str     w8, [x20, #0xc]
    ldr     x22, [x19, #0x268]          // the DriftVariable
    cbz     x22, .Lack
    ldr     w8, [x20, #0x8]
    cmp     w8, #1
    b.eq    .Ltarget
    cmp     w8, #2
    b.eq    .Lcancel
    cmp     w8, #3
    b.eq    .Lwarp
    cmp     w8, #4
    b.eq    .Lopacity
    cmp     w8, #5
    b.eq    .Lspeed
    b       .Lack

.Ltarget:                               // RequestSetLineMoveTarget(label)
    mov     x0, x22
    add     x1, x20, #0x10
    bl      main_89ecf8
    b       .Ldone

.Lcancel:                               // RequestCancelLineMove()
    mov     x0, x22
    bl      main_89ef0c
    b       .Ldone

.Lwarp:                                 // the chart's WarpIslandShip(point, label)
    mov     x0, x19                     // the location setter finds the DriftVariable from its world context
    bl      main_89adac
    cmp     x0, x22
    b.ne    .Lack
    mov     x9, #1
    movk    x9, #1, lsl #32             // TArray Num 1, Max 1
    add     x8, x22, #0x2b0             // the island ship's label
    stp     x8, x9, [sp]
    add     x8, x20, #0x18
    stp     x8, x9, [sp, #0x10]
    mov     x0, x19
    mov     x1, sp
    add     x2, sp, #0x10
    mov     w3, wzr
    bl      main_89b1f0                 // SetDriftIslandLocation([ship], [point], false)
    mov     x0, x22
    add     x1, x22, #0x2b0
    add     x2, x20, #0x10
    bl      main_89b76c                 // SetDriftIslandLine's step: the ship onto the current
    b       .Ldone

.Lopacity:                              // UWidget::SetRenderOpacity(widget, opacity)
    ldr     x0, [x20, #0x10]
    cbz     x0, .Lack
    ldr     s0, [x20, #0x18]
    bl      main_210ccb8
    b       .Ldone

.Lspeed:                                // the island ship's SetSpeedRate(rate), as DriftUtil's: the game's effects follow
    ldr     x0, [x22, #0x2a8]
    cbz     x0, .Lack
    ldr     s0, [x20, #0x18]
    bl      main_874358

.Ldone:
    mov     w8, #1
    str     w8, [x20, #0xc]
.Lack:
    add     x8, x20, #0x4
    stlr    w21, [x8]

.Lsound:
    bl      mlb_serve
    mov     x0, x19
    ldr     s0, [sp, #0x2c]
    ldp     x19, x20, [sp, #0x30]
    ldp     x21, x22, [sp, #0x40]
    ldp     x23, x24, [sp, #0x50]
    ldp     x29, x30, [sp, #0x60]
    add     sp, sp, #0x70
    b       main_890284

    .globl mlb_event
mlb_event:                              // UObject::ProcessEvent(object, function, parameters) enters here
    adrp    x16, mailbox
    add     x16, x16, :lo12:mailbox
    cbz     x1, .Lprocess
    ldr     x17, [x16, #0xe0]
    cmp     x17, x1
    b.eq    .Lserve
    ldr     x17, [x16, #0xe8]
    cmp     x17, x1
    b.eq    .Lserve
    ldr     x17, [x16, #0xf0]
    cmp     x17, x1
    b.ne    .Lprocess
.Lserve:
    stp     x29, x30, [sp, #-0x30]!
    mov     x29, sp
    stp     x0, x1, [sp, #0x10]
    str     x2, [sp, #0x20]
    ldr     w8, [x16, #0xf8]
    add     w8, w8, #1
    str     w8, [x16, #0xf8]
    bl      mlb_serve
    ldp     x0, x1, [sp, #0x10]
    ldr     x2, [sp, #0x20]
    ldp     x29, x30, [sp], #0x30
.Lprocess:
    stp     x29, x30, [sp, #-0x40]!     // ProcessEvent's own first instruction, then the rest of it
    b       main_d884ec

    .globl mlb_guard
mlb_guard:                              // the thunk's load of the rate (x19: the target) enters here
    ldr     s0, [x29, #0x18]
    adrp    x9, mailbox
    add     x9, x9, :lo12:mailbox
    ldr     x10, [x9, #0x4e0]
    cbz     x10, .Lguarded
    ldr     x11, [x19, #0x10]           // the target's class, then its supers (UStruct::SuperStruct)
    mov     w12, #8
.Lclass:
    cmp     x11, x10
    b.eq    .Lside
    cbz     x11, .Lguarded
    ldr     x11, [x11, #0x40]
    subs    w12, w12, #1
    b.ne    .Lclass
    b       .Lguarded
.Lside:
    ldr     w10, [x9, #0x4e8]
    ldr     w11, [x19, x10]
    cmp     w11, #0
    mov     x12, #0x4ec
    mov     x13, #0x4f0
    csel    x12, x12, x13, gt
    ldr     s1, [x9, x12]
    fmul    s0, s0, s1
    mov     x13, #0x4f4
    mov     x14, #0x4f8
    csel    x13, x13, x14, gt
    ldr     w14, [x9, x13]
    add     w14, w14, #1
    str     w14, [x9, x13]
.Lguarded:
    b       main_34fd910

mlb_serve:                              // the sounds and the calls waiting in the mailbox
    stp     x29, x30, [sp, #-0x40]!
    mov     x29, sp
    stp     x19, x20, [sp, #0x10]
    stp     x21, x22, [sp, #0x20]
    str     x23, [sp, #0x30]
    adrp    x20, mailbox
    add     x20, x20, :lo12:mailbox
.Lsound2:                               // UAkComponent::PostAkEventByName(component, name)
    add     x8, x20, #0x30
    ldar    w21, [x8]
    ldr     w8, [x20, #0x34]
    cmp     w21, w8
    b.eq    .Lcalls
    ldr     x0, [x20, #0x38]
    cbz     x0, .Lsounded
    add     x1, x20, #0x40
    bl      main_45bf0
    str     w0, [x20, #0x50]
.Lsounded:
    add     x8, x20, #0x34
    stlr    w21, [x8]

.Lcalls:                                // UObject::ProcessEvent(object, function, parameters), each call in turn
    add     x8, x20, #0x100
    ldar    w21, [x8]
    ldr     w8, [x20, #0x104]
    cmp     w21, w8
    b.eq    .Lserved
    ldr     w22, [x20, #0x108]
    cmp     w22, #40                    // the mailbox's room for calls
    b.hi    .Lcalled
    add     x23, x20, #0x110
.Lcall:
    cbz     w22, .Lcalled
    ldp     x0, x1, [x23]
    ldr     x2, [x23, #0x10]
    add     x23, x23, #0x18
    sub     w22, w22, #1
    cbz     x0, .Lcall
    cbz     x1, .Lcall
    bl      main_d884e8
    b       .Lcall
.Lcalled:
    add     x8, x20, #0x104
    stlr    w21, [x8]

.Lserved:
    ldp     x19, x20, [sp, #0x10]
    ldp     x21, x22, [sp, #0x20]
    ldr     x23, [sp, #0x30]
    ldp     x29, x30, [sp], #0x40
    ret
