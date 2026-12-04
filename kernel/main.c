/*
 * main.c — portable kernel entry point.
 *
 * The architecture's boot stub has already set up a stack and zeroed .bss.
 */
#include <kernel/arch.h>
#include <kernel/clock.h>
#include <kernel/kprintf.h>
#include <kernel/panic.h>

static const char banner[] =
        "\n"
        "========================================\n"
        "  arm64-kernel v0.2 (AArch64, QEMU virt)\n"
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

/*
 * Idle loop: sleep until an interrupt, and report uptime once a second.
 * Printing happens here rather than in the interrupt handler, so handlers
 * stay short and never compete with this code for the UART.
 */
static noreturn void idle_loop(void)
{
        u64 next_report = CLOCK_HZ;

        for (;;) {
                arch_wait_for_interrupt();
                u64 now = clock_ticks();
                if (now < next_report)
                        continue;

                kprintf("[timer] %lu ticks, uptime %lu ms\n",
                        (unsigned long)now, (unsigned long)arch_uptime_ms());
                if (next_report == 2 * CLOCK_HZ)
                        kprintf("[boot] milestone 2 OK\n");
                next_report += CLOCK_HZ;
        }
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

        arch_irq_init();
        arch_timer_init(CLOCK_HZ);

        if (arch_test_flags() & TESTF_DATA_ABORT) {
                kprintf("[test] reading an invalid address on purpose\n");
                arch_test_fault();
        }

        arch_irq_enable();
        idle_loop();
}
