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

/* ---- Memory ---- */
#define PAGE_SIZE       4096

void arch_mmu_init(void);               /* kernel page tables, MMU + caches on */
/* The physical range the page allocator may hand out (page aligned). */
void arch_free_memory(uintptr_t *start, uintptr_t *end);

/* User address spaces. Every space also contains the kernel's mappings
 * (EL1-only), so kernel code keeps running across arch_as_switch(). User
 * mappings must lie in [ARCH_USER_BASE, ARCH_USER_TOP). */
#define ARCH_USER_BASE  0x80000000ul
#define ARCH_USER_TOP   0xc0000000ul

#define VM_READ         (1u << 0)
#define VM_WRITE        (1u << 1)
#define VM_EXEC         (1u << 2)
#define VM_USER         (1u << 3)

struct arch_as;                         /* opaque */
struct arch_as *arch_as_create(void);   /* NULL if out of memory */
/* Map one page; the space takes ownership of the physical page and frees
 * it in arch_as_destroy(). Returns 0, or -1 (bad range, already mapped,
 * out of memory). */
int  arch_as_map(struct arch_as *as, uintptr_t va, uintptr_t pa, unsigned flags);
/* Translate a user VA if it is mapped with at least the access in need. */
bool arch_as_translate(struct arch_as *as, uintptr_t va, unsigned need,
                       uintptr_t *pa);
void arch_as_switch(struct arch_as *as); /* NULL: kernel mappings only */
void arch_as_destroy(struct arch_as *as); /* must not be the active space */

/* Make code just written through the data side (at kernel address p)
 * visible to instruction fetch. */
void arch_sync_code(const void *p, size_t len);

/* ---- User mode ---- */
/* Leave the kernel for good: run user code at entry with stack user_sp in
 * the current address space. Later exceptions from EL0 enter the kernel on
 * the stack ending at kstack_top. */
noreturn void arch_enter_user(uintptr_t entry, uintptr_t user_sp,
                              uintptr_t kstack_top);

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
long syscall_dispatch(u64 nr, u64 a0, u64 a1, u64 a2);  /* svc from EL0 */
/* A user program faulted: report why and end the process. */
noreturn void proc_kill(const char *why, uintptr_t addr, uintptr_t pc);

#endif /* KERNEL_ARCH_H */
