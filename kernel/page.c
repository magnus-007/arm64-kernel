/*
 * page.c — physical page allocator: one bit per 4 KiB page.
 *
 * A bitmap rather than a free list because the kernel needs contiguous
 * runs (16 KiB thread stacks) as well as single pages, and a bitmap makes
 * both, plus double-free detection, trivial. 128 MiB of RAM is 32768 pages,
 * so the bitmap is 4 KiB and a full scan is cheap.
 */
#include <kernel/arch.h>
#include <kernel/kprintf.h>
#include <kernel/page.h>
#include <kernel/panic.h>
#include <kernel/string.h>

#define MAX_PAGES       32768           /* 128 MiB */

static u64 bitmap[MAX_PAGES / 64];      /* bit set = page in use */
static uintptr_t base;                  /* address of page 0 */
static size_t npages, nfree;

static bool used(size_t i)  { return bitmap[i / 64] & (1ull << (i % 64)); }
static void set(size_t i)   { bitmap[i / 64] |= 1ull << (i % 64); }
static void clear(size_t i) { bitmap[i / 64] &= ~(1ull << (i % 64)); }

void page_init(void)
{
        uintptr_t start, end;

        arch_free_memory(&start, &end);
        base = start;
        npages = (end - start) / PAGE_SIZE;
        if (npages > MAX_PAGES)
                npages = MAX_PAGES;
        nfree = npages;
        kprintf("[mem] page allocator: %lu free pages (%lu KiB) at %p-%p\n",
                (unsigned long)npages, (unsigned long)(npages * PAGE_SIZE / 1024),
                (void *)start, (void *)(start + npages * PAGE_SIZE));
}

void *page_alloc_n(size_t n)
{
        unsigned long flags = arch_irq_save();
        void *p = NULL;

        /* First fit: find n clear bits in a row. */
        for (size_t i = 0; n && i + n <= npages; i++) {
                size_t run = 0;
                while (run < n && !used(i + run))
                        run++;
                if (run == n) {
                        for (size_t j = 0; j < n; j++)
                                set(i + j);
                        nfree -= n;
                        p = (void *)(base + i * PAGE_SIZE);
                        break;
                }
                i += run;               /* skip past the used page we hit */
        }
        arch_irq_restore(flags);

        if (p)
                memset(p, 0, n * PAGE_SIZE);    /* never leak old contents */
        return p;
}

void page_free_n(void *p, size_t n)
{
        uintptr_t addr = (uintptr_t)p;
        size_t first = (addr - base) / PAGE_SIZE;

        if (addr < base || addr % PAGE_SIZE || first + n > npages)
                panic("page_free: bad address %p", p);

        unsigned long flags = arch_irq_save();
        for (size_t i = first; i < first + n; i++) {
                if (!used(i))
                        panic("page_free: double free of %p",
                              (void *)(base + i * PAGE_SIZE));
                clear(i);
        }
        nfree += n;
        arch_irq_restore(flags);
}

size_t page_free_count(void)
{
        return nfree;
}
