/*
 * mmu.c — page tables and address spaces.
 *
 * Kernel mappings (identity: VA == PA), built once at boot in static tables:
 *
 *   0x0800_0000  2 MiB block   Device   GICv2 distributor + CPU interface
 *   0x0900_0000  2 MiB block   Device   PL011 UART
 *   0x4000_0000  4 KiB pages   Normal   first 2 MiB of RAM, holding the
 *                                       kernel image: text R-X, rodata R--,
 *                                       everything else RW- (execute-never)
 *   0x4020_0000  2 MiB blocks  Normal   rest of RAM, RW-, execute-never
 *
 * Everything else, including page 0, is unmapped, so stray pointers fault.
 * All kernel entries are EL1-only.
 *
 * A user address space is its own L1 table whose entries 0 and 1 point to
 * the kernel's shared L2 tables, plus private tables for the user region
 * (L1 entry 2: 0x8000_0000-0xbfff_ffff). Switching spaces just loads TTBR0;
 * the kernel half is identical in every space, so kernel code keeps running.
 * We don't use ASIDs, so each switch flushes the TLB: simple, and cheap
 * enough at a 10 ms time slice.
 */
#include <asm/mmu.h>
#include <asm/platform.h>
#include <asm/sysreg.h>
#include <kernel/arch.h>
#include <kernel/kprintf.h>
#include <kernel/page.h>
#include <kernel/panic.h>

extern char __kernel_start[], __text_end[], __rodata_start[], __rodata_end[];
extern char __kernel_end[];

typedef u64 pte_t;

static pte_t kernel_l1[ENTRIES_PER_TABLE] __aligned(PAGE_SIZE);
static pte_t l2_low[ENTRIES_PER_TABLE] __aligned(PAGE_SIZE);   /* 0-1 GiB */
static pte_t l2_ram[ENTRIES_PER_TABLE] __aligned(PAGE_SIZE);   /* 1-2 GiB */
static pte_t l3_kernel[ENTRIES_PER_TABLE] __aligned(PAGE_SIZE);

static uintptr_t active_ttbr0;

#define L1_INDEX(va)    (((va) >> L1_SHIFT) & (ENTRIES_PER_TABLE - 1))
#define L2_INDEX(va)    (((va) >> L2_SHIFT) & (ENTRIES_PER_TABLE - 1))
#define L3_INDEX(va)    (((va) >> L3_SHIFT) & (ENTRIES_PER_TABLE - 1))

/* Attribute bits for a leaf entry, from portable VM_* flags. */
static pte_t leaf_attrs(unsigned flags)
{
        pte_t a = PTE_AF | PTE_ATTR(ATTR_NORMAL) | PTE_SH_INNER;

        if (!(flags & VM_WRITE))
                a |= PTE_AP_RO;
        if (flags & VM_USER) {
                a |= PTE_AP_EL0 | PTE_PXN;      /* kernel never runs user code */
                if (!(flags & VM_EXEC))
                        a |= PTE_UXN;
        } else {
                a |= PTE_UXN;
                if (!(flags & VM_EXEC))
                        a |= PTE_PXN;
        }
        return a;
}

static const pte_t device_block = PTE_VALID | PTE_AF | PTE_ATTR(ATTR_DEVICE) |
                                  PTE_PXN | PTE_UXN;

static pte_t table_entry(const pte_t *table)
{
        return (uintptr_t)table | PTE_TABLE | PTE_VALID;
}

/* Clean and invalidate a range from the data cache, so the table walker
 * sees what we wrote with the caches off. Line size from CTR_EL0.DminLine. */
static void dcache_clean_inval(const void *start, size_t len)
{
        size_t line = 4ul << ((read_sysreg(ctr_el0) >> 16) & 0xf);
        uintptr_t p = (uintptr_t)start & ~(line - 1);

        for (; p < (uintptr_t)start + len; p += line)
                __asm__ __volatile__("dc civac, %0" :: "r"(p) : "memory");
        __asm__ __volatile__("dsb sy" ::: "memory");
}

