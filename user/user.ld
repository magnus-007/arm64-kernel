/*
 * user.ld — memory layout of a user program.
 *
 * Programs are static ELF executables linked at the bottom of the user
 * region (ARCH_USER_BASE in include/kernel/arch.h). Each segment starts on
 * a page boundary so the kernel can map it with its own permissions:
 * text R-X, rodata R--, data+bss RW-.
 */
OUTPUT_ARCH(aarch64)
ENTRY(_start)

PHDRS
{
        text   PT_LOAD FLAGS(5);        /* R-X */
        rodata PT_LOAD FLAGS(4);        /* R-- */
        data   PT_LOAD FLAGS(6);        /* RW- */
}

SECTIONS
{
        . = 0x80000000;

        .text : {
                KEEP(*(.text.start))    /* _start first */
                *(.text .text.*)
        } :text

        . = ALIGN(4096);
        .rodata : {
                *(.rodata .rodata.*)
        } :rodata

        . = ALIGN(4096);
        .data : {
                *(.data .data.*)
        } :data
        .bss : {
                *(.bss .bss.*)
                *(COMMON)
        } :data

        /DISCARD/ : {
                *(.comment)
                *(.note .note.*)
                *(.eh_frame .eh_frame_hdr)
        }
}
