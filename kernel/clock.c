/*
 * clock.c — counts timer interrupts.
 *
 * clock_tick() runs in interrupt context. A 64-bit aligned load/store is
 * single-copy atomic on AArch64, so readers never see a torn value;
 * `volatile` makes sure each read really goes to memory.
 */
#include <kernel/arch.h>
#include <kernel/clock.h>

static volatile u64 ticks;

void clock_tick(void)
{
        ticks++;        /* only the interrupt handler writes, so no race */
}

u64 clock_ticks(void)
{
        return ticks;
}
