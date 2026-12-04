/*
 * traps.c — exception dispatch and the "what went wrong" dump.
 *
 * Every exception lands in arm64_trap() with a pointer to the saved CPU
 * state. Interrupts go to the GIC driver; synchronous exceptions are decoded
 * from ESR_EL1; anything unexpected prints a register dump and panics.
 */
#include <asm/irq.h>
#include <asm/sysreg.h>
#include <asm/trap.h>
#include <kernel/arch.h>
#include <kernel/kprintf.h>
#include <kernel/panic.h>

/* The assembly offsets in trap.h must match the C layout. */
_Static_assert(offsetof(struct trap_frame, x[30]) == TF_X(30), "x30 offset");
_Static_assert(offsetof(struct trap_frame, sp_el0) == TF_SP_EL0, "sp_el0 offset");
_Static_assert(offsetof(struct trap_frame, elr) == TF_ELR, "elr offset");
_Static_assert(offsetof(struct trap_frame, spsr) == TF_SPSR, "spsr offset");
_Static_assert(sizeof(struct trap_frame) == TF_SIZE, "frame size");
_Static_assert(TF_SIZE % 16 == 0, "sp must stay 16-byte aligned");

/* ESR_EL1 fields */
#define ESR_EC(esr)     (((esr) >> 26) & 0x3f)  /* exception class */
#define ESR_IL(esr)     (((esr) >> 25) & 1)     /* 32-bit instruction */
#define ESR_ISS(esr)    ((esr) & 0x1ffffff)     /* class-specific syndrome */

#define EC_SVC64        0x15
#define EC_BRK          0x3c
#define EC_IABT_LOW     0x20
#define EC_IABT_CUR     0x21
#define EC_DABT_LOW     0x24
#define EC_DABT_CUR     0x25

extern char vectors[];          /* vectors.S */

static const char *const vector_names[16] = {
        "Synchronous (EL1t)", "IRQ (EL1t)", "FIQ (EL1t)", "SError (EL1t)",
        "Synchronous (EL1h)", "IRQ (EL1h)", "FIQ (EL1h)", "SError (EL1h)",
        "Synchronous (EL0, AArch64)", "IRQ (EL0, AArch64)",
        "FIQ (EL0, AArch64)", "SError (EL0, AArch64)",
        "Synchronous (EL0, AArch32)", "IRQ (EL0, AArch32)",
        "FIQ (EL0, AArch32)", "SError (EL0, AArch32)",
};

static const char *ec_name(u32 ec)
{
        switch (ec) {
        case 0x00: return "unknown reason / undefined instruction";
        case 0x01: return "WFI/WFE trapped";
        case 0x07: return "FP/SIMD access trapped";
        case 0x0e: return "illegal execution state";
        case EC_SVC64: return "SVC from AArch64";
        case 0x18: return "MSR/MRS/system instruction trapped";
        case EC_IABT_LOW: return "instruction abort from lower EL";
        case EC_IABT_CUR: return "instruction abort, same EL";
        case 0x22: return "PC alignment fault";
        case EC_DABT_LOW: return "data abort from lower EL";
        case EC_DABT_CUR: return "data abort, same EL";
        case 0x26: return "SP alignment fault";
        case 0x2f: return "SError";
        case 0x30: case 0x31: return "hardware breakpoint";
        case 0x32: case 0x33: return "software step";
        case 0x34: case 0x35: return "watchpoint";
        case EC_BRK: return "BRK instruction";
        default:   return "(not decoded)";
        }
}

/* Describe an abort's fault status code (IFSC/DFSC), e.g.
 * "translation fault, level 2". */
static void describe_fsc(char *buf, size_t size, u32 iss)
{
        static const char *const kinds[4] = {
                "address size fault", "translation fault",
                "access flag fault", "permission fault",
        };
        u32 fsc = iss & 0x3f;

        if (fsc < 0x10)
                ksnprintf(buf, size, "%s, level %u", kinds[fsc >> 2], fsc & 3);
        else if (fsc == 0x10)
                ksnprintf(buf, size, "synchronous external abort");
        else if (fsc == 0x21)
                ksnprintf(buf, size, "alignment fault");
        else
                ksnprintf(buf, size, "not decoded");
}

static const char *access_kind(u32 iss)
{
        return (iss & (1u << 6)) ? "write" : "read";    /* ISS.WnR */
}

static void print_fault_status(u32 iss, bool is_data)
{
        char what[48];

        describe_fsc(what, sizeof(what), iss);
        kprintf("            FSC=0x%02x (%s)", iss & 0x3f, what);
        if (is_data)
                kprintf(", %s", access_kind(iss));
        kprintf("\n");
}

static const char *spsr_mode(u64 spsr)
{
        switch (spsr & 0xf) {
        case 0x0: return "EL0t";
        case 0x4: return "EL1t";
        case 0x5: return "EL1h";
        default:  return "?";
        }
}

