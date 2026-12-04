/*
 * platform.h — physical addresses for QEMU's `virt` machine.
 *
 * Every value here was checked against the device tree QEMU generates
 * (`make check-platform` re-verifies them automatically).
 * Safe to include from both C and assembly.
 */
#ifndef ASM_PLATFORM_H
#define ASM_PLATFORM_H

/* DRAM: memory@40000000, 128 MiB with -m 128M */
#define RAM_BASE        0x40000000
#define RAM_SIZE        0x08000000

/* PL011 UART: pl011@9000000, clocked by "apb-pclk" at 24 MHz */
#define UART0_BASE      0x09000000
#define UART0_CLK_HZ    24000000
#define UART0_BAUD      115200

/* GICv2: intc@8000000 — distributor, then CPU interface */
#define GICD_BASE       0x08000000
#define GICC_BASE       0x08010000

#endif /* ASM_PLATFORM_H */
