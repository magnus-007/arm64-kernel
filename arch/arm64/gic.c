/*
 * gic.c — ARM Generic Interrupt Controller v2 driver.
 *
 * Two register blocks (GIC architecture spec v2, IHI 0048B):
 *   Distributor (GICD): global; decides which interrupts are enabled, their
 *                       priority, and which CPU receives each SPI.
 *   CPU interface (GICC): per CPU; the CPU reads IAR to acknowledge an
 *                       interrupt and writes EOIR when done.
 *
 * QEMU's virt GIC has no security extensions unless started with
 * secure=on, so every interrupt stays in group 0 and group 0 is signalled as
 * IRQ (not FIQ). That keeps setup to "enable group 0" in both blocks.
 */
#include <asm/irq.h>
#include <asm/mmio.h>
#include <asm/platform.h>
#include <kernel/kprintf.h>

/* Distributor registers */
#define GICD_CTLR               0x000
#define GICD_TYPER              0x004
#define GICD_ISENABLER(n)       (0x100 + 4 * (n))  /* 1 bit per INTID */
#define GICD_ICENABLER(n)       (0x180 + 4 * (n))
#define GICD_ICPENDR(n)         (0x280 + 4 * (n))
#define GICD_IPRIORITYR(n)      (0x400 + 4 * (n))  /* 8 bits per INTID */
#define GICD_ITARGETSR(n)       (0x800 + 4 * (n))  /* 8 bits per INTID */
#define GICD_ICFGR(n)           (0xc00 + 4 * (n))  /* 2 bits per INTID */

/* CPU interface registers */
#define GICC_CTLR               0x000
#define GICC_PMR                0x004   /* priority mask */
#define GICC_BPR                0x008   /* binary point (preemption groups) */
#define GICC_IAR                0x00c   /* interrupt acknowledge */
#define GICC_EOIR               0x010   /* end of interrupt */

#define CTLR_ENABLE_GRP0        1u
#define INTID_SPURIOUS          1020    /* IAR values >= 1020 are special */
#define DEFAULT_PRIORITY        0xa0    /* lower value = higher priority */
#define MAX_IRQS                1020

static unsigned num_irqs;

static struct {
        irq_handler_t fn;
        void *arg;
} handlers[MAX_IRQS];

static inline void gicd_write(u32 reg, u32 val) { mmio_write32(GICD_BASE + reg, val); }
static inline u32  gicd_read(u32 reg)           { return mmio_read32(GICD_BASE + reg); }
static inline void gicc_write(u32 reg, u32 val) { mmio_write32(GICC_BASE + reg, val); }
static inline u32  gicc_read(u32 reg)           { return mmio_read32(GICC_BASE + reg); }

void gic_init(void)
{
        /* TYPER.ITLinesNumber: the GIC supports 32 * (N + 1) INTIDs. */
        num_irqs = 32 * ((gicd_read(GICD_TYPER) & 0x1f) + 1);
        if (num_irqs > MAX_IRQS)
                num_irqs = MAX_IRQS;

        gicd_write(GICD_CTLR, 0);       /* disable while configuring */

        for (unsigned i = 0; i < num_irqs / 32; i++) {
                gicd_write(GICD_ICENABLER(i), 0xffffffff);  /* all disabled */
                gicd_write(GICD_ICPENDR(i), 0xffffffff);    /* none pending */
        }

        /* Same priority for everything; 4 INTIDs per register. */
        for (unsigned i = 0; i < num_irqs / 4; i++)
                gicd_write(GICD_IPRIORITYR(i), DEFAULT_PRIORITY * 0x01010101u);

        /* SPIs (32+): route to CPU 0 and make them level-triggered. The
         * SGI/PPI target registers are read-only, so start at INTID 32. */
        for (unsigned i = 32 / 4; i < num_irqs / 4; i++)
                gicd_write(GICD_ITARGETSR(i), 0x01010101);
        for (unsigned i = 32 / 16; i < num_irqs / 16; i++)
                gicd_write(GICD_ICFGR(i), 0);

        gicd_write(GICD_CTLR, CTLR_ENABLE_GRP0);

        /* CPU interface: let every priority through, no preemption groups. */
        gicc_write(GICC_PMR, 0xff);
        gicc_write(GICC_BPR, 0);
        gicc_write(GICC_CTLR, CTLR_ENABLE_GRP0);

        kprintf("[gic] GICv2 at 0x%x/0x%x: %u interrupt IDs, enabled\n",
                GICD_BASE, GICC_BASE, num_irqs);
}

void gic_enable_irq(unsigned intid)
{
        gicd_write(GICD_ISENABLER(intid / 32), 1u << (intid % 32));
}

void gic_disable_irq(unsigned intid)
{
        gicd_write(GICD_ICENABLER(intid / 32), 1u << (intid % 32));
}

void irq_register(unsigned intid, irq_handler_t fn, void *arg)
{
        if (intid < MAX_IRQS) {
                handlers[intid].fn = fn;
                handlers[intid].arg = arg;
        }
}

void gic_handle_irq(void)
{
        for (;;) {
                u32 iar = gicc_read(GICC_IAR);  /* acknowledge: pending -> active */
                u32 intid = iar & 0x3ff;

                if (intid >= INTID_SPURIOUS)    /* nothing (more) pending */
                        return;

                if (handlers[intid].fn) {
                        handlers[intid].fn(handlers[intid].arg);
                } else {
                        kprintf("[gic] no handler for INTID %u, disabling it\n",
                                intid);
                        gic_disable_irq(intid);
                }
                gicc_write(GICC_EOIR, iar);     /* active -> inactive */
        }
}

void arch_irq_init(void)
{
        gic_init();
}
