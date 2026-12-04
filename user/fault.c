/*
 * fault.c — misbehaves on purpose to show that the kernel is protected.
 *
 * First it hands write() a pointer into kernel memory (the kernel refuses
 * with -EFAULT), then it writes to kernel memory directly, which faults
 * and gets the process killed. The other processes are unaffected.
 */
#include <ulib.h>

/* Start of the kernel image. Kept in a volatile variable so the compiler
 * can't reason about (or warn about) the constant address. */
static volatile unsigned long kernel_addr = 0x40080000;

int main(void)
{
        int pid = getpid();

        long r = write(1, (const void *)kernel_addr, 16);
        printf("[user %d] fault: write() from kernel memory returned %ld\n",
               pid, r);

        printf("[user %d] fault: now storing to kernel memory at 0x%lx\n",
               pid, kernel_addr);
        *(volatile int *)kernel_addr = 1;

        printf("[user %d] fault: still alive (this is a bug)\n", pid);
        return 1;
}
