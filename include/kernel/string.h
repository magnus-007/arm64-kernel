/*
 * string.h — the few memory/string routines the kernel needs.
 *
 * GCC may emit calls to memcpy/memset/memmove/memcmp even in freestanding
 * code (e.g. for struct copies), so these must always exist.
 */
#ifndef KERNEL_STRING_H
#define KERNEL_STRING_H

#include <kernel/types.h>

void  *memset(void *dst, int c, size_t n);
void  *memcpy(void *restrict dst, const void *restrict src, size_t n);
void  *memmove(void *dst, const void *src, size_t n);
int    memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int    strcmp(const char *a, const char *b);

#endif /* KERNEL_STRING_H */