void arch_mmu_init(void)
{
        uintptr_t ks = (uintptr_t)__kernel_start, ke = (uintptr_t)__kernel_end;

        if (ke > RAM_BASE + L2_BLOCK_SIZE)
                panic("kernel image ends at %p, beyond its 2 MiB page table",
                      (void *)ke);

        /* Devices: one 2 MiB block each. */
        l2_low[L2_INDEX(GICD_BASE)] = (GICD_BASE & ~(L2_BLOCK_SIZE - 1)) | device_block;
        l2_low[L2_INDEX(UART0_BASE)] = (UART0_BASE & ~(L2_BLOCK_SIZE - 1)) | device_block;

        /* First 2 MiB of RAM page by page, with per-section permissions. */
        for (unsigned i = 0; i < ENTRIES_PER_TABLE; i++) {
                uintptr_t pa = RAM_BASE + (uintptr_t)i * PAGE_SIZE;
                unsigned flags = VM_READ | VM_WRITE;

                if (pa >= ks && pa < (uintptr_t)__text_end)
                        flags = VM_READ | VM_EXEC;
                else if (pa >= (uintptr_t)__rodata_start &&
                         pa < (uintptr_t)__rodata_end)
                        flags = VM_READ;
                l3_kernel[i] = pa | PTE_PAGE | PTE_VALID | leaf_attrs(flags);
        }
        l2_ram[0] = table_entry(l3_kernel);

        /* The rest of RAM in 2 MiB blocks. */
        for (uintptr_t pa = RAM_BASE + L2_BLOCK_SIZE; pa < RAM_BASE + RAM_SIZE;
             pa += L2_BLOCK_SIZE)
                l2_ram[L2_INDEX(pa)] = pa | PTE_VALID |
                                       leaf_attrs(VM_READ | VM_WRITE);

        kernel_l1[0] = table_entry(l2_low);
        kernel_l1[1] = table_entry(l2_ram);

        dcache_clean_inval(kernel_l1, sizeof(kernel_l1));
        dcache_clean_inval(l2_low, sizeof(l2_low));
        dcache_clean_inval(l2_ram, sizeof(l2_ram));
        dcache_clean_inval(l3_kernel, sizeof(l3_kernel));

        write_sysreg(mair_el1, MAIR_VALUE);
        write_sysreg(tcr_el1, TCR_VALUE);
        active_ttbr0 = (uintptr_t)kernel_l1;
        write_sysreg(ttbr0_el1, active_ttbr0);
        isb();
        __asm__ __volatile__("tlbi vmalle1\n\t"        /* drop stale entries */
                             "dsb nsh\n\t"
                             "isb" ::: "memory");

        /* Identity mapping: the next instruction's address means the same
         * thing with the MMU on, so we just keep going. */
        write_sysreg(sctlr_el1, read_sysreg(sctlr_el1) | SCTLR_M | SCTLR_C |
                     SCTLR_I | SCTLR_SA | SCTLR_SA0 | SCTLR_WXN);
        isb();

        kprintf("[mmu] on: 39-bit VA, 4 KiB pages; kernel text R-X %p-%p, "
                "rodata R-- to %p, data RW- to %p\n", (void *)ks,
                (void *)__text_end, (void *)__rodata_end, (void *)ke);
}

void arch_sync_code(const void *p, size_t len)
{
        size_t line = 4ul << (read_sysreg(ctr_el0) & 0xf);     /* IminLine */
        size_t dline = 4ul << ((read_sysreg(ctr_el0) >> 16) & 0xf);
        uintptr_t start = (uintptr_t)p, end = start + len;

        if (dline < line)
                line = dline;           /* step by the smaller line size */
        for (uintptr_t a = start & ~(line - 1); a < end; a += line)
                __asm__ __volatile__("dc cvau, %0" :: "r"(a) : "memory");
        __asm__ __volatile__("dsb ish\n\t"     /* data written back to PoU */
                             "ic iallu\n\t"    /* then drop stale instructions */
                             "dsb ish\n\t"
                             "isb" ::: "memory");
}

void arch_free_memory(uintptr_t *start, uintptr_t *end)
{
        *start = (uintptr_t)__kernel_end;       /* page aligned by linker.ld */
        *end = RAM_BASE + RAM_SIZE;
}

/* ---- User address spaces ---- */

