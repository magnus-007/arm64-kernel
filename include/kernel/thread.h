/*
 * thread.h — kernel threads and the round-robin scheduler.
 *
 * Single CPU. Scheduler state is only changed with IRQs masked, which on
 * one CPU is all the locking it needs.
 */
#ifndef KERNEL_THREAD_H
#define KERNEL_THREAD_H

#include <kernel/compiler.h>
#include <kernel/types.h>

struct arch_as;

#define MAX_THREADS     16
#define KSTACK_SIZE     (16 * 1024)     /* 4 pages */

enum thread_state {
        T_UNUSED,       /* free slot */
        T_NEW,          /* allocated, not yet started */
        T_RUNNABLE,     /* waiting for the CPU */
        T_RUNNING,      /* on the CPU (exactly one thread) */
        T_SLEEPING,     /* waiting for clock_ticks() >= wake_tick */
        T_BLOCKED,      /* waiting in thread_join() */
        T_ZOMBIE,       /* exited; waiting to be joined */
};

struct thread {
        uintptr_t sp;           /* saved kernel sp while not running */
        enum thread_state state;
        int tid;
        char name[16];
        u8 *kstack;             /* stack base (lowest address) */
        u64 wake_tick;          /* T_SLEEPING: when to wake */
        struct thread *joiner;  /* thread blocked in thread_join() on us */
        int exit_status;
        u64 preemptions;        /* times the timer took the CPU away */

        /* User processes only (NULL / 0 for kernel threads): */
        struct arch_as *as;     /* address space, freed by thread_join() */
        uintptr_t user_entry;   /* where the program starts */
};

void sched_init(void);                  /* the caller becomes the idle thread */
struct thread *thread_current(void);

/* Create a thread that runs fn(arg). thread_alloc() leaves it in T_NEW so
 * the caller can finish setting it up; thread_start() makes it runnable.
 * Both return NULL / do nothing when out of thread slots. */
struct thread *thread_alloc(const char *name, void (*fn)(void *), void *arg);
void thread_start(struct thread *t);
struct thread *thread_create(const char *name, void (*fn)(void *), void *arg);

void thread_yield(void);
void thread_sleep_ms(u64 ms);
noreturn void thread_exit(int status);

/* Wait for t to exit, free its slot, and return its exit status. Every
 * thread must be joined exactly once (there are no detached threads). */
int thread_join(struct thread *t);

u64 sched_switches(void);               /* context switches so far */
void sched_tick(u64 now);               /* from clock_tick(), IRQ context */

#endif /* KERNEL_THREAD_H */
