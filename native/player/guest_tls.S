// Android reads TPIDR_EL0 inline. Preserve the caller's complete volatile state,
// including NZCV and the floating point registers (the caller did not make a C call).
.text
.p2align 3
.global ua_read_guest_tp
.hidden ua_read_guest_tp
.type ua_read_guest_tp, %function
ua_read_guest_tp:
    .cfi_startproc
    sub sp, sp, #704
    .cfi_def_cfa_offset 704
    stp x0, x1, [sp, #0]
    stp x2, x3, [sp, #16]
    stp x4, x5, [sp, #32]
    stp x6, x7, [sp, #48]
    stp x8, x9, [sp, #64]
    stp x10, x11, [sp, #80]
    stp x12, x13, [sp, #96]
    stp x14, x15, [sp, #112]
    stp x17, x30, [sp, #128]
    .cfi_offset 30, -568
    mrs x0, nzcv
    mrs x1, fpcr
    mrs x2, fpsr
    stp x0, x1, [sp, #144]
    str x2, [sp, #160]
    stp q0, q1, [sp, #192]
    stp q2, q3, [sp, #224]
    stp q4, q5, [sp, #256]
    stp q6, q7, [sp, #288]
    stp q8, q9, [sp, #320]
    stp q10, q11, [sp, #352]
    stp q12, q13, [sp, #384]
    stp q14, q15, [sp, #416]
    stp q16, q17, [sp, #448]
    stp q18, q19, [sp, #480]
    stp q20, q21, [sp, #512]
    stp q22, q23, [sp, #544]
    stp q24, q25, [sp, #576]
    stp q26, q27, [sp, #608]
    stp q28, q29, [sp, #640]
    stp q30, q31, [sp, #672]
    bl ua_guest_slots
    str x0, [sp, #720]
    ldp q0, q1, [sp, #192]
    ldp q2, q3, [sp, #224]
    ldp q4, q5, [sp, #256]
    ldp q6, q7, [sp, #288]
    ldp q8, q9, [sp, #320]
    ldp q10, q11, [sp, #352]
    ldp q12, q13, [sp, #384]
    ldp q14, q15, [sp, #416]
    ldp q16, q17, [sp, #448]
    ldp q18, q19, [sp, #480]
    ldp q20, q21, [sp, #512]
    ldp q22, q23, [sp, #544]
    ldp q24, q25, [sp, #576]
    ldp q26, q27, [sp, #608]
    ldp q28, q29, [sp, #640]
    ldp q30, q31, [sp, #672]
    ldp x0, x1, [sp, #144]
    ldr x2, [sp, #160]
    msr nzcv, x0
    msr fpcr, x1
    msr fpsr, x2
    ldp x17, x30, [sp, #128]
    ldp x14, x15, [sp, #112]
    ldp x12, x13, [sp, #96]
    ldp x10, x11, [sp, #80]
    ldp x8, x9, [sp, #64]
    ldp x6, x7, [sp, #48]
    ldp x4, x5, [sp, #32]
    ldp x2, x3, [sp, #16]
    ldp x0, x1, [sp, #0]
    add sp, sp, #704
    ret
    .cfi_endproc
.size ua_read_guest_tp, .-ua_read_guest_tp

// The loader copies this position-independent adapter beside its own Unity module.
// x16 and the original LR are restored before the destination register is written.
.p2align 3
.global ua_tp_site, ua_tp_load, ua_tp_return, ua_tp_target, ua_tp_end
.hidden ua_tp_site, ua_tp_load, ua_tp_return, ua_tp_target, ua_tp_end
ua_tp_site:
    stp x16, x30, [sp, #-32]!
    ldr x16, .Ltarget
    blr x16
    ldp x16, x30, [sp]
ua_tp_load:
    ldr x0, [sp, #16]
    add sp, sp, #32
ua_tp_return:
    b .
    nop
ua_tp_target:
.Ltarget:
    .quad 0
ua_tp_end:

.global ua_tp_check, ua_tp_check_end
.hidden ua_tp_check, ua_tp_check_end
ua_tp_check:
    mrs x16, tpidr_el0
    mov x0, x16
    ret
ua_tp_check_end:
