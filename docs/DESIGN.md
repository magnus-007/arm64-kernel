# Design notes

This file records the decisions behind the code and what each one trades
away. It grows with each milestone.

## Target platform

QEMU `virt` with a Cortex-A72 and 128 MiB of RAM. All addresses are in
`arch/arm64/include/asm/platform.h`. `make check-platform` checks them against
the device tree QEMU generates (`-machine dumpdtb=...`, decompiled with `dtc`).

| Device | Address | Interrupt |
|---|---|---|
| RAM | 0x4000_0000, 128 MiB | — |
| PL011 UART (24 MHz clock) | 0x0900_0000 | SPI 1 → INTID 33 |
| GICv2 distributor | 0x0800_0000 | — |
| GICv2 CPU interface | 0x0801_0000 | — |
| EL1 physical timer | — | PPI 14 → INTID 30 |

**Hard-coded addresses rather than parsing the DTB at runtime.** A DTB parser
is a few hundred lines that teach little about the kernel itself. The cost is
that the kernel runs only on `virt`. The platform check keeps the constants
honest, and CI runs it.

## Milestone 1: boot

### Load address

The ELF is linked and loaded at 0x4008_0000, 512 KiB into RAM. That's the
offset the Linux arm64 image uses, which leaves room below the kernel for a
device tree blob if a bootloader ever supplies one. For a bare ELF, QEMU
doesn't pass a DTB at all: at entry `x0` is 0, and no FDT magic (`0xd00dfeed`)
appears anywhere in RAM (checked with GDB). That's one more reason the
addresses are compile-time constants. The linker script page-aligns `.text`, `.rodata` and `.data/.bss`,
and emits one program header per permission set (R-X, R--, RW-). That gets
milestone 4 ready to map each with the right permissions. It also avoids the
"RWX segment" warning from newer binutils.

### Entry exception level

QEMU enters the kernel at EL1 by default, and at EL2 with
`-M virt,virtualization=on`. `boot.S` handles both:

- **EL2:** set `HCR_EL2.RW` so EL1 is AArch64. Let EL1 use the physical
  counter and timer (`CNTHCTL_EL2`). Turn off FP and CP15 traps
  (`CPTR_EL2`, `HSTR_EL2`). Copy the real MIDR/MPIDR into
  `VPIDR_EL2`/`VMPIDR_EL2`, since EL1 reads see those. Put `SCTLR_EL1` in a
  known MMU-off state, then `eret` into EL1h with all interrupts masked.
- **EL1:** fall straight through to the common path.
- **EL3:** not supported; the CPU parks. QEMU only enters at EL3 when given
  firmware (`secure=on`), which this project doesn't use.

The kernel never returns to EL2, and EL2 has no vector table. A trap to EL2
would therefore hang the CPU. Nothing in the setup above is configured to
trap, so this trade-off keeps `boot.S` short.

The test suite boots both ways (`boot-el1` and `boot-el2`).

### Secondary CPUs

`boot.S` parks every CPU whose MPIDR affinity fields aren't all zero, using
`wfe` in a loop. On QEMU with `-kernel` and no firmware this path never runs:
QEMU holds the secondaries in the PSCI powered-off state until someone calls
`CPU_ON` (checked with GDB: CPUs 1–3 report `halted` at `_start`). The parking
stays as a safeguard for loaders that release every core at once. The
`boot-smp4` test only shows that a 4-CPU machine boots and prints once. It
doesn't exercise the parking path.

### Stack and .bss

The 16 KiB boot stack is its own NOLOAD section after `.bss`, so it isn't
part of the region we zero. `.bss` starts and ends on 16-byte boundaries, so
the 8-byte store loop can't overrun. Symbols are found with `adrp`/`add`
(PC-relative), so the boot code doesn't depend on its link address. That
matters once the MMU is on.

The entry EL stays in `x19` (callee-saved, unchanged by `eret`) until `.bss`
is zeroed, then goes into `boot_entry_el`. Storing it any earlier would be
wiped by the zeroing.

### Compiler flags worth explaining

- `-mgeneral-regs-only`: the kernel never touches FP/SIMD registers. A
  context switch or exception then saves only x0–x30 and never has to
  save the 512-byte FP/SIMD state.
- `-mstrict-align`: with the MMU off, every data access is Device memory,
  and an unaligned access there faults. GCC is allowed to generate unaligned
  accesses (e.g. when merging stores), so we forbid it. We may relax this
  for kernel code once the MMU maps RAM as Normal memory.
- `-fno-tree-loop-distribute-patterns`: otherwise GCC can recognise the
  loop inside `memset()` and replace it with a call to `memset()`, which
  recurses forever.
- `-mno-outline-atomics`: Linux-targeted GCC calls libgcc helpers for
  atomics by default. We want inline instructions.

### UART

Polled, transmit only. QEMU's PL011 transmits without any setup. The driver
still disables the UART, waits for BUSY to clear, masks interrupts, and
programs the baud divisor and 8N1 framing, following the PL011 TRM. That way
the driver isn't relying on QEMU's leniency. `\n` → `\r\n` conversion
happens in `kprintf`'s console sink, not in the driver, so the driver stays a
plain byte pipe.

### kprintf

One formatter writes characters through a callback, so `kprintf` (console)
and `ksnprintf` (buffer) share all their formatting code. It supports exactly
what the kernel needs: `%d %i %u %x %X %p %c %s %%`, the `-` and `0` flags, a
width, and the `l`/`ll`/`z` length modifiers. Negative numbers are negated in
unsigned arithmetic, so `INT64_MIN` prints correctly.

A boot-time self-test prints a fixed line covering each feature. The test
runner compares it character for character. `ksnprintf` follows C's
truncation rules: it returns the full length and always NUL-terminates.

Not yet safe against concurrent callers. Milestone 3 will need a lock, or
interrupt masking around output.

## Architecture boundary

`include/kernel/arch.h` is the only interface portable code uses to reach the
hardware. Headers in `arch/arm64/include/asm/` (system registers, MMIO,
addresses) are private to `arch/arm64/`. A new port would implement
`arch.h` and provide a boot stub that calls `kernel_main()`.
