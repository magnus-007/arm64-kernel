/*
 * format.h — the printf engine shared by kprintf, ksnprintf and user code.
 */
#ifndef KERNEL_FORMAT_H
#define KERNEL_FORMAT_H

#include <stdarg.h>
#include <kernel/types.h>

/* Called once per output character. */
typedef void (*emit_fn)(char c, void *ctx);

/* Format fmt/ap, passing each character to emit. Returns the count. */
int kformat(emit_fn emit, void *ctx, const char *fmt, va_list ap);

/* See kprintf.h; declared here too so user code needn't include it. */
int kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
int ksnprintf(char *buf, size_t size, const char *fmt, ...)
        __attribute__((format(printf, 3, 4)));

#endif /* KERNEL_FORMAT_H */