void arm64_dump_frame(const struct trap_frame *tf, unsigned kind)
{
        u64 esr = read_sysreg(esr_el1);
        u64 far = read_sysreg(far_el1);
        u32 ec = ESR_EC(esr);
        bool from_el0 = (tf->spsr & 0xf) == 0;

        kprintf("\n*** Unhandled exception: %s ***\n", vector_names[kind & 15]);
        kprintf("  ESR_EL1  = 0x%016lx  EC=0x%02x (%s), IL=%lu, ISS=0x%07lx\n",
                esr, ec, ec_name(ec), ESR_IL(esr), ESR_ISS(esr));
        if (ec == EC_DABT_CUR || ec == EC_DABT_LOW)
                print_fault_status(ESR_ISS(esr), true);
        else if (ec == EC_IABT_CUR || ec == EC_IABT_LOW)
                print_fault_status(ESR_ISS(esr), false);
        kprintf("  ELR_EL1  = 0x%016lx  (faulting/return address)\n", tf->elr);
        kprintf("  FAR_EL1  = 0x%016lx  (fault address; valid for aborts)\n", far);
        kprintf("  SPSR_EL1 = 0x%016lx  (%s, DAIF=%c%c%c%c)\n", tf->spsr,
                spsr_mode(tf->spsr),
                (tf->spsr & (1 << 9)) ? 'D' : '-', (tf->spsr & (1 << 8)) ? 'A' : '-',
                (tf->spsr & (1 << 7)) ? 'I' : '-', (tf->spsr & (1 << 6)) ? 'F' : '-');

        for (int i = 0; i < 31; i++) {
                kprintf("  x%-2d = 0x%016lx", i, tf->x[i]);
                if (i % 3 == 2)
                        kprintf("\n");
        }
        /* For a kernel trap the interrupted sp is just above the frame. */
        u64 sp = from_el0 ? tf->sp_el0 : (u64)(uintptr_t)tf + TF_SIZE;
        kprintf("  sp  = 0x%016lx\n", sp);
}

/*
 * A synchronous exception from user code. svc is a system call. Anything
 * else is the program's fault: it is killed and the kernel carries on.
 */
static void handle_user_sync(struct trap_frame *tf, u64 esr)
{
        u32 ec = ESR_EC(esr), iss = ESR_ISS(esr);
        char why[96];

        if (ec == EC_SVC64) {
                /* ELR already points past the svc, so returning resumes
                 * after it. The result goes back in x0. */
                tf->x[0] = (u64)syscall_dispatch(tf->x[8], tf->x[0],
                                                 tf->x[1], tf->x[2]);
                return;
        }

        int n = ksnprintf(why, sizeof(why), "%s", ec_name(ec));
        if (ec == EC_DABT_LOW || ec == EC_IABT_LOW) {
                char fsc[48];
                describe_fsc(fsc, sizeof(fsc), iss);
                n += ksnprintf(why + n, sizeof(why) - n, " (%s)", fsc);
                if (ec == EC_DABT_LOW)
                        ksnprintf(why + n, sizeof(why) - n, ", %s",
                                  access_kind(iss));
        }
        proc_kill(why, read_sysreg(far_el1), tf->elr);
}

static void handle_sync(struct trap_frame *tf, unsigned kind)
{
        u64 esr = read_sysreg(esr_el1);

        if (kind == VEC_EL0_SYNC) {
                handle_user_sync(tf, esr);
                return;
        }

        /* Self-test breakpoint: report back through x0 and skip the brk. */
        if (ESR_EC(esr) == EC_BRK && (esr & 0xffff) == BRK_SELFTEST) {
                tf->x[0] = BRK_SELFTEST_RESULT;
                tf->elr += 4;           /* brk returns to itself otherwise */
                return;
        }

        arm64_dump_frame(tf, kind);
        panic("unhandled synchronous exception");
}

void arm64_trap(struct trap_frame *tf, unsigned kind)
{
        switch (kind) {
        case VEC_EL1H_SYNC:
        case VEC_EL0_SYNC:
                handle_sync(tf, kind);
                break;
        case VEC_EL1H_IRQ:
        case VEC_EL0_IRQ:
                gic_handle_irq();
                sched_preempt();        /* the tick may have asked to switch */
                break;
        default:
                arm64_dump_frame(tf, kind);
                panic("unexpected exception vector");
        }
}

void arch_trap_init(void)
{
        write_sysreg(vbar_el1, (u64)(uintptr_t)vectors);
        isb();          /* make sure the new table is used from here on */
        kprintf("[trap] exception vectors installed at %p\n", (void *)vectors);
}

int arch_selftest(void)
{
        int bad = arm64_brk_selftest();

        if (bad == 0)
                kprintf("[test] brk round trip: x0-x30 preserved, "
                        "handler result returned in x0\n");
        else if (bad == 31)
                kprintf("[test] brk round trip FAILED: x0 not set by handler\n");
        else
                kprintf("[test] brk round trip FAILED: x%d corrupted\n", bad);
        return bad;
}

void arch_irq_enable(void)
{
        __asm__ __volatile__("msr daifclr, #2" ::: "memory");  /* clear I */
}

void arch_irq_disable(void)
{
        __asm__ __volatile__("msr daifset, #2" ::: "memory");  /* set I */
}

unsigned long arch_irq_save(void)
{
        unsigned long daif;

        __asm__ __volatile__("mrs %0, daif\n\t"        /* remember D/A/I/F */
                             "msr daifset, #2"         /* mask IRQs */
                             : "=r"(daif) :: "memory");
        return daif;
}

void arch_irq_restore(unsigned long flags)
{
        __asm__ __volatile__("msr daif, %0" :: "r"(flags) : "memory");
}

void arch_wait_for_interrupt(void)
{
        __asm__ __volatile__("wfi" ::: "memory");
}
