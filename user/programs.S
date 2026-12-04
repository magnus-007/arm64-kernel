/*
 * programs.S — embed the user programs in the kernel image.
 *
 * There is no file system, so each program's ELF file is included byte for
 * byte in .rodata, between the symbols user_<name>_elf and
 * user_<name>_elf_end. The kernel loads them with elf_load(). The Makefile
 * builds build/user/<name>.elf before assembling this file.
 */

.macro program name
        .section ".rodata", "a"
        .balign 8                       // elf_load() needs 8-byte alignment
        .global user_\name\()_elf, user_\name\()_elf_end
user_\name\()_elf:
        .incbin "build/user/\name\().elf"
user_\name\()_elf_end:
.endm

        program counter
        program primes
        program fault
