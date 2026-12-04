/*
 * main.c — portable kernel entry point.
 *
 * The architecture's boot stub has already set up a stack and zeroed .bss.
 */
#include <kernel/arch.h>
#include <kernel/kprintf.h>

static const char banner[] =
        "\n"
        "========================================\n"
        "  arm64-kernel v0.1 (AArch64, QEMU virt)\n"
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

noreturn void kernel_main(void)
{
        arch_console_init();
        kprintf("%s", banner);
        arch_print_boot_info();
        kprintf_selftest();
        kprintf("[boot] milestone 1 OK\n");
        arch_halt();
}
