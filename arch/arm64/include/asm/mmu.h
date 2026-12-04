/*
 * mmu.h — AArch64 translation table formats and MMU control bits.
 *
 * Configuration (see mmu.c): 4 KiB granule, 39-bit virtual addresses, so a
 * walk is three levels:
 *
 *   VA bits  38..30   29..21   20..12   11..0
 *            L1 idx   L2 idx   L3 idx   offset
 *   entry    1 GiB    2 MiB    4 KiB
 *
 * Bit positions from the Arm ARM (DDI 0487), section D8.
 */
#ifndef ASM_MMU_H
#define ASM_MMU_H

#define PAGE_SHIFT              12
#define ENTRIES_PER_TABLE       512
#define L1_SHIFT                30
#define L2_SHIFT                21
#define L3_SHIFT                12
#define L2_BLOCK_SIZE           (1ul << L2_SHIFT)

/* ---- Descriptor bits ---- */
#define PTE_VALID       (1ul << 0)
#define PTE_TABLE       (1ul << 1)      /* L1/L2: next-level table (else block) */
#define PTE_PAGE        (1ul << 1)      /* L3: must be set for a page */
#define PTE_ATTR(i)     ((unsigned long)(i) << 2)  /* index into MAIR_EL1 */
#define PTE_AP_EL0      (1ul << 6)      /* AP[1]: EL0 may access */
#define PTE_AP_RO       (1ul << 7)      /* AP[2]: read-only (all ELs) */
#define PTE_SH_INNER    (3ul << 8)      /* inner shareable */
#define PTE_AF          (1ul << 10)     /* access flag: else first use faults */
#define PTE_PXN         (1ul << 53)     /* EL1 may not execute */
#define PTE_UXN         (1ul << 54)     /* EL0 may not execute */
#define PTE_ADDR_MASK   0x0000fffffffff000ul

/* ---- MAIR_EL1: the memory types descriptors can select ---- */
#define ATTR_DEVICE     0               /* Device-nGnRE: MMIO */
#define ATTR_NORMAL     1               /* Normal, write-back cacheable */
#define MAIR_VALUE      ((0x04ul << (8 * ATTR_DEVICE)) | \
                         (0xfful << (8 * ATTR_NORMAL)))

/* ---- TCR_EL1: translation control ---- */
#define TCR_T0SZ        (64 - 39)       /* 39-bit VAs through TTBR0 */
#define TCR_IRGN0_WBWA  (1ul << 8)      /* table walks: inner write-back */
#define TCR_ORGN0_WBWA  (1ul << 10)     /*              outer write-back */
#define TCR_SH0_INNER   (3ul << 12)     /*              inner shareable */
#define TCR_TG0_4K      (0ul << 14)
#define TCR_T1SZ        ((64ul - 39) << 16)
#define TCR_EPD1        (1ul << 23)     /* no TTBR1 walks: high half unused */
#define TCR_TG1_4K      (2ul << 30)
#define TCR_IPS_40BIT   (2ul << 32)     /* 1 TiB physical: covers all of virt */
#define TCR_VALUE       (TCR_T0SZ | TCR_IRGN0_WBWA | TCR_ORGN0_WBWA | \
                         TCR_SH0_INNER | TCR_TG0_4K | TCR_T1SZ | TCR_EPD1 | \
                         TCR_TG1_4K | TCR_IPS_40BIT)

/* ---- SCTLR_EL1 bits turned on with the MMU ---- */
#define SCTLR_M         (1ul << 0)      /* MMU enable */
#define SCTLR_C         (1ul << 2)      /* data cache enable */
#define SCTLR_SA        (1ul << 3)      /* EL1 sp alignment check */
#define SCTLR_SA0       (1ul << 4)      /* EL0 sp alignment check */
#define SCTLR_I         (1ul << 12)     /* instruction cache enable */
#define SCTLR_WXN       (1ul << 19)     /* writable implies execute-never */

#endif /* ASM_MMU_H */
