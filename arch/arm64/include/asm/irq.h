/*
 * irq.h — arm64-internal interrupt plumbing (GICv2 driver).
 *
 * GIC interrupt IDs (INTIDs):
 *   0–15   SGIs  software-generated (inter-processor)
 *   16–31  PPIs  private per CPU (e.g. the timers): INTID = 16 + PPI number
 *   32+    SPIs  shared peripherals:                INTID = 32 + SPI number
 */
#ifndef ASM_IRQ_H
#define ASM_IRQ_H

#include <kernel/types.h>

#define IRQ_VTIMER      27      /* virtual timer: PPI 11 in the device tree */
#define IRQ_UART0       33      /* PL011: SPI 1 */

typedef void (*irq_handler_t)(void *arg);

void gic_init(void);
void gic_enable_irq(unsigned intid);
void gic_disable_irq(unsigned intid);

/* Install a handler for an INTID (does not enable it). */
void irq_register(unsigned intid, irq_handler_t fn, void *arg);

/* Acknowledge and run handlers for all pending interrupts. */
void gic_handle_irq(void);

#endif /* ASM_IRQ_H */
