/*
 * boot.S — first code to run after QEMU loads the kernel.
 *
 * On entry: MMU and caches off, interrupts in an unknown state, no stack.
 * We may be running at EL2 (hypervisor) or EL1 (kernel), depending on
 * how QEMU was started. This file:
 *
 *   1. parks every CPU except CPU 0,
 *   2. drops from EL2 to EL1 if needed,
 *   3. sets up the EL1 stack,
 *   4. zeroes .bss,
 *   5. calls kernel_main() in C.
 *
 * Register use: x19 holds the exception level we were entered at. It is a
 * callee-saved register, so it survives the ERET and any C calls until we
 * store it in memory.
 */

#include <asm/sysreg.h>

        .section ".text.boot", "ax"     // placed first by linker.ld
        .global _start
_start:
        /* ---- 1. Only CPU 0 boots; park the others ------------------------ */
        mrs     x0, mpidr_el1           // multiprocessor affinity register
        and     x1, x0, #0xffffff       // Aff2:Aff1:Aff0 (bits 23:0)
        ubfx    x2, x0, #32, #8         // Aff3 (bits 39:32)
        orr     x1, x1, x2              // nonzero if any affinity field set
        cbnz    x1, park                // not CPU 0 -> park forever

        /* ---- 2. Find out which exception level we are at ----------------- */
        mrs     x19, CurrentEL          // EL is in bits [3:2]
        lsr     x19, x19, #CURRENTEL_SHIFT
        cmp     x19, #2
        b.eq    from_el2
        cmp     x19, #1
        b.eq    at_el1
        b       park                    // EL3 is not supported: stop here

from_el2:
        /*
         * We are the hypervisor. Configure EL2 so that EL1 runs normally,
         * then "return" into EL1 at label at_el1.
         */
        mov     x0, #HCR_EL2_RW         // EL1 is AArch64; no stage-2, no traps
        msr     hcr_el2, x0

        mrs     x0, cnthctl_el2         // let EL1 access the physical
        orr     x0, x0, #(CNTHCTL_EL1PCTEN | CNTHCTL_EL1PCEN) // counter + timer
        msr     cnthctl_el2, x0
        msr     cntvoff_el2, xzr        // virtual counter == physical counter

        mov     x0, #CPTR_EL2_NO_TRAPS  // don't trap FP/SIMD or other
        msr     cptr_el2, x0            // feature use to EL2
        msr     hstr_el2, xzr           // don't trap CP15 accesses

        mrs     x0, midr_el1            // EL1 reads of MIDR/MPIDR return the
        msr     vpidr_el2, x0           // "virtual" copies from EL2; make
        mrs     x0, mpidr_el1           // them match the real CPU
        msr     vmpidr_el2, x0

        ldr     x0, =SCTLR_EL1_MMU_OFF  // known-good EL1 state: MMU/caches off
        msr     sctlr_el1, x0

        mov     x0, #(SPSR_DAIF_MASKED | SPSR_MODE_EL1H)
        msr     spsr_el2, x0            // ERET target: EL1h, interrupts masked
        adr     x0, at_el1
        msr     elr_el2, x0             // ERET target address
        eret                            // drop to EL1 (jumps to at_el1)

at_el1:
        /* ---- 3. Now at EL1: put the CPU in a known state, set up a stack -- */
        msr     daifset, #0xf           // mask debug, SError, IRQ, FIQ
        ldr     x0, =SCTLR_EL1_MMU_OFF  // MMU off, caches off, LE
        msr     sctlr_el1, x0
        isb                             // make the SCTLR change take effect

        msr     spsel, #1               // use SP_EL1 (not SP_EL0) at EL1
        adrp    x0, __stack_top         // PC-relative address of stack top
        add     x0, x0, :lo12:__stack_top
        mov     sp, x0                  // stack grows down from __stack_top

        /* ---- 4. Zero .bss (C expects uninitialised globals to be 0) ------- */
        adrp    x0, __bss_start
        add     x0, x0, :lo12:__bss_start
        adrp    x1, __bss_end
        add     x1, x1, :lo12:__bss_end
1:      cmp     x0, x1                  // linker.ld aligns both to 16 bytes,
        b.hs    2f                      // so 8-byte stores never overrun
        str     xzr, [x0], #8           // *x0 = 0; x0 += 8
        b       1b
2:
        /* Record the entry EL now that .bss (where it lives) is zeroed. */
        adrp    x0, boot_entry_el
        str     x19, [x0, :lo12:boot_entry_el]

        /* ---- 5. Enter C. kernel_main() never returns. --------------------- */
        mov     x29, xzr                // frame pointer = 0: ends backtraces
        mov     x30, xzr                // link register = 0
        bl      kernel_main

        /* Secondary CPUs (and CPU 0 if kernel_main ever returned) end up here. */
park:
        wfe                             // sleep until an event; loop forever
        b       park
