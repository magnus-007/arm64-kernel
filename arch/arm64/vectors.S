/*
 * vectors.S — the EL1 exception vector table and trap entry/exit.
 *
 * On an exception the CPU jumps to VBAR_EL1 + offset, where the offset picks
 * one of 16 slots (0x80 bytes = 32 instructions each):
 *
 *   0x000  current EL with SP_EL0   sync / IRQ / FIQ / SError
 *   0x200  current EL with SP_ELx   sync / IRQ / FIQ / SError   <- kernel
 *   0x400  lower EL, AArch64        sync / IRQ / FIQ / SError   <- user
 *   0x600  lower EL, AArch32        sync / IRQ / FIQ / SError
 *
 * The CPU has already: saved the return address in ELR_EL1, saved PSTATE in
 * SPSR_EL1, masked all of D/A/I/F, and switched to SP_EL1. It saves nothing
 * else, so every general-purpose register still holds the interrupted
 * code's value. Each slot saves x0/x1 and branches to one shared routine
 * that saves everything else into a struct trap_frame (asm/trap.h) and
 * calls arm64_trap(frame, kind) in C.
 *
 * FP/SIMD registers are not saved: the kernel and user programs are built
 * with -mgeneral-regs-only, so they never hold live state.
 */

#include <asm/trap.h>

/*
 * One vector slot. Must not touch any register before saving it; x1 is free
 * once saved, so it carries the slot number into trap_common.
 */
.macro ventry kind
        .balign 0x80                    // each slot is 0x80 bytes
        sub     sp, sp, #TF_SIZE        // reserve a trap frame on the stack
        stp     x0, x1, [sp, #TF_X(0)]  // save x0, x1 (frees them for use)
        mov     x1, #\kind              // 2nd argument: which slot we came from
        b       trap_common
.endm

        .text
        .balign 0x800                   // VBAR_EL1 requires 2 KiB alignment
        .global vectors
vectors:
        ventry  VEC_EL1T_SYNC
        ventry  VEC_EL1T_IRQ
        ventry  VEC_EL1T_FIQ
        ventry  VEC_EL1T_SERR

        ventry  VEC_EL1H_SYNC
        ventry  VEC_EL1H_IRQ
        ventry  VEC_EL1H_FIQ
        ventry  VEC_EL1H_SERR

        ventry  VEC_EL0_SYNC
        ventry  VEC_EL0_IRQ
        ventry  VEC_EL0_FIQ
        ventry  VEC_EL0_SERR

        ventry  VEC_EL0_32_SYNC
        ventry  VEC_EL0_32_IRQ
        ventry  VEC_EL0_32_FIQ
        ventry  VEC_EL0_32_SERR

/*
 * trap_common: finish building the trap frame, call C, then fall through
 * into trap_return.
 *   in: sp -> trap frame with x0/x1 saved, x1 = slot number
 */
trap_common:
        stp     x2,  x3,  [sp, #TF_X(2)]   // save the remaining GPRs in pairs
        stp     x4,  x5,  [sp, #TF_X(4)]
        stp     x6,  x7,  [sp, #TF_X(6)]
        stp     x8,  x9,  [sp, #TF_X(8)]
        stp     x10, x11, [sp, #TF_X(10)]
        stp     x12, x13, [sp, #TF_X(12)]
        stp     x14, x15, [sp, #TF_X(14)]
        stp     x16, x17, [sp, #TF_X(16)]
        stp     x18, x19, [sp, #TF_X(18)]
        stp     x20, x21, [sp, #TF_X(20)]
        stp     x22, x23, [sp, #TF_X(22)]
        stp     x24, x25, [sp, #TF_X(24)]
        stp     x26, x27, [sp, #TF_X(26)]
        stp     x28, x29, [sp, #TF_X(28)]

        mrs     x2, sp_el0              // user stack pointer (needed once we
        stp     x30, x2, [sp, #TF_X(30)] // run EL0); x30 and sp_el0 adjacent
        mrs     x2, elr_el1             // where to resume
        mrs     x3, spsr_el1            // PSTATE to resume with
        stp     x2, x3, [sp, #TF_ELR]

        mov     x0, sp                  // 1st argument: struct trap_frame *
        bl      arm64_trap              // x1 still holds the slot number

/*
 * trap_return: restore the CPU state from the trap frame at sp and eret.
 * Global so that new threads (milestone 3) and user processes
 * (milestone 5) can be started by "returning" from a hand-built frame.
 */
        .global trap_return
trap_return:
        ldp     x2, x3, [sp, #TF_ELR]   // C may have changed these (e.g. to
        msr     elr_el1, x2             // skip an instruction)
        msr     spsr_el1, x3
        ldp     x30, x2, [sp, #TF_X(30)]
        msr     sp_el0, x2

        ldp     x0,  x1,  [sp, #TF_X(0)]   // restore GPRs; x2/x3 are
        ldp     x2,  x3,  [sp, #TF_X(2)]   // overwritten here with their
        ldp     x4,  x5,  [sp, #TF_X(4)]   // saved values, after their use
        ldp     x6,  x7,  [sp, #TF_X(6)]   // as scratch above
        ldp     x8,  x9,  [sp, #TF_X(8)]
        ldp     x10, x11, [sp, #TF_X(10)]
        ldp     x12, x13, [sp, #TF_X(12)]
        ldp     x14, x15, [sp, #TF_X(14)]
        ldp     x16, x17, [sp, #TF_X(16)]
        ldp     x18, x19, [sp, #TF_X(18)]
        ldp     x20, x21, [sp, #TF_X(20)]
        ldp     x22, x23, [sp, #TF_X(22)]
        ldp     x24, x25, [sp, #TF_X(24)]
        ldp     x26, x27, [sp, #TF_X(26)]
        ldp     x28, x29, [sp, #TF_X(28)]
        add     sp, sp, #TF_SIZE        // pop the frame
        eret                            // PC = ELR_EL1, PSTATE = SPSR_EL1

/*
 * noreturn void arch_enter_user(uintptr_t entry, uintptr_t user_sp,
 *                               uintptr_t kstack_top)
 *
 * Start a user program by "returning" from an exception it never took:
 * build a trap frame at the very top of this thread's kernel stack that
 * resumes EL0 at entry, then take the normal exit path. The thread's old
 * kernel call chain is abandoned. From now on SP_EL1 rests at kstack_top
 * whenever user code runs, so every trap from EL0 starts on an empty stack.
 *   x0 = entry, x1 = user_sp, x2 = kstack_top (16-byte aligned)
 */
        .global arch_enter_user
arch_enter_user:
        msr     daifset, #2             // no IRQs while sp moves
        sub     sp, x2, #TF_SIZE        // frame at the top of the stack
        mov     x3, sp                  // x3 = write cursor
        add     x4, sp, #TF_ELR         // end of x0-x30 + sp_el0
1:      stp     xzr, xzr, [x3], #16     // zero 2 words, advance
        cmp     x3, x4
        b.lo    1b                      // user starts with all registers 0
        str     x1, [sp, #TF_SP_EL0]    // user stack pointer
        stp     x0, xzr, [sp, #TF_ELR]  // ELR = entry; SPSR = 0, meaning
                                        // EL0t with D/A/I/F all unmasked
        b       trap_return             // restore the frame and eret to EL0
