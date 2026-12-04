/*
 * syscall.c — the system calls (numbers in kernel/syscall_nr.h).
 *
 * Called from the EL0 synchronous exception path with IRQs masked, so a
 * system call runs to completion without being preempted. That's fine
 * because none of them takes long.
 */
#include <kernel/arch.h>
#include <kernel/kprintf.h>
#include <kernel/syscall_nr.h>
#include <kernel/thread.h>

#define WRITE_MAX       4096    /* longer writes are cut short */

/*
 * The kernel never dereferences user pointers. Each page of the buffer is
 * translated through the caller's page tables, which also checks that the
 * page is user-readable, and then read through the kernel's identity map.
 * A pointer into kernel memory fails translation exactly like an unmapped
 * one.
 */
static long sys_write(int fd, uintptr_t buf, size_t len)
{
        struct arch_as *as = thread_current()->as;
        uintptr_t pa;

        if (fd != 1 && fd != 2)
                return -EBADF;
        if (len > WRITE_MAX)
                len = WRITE_MAX;
        if (buf + len < buf)
                return -EFAULT;         /* wraps around */

        /* Check the whole buffer first, so a bad one prints nothing. */
        for (uintptr_t p = buf; p < buf + len; p = (p | (PAGE_SIZE - 1)) + 1)
                if (!arch_as_translate(as, p, VM_READ, &pa))
                        return -EFAULT;

        for (uintptr_t p = buf; p < buf + len; ) {
                uintptr_t page_end = (p | (PAGE_SIZE - 1)) + 1;
                size_t n = (page_end < buf + len ? page_end : buf + len) - p;

                arch_as_translate(as, p, VM_READ, &pa);
                console_write((const char *)pa, n);
                p += n;
        }
        return (long)len;
}

long syscall_dispatch(u64 nr, u64 a0, u64 a1, u64 a2)
{
        switch (nr) {
        case SYS_WRITE:
                return sys_write((int)a0, (uintptr_t)a1, (size_t)a2);
        case SYS_YIELD:
                thread_yield();
                return 0;
        case SYS_EXIT:
                thread_exit((int)a0);
        case SYS_GETPID:
                return thread_current()->tid;
        default:
                return -ENOSYS;
        }
}
