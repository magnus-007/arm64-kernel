/*
 * ulib.c — system call wrappers and printf for user programs.
 *
 * printf reuses the kernel's formatting engine (kernel/format.c is linked
 * into every program), so user and kernel output support the same
 * conversions.
 */
#include <kernel/format.h>
#include <ulib.h>

/* svc #0 with the number in x8 and up to three arguments (syscall_nr.h). */
static long syscall3(long nr, long a0, long a1, long a2)
{
        register long x8 __asm__("x8") = nr;
        register long x0 __asm__("x0") = a0;
        register long x1 __asm__("x1") = a1;
        register long x2 __asm__("x2") = a2;

        __asm__ __volatile__("svc #0"
                             : "+r"(x0)
                             : "r"(x8), "r"(x1), "r"(x2)
                             : "memory");
        return x0;
}

long write(int fd, const void *buf, size_t len)
{
        return syscall3(SYS_WRITE, fd, (long)buf, (long)len);
}

void yield(void)
{
        syscall3(SYS_YIELD, 0, 0, 0);
}

noreturn void exit(int status)
{
        syscall3(SYS_EXIT, status, 0, 0);
        for (;;)
                ;                       /* not reached */
}

int getpid(void)
{
        return (int)syscall3(SYS_GETPID, 0, 0, 0);
}

int printf(const char *fmt, ...)
{
        char buf[256];
        va_list ap;

        va_start(ap, fmt);
        int n = kvsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);

        size_t len = (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1;
        write(1, buf, len);
        return n;
}
