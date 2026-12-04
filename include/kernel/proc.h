/*
 * proc.h — user processes.
 *
 * A process is a thread with its own address space that runs at EL0. Its
 * pid is its thread id; wait for it with thread_join(), which also frees
 * its memory.
 */
#ifndef KERNEL_PROC_H
#define KERNEL_PROC_H

#include <kernel/thread.h>

#define PROC_KILLED             (-1)    /* exit status of a faulting process */
#define USER_STACK_PAGES        4       /* 16 KiB below ARCH_USER_TOP */

/* Load an ELF executable into a new address space and start it. Returns
 * NULL if the image is invalid or memory/thread slots run out. */
struct thread *proc_spawn(const char *name, const void *elf, size_t size);

/* Map an ELF executable's PT_LOAD segments into as. Returns 0 and the
 * entry point, or -1 if the image is malformed or doesn't fit. */
int elf_load(struct arch_as *as, const void *image, size_t size,
             uintptr_t *entry);

#endif /* KERNEL_PROC_H */
