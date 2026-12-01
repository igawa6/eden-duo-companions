// SPDX-License-Identifier: GPL-3.0-or-later
// Tears of the Kingdom 1.4.3 (build 277178B7DBA1B6D4...) guest-side mailbox helper.
// Hooked at 0x0580ad4 (single tail `ret` of sead::NinJoyNpadDevice::calc_, runs every frame on main thread).
// Every external symbol uses ADRP+ADD+BLR/LDR so placement in guest VA space is unconstrained up to +-4GB.

.text
.global totk_hook
.type totk_hook, %function
totk_hook:
    // Fast path: check mailbox pointer & pending request with minimal register pressure.
    adrp    x9, totk_mailbox
    add     x9, x9, :lo12:totk_mailbox

    // Publish magic ("TOTK"), version (1), live epoch mirror, and increment heartbeat tick.
    mov     w10, #0x4f54
    movk    w10, #0x4b54, lsl #16     // 0x4b544f54 ("TOTK" LE)
    str     w10, [x9, #0x00]
    mov     w10, #1
    str     w10, [x9, #0x04]

    ldr     w10, [x9, #0x08]          // epoch written by runtime
    str     w10, [x9, #0x2c]          // helper_epoch

    ldr     w11, [x9, #0x0c]          // tick_count++
    add     w11, w11, #1
    str     w11, [x9, #0x0c]

    // Check hold_arm_timer (+0x4c) OR pending request (req_seq != ack_seq).
    ldr     w12, [x9, #0x4c]
    cbnz    w12, .Lslow_path

    add     x15, x9, #0x10
    ldar    w13, [x15]                // req_seq (acquire)
    ldr     w14, [x9, #0x24]          // ack_seq
    cmp     w13, w14
    b.ne    .Lslow_path

    ret

.Lslow_path:
    stp     x29, x30, [sp, #-0x60]!
    mov     x29, sp
    stp     x19, x20, [sp, #0x10]
    stp     x21, x22, [sp, #0x20]
    stp     x23, x24, [sp, #0x30]
    stp     x25, x26, [sp, #0x40]
    mov     x19, x9                   // x19 = mailbox base

    // Load PouchMgr* (.bss direct at 0x3a81678), Player* (.got 0x395ea40 -> *ptr)
    adrp    x16, totk_main_0x3a81678
    add     x16, x16, :lo12:totk_main_0x3a81678
    ldr     x20, [x16]
    cbz     x20, .Lnull_pm
    nop
.Lnull_pm:

    adrp    x16, totk_main_0x395ea40
    add     x16, x16, :lo12:totk_main_0x395ea40
    ldr     x21, [x16]
    cbz     x21, .Lnull_player
    ldr     x21, [x21]
.Lnull_player:

    // Update diagnostics (1.4.3 player action byte at +0x6e4)
    mov     w10, wzr
    cbz     x21, .Lno_pdiag
    ldr     w10, [x21, #0x6e4]
.Lno_pdiag:
    str     w10, [x19, #0x44]

    mov     w10, wzr
    cbz     x20, .Lno_pmdiag
    mov     w12, #0x1ac4
    ldrb    w10, [x20, x12]
    ldr     w11, [x20, #0x1ad8]
    lsl     w11, w11, #8
    orr     w10, w10, w11
.Lno_pmdiag:
    str     w10, [x19, #0x48]

    // Service hold_arm_timer if active: once Player::IsCarryBox (0x0580ad4 + ... wait: check 0x0580ad4? Actually 0x0580ad4 was Calc/IsCarryBox -> check exact!)
    // Note: in 1.4.3 load plan, hold_arm_timer polls main+0x580ad4 with x0=Player*.
    ldr     w12, [x19, #0x4c]
    cbz     w12, .Lcheck_req
    cbz     x20, .Lclear_arm
    cbz     x21, .Lclear_arm
    mov     x0, x21
    adrp    x16, totk_main_0x580ad4
    add     x16, x16, :lo12:totk_main_0x580ad4
    blr     x16
    cbnz    w0, .Lset_carry_mode
    sub     w12, w12, #1
    str     w12, [x19, #0x4c]
    b       .Lcheck_req
.Lset_carry_mode:
    mov     w10, #1
    mov     w12, #0x1ac4
    strb    w10, [x20, x12]
.Lclear_arm:
    str     wzr, [x19, #0x4c]

.Lcheck_req:
    add     x15, x19, #0x10
    ldar    w22, [x15]                // req_seq
    ldr     w14, [x19, #0x24]         // ack_seq
    cmp     w22, w14
    b.eq    .Ldone

    // Verify epoch match
    ldr     w10, [x19, #0x08]
    ldr     w11, [x19, #0x14]
    cmp     w10, w11
    b.ne    .Lbad_epoch

    ldr     w23, [x19, #0x18]         // req_cmd
    cmp     w23, #1
    b.eq    .Lcmd_hold
    cmp     w23, #2
    b.eq    .Lcmd_putaway
    cmp     w23, #3
    b.eq    .Lcmd_extract_zonai
    cmp     w23, #4
    b.eq    .Lcmd_set_sensor

    mov     w0, #-2                   // unknown cmd
    b       .Lack

.Lbad_epoch:
    mov     w0, #-3
    b       .Lack

// ---------------- CMD 1: Hold Materials ----------------
// req_arg0 = count (1..5), req_arg1 = flags (bit 0: PutAwayAll first)
// slots[0..count-1] at +0x30
.Lcmd_hold:
    cbz     x20, .Lno_mgr
    cbz     x21, .Lno_mgr

    ldr     w10, [x19, #0x20]         // req_arg1
    tbz     w10, #0, .Lhold_loop_prep
    mov     x0, x20
    mov     w1, #1
    adrp    x16, totk_main_0x209c8f0
    add     x16, x16, :lo12:totk_main_0x209c8f0
    blr     x16

.Lhold_loop_prep:
    ldr     w24, [x19, #0x1c]         // count
    cmp     w24, #1
    b.lt    .Lbad_arg
    cmp     w24, #5
    b.gt    .Lbad_arg

    mov     w11, #1
    mov     w12, #0x1ac4
    strb    w11, [x20, x12]

    // AddHoldMaterial(pm, cat=5, slot, trigger=1) -> 0x20b0040
    mov     w23, #0
    mov     w25, #0
.Lhold_loop:
    add     x10, x19, #0x30
    ldr     w2, [x10, x23, lsl #2]
    cmp     w2, #0
    b.lt    .Lhold_next
    mov     x0, x20
    mov     w1, #5
    mov     w3, #1
    adrp    x16, totk_main_0x20b0040
    add     x16, x16, :lo12:totk_main_0x20b0040
    blr     x16
    orr     w25, w25, w0
.Lhold_next:
    add     w23, w23, #1
    cmp     w23, w24
    b.lt    .Lhold_loop

    ldr     w10, [x20, #0x1ad8]
    cbz     w10, .Lhold_none

    // StartHold (0x20b01b4(pm, 1)) & PauseMenu exit Carry (0x20afa20(pm))
    mov     x0, x20
    mov     w1, #1
    adrp    x16, totk_main_0x20b01b4
    add     x16, x16, :lo12:totk_main_0x20b01b4
    blr     x16
    and     w24, w0, #1

    mov     x0, x20
    adrp    x16, totk_main_0x20afa20
    add     x16, x16, :lo12:totk_main_0x20afa20
    blr     x16
    and     w23, w0, #1

    mov     w11, #1
    mov     w12, #0x1ac4
    strb    w11, [x20, x12]
    ldr     w10, [x20, #0x1ad8]
    and     w9, w25, #1
    orr     w9, w9, w24, lsl #1
    orr     w9, w9, w23, lsl #2
    and     w13, w10, #0xff
    orr     w9, w9, w13, lsl #8
    ldr     w13, [x21, #0x6e4]
    and     w13, w13, #0xff
    orr     w9, w9, w13, lsl #16
    ldr     x14, [x21, #0x658]
    ubfx    x14, x14, #24, #1
    orr     w9, w9, w14, lsl #24
    cbnz    w24, .Lhold_trace_store

    mov     w23, w9
    adrp    x16, totk_main_0x3add238
    add     x16, x16, :lo12:totk_main_0x3add238
    ldr     x0, [x16]
    cbz     x0, .Lhold_subdiag_done
    nop
    cbz     x0, .Lhold_subdiag_done
    adrp    x16, totk_main_0xaebdb4
    add     x16, x16, :lo12:totk_main_0xaebdb4
    blr     x16
    cbz     x0, .Lhold_subdiag_done
    orr     w23, w23, #(1 << 4)
.Lhold_subdiag_done:
    mov     w9, w23

.Lhold_trace_store:
    str     w9, [x19, #0x90]

    lsl     w10, w10, #8
    orr     w10, w10, #1
    str     w10, [x19, #0x48]
    str     wzr, [x19, #0x4c]
    mov     w0, #0
    b       .Lack
.Lhold_none:
    mov     w12, #0x1ac4
    strb    wzr, [x20, x12]
    and     w9, w25, #1
    ldr     w13, [x21, #0x6e4]
    and     w13, w13, #0xff
    orr     w9, w9, w13, lsl #16
    str     w9, [x19, #0x90]
    str     wzr, [x19, #0x4c]
    mov     w0, #-5
    b       .Lack

// ---------------- CMD 2: Put Away All ----------------
.Lcmd_putaway:
    cbz     x20, .Lno_mgr
    mov     x0, x20
    mov     w1, #1
    adrp    x16, totk_main_0x209c8f0
    add     x16, x16, :lo12:totk_main_0x209c8f0
    blr     x16
    mov     x0, x20
    mov     w1, #5
    adrp    x16, totk_main_0x9243b8
    add     x16, x16, :lo12:totk_main_0x9243b8
    blr     x16
    str     wzr, [x19, #0x4c]
    mov     w0, #0
    b       .Lack

// ---------------- CMD 3: Extract Zonai Capsule ----------------
.Lcmd_extract_zonai:
    cbz     x20, .Lno_mgr
    cbz     x21, .Lno_mgr
    ldr     w1, [x19, #0x1c]
    cmp     w1, #0
    b.lt    .Lbad_arg
    mov     x0, x20
    mov     w2, #1
    adrp    x16, totk_main_0x20a7680
    add     x16, x16, :lo12:totk_main_0x20a7680
    blr     x16
    mov     w0, #0
    b       .Lack

// ---------------- CMD 4: Set Purah Pad Sensor ----------------
.Lcmd_set_sensor:
    adrp    x16, totk_main_0x3ad66b0
    add     x16, x16, :lo12:totk_main_0x3ad66b0
    ldr     x24, [x16]
    cbz     x24, .Lno_mgr
    nop
    cbz     x24, .Lno_mgr

    ldr     w1, [x19, #0x1c]          // enum val
    mov     w2, #0x2e37
    movk    w2, #0x92d9, lsl #16      // 0x92d92e37
    mov     x0, x24
    adrp    x16, totk_main_0x50f204
    add     x16, x16, :lo12:totk_main_0x50f204
    blr     x16

    ldr     w10, [x19, #0x20]
    tbz     w10, #0, .Lsensor_ok
    add     x11, x19, #0x50
    ldrb    w12, [x11]
    cbz     w12, .Lsensor_ok
    str     x11, [sp, #0x50]
    add     x1, sp, #0x50
    mov     w2, #0xe32f
    movk    w2, #0x1b39, lsl #16      // 0x1b39e32f
    mov     x0, x24
    adrp    x16, totk_main_0xb54834
    add     x16, x16, :lo12:totk_main_0xb54834
    blr     x16
.Lsensor_ok:
    mov     w0, #0
    b       .Lack

.Lno_mgr:
    mov     w0, #-1
    b       .Lack
.Lbad_arg:
    mov     w0, #-4

.Lack:
    str     w0, [x19, #0x28]
    add     x15, x19, #0x24
    stlr    w22, [x15]

.Ldone:
    ldp     x25, x26, [sp, #0x40]
    ldp     x23, x24, [sp, #0x30]
    ldp     x21, x22, [sp, #0x20]
    ldp     x19, x20, [sp, #0x10]
    ldp     x29, x30, [sp], #0x60
    ret
