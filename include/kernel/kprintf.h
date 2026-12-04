/*
 * kprintf.h — formatted output for the kernel.
 *
 * Supported conversions: %d %i %u %x %X %p %c %s %%
 * Flags: '-' (left-justify), '0' (zero-pad); a decimal field width;
 * length modifiers: l, ll, z.
 */
#ifndef KERNEL_KPRINTF_H
#define KERNEL_KPRINTF_H

#include <stdarg.h>
#include <kernel/compiler.h>
#include <kernel/types.h>

/* Write formatted text to the console. Returns characters written. */
int kprintf(const char *fmt, ...) __printf(1, 2);
int kvprintf(const char *fmt, va_list ap);

/* Format into buf (always NUL-terminated when size > 0). Returns the
 * length the full output would have had, like C's snprintf. */
int ksnprintf(char *buf, size_t size, const char *fmt, ...) __printf(3, 4);
int kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap);

/* Write len raw bytes to the console ("\n" becomes CR LF), atomically. */
void console_write(const char *s, size_t len);

#endif /* KERNEL_KPRINTF_H */
