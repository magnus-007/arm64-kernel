/*
 * linker.ld — memory layout of the kernel image.
 *
 * QEMU loads the ELF at its physical (load) addresses. We start 512 KiB into
 * RAM (the same offset the Linux arm64 image uses), keeping the first 512 KiB
 * free for a device tree blob in case a bootloader ever supplies one.
 * Sections are page-aligned so milestone 4 can map text read-only+executable,
 * rodata read-only, and data/bss read-write+no-execute.
 */
OUTPUT_ARCH(aarch64)
ENTRY(_start)

KERNEL_BASE = 0x40080000;
STACK_SIZE  = 0x4000;           /* 16 KiB boot stack */

PHDRS
{
        text   PT_LOAD FLAGS(5);        /* R-X */
        rodata PT_LOAD FLAGS(4);        /* R-- */
        data   PT_LOAD FLAGS(6);        /* RW- */
}

SECTIONS
{
        . = KERNEL_BASE;
        __kernel_start = .;

        .text : {
                KEEP(*(.text.boot))     /* _start must be first */
                *(.text .text.*)
        } :text

        . = ALIGN(4096);
        __text_end = .;
        .rodata : {
                __rodata_start = .;
                *(.rodata .rodata.*)
        } :rodata

        . = ALIGN(4096);
        __rodata_end = .;
        .data : {
                *(.data .data.*)
        } :data

        .bss (NOLOAD) : ALIGN(16) {
                __bss_start = .;
                *(.bss .bss.*)
                *(COMMON)
                . = ALIGN(16);
                __bss_end = .;
        } :data

        .stack (NOLOAD) : ALIGN(4096) {
                __stack_bottom = .;
                . += STACK_SIZE;
                __stack_top = .;
        } :data

        . = ALIGN(4096);
        __kernel_end = .;               /* free memory starts here */

        /DISCARD/ : {
                *(.comment)
                *(.note .note.*)
                *(.eh_frame .eh_frame_hdr)
        }
}
