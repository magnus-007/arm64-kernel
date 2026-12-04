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
| EL1 virtual timer (used) | — | PPI 11 → INTID 27 |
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

## Milestone 2: exceptions and interrupts

### Vector table and trap frame

`vectors.S` holds the 16-slot table (2 KiB aligned, 0x80 bytes per slot).
Each slot reserves a `struct trap_frame` on the stack, saves x0/x1, puts its
slot number in x1 and branches to one shared `trap_common`. That routine saves
x2–x30, `SP_EL0`, `ELR_EL1` and `SPSR_EL1`, then calls `arm64_trap(frame,
slot)`. The return path restores everything *from the frame*, so C code can
change the interrupted context. Syscalls (milestone 5) will return values
through `frame->x[0]`, and new threads (milestone 3) will start by
"returning" from a frame built by hand. `trap_return` is global for that
reason.

The frame offsets are plain `#define`s shared with assembly. `_Static_assert`s
in `traps.c` check them against the C struct, so the two can't drift apart.
The frame is 272 bytes, a multiple of 16, so `sp` stays aligned.

Every exception is handled on `SP_EL1`, with all of DAIF masked until it
returns. No nesting means no re-entrancy questions. The cost is interrupt
latency during long handlers, so handlers stay short and never print on the
normal path.

FP/SIMD registers are not saved, because everything is built with
`-mgeneral-regs-only`. User programs will follow the same rule.

### Proving the round trip

`selftest.S` fills x1–x30 with distinct patterns and executes `brk #0x7e57`.
The handler writes 42 into the saved x0 and steps `ELR` past the `brk`. Back
in the test, every register must hold its pattern and x0 must be 42. That
checks the save, the restore, the return address and the
"result through the frame" path in one go, before interrupts are turned on.

### Exception dump

Anything unexpected prints the vector name, `ESR_EL1` with its exception
class decoded, the fault status code for aborts, `ELR`, `FAR`, `SPSR` (mode
and DAIF) and all 31 registers, then panics. The `data-abort` test triggers
this on purpose by reading `0xffff_0000_0000_0000`. With the MMU off that
address is beyond the 44-bit physical address range, so it raises an address
size fault without needing page tables. The test runner turns this on by
writing a magic word plus flags to the base of RAM with QEMU's
`-device loader`. On a normal boot that word is zero.

### GICv2

QEMU's GIC has no security extensions by default, so all interrupts stay in
group 0, signalled as IRQ. Setup disables and clears everything, gives every
INTID the same priority, routes SPIs to CPU 0 as level-triggered, and enables
group 0 in both the distributor and the CPU interface. The IRQ handler loops
"acknowledge (IAR) → run handler → EOI" until IAR reports spurious (1020+).
That way one exception can drain several pending interrupts. An INTID with no
handler is reported once and disabled, instead of firing forever.

### Timer: virtual, with absolute deadlines

The milestone plan named the physical timer (INTID 30). The code uses the
**virtual** timer (`CNTV_*`, INTID 27) because EL1 can always use it, even
under a hypervisor such as KVM or Apple's Hypervisor.framework, where the
physical timer may belong to the host. When the kernel enters at EL2,
`boot.S` sets `CNTVOFF_EL2 = 0`, so virtual time equals physical time.

The frequency comes from `CNTFRQ_EL0` (62.5 MHz on QEMU 11.1), never a
constant. Each deadline is written to `CVAL` as *previous deadline + period*
rather than "N ticks from now" via `TVAL`, so handling an interrupt late never
makes the tick drift. Under QEMU TCG on macOS, interrupts arrive about 2–3 ms
late on average. That was measured while developing this milestone. The
uptime reported at tick N still stays within a few ms of N × 10 ms, and the
error doesn't grow.

The interrupt handler only reprograms `CVAL` and calls the portable
`clock_tick()`. The idle loop sleeps in `wfi` and prints uptime once a second,
so interrupt context never touches the UART.

## Milestone 3: threads

### A thread is a saved stack pointer

`arch_context_switch()` (`switch.S`) pushes the callee-saved registers
x19–x30 onto the current stack, stores `sp` in the old thread, loads the new
thread's `sp`, pops and returns. The caller-saved registers need no saving,
because the switch is an ordinary function call. A suspended thread is
therefore just its stack: its call chain, plus a trap frame if an interrupt
preempted it. Portable code never sees register layouts. `struct thread`
holds a single `uintptr_t sp`.

A new thread gets a hand-made switch frame whose saved x30 is
`thread_trampoline`, with the entry point and argument in x19/x20. The
trampoline unmasks IRQs (switches always happen with them masked), calls
`entry(arg)` and then `thread_exit(0)`.

### Scheduling and preemption

Round robin over a fixed table of 16 threads. `pick_next()` takes the first
runnable thread after the current one. Slot 0 is the idle thread, the boot
context itself, chosen only when nothing else can run. Every timer tick sets
`need_resched`, and the IRQ exit path calls `sched_preempt()`, so the time
slice is one tick (10 ms). A thread preempted inside an interrupt is switched
out *from within the handler*. Its trap frame stays on its own stack, and
when it is picked again the handler simply finishes and `eret`s.

The self-test proves preemption, not just switching. Three threads spin
without ever yielding until all three have made progress. Without
preemption the first would spin forever and the test would time out.

### Locking

There is one CPU (QEMU keeps the secondaries powered off), so masking IRQs
is a complete lock. Scheduler state is only touched under
`arch_irq_save()`/`arch_irq_restore()`, which nest correctly. `kprintf` holds
the same lock for a whole call, so lines from different threads never
interleave. The cost is that IRQs stay masked while a line is printed. That's
harmless under QEMU, but on real hardware it would be about 87 µs per
character at 115200 baud. An SMP kernel would need real spinlocks here.

### Sleeping, joining, stacks

`thread_sleep_ms()` rounds up to whole ticks, and `sched_tick()` wakes due
sleepers. `thread_join()` blocks until the target is a zombie, then returns
its exit status and frees the slot. Freeing at join time is safe because a
zombie never runs again, so nothing is using its stack. Each thread has a
16 KiB stack from a static array. The bottom word is a canary that is
checked at every switch, so an overflow panics with the thread's name instead
of silently corrupting a neighbour.

## Architecture boundary

`include/kernel/arch.h` is the only interface portable code uses to reach the
hardware. Headers in `arch/arm64/include/asm/` (system registers, MMIO,
addresses) are private to `arch/arm64/`. A new port would implement
`arch.h` and provide a boot stub that calls `kernel_main()`.
