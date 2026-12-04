/*
 * panic.c — report a fatal error and stop.
 */
#include <kernel/arch.h>
#include <kernel/kprintf.h>
#include <kernel/panic.h>

noreturn void panic(const char *fmt, ...)
{
        va_list ap;

        arch_irq_disable();
        kprintf("\nPANIC: ");
        va_start(ap, fmt);
        kvprintf(fmt, ap);
        va_end(ap);
        kprintf("\n");
        arch_halt();
}
