/*
 * selftest.h — boot-time checks run by the init thread.
 *
 * Each prints one or more "... OK" lines that the test runner looks for,
 * and panics on failure.
 */
#ifndef KERNEL_SELFTEST_H
#define KERNEL_SELFTEST_H

void selftest_timer(void);      /* milestone 2: tick rate */
void selftest_threads(void);    /* milestone 3: preemption, sleep, join */
void selftest_memory(void);     /* milestone 4: pages, address spaces */

#endif /* KERNEL_SELFTEST_H */
