/*
 * panic.h — stop the kernel with a message.
 */
#ifndef KERNEL_PANIC_H
#define KERNEL_PANIC_H

#include <kernel/compiler.h>

noreturn void panic(const char *fmt, ...) __printf(1, 2);

#endif /* KERNEL_PANIC_H */
