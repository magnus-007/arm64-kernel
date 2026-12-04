/*
 * syscall_nr.h — the system call ABI, shared by the kernel and user programs.
 *
 * Calling convention (like Linux on arm64): number in x8, arguments in
 * x0–x2, `svc #0`, result in x0. A negative result is -errno. Every other
 * register is preserved.
 */
#ifndef KERNEL_SYSCALL_NR_H
#define KERNEL_SYSCALL_NR_H

#define SYS_WRITE       0       /* long write(int fd, const void *buf, size_t len) */
#define SYS_YIELD       1       /* void yield(void) */
#define SYS_EXIT        2       /* noreturn void exit(int status) */
#define SYS_GETPID      3       /* int getpid(void) */

#define EBADF           9       /* bad file descriptor (only 1 and 2 exist) */
#define EFAULT          14      /* buffer not readable by the caller */
#define ENOSYS          38      /* no such system call */

#endif /* KERNEL_SYSCALL_NR_H */
