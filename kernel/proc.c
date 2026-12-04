/*
 * proc.c — creating, running and killing user processes.
 */
#include <kernel/arch.h>
#include <kernel/kprintf.h>
#include <kernel/page.h>
#include <kernel/proc.h>

/* First code of a process's thread, still in the kernel. The scheduler has
 * already switched to its address space; drop to EL0 and never come back
 * here (system calls and faults enter the kernel through the vectors). */
static void proc_entry(void *arg)
{
        struct thread *t = thread_current();

        (void)arg;
        arch_enter_user(t->user_entry, ARCH_USER_TOP,
                        (uintptr_t)t->kstack + KSTACK_SIZE);
}

struct thread *proc_spawn(const char *name, const void *elf, size_t size)
{
        struct arch_as *as = arch_as_create();
        uintptr_t entry;

        if (!as)
                return NULL;
        if (elf_load(as, elf, size, &entry) != 0)
                goto fail;

        for (unsigned i = 1; i <= USER_STACK_PAGES; i++) {
                void *page = page_alloc();
                if (!page)
                        goto fail;
                if (arch_as_map(as, ARCH_USER_TOP - i * PAGE_SIZE,
                                (uintptr_t)page,
                                VM_READ | VM_WRITE | VM_USER) != 0) {
                        page_free(page);
                        goto fail;
                }
        }

        struct thread *t = thread_alloc(name, proc_entry, NULL);
        if (!t)
                goto fail;
        t->as = as;
        t->user_entry = entry;
        thread_start(t);                /* only now may it be scheduled */
        return t;

fail:
        arch_as_destroy(as);            /* frees whatever got mapped */
        return NULL;
}

noreturn void proc_kill(const char *why, uintptr_t addr, uintptr_t pc)
{
        struct thread *t = thread_current();

        kprintf("[proc] pid %d (%s) killed: %s at %p, pc %p\n",
                t->tid, t->name, why, (void *)addr, (void *)pc);
        thread_exit(PROC_KILLED);
}
