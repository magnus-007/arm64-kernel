/*
 * page.h — physical page allocator.
 *
 * Pages are identity mapped for the kernel, so a page's physical address is
 * also a usable kernel pointer.
 */
#ifndef KERNEL_PAGE_H
#define KERNEL_PAGE_H

#include <kernel/types.h>

void page_init(void);

/* Allocate n physically contiguous, zeroed pages; NULL if none. */
void *page_alloc_n(size_t n);
void  page_free_n(void *p, size_t n);

static inline void *page_alloc(void) { return page_alloc_n(1); }
static inline void  page_free(void *p) { page_free_n(p, 1); }

size_t page_free_count(void);

#endif /* KERNEL_PAGE_H */
