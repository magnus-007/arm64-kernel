/*
 * timer.c — periodic tick from the ARM generic timer.
 *
 * We use the EL1 *virtual* timer (CNTV_*, PPI 11 -> INTID 27). Unlike the
 * physical timer, it is always usable from EL1 even under a hypervisor such
 * as KVM or HVF. When we started at EL2, boot.S set CNTVOFF_EL2 = 0, so
 * virtual time equals physical time.
 *
 * Ticks use absolute deadlines (CVAL) rather than "fire in N cycles" (TVAL):
 * each deadline is the previous one plus one period, so the tick never drifts
 * however late an interrupt is handled. A missed tick fires immediately and
 * the count catches up.
 */
#include <asm/irq.h>
#include <asm/sysreg.h>
#include <kernel/arch.h>
#include <kernel/kprintf.h>

#define CNTV_CTL_ENABLE         (1u << 0)
#define CNTV_CTL_IMASK          (1u << 1)

static u64 freq;        /* counter frequency, Hz */
static u64 period;      /* counter ticks per timer tick */
static u64 deadline;    /* next CNTV_CVAL_EL0 value */
static u64 epoch;       /* counter value when the timer started */

static inline u64 counter(void)
{
        isb();          /* stop the read being speculated early */
        return read_sysreg(cntvct_el0);
}

static void timer_irq(void *arg)
{
        (void)arg;
        deadline += period;
        write_sysreg(cntv_cval_el0, deadline);  /* also clears the condition */
        clock_tick();
}

void arch_timer_init(unsigned hz)
{
        freq = read_sysreg(cntfrq_el0);
        period = freq / hz;
        epoch = counter();
        deadline = epoch + period;

        write_sysreg(cntv_cval_el0, deadline);
        write_sysreg(cntv_ctl_el0, CNTV_CTL_ENABLE);    /* IMASK = 0 */

        irq_register(IRQ_VTIMER, timer_irq, NULL);
        gic_enable_irq(IRQ_VTIMER);

        kprintf("[timer] virtual timer at %u Hz (%lu counter ticks per period)\n",
                hz, (unsigned long)period);
}

u64 arch_uptime_ms(void)
{
        return (counter() - epoch) * 1000 / freq;
}
