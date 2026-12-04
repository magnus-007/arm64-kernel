/*
 * thread.c — arm64 side of kernel threads: the initial stack of a new thread.
 */
#include <asm/context.h>
#include <kernel/arch.h>

_Static_assert(sizeof(struct switch_frame) == SWITCH_FRAME_SIZE, "frame size");

uintptr_t arch_thread_init_stack(uintptr_t stack_top,
                                 void (*entry)(void *), void *arg)
{
        /* A switch frame that arch_context_switch() will "restore": it
         * returns into thread_trampoline with entry/arg in x19/x20. */
        uintptr_t sp = (stack_top & ~(uintptr_t)15) - SWITCH_FRAME_SIZE;
        struct switch_frame *f = (struct switch_frame *)sp;

        *f = (struct switch_frame){
                .x19 = (u64)(uintptr_t)entry,
                .x20 = (u64)(uintptr_t)arg,
                .x29 = 0,               /* end of the frame-pointer chain */
                .x30 = (u64)(uintptr_t)thread_trampoline,
        };
        return sp;
}
