/*
 * switch.S — switching between kernel threads.
 *
 * A thread that is not running is fully described by its saved stack
 * pointer: arch_context_switch() pushes the callee-saved registers onto the
 * thread's own stack (struct switch_frame, asm/context.h) and records sp.
 * Resuming is the reverse: load sp, pop the registers, `ret` to the saved
 * x30. Everything else the thread needs (its call chain, and a trap frame
 * if it was preempted by an interrupt) is already on that stack.
 */

#include <asm/context.h>

        .text

/*
 * void arch_context_switch(uintptr_t *save_sp, uintptr_t next_sp)
 *   x0 = where to store the current thread's sp
 *   x1 = the next thread's saved sp
 * Called with IRQs masked, so nothing can run between the two halves.
 */
        .global arch_context_switch
arch_context_switch:
        sub     sp, sp, #SWITCH_FRAME_SIZE   // make room for the frame
        stp     x19, x20, [sp, #0]           // save callee-saved registers
        stp     x21, x22, [sp, #16]
        stp     x23, x24, [sp, #32]
        stp     x25, x26, [sp, #48]
        stp     x27, x28, [sp, #64]
        stp     x29, x30, [sp, #80]          // x30 = our return address
        mov     x9, sp                       // sp can't be stored directly
        str     x9, [x0]                     // *save_sp = sp

        mov     sp, x1                       // --- now on the next thread's stack
        ldp     x19, x20, [sp, #0]           // restore its registers
        ldp     x21, x22, [sp, #16]
        ldp     x23, x24, [sp, #32]
        ldp     x25, x26, [sp, #48]
        ldp     x27, x28, [sp, #64]
        ldp     x29, x30, [sp, #80]
        add     sp, sp, #SWITCH_FRAME_SIZE   // pop the frame
        ret                                  // to where *it* called us from

/*
 * thread_trampoline: where a new thread "returns" to on its first switch.
 * arch_thread_init_stack() left entry in x19 and arg in x20.
 */
        .global thread_trampoline
thread_trampoline:
        msr     daifclr, #2             // switches happen with IRQs masked;
                                        // a fresh thread starts with them on
        mov     x0, x20                 // entry(arg)
        blr     x19
        mov     x0, #0                  // entry returned: exit status 0
        bl      thread_exit             // never returns
1:      b       1b
