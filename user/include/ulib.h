/*
 * ulib.h — the tiny C library for user programs.
 */
#ifndef ULIB_H
#define ULIB_H

#include <stdarg.h>
#include <stddef.h>
#include <stdnoreturn.h>
#include <kernel/syscall_nr.h>

/* System calls */
long write(int fd, const void *buf, size_t len);
void yield(void);
noreturn void exit(int status);
int  getpid(void);

/* Format and write in one system call, so a line is never split. */
int printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#endif /* ULIB_H */
