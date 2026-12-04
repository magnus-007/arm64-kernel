/*
 * compiler.h — small wrappers around compiler attributes.
 */
#ifndef KERNEL_COMPILER_H
#define KERNEL_COMPILER_H

#include <stdnoreturn.h>   /* C11 freestanding header: provides `noreturn` */

#define __unused        __attribute__((unused))
#define __aligned(n)    __attribute__((aligned(n)))
#define __printf(f, a)  __attribute__((format(printf, f, a)))

#define ARRAY_SIZE(a)   (sizeof(a) / sizeof((a)[0]))

#endif /* KERNEL_COMPILER_H */
