/*
 * sysreg.h — AArch64 system register bit definitions and accessors.
 *
 * The constants are shared by C and assembly; the accessor macros are C-only.
 * Bit positions come from the Arm Architecture Reference Manual (DDI 0487).
 */
#ifndef ASM_SYSREG_H
#define ASM_SYSREG_H

/* ---- HCR_EL2: Hypervisor Configuration Register ---- */
#define HCR_EL2_RW          (1 << 31)   /* EL1 executes in AArch64 */

/* ---- CNTHCTL_EL2: let EL1 use the physical counter and timer ---- */
#define CNTHCTL_EL1PCTEN    (1 << 0)    /* EL1 may read CNTPCT_EL0 */
#define CNTHCTL_EL1PCEN     (1 << 1)    /* EL1 may use CNTP_* timer registers */

/* ---- CPTR_EL2: don't trap anything to EL2 (TFP=0, TCPAC=0) ----
 * 0x33ff is the RES1 bits (13:12, 9:0) with every trap bit cleared. */
#define CPTR_EL2_NO_TRAPS   0x33ff

/* ---- SCTLR_EL1: system control for EL1 ----
 * RES1 bits in ARMv8.0: 29, 28, 23, 22, 20, 11. With every other bit 0 this
 * means: MMU off, caches off, alignment checks off, little-endian. */
#define SCTLR_EL1_RES1      ((1 << 29) | (1 << 28) | (1 << 23) | \
                             (1 << 22) | (1 << 20) | (1 << 11))
#define SCTLR_EL1_MMU_OFF   SCTLR_EL1_RES1

/* ---- SPSR: saved processor state used by ERET ---- */
#define SPSR_MODE_EL1H      0x5         /* return to EL1 using SP_EL1 */
#define SPSR_DAIF_MASKED    (0xf << 6)  /* D, A, I, F all masked */

/* ---- CurrentEL: EL is in bits [3:2] ---- */
#define CURRENTEL_SHIFT     2

#ifndef __ASSEMBLER__

#include <kernel/types.h>

/* Read/write a system register by name, e.g. read_sysreg(midr_el1). */
#define read_sysreg(reg) ({                                         \
        u64 __val;                                                  \
        __asm__ __volatile__("mrs %0, " #reg : "=r"(__val));        \
        __val;                                                      \
})

#define write_sysreg(reg, val) do {                                 \
        u64 __val = (u64)(val);                                     \
        __asm__ __volatile__("msr " #reg ", %0" :: "r"(__val));     \
} while (0)

static inline void isb(void) { __asm__ __volatile__("isb" ::: "memory"); }

static inline unsigned current_el(void)
{
        return (unsigned)(read_sysreg(CurrentEL) >> CURRENTEL_SHIFT) & 3;
}

#endif /* !__ASSEMBLER__ */
#endif /* ASM_SYSREG_H */
