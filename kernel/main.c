/*
 * main.c — portable kernel entry point.
 *
 * The architecture's boot stub has already set up a stack and zeroed .bss.
 * kernel_main() brings up the hardware, then becomes the idle thread; the
 * first real thread, init, runs the boot-time checks and demos.
 */
#include <kernel/arch.h>
#include <kernel/clock.h>
#include <kernel/kprintf.h>
#include <kernel/page.h>
#include <kernel/panic.h>
#include <kernel/proc.h>
#include <kernel/selftest.h>
#include <kernel/thread.h>

static const char banner[] =
        "\n"
        "========================================\n"
        "  arm64-kernel v1.0 (AArch64, QEMU virt)\n"
        "========================================\n";

/*
 * Exercise kprintf/ksnprintf once at boot. The test runner compares this
 * line character for character, so formatting regressions are caught.
 */
static void kprintf_selftest(void)
{
        char buf[16];
        int n = ksnprintf(buf, sizeof(buf), "%s-%d", "truncate-me", 12345);

        kprintf("[test] kprintf: %d %u 0x%x %X [%5d] [%-5d] [%05d] %c %s %%\n",
                -42, 42u, 0xdeadbeefu, 0xcafeu, 7, 7, -7, 'k', "ok");
        kprintf("[test] kprintf: %ld %lx %p\n",
                (long)-9000000000L, 0xfedcba9876543210UL, (void *)0x40080000UL);
        kprintf("[test] ksnprintf: \"%s\" len=%d\n", buf, n);
}

/* User programs embedded by user/programs.S. */
#define USER_PROGRAM(name) \
        extern const char user_##name##_elf[], user_##name##_elf_end[]
USER_PROGRAM(counter);
USER_PROGRAM(primes);
USER_PROGRAM(fault);

static const struct {
        const char *name;
        const char *start, *end;
} programs[] = {
        { "counter", user_counter_elf, user_counter_elf_end },
        { "counter", user_counter_elf, user_counter_elf_end },
        { "primes",  user_primes_elf,  user_primes_elf_end },
        { "fault",   user_fault_elf,   user_fault_elf_end },
};

/* Start every program at once, then wait for each to finish. */
static void run_user_programs(void)
{
        struct thread *t[ARRAY_SIZE(programs)];
        size_t free_before = page_free_count();

        for (size_t i = 0; i < ARRAY_SIZE(programs); i++) {
                t[i] = proc_spawn(programs[i].name, programs[i].start,
                                  (size_t)(programs[i].end - programs[i].start));
                if (!t[i])
                        panic("cannot start %s", programs[i].name);
                kprintf("[proc] started pid %d (%s)\n", t[i]->tid, t[i]->name);
        }
        for (size_t i = 0; i < ARRAY_SIZE(programs); i++) {
                int pid = t[i]->tid;
                int status = thread_join(t[i]);
                /* Read after the join: the slot isn't reused until the next
                 * thread_alloc(), and only this thread allocates. */
                kprintf("[proc] pid %d (%s) exited with status %d, "
                        "preempted %lu times\n", pid, programs[i].name, status,
                        (unsigned long)t[i]->preemptions);
        }
        if (page_free_count() != free_before)
                panic("user programs leaked %ld pages",
                      (long)(free_before - page_free_count()));
        kprintf("[proc] all processes reaped, no pages leaked\n");
}

/* The first thread: run each milestone's checks in order. */
static void init_main(void *arg)
{
        (void)arg;
        selftest_timer();
        kprintf("[boot] milestone 2 OK\n");
        selftest_threads();
        kprintf("[boot] milestone 3 OK\n");
        selftest_memory();
        kprintf("[boot] milestone 4 OK\n");
        run_user_programs();
        kprintf("[boot] milestone 5 OK\n");
        kprintf("[boot] all milestones passed; idling\n");
}

noreturn void kernel_main(void)
{
        arch_console_init();
        kprintf("%s", banner);
        arch_print_boot_info();
        kprintf_selftest();

        arch_trap_init();
        if (arch_selftest() != 0)
                panic("exception self-test failed");

        arch_mmu_init();
        page_init();

        arch_irq_init();
        arch_timer_init(CLOCK_HZ);

        if (arch_test_flags() & TESTF_DATA_ABORT) {
                kprintf("[test] reading an invalid address on purpose\n");
                arch_test_fault();
        }

        sched_init();                   /* from here on we are the idle thread */
        if (!thread_create("init", init_main, NULL))
                panic("cannot create init thread");
        arch_irq_enable();

        /* Idle: hand the CPU to anyone runnable, otherwise sleep until the
         * next interrupt (whose handler may switch to a woken thread). */
        for (;;) {
                thread_yield();
                arch_wait_for_interrupt();
        }
}
