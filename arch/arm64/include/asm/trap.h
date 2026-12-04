/*
 * trap.h — the trap frame: CPU state saved on every exception.
 *
 * vectors.S builds this structure on the stack on entry and restores from it
 * on exit, so C code can inspect *and modify* the interrupted context (e.g.
 * set a syscall's return value in x0, or skip an instruction via elr).
 *
 * The offsets are shared with assembly, so they're plain numbers here and
 * checked against the C struct with static assertions in traps.c.
 */
#ifndef ASM_TRAP_H
#define ASM_TRAP_H

#define TF_X(n)         ((n) * 8)       /* x0..x30 at 0..240 */
#define TF_SP_EL0       248             /* user stack pointer */
#define TF_ELR          256             /* return address */
#define TF_SPSR         264             /* saved PSTATE */
#define TF_SIZE         272             /* multiple of 16: keeps sp aligned */

/* Vector table slots, in hardware order: 4 groups x {sync, IRQ, FIQ, SError}. */
#define VEC_EL1T_SYNC   0       /* current EL, using SP_EL0 (we never do) */
#define VEC_EL1T_IRQ    1
#define VEC_EL1T_FIQ    2
#define VEC_EL1T_SERR   3
#define VEC_EL1H_SYNC   4       /* current EL, using SP_EL1: kernel code */
#define VEC_EL1H_IRQ    5
#define VEC_EL1H_FIQ    6
#define VEC_EL1H_SERR   7
#define VEC_EL0_SYNC    8       /* lower EL, AArch64: user code */
#define VEC_EL0_IRQ     9
#define VEC_EL0_FIQ     10
#define VEC_EL0_SERR    11
#define VEC_EL0_32_SYNC 12      /* lower EL, AArch32: unsupported */
#define VEC_EL0_32_IRQ  13
#define VEC_EL0_32_FIQ  14
#define VEC_EL0_32_SERR 15

/* `brk` immediate used by the exception round-trip self-test. */
#define BRK_SELFTEST    0x7e57
/* Value the self-test handler writes into the saved x0. */
#define BRK_SELFTEST_RESULT 42

#ifndef __ASSEMBLER__

#include <kernel/types.h>

struct trap_frame {
        u64 x[31];      /* x0..x30 (x29 = frame pointer, x30 = link register) */
        u64 sp_el0;
        u64 elr;
        u64 spsr;
};

/* C entry point for every exception, called from vectors.S. */
void arm64_trap(struct trap_frame *tf, unsigned kind);

/* Restore a trap frame and eret. Defined in vectors.S. */
extern void trap_return(void);

/* Exception round-trip test (selftest.S). 0 = pass, else failing register. */
int arm64_brk_selftest(void);

#endif /* !__ASSEMBLER__ */
#endif /* ASM_TRAP_H */
