/*
 * cpu.c — CPU identification and halting.
 */
#include <asm/mmio.h>
#include <asm/platform.h>
#include <asm/sysreg.h>
#include <kernel/arch.h>
#include <kernel/kprintf.h>

/* Exception level we were entered at. Written by boot.S after .bss is zeroed. */
u64 boot_entry_el;

struct cpu_part {
        u32 part;
        const char *name;
};

/* MIDR_EL1.PartNum values for Arm Ltd. cores (implementer 0x41). */
static const struct cpu_part arm_parts[] = {
        { 0xd03, "Cortex-A53" },
        { 0xd07, "Cortex-A57" },
        { 0xd08, "Cortex-A72" },
        { 0xd0b, "Cortex-A76" },
};

static const char *cpu_name(u64 midr)
{
        u32 implementer = (midr >> 24) & 0xff;
        u32 part = (midr >> 4) & 0xfff;

        if (implementer == 0x41) {
                for (size_t i = 0; i < ARRAY_SIZE(arm_parts); i++)
                        if (arm_parts[i].part == part)
                                return arm_parts[i].name;
        }
        return "unknown";
}

void arch_print_boot_info(void)
{
        u64 midr = read_sysreg(midr_el1);

        kprintf("[boot] entered at EL%lu, now running at EL%u\n",
                (unsigned long)boot_entry_el, current_el());
        kprintf("[boot] CPU: %s (MIDR_EL1=0x%08lx)\n",
                cpu_name(midr), (unsigned long)midr);
        kprintf("[boot] counter frequency: %lu Hz\n",
                (unsigned long)read_sysreg(cntfrq_el0));
}

noreturn void arch_halt(void)
{
        __asm__ __volatile__("msr daifset, #0xf");      /* mask all interrupts */
        for (;;)
                __asm__ __volatile__("wfi");            /* sleep */
}

unsigned arch_test_flags(void)
{
        u32 word = mmio_read32(TEST_FLAGS_ADDR);

        if ((word >> 16) != TEST_FLAGS_MAGIC)
                return 0;
        return word & 0xffff;
}

noreturn void arch_test_fault(void)
{
        u64 val;

        /* In assembly: C compilers may turn a constant near-NULL load into
         * a trap instruction instead of a real access. */
        __asm__ __volatile__("ldr %0, [%1]" : "=r"(val)
                             : "r"((uintptr_t)TEST_FAULT_ADDR) : "memory");
        (void)val;
        arch_halt();                            /* not reached */
}