struct arch_as {
        pte_t l1[ENTRIES_PER_TABLE];    /* the space *is* its L1 table page */
};

_Static_assert(sizeof(struct arch_as) == PAGE_SIZE, "one page");
_Static_assert(L1_INDEX(ARCH_USER_BASE) == 2 &&
               L1_INDEX(ARCH_USER_TOP - 1) == 2, "user region is L1 entry 2");

struct arch_as *arch_as_create(void)
{
        struct arch_as *as = page_alloc();

        if (as) {
                as->l1[0] = kernel_l1[0];       /* share the kernel's tables */
                as->l1[1] = kernel_l1[1];
        }
        return as;
}

/* Find the L3 entry for va, creating intermediate tables if asked. */
static pte_t *walk(struct arch_as *as, uintptr_t va, bool create)
{
        pte_t *table = as->l1;
        unsigned idx[2] = { L1_INDEX(va), L2_INDEX(va) };

        for (int level = 0; level < 2; level++) {
                pte_t e = table[idx[level]];

                if (!(e & PTE_VALID)) {
                        if (!create)
                                return NULL;
                        pte_t *next = page_alloc();
                        if (!next)
                                return NULL;
                        e = table_entry(next);
                        table[idx[level]] = e;
                }
                table = (pte_t *)(uintptr_t)(e & PTE_ADDR_MASK);
        }
        return &table[L3_INDEX(va)];
}

static bool user_range(uintptr_t va)
{
        return va >= ARCH_USER_BASE && va < ARCH_USER_TOP;
}

int arch_as_map(struct arch_as *as, uintptr_t va, uintptr_t pa, unsigned flags)
{
        if (!user_range(va) || va % PAGE_SIZE || pa % PAGE_SIZE ||
            !(flags & VM_USER) || (flags & VM_WRITE && flags & VM_EXEC))
                return -1;

        pte_t *pte = walk(as, va, true);
        if (!pte || (*pte & PTE_VALID))
                return -1;
        *pte = pa | PTE_PAGE | PTE_VALID | leaf_attrs(flags);
        __asm__ __volatile__("dsb ishst" ::: "memory"); /* visible to walker */
        return 0;
}

bool arch_as_translate(struct arch_as *as, uintptr_t va, unsigned need,
                       uintptr_t *pa)
{
        if (!as || !user_range(va))
                return false;

        pte_t *pte = walk(as, va, false);
        if (!pte || !(*pte & PTE_VALID) || !(*pte & PTE_AP_EL0))
                return false;
        if ((need & VM_WRITE) && (*pte & PTE_AP_RO))
                return false;
        *pa = (*pte & PTE_ADDR_MASK) | (va & (PAGE_SIZE - 1));
        return true;
}

void arch_as_switch(struct arch_as *as)
{
        uintptr_t ttbr = as ? (uintptr_t)as->l1 : (uintptr_t)kernel_l1;

        if (ttbr == active_ttbr0)
                return;
        active_ttbr0 = ttbr;
        write_sysreg(ttbr0_el1, ttbr);
        isb();
        __asm__ __volatile__("tlbi vmalle1\n\t"        /* no ASIDs: flush all */
                             "dsb nsh\n\t"
                             "isb" ::: "memory");
}

void arch_as_destroy(struct arch_as *as)
{
        pte_t e1 = as->l1[L1_INDEX(ARCH_USER_BASE)];

        if ((uintptr_t)as->l1 == active_ttbr0)
                panic("destroying the active address space");

        if (e1 & PTE_VALID) {
                pte_t *l2 = (pte_t *)(uintptr_t)(e1 & PTE_ADDR_MASK);
                for (unsigned i = 0; i < ENTRIES_PER_TABLE; i++) {
                        if (!(l2[i] & PTE_VALID))
                                continue;
                        pte_t *l3 = (pte_t *)(uintptr_t)(l2[i] & PTE_ADDR_MASK);
                        for (unsigned j = 0; j < ENTRIES_PER_TABLE; j++)
                                if (l3[j] & PTE_VALID)
                                        page_free((void *)(uintptr_t)
                                                  (l3[j] & PTE_ADDR_MASK));
                        page_free(l3);
                }
                page_free(l2);
        }
        page_free(as);
}
