/*
 * context.h — what arch_context_switch() saves on a thread's stack.
 *
 * Only the callee-saved registers need saving: arch_context_switch() is an
 * ordinary function call, so the C calling convention already lets it
 * clobber x0–x18. A suspended thread's whole CPU state is therefore this
 * 96-byte frame at the top of its stack plus the saved stack pointer.
 */
#ifndef ASM_CONTEXT_H
#define ASM_CONTEXT_H

#define SWITCH_FRAME_SIZE       96      /* 12 registers, multiple of 16 */

#ifndef __ASSEMBLER__

#include <kernel/types.h>

struct switch_frame {
        u64 x19, x20;   /* thread_trampoline: x19 = entry, x20 = arg */
        u64 x21, x22, x23, x24, x25, x26, x27, x28;
        u64 x29;        /* frame pointer */
        u64 x30;        /* link register: where arch_context_switch "returns" */
};

/* First code a new thread runs (switch.S). */
void thread_trampoline(void);

#endif /* !__ASSEMBLER__ */
#endif /* ASM_CONTEXT_H */
