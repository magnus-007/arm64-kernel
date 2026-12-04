/*
 * string.c — byte-at-a-time memory and string routines.
 *
 * Simple, not fast. The build uses -fno-tree-loop-distribute-patterns so GCC
 * doesn't "optimise" the loop in memset() into a call to memset().
 */
#include <kernel/string.h>

void *memset(void *dst, int c, size_t n)
{
        unsigned char *d = dst;
        while (n--)
                *d++ = (unsigned char)c;
        return dst;
}

void *memcpy(void *restrict dst, const void *restrict src, size_t n)
{
        unsigned char *d = dst;
        const unsigned char *s = src;
        while (n--)
                *d++ = *s++;
        return dst;
}

void *memmove(void *dst, const void *src, size_t n)
{
        unsigned char *d = dst;
        const unsigned char *s = src;

        if (d < s) {
                while (n--)
                        *d++ = *s++;
        } else if (d > s) {             /* overlap: copy backwards */
                d += n;
                s += n;
                while (n--)
                        *--d = *--s;
        }
        return dst;
}

int memcmp(const void *a, const void *b, size_t n)
{
        const unsigned char *x = a, *y = b;
        for (; n; n--, x++, y++)
                if (*x != *y)
                        return *x - *y;
        return 0;
}

size_t strlen(const char *s)
{
        size_t n = 0;
        while (s[n])
                n++;
        return n;
}

int strcmp(const char *a, const char *b)
{
        while (*a && *a == *b) {
                a++;
                b++;
        }
        return (unsigned char)*a - (unsigned char)*b;
}
