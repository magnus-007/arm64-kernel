/*
 * clock.h — the system tick.
 */
#ifndef KERNEL_CLOCK_H
#define KERNEL_CLOCK_H

#include <kernel/types.h>

#define CLOCK_HZ        100     /* timer interrupts per second */

u64 clock_ticks(void);          /* ticks since the timer started */

#endif /* KERNEL_CLOCK_H */
