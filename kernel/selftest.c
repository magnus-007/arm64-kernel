/*
 * selftest.c — boot-time checks run by the init thread.
 *
 * They print fixed "... OK" lines for the test runner and panic on failure,
 * so a broken kernel can never print the milestone line by accident.
 */
#include <kernel/arch.h>
#include <kernel/clock.h>
#include <kernel/kprintf.h>
#include <kernel/panic.h>
#include <kernel/selftest.h>
#include <kernel/thread.h>

/* ---- Milestone 2: the timer ticks at CLOCK_HZ ---- */

void selftest_timer(void)
{
        u64 t0 = clock_ticks(), ms0 = arch_uptime_ms();

        thread_sleep_ms(500);
        u64 dt = clock_ticks() - t0, dms = arch_uptime_ms() - ms0;

        /* 500 ms = 50 ticks; sleeping starts mid-tick, so allow one extra. */
        if (dt < 50 || dt > 51 || dms < 490 || dms > 530)
                panic("timer: sleep(500 ms) took %lu ticks, %lu ms",
                      (unsigned long)dt, (unsigned long)dms);
        kprintf("[timer] %d Hz tick OK: sleep(500 ms) took %lu ticks, %lu ms\n",
                CLOCK_HZ, (unsigned long)dt, (unsigned long)dms);
}

/* ---- Milestone 3: threads ---- */

#define SPINNERS        3
#define SPIN_MIN        200000

static volatile u64 spin_count[SPINNERS];

/*
 * Spin without ever yielding until every spinner has made progress. With a
 * cooperative scheduler the first spinner would loop forever and the test
 * would time out; only preemption lets the others run.
 */
static void spinner(void *arg)
{
        unsigned me = (unsigned)(uintptr_t)arg;

        for (;;) {
                spin_count[me]++;
                bool all = true;
                for (unsigned i = 0; i < SPINNERS; i++)
                        if (spin_count[i] == 0)
                                all = false;
                if (all && spin_count[me] >= SPIN_MIN)
                        break;
        }
}

static void test_preemption(void)
{
        struct thread *t[SPINNERS];
        u64 sw0 = sched_switches();

        for (unsigned i = 0; i < SPINNERS; i++) {
                t[i] = thread_create("spinner", spinner, (void *)(uintptr_t)i);
                if (!t[i])
                        panic("cannot create spinner %u", i);
        }
        for (unsigned i = 0; i < SPINNERS; i++)
                thread_join(t[i]);

        kprintf("[sched] preemption OK: %d busy threads finished without "
                "yielding (%lu context switches)\n",
                SPINNERS, (unsigned long)(sched_switches() - sw0));
}

/* Sleepers record the order they wake in, and exit with their delay. */
static volatile int wake_order[3];
static volatile int wake_count;

static void sleeper(void *arg)
{
        int ms = (int)(uintptr_t)arg;

        thread_sleep_ms((u64)ms);
        unsigned long flags = arch_irq_save();
        wake_order[wake_count++] = ms;
        arch_irq_restore(flags);
        thread_exit(ms);
}

static void test_sleep_join(void)
{
        static const int delays[3] = { 60, 20, 40 };    /* created in this order */
        struct thread *t[3];

        for (int i = 0; i < 3; i++)
                t[i] = thread_create("sleeper", sleeper,
                                     (void *)(uintptr_t)delays[i]);
        for (int i = 0; i < 3; i++) {
                int status = thread_join(t[i]);
                if (status != delays[i])
                        panic("join returned %d, expected %d", status, delays[i]);
        }
        if (wake_order[0] != 20 || wake_order[1] != 40 || wake_order[2] != 60)
                panic("sleepers woke in order %d %d %d",
                      wake_order[0], wake_order[1], wake_order[2]);
        kprintf("[sched] sleep/join OK: woke in order 20 40 60 ms, "
                "exit statuses returned by join\n");
}

void selftest_threads(void)
{
        test_preemption();
        test_sleep_join();
}
