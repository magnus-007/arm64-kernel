/*
 * printf.c — console output for the kernel.
 *
 * The formatting itself lives in format.c. Here we only route characters to
 * the UART, with interrupts masked for the whole call: on a single CPU that
 * makes each kprintf() atomic, so lines from different threads never mix.
 */
#include <kernel/arch.h>
#include <kernel/format.h>
#include <kernel/kprintf.h>

/* ---- Console output ---- */

static void emit_console(char c, void *ctx)
{
        (void)ctx;
        if (c == '\n')
                arch_console_putc('\r');        /* terminals want CR LF */
        arch_console_putc(c);
}

int kvprintf(const char *fmt, va_list ap)
{
        unsigned long flags = arch_irq_save();
        int n = kformat(emit_console, NULL, fmt, ap);

        arch_irq_restore(flags);
        return n;
}

int kprintf(const char *fmt, ...)
{
        va_list ap;
        va_start(ap, fmt);
        int n = kvprintf(fmt, ap);
        va_end(ap);
        return n;
}

/* Write raw bytes (e.g. from the write() syscall), with the same CR LF
 * handling and atomicity as kprintf. */
void console_write(const char *s, size_t len)
{
        unsigned long flags = arch_irq_save();

        for (size_t i = 0; i < len; i++)
                emit_console(s[i], NULL);
        arch_irq_restore(flags);
}
