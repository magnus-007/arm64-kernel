/*
 * arch.h — the interface between portable kernel code and the architecture.
 *
 * Everything under kernel/ talks to the hardware only through these
 * functions. Porting to a new architecture means implementing this header
 * (plus a boot stub that ends up calling kernel_main()).
 */
#ifndef KERNEL_ARCH_H
#define KERNEL_ARCH_H

#include <kernel/compiler.h>
#include <kernel/types.h>

/* ---- Console: a polled, byte-oriented serial port ---- */
void arch_console_init(void);
void arch_console_putc(char c);

/* ---- CPU ---- */
void arch_print_boot_info(void);
noreturn void arch_halt(void);          /* mask interrupts, stop forever */

/* ---- Exceptions and interrupts ---- */
void arch_trap_init(void);              /* install exception handlers */
void arch_irq_init(void);               /* set up the interrupt controller */
void arch_irq_enable(void);
void arch_irq_disable(void);
void arch_wait_for_interrupt(void);     /* sleep until an interrupt */

/* Critical sections on our single CPU: mask IRQs, later restore the old
 * state. Nests correctly, unlike a plain disable/enable pair. */
unsigned long arch_irq_save(void);
void arch_irq_restore(unsigned long flags);

/* ---- Threads ---- */
/* Prepare a new thread's kernel stack so that the first switch to it calls
 * entry(arg) with interrupts enabled; returns the initial saved sp. If
 * entry returns, the thread calls thread_exit(0). */
uintptr_t arch_thread_init_stack(uintptr_t stack_top,
                                 void (*entry)(void *), void *arg);
/* Save callee-saved registers on the current stack, store sp in *save_sp,
 * then resume the thread whose saved sp is next_sp. Call with IRQs masked. */
void arch_context_switch(uintptr_t *save_sp, uintptr_t next_sp);

/* ---- Timer ---- */
void arch_timer_init(unsigned hz);      /* call clock_tick() hz times a second */
u64  arch_uptime_ms(void);              /* milliseconds since arch_timer_init */

/* ---- Self-tests and test hooks ---- */
int  arch_selftest(void);               /* 0 = pass */

/* Flags set by the test runner before boot (0 on a normal boot). */
#define TESTF_DATA_ABORT        (1u << 0)       /* take a deliberate fault */
unsigned arch_test_flags(void);
noreturn void arch_test_fault(void);    /* access an invalid address */

/* ---- Implemented by portable code, called from the arch layer ---- */
noreturn void kernel_main(void);        /* boot stub -> C */
void clock_tick(void);                  /* timer interrupt */
void sched_preempt(void);               /* end of every IRQ: maybe switch */

#endif /* KERNEL_ARCH_H */
