/*
 * thread.c — kernel threads and a preemptive round-robin scheduler.
 *
 * Threads live in a fixed table; kernel stacks come from the page allocator. Slot 0 is the idle thread: the boot
 * context that called sched_init(), running on the boot stack. It runs
 * only when nothing else is runnable.
 *
 * Preemption: every timer tick sets need_resched, and the IRQ exit path
 * calls sched_preempt(), so a thread that never yields still loses the CPU
 * after one tick (10 ms). Threads can also give it up voluntarily
 * (thread_yield, thread_sleep_ms, thread_join, thread_exit).
 *
 * All scheduler state is touched with IRQs masked. On one CPU that is a
 * complete lock: neither the timer nor another thread can get in.
 */
#include <kernel/arch.h>
#include <kernel/clock.h>
#include <kernel/page.h>
#include <kernel/panic.h>
#include <kernel/string.h>
#include <kernel/thread.h>

#define STACK_CANARY    0x57ac4ca4a2157ac4ull   /* bottom word of each stack */

static struct thread threads[MAX_THREADS];
static struct thread *current;
static int next_tid;
static volatile bool need_resched;
static u64 switches;

void sched_init(void)
{
        struct thread *idle = &threads[0];

        idle->state = T_RUNNING;
        idle->tid = next_tid++;
        memcpy(idle->name, "idle", 5);
        current = idle;                 /* idle->kstack stays NULL: boot stack */
}

struct thread *thread_current(void)
{
        return current;
}

u64 sched_switches(void)
{
        return switches;
}

/* Round robin: the first runnable thread after the current one in table
 * order. The current thread may continue if nobody else is ready; the idle
 * thread (slot 0) is chosen only as a last resort. */
static struct thread *pick_next(void)
{
        unsigned start = (unsigned)(current - threads);

        for (unsigned i = 1; i <= MAX_THREADS; i++) {
                struct thread *t = &threads[(start + i) % MAX_THREADS];

                if (t == &threads[0])
                        continue;
                if (t->state == T_RUNNABLE ||
                    (t == current && t->state == T_RUNNING))
                        return t;
        }
        return &threads[0];
}

static void check_stack(const struct thread *t)
{
        if (t->kstack && *(const u64 *)t->kstack != STACK_CANARY)
                panic("kernel stack overflow in thread %d (%s)", t->tid, t->name);
}

/* Switch to the next thread. IRQs must be masked. Returns when the current
 * thread is next chosen to run (never, for a zombie). */
static void schedule(void)
{
        struct thread *prev = current;
        struct thread *next = pick_next();

        need_resched = false;
        check_stack(prev);
        if (next == prev)
                return;

        if (prev->state == T_RUNNING)
                prev->state = T_RUNNABLE;
        next->state = T_RUNNING;
        current = next;
        switches++;
        arch_as_switch(next->as);       /* kernel half is the same everywhere */
        arch_context_switch(&prev->sp, next->sp);
}

void sched_tick(u64 now)
{
        for (unsigned i = 1; i < MAX_THREADS; i++) {
                struct thread *t = &threads[i];

                if (t->state == T_SLEEPING && now >= t->wake_tick)
                        t->state = T_RUNNABLE;
        }
        need_resched = true;            /* time slice: one tick */
}

void sched_preempt(void)
{
        if (need_resched) {
                struct thread *me = current;
                u64 before = switches;

                schedule();             /* returns when we run again */
                if (switches != before)
                        me->preemptions++;
        }
}

struct thread *thread_alloc(const char *name, void (*fn)(void *), void *arg)
{
        unsigned long flags = arch_irq_save();
        struct thread *t = NULL;

        for (unsigned i = 1; i < MAX_THREADS; i++) {
                if (threads[i].state == T_UNUSED) {
                        t = &threads[i];
                        break;
                }
        }
        u8 *stack = t ? page_alloc_n(KSTACK_SIZE / PAGE_SIZE) : NULL;

        if (!stack) {
                t = NULL;
        } else {
                memset(t, 0, sizeof(*t));
                t->state = T_NEW;
                t->tid = next_tid++;
                for (int i = 0; i < (int)sizeof(t->name) - 1 && name[i]; i++)
                        t->name[i] = name[i];
                t->kstack = stack;
                *(u64 *)t->kstack = STACK_CANARY;
                t->sp = arch_thread_init_stack(
                        (uintptr_t)(t->kstack + KSTACK_SIZE), fn, arg);
        }
        arch_irq_restore(flags);
        return t;
}

void thread_start(struct thread *t)
{
        unsigned long flags = arch_irq_save();

        if (t->state == T_NEW)
                t->state = T_RUNNABLE;
        arch_irq_restore(flags);
}

struct thread *thread_create(const char *name, void (*fn)(void *), void *arg)
{
        struct thread *t = thread_alloc(name, fn, arg);

        if (t)
                thread_start(t);
        return t;
}

void thread_yield(void)
{
        unsigned long flags = arch_irq_save();

        schedule();
        arch_irq_restore(flags);
}

void thread_sleep_ms(u64 ms)
{
        unsigned long flags = arch_irq_save();
        u64 n = (ms * CLOCK_HZ + 999) / 1000;   /* round up to whole ticks */

        current->wake_tick = clock_ticks() + (n ? n : 1);
        current->state = T_SLEEPING;
        schedule();
        arch_irq_restore(flags);
}

noreturn void thread_exit(int status)
{
        arch_irq_save();                /* never restored: we don't come back */

        if (current == &threads[0])
                panic("idle thread exited");
        current->exit_status = status;
        current->state = T_ZOMBIE;
        if (current->joiner)
                current->joiner->state = T_RUNNABLE;
        schedule();
        panic("zombie thread %d was scheduled", current->tid);
}

int thread_join(struct thread *t)
{
        unsigned long flags = arch_irq_save();

        if (t == current || t->joiner)
                panic("bad thread_join of thread %d", t->tid);
        while (t->state != T_ZOMBIE) {
                t->joiner = current;
                current->state = T_BLOCKED;
                schedule();             /* thread_exit() wakes us */
        }
        int status = t->exit_status;
        page_free_n(t->kstack, KSTACK_SIZE / PAGE_SIZE);  /* safe: never runs again */
        if (t->as)
                arch_as_destroy(t->as); /* not active: we switched away from it */
        t->state = T_UNUSED;
        arch_irq_restore(flags);
        return status;
}
