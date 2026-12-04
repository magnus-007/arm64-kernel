/*
 * selftest.S — prove that an exception round trip preserves every register.
 *
 * int arm64_brk_selftest(void)
 *
 * Fills x1–x30 with distinct values, executes `brk`, and after the handler
 * returns checks that each register still holds its value. The handler
 * (traps.c) also writes BRK_SELFTEST_RESULT into the saved x0, which proves
 * that registers are restored *from the trap frame* — the mechanism syscalls
 * will use to return values.
 *
 * Returns 0 on success, n (1–30) if xn was corrupted, or 31 if x0 did not
 * receive the handler's result.
 */

#include <asm/trap.h>

/* Value placed in register n: 0x5a5a_0000_0000_00nn. */
.macro pattern reg, n
        movz    \reg, #\n               // low 16 bits = register number
        movk    \reg, #0x5a5a, lsl #48  // top 16 bits = marker
.endm

        .text
        .global arm64_brk_selftest
arm64_brk_selftest:
        /* Save what the C ABI says we must preserve: x19–x28, fp, lr. */
        stp     x29, x30, [sp, #-96]!   // push 96 bytes, store fp/lr at top
        mov     x29, sp
        stp     x19, x20, [sp, #16]
        stp     x21, x22, [sp, #32]
        stp     x23, x24, [sp, #48]
        stp     x25, x26, [sp, #64]
        stp     x27, x28, [sp, #80]

        /* Fill every register with its pattern. */
        .irp n, 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30
        pattern x\n, \n
        .endr
        mov     x0, #0

        brk     #BRK_SELFTEST           // -> synchronous exception, EC 0x3c

        /* Handler should have set x0; then x0 becomes our scratch register. */
        cmp     x0, #BRK_SELFTEST_RESULT
        b.ne    .Lbad_x0

        .irp n, 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30
        pattern x0, \n                  // expected value
        cmp     x\n, x0
        b.ne    .Lbad_\n
        .endr

        mov     x0, #0                  // all good
        b       .Lout

.Lbad_x0:
        mov     x0, #31
        b       .Lout

        .irp n, 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30
.Lbad_\n:
        mov     x0, #\n
        b       .Lout
        .endr

.Lout:
        /* sp was never changed by us since the push, so the frame is here
         * only if the exception path restored sp correctly. */
        ldp     x19, x20, [sp, #16]
        ldp     x21, x22, [sp, #32]
        ldp     x23, x24, [sp, #48]
        ldp     x25, x26, [sp, #64]
        ldp     x27, x28, [sp, #80]
        ldp     x29, x30, [sp], #96     // restore fp/lr and pop
        ret
