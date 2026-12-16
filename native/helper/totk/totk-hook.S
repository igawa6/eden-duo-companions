// SPDX-License-Identifier: GPL-3.0-or-later
// Tears of the Kingdom 1.2.0 (build 6F32C68DD3BC7D77...) guest-side mailbox helper.
// Hooked at 0x2a175ac (single tail `ret` of sead::NinJoyNpadDevice::calc_, runs every frame on main thread).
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

    // Load PouchMgr* (0x4621028), Player* (0x461fc90), GameDataMgr* (0x461f3e8)
    adrp    x16, totk_main_0x4621028
    add     x16, x16, :lo12:totk_main_0x4621028
    ldr     x20, [x16]
    cbz     x20, .Lnull_pm
    ldr     x20, [x20]
.Lnull_pm:

    adrp    x16, totk_main_0x461fc90
    add     x16, x16, :lo12:totk_main_0x461fc90
    ldr     x21, [x16]
    cbz     x21, .Lnull_player
    ldr     x21, [x21]
.Lnull_player:

    // Update diagnostics
    mov     w10, wzr
    cbz     x21, .Lno_pdiag
    ldr     w10, [x21, #0x69c]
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

    // Service hold_arm_timer if active: once Player::IsCarryBox (0x19a9174) == 1, set [pm+0x1ac4]=1.
    ldr     w12, [x19, #0x4c]
    cbz     w12, .Lcheck_req
    cbz     x20, .Lclear_arm
    cbz     x21, .Lclear_arm
    mov     x0, x21
    adrp    x16, totk_main_0x19a9174
    add     x16, x16, :lo12:totk_main_0x19a9174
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
    adrp    x16, totk_main_0xbf6a70
    add     x16, x16, :lo12:totk_main_0xbf6a70
    blr     x16

.Lhold_loop_prep:
    ldr     w24, [x19, #0x1c]         // count
    cmp     w24, #1
    b.lt    .Lbad_arg
    cmp     w24, #5
    b.gt    .Lbad_arg

    // Set CarryMode flag (+0x1ac4 = 1) BEFORE AddHoldMaterial, matching SeqOneShotCarryMaterialFromMaterialRecipeCard (0x1999e44)
    mov     w11, #1
    mov     w12, #0x1ac4
    strb    w11, [x20, x12]

    // AddHoldMaterial(pm, cat=5, slot, trigger=1)
    mov     w23, #0                   // i = 0
    mov     w25, #0                   // any_ok = 0
.Lhold_loop:
    add     x10, x19, #0x30
    ldr     w2, [x10, x23, lsl #2]    // slot_idx
    cmp     w2, #0
    b.lt    .Lhold_next
    mov     x0, x20
    mov     w1, #5                    // Material category = 5
    mov     w3, #1                    // trigger = 1
    adrp    x16, totk_main_0x199a40c
    add     x16, x16, :lo12:totk_main_0x199a40c
    blr     x16
    orr     w25, w25, w0
.Lhold_next:
    add     w23, w23, #1
    cmp     w23, w24
    b.lt    .Lhold_loop

    // Check PouchMgr->held_count (+0x1ad8)
    ldr     w10, [x20, #0x1ad8]
    cbz     w10, .Lhold_none

    // Trigger CarryBox StartHold (0x1a62318(pm, 1)) and PauseMenu-exit Carry msg (0x1a621f8(pm) -> 0x76910012)
    mov     x0, x20
    mov     w1, #1
    adrp    x16, totk_main_0x1a62318
    add     x16, x16, :lo12:totk_main_0x1a62318
    blr     x16
    and     w24, w0, #1

    mov     x0, x20
    adrp    x16, totk_main_0x1a621f8
    add     x16, x16, :lo12:totk_main_0x1a621f8
    blr     x16
    and     w23, w0, #1

    // Ensure [pm+0x1ac4] = 1 and record detailed hold_trace at mailbox+0x90
    mov     w11, #1
    mov     w12, #0x1ac4
    strb    w11, [x20, x12]
    ldr     w10, [x20, #0x1ad8]
    and     w9, w25, #1
    orr     w9, w9, w24, lsl #1
    orr     w9, w9, w23, lsl #2
    and     w13, w10, #0xff
    orr     w9, w9, w13, lsl #8
    ldr     w13, [x21, #0x69c]
    and     w13, w13, #0xff
    orr     w9, w9, w13, lsl #16
    ldr     x14, [x21, #0x610]
    ubfx    x14, x14, #24, #1
    orr     w9, w9, w14, lsl #24
    cbnz    w24, .Lhold_trace_store

    // Diagnostic when 0x1a62318 returned 0: trace step 4..6 (bits 4..6 of htr)
    mov     w23, w9
    adrp    x16, totk_main_0x461f190
    add     x16, x16, :lo12:totk_main_0x461f190
    ldr     x0, [x16]
    cbz     x0, .Lhold_subdiag_done
    ldr     x0, [x0]
    cbz     x0, .Lhold_subdiag_done
    adrp    x16, totk_main_0xbf45cc
    add     x16, x16, :lo12:totk_main_0xbf45cc
    blr     x16
    cbz     x0, .Lhold_subdiag_done
    orr     w23, w23, #(1 << 4)
    adrp    x16, totk_main_0xbf5848
    add     x16, x16, :lo12:totk_main_0xbf5848
    blr     x16
    cbz     x0, .Lhold_subdiag_done
    orr     w23, w23, #(1 << 5)
    adrp    x16, totk_main_0x4626500
    add     x16, x16, :lo12:totk_main_0x4626500
    ldr     x1, [x16]
    adrp    x16, totk_main_0x120a614
    add     x16, x16, :lo12:totk_main_0x120a614
    blr     x16
    adrp    x16, totk_main_0xc87174
    add     x16, x16, :lo12:totk_main_0xc87174
    blr     x16
    tbz     w0, #0, .Lhold_subdiag_done
    orr     w23, w23, #(1 << 6)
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
    ldr     w13, [x21, #0x69c]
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
    adrp    x16, totk_main_0xbf6a70
    add     x16, x16, :lo12:totk_main_0xbf6a70
    blr     x16
    mov     x0, x20
    mov     w1, #5
    adrp    x16, totk_main_0xbf711c
    add     x16, x16, :lo12:totk_main_0xbf711c
    blr     x16
    str     wzr, [x19, #0x4c]
    mov     w0, #0
    b       .Lack

// ---------------- CMD 3: Extract Zonai Capsule ----------------
// req_arg0 = special_parts_slot_idx
.Lcmd_extract_zonai:
    cbz     x20, .Lno_mgr
    cbz     x21, .Lno_mgr
    ldr     w1, [x19, #0x1c]
    cmp     w1, #0
    b.lt    .Lbad_arg
    mov     x0, x20
    mov     w2, #1                    // rebuild UI
    adrp    x16, totk_main_0x1a5cd54
    add     x16, x16, :lo12:totk_main_0x1a5cd54
    blr     x16
    mov     w0, #0
    b       .Lack

// ---------------- CMD 4: Set Purah Pad Sensor ----------------
// req_arg0 = Enum value for 0x92d92e37, req_arg1 bit 0 = write actor_str (+0x50) to String64 0x1b39e32f
.Lcmd_set_sensor:
    adrp    x16, totk_main_0x461f3e8
    add     x16, x16, :lo12:totk_main_0x461f3e8
    ldr     x24, [x16]
    cbz     x24, .Lno_mgr
    ldr     x24, [x24]
    cbz     x24, .Lno_mgr

    ldr     w1, [x19, #0x1c]          // enum val
    mov     w2, #0x2e37
    movk    w2, #0x92d9, lsl #16      // 0x92d92e37
    mov     x0, x24
    adrp    x16, totk_main_0xcd362c
    add     x16, x16, :lo12:totk_main_0xcd362c
    blr     x16

    ldr     w10, [x19, #0x20]
    tbz     w10, #0, .Lsensor_ok
    add     x11, x19, #0x50
    ldrb    w12, [x11]
    cbz     w12, .Lsensor_ok
    str     x11, [sp, #0x50]          // const char* on stack (SafeString/char** arg)
    add     x1, sp, #0x50
    mov     w2, #0xe32f
    movk    w2, #0x1b39, lsl #16      // 0x1b39e32f
    mov     x0, x24
    adrp    x16, totk_main_0xfe0b08
    add     x16, x16, :lo12:totk_main_0xfe0b08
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
    str     w0, [x19, #0x28]          // ack_result
    add     x15, x19, #0x24
    stlr    w22, [x15]                // ack_seq (release)

.Ldone:
    ldp     x25, x26, [sp, #0x40]
    ldp     x23, x24, [sp, #0x30]
    ldp     x21, x22, [sp, #0x20]
    ldp     x19, x20, [sp, #0x10]
    ldp     x29, x30, [sp], #0x60
    ret
