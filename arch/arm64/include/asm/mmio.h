/*
 * mmio.h — memory-mapped I/O accessors.
 *
 * `volatile` stops the compiler from caching, merging or removing device
 * accesses. The CPU side is handled by the memory type: with the MMU off
 * (and later, with device mappings) accesses to a device stay in order.
 */
#ifndef ASM_MMIO_H
#define ASM_MMIO_H

#include <kernel/types.h>

static inline u32 mmio_read32(uintptr_t addr)
{
        return *(volatile u32 *)addr;
}

static inline void mmio_write32(uintptr_t addr, u32 val)
{
        *(volatile u32 *)addr = val;
}

#endif /* ASM_MMIO_H */
