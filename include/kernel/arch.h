/*
 * arch.h — the interface between portable kernel code and the architecture.
 *
 * Everything under kernel/ talks to the hardware only through these
 * functions. Porting to a new architecture means implementing this header
 * (plus a boot stub that ends up calling kernel_main()).
 */
#ifndef KERNEL_ARCH_H
#define KERNEL_ARCH_H

#include <kernel/compiler.h>

/* Console: a polled, byte-oriented serial port. */
void arch_console_init(void);
void arch_console_putc(char c);

/* Print a short description of the CPU and boot state. */
void arch_print_boot_info(void);

/* Mask interrupts and stop this CPU forever. */
noreturn void arch_halt(void);

/* Entry point from the boot stub, implemented in kernel/main.c. */
noreturn void kernel_main(void);

#endif /* KERNEL_ARCH_H */
