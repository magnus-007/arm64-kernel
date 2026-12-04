# arm64-kernel

A small, readable bare-metal kernel for 64-bit ARM (AArch64), written in C and
assembly and run on QEMU's `virt` machine.

The aim is a kernel you can read in an afternoon. It should still be correct: it boots from
EL2 or EL1, prints over a PL011 UART, and every milestone is checked by an
automated boot test in CI.

## Status

| Milestone | What | State |
|---|---|---|
| 1 | Boot, EL2→EL1 drop, PL011 UART, `kprintf` | ✅ done |
| 2 | Exception vectors, GICv2, 100 Hz generic timer | ✅ done |
| 3 | Kernel threads, preemptive round-robin scheduler | planned |
| 4 | Page allocator, 4 KB page tables, MMU | planned |
| 5 | EL0 user processes, `svc` syscalls | planned |

## Building

You need an AArch64 bare-metal cross compiler, QEMU, Python 3 and `make`.
`dtc` and GDB are optional (platform check and debugging).

macOS (Homebrew):

```sh
brew install aarch64-elf-gcc aarch64-elf-binutils aarch64-elf-gdb qemu dtc
```

Ubuntu / Debian / WSL2:

```sh
sudo apt install gcc-aarch64-linux-gnu qemu-system-arm device-tree-compiler gdb-multiarch make python3
```

The Makefile finds the first of `aarch64-none-elf-`, `aarch64-elf-` or
`aarch64-linux-gnu-` on your `PATH`. To choose one yourself, pass `CROSS_COMPILE=...`.

```sh
make            # build build/kernel.elf
make run        # boot in QEMU (entered at EL1); quit with Ctrl-A then X
make run-el2    # boot with virtualization on (entered at EL2)
make test       # headless boot tests; fails on timeout or wrong output
make check-platform   # compare platform.h with QEMU's device tree
```

The run target is equivalent to:

```sh
qemu-system-aarch64 -M virt -cpu cortex-a72 -m 128M -nographic -kernel build/kernel.elf
```

## Sample output

```
========================================
  arm64-kernel v0.2 (AArch64, QEMU virt)
========================================
[boot] entered at EL2, now running at EL1
[boot] CPU: Cortex-A72 (MIDR_EL1=0x410fd083)
[boot] counter frequency: 62500000 Hz
[test] kprintf: -42 42 0xdeadbeef CAFE [    7] [7    ] [-0007] k ok %
[test] kprintf: -9000000000 fedcba9876543210 0x40080000
[test] ksnprintf: "truncate-me-123" len=17
[trap] exception vectors installed at 0x40080800
[test] brk round trip: x0-x30 preserved, handler result returned in x0
[gic] GICv2 at 0x8000000/0x8010000: 288 interrupt IDs, enabled
[timer] virtual timer at 100 Hz (625000 counter ticks per period)
[timer] 100 ticks, uptime 1002 ms
[timer] 200 ticks, uptime 2002 ms
[boot] milestone 2 OK
[timer] 300 ticks, uptime 3001 ms
...
```

An unexpected exception prints a decoded dump and panics, for example:

```
*** Unhandled exception: Synchronous (EL1h) ***
  ESR_EL1  = 0x0000000096000000  EC=0x25 (data abort, same EL), IL=1, ISS=0x0000000
            FSC=0x00 (address size fault, level 0), read
  ELR_EL1  = 0x000000004008114c  (faulting/return address)
  FAR_EL1  = 0xffff000000000000  (fault address; valid for aborts)
  SPSR_EL1 = 0x00000000600003c5  (EL1h, DAIF=DAIF)
  x0  = 0xffff000000000000  x1  = 0x0000000009000000  x2  = 0x0000000009000018
  ...
PANIC: unhandled synchronous exception
```

## Testing

`make test` runs `tools/run_tests.py`. Each case boots QEMU headless and waits
for a list of lines, which must appear in order. A case fails on a timeout
(10 s by default), on early QEMU exit, or on forbidden output such as `PANIC`.
Current cases:

- `boot-el1`: default machine, kernel entered at EL1
- `boot-el2`: `virtualization=on`, kernel entered at EL2 and must drop to EL1
- `boot-smp4`: four CPUs; the banner must appear exactly once
- `data-abort`: the kernel reads an invalid address on purpose and must print
  a decoded exception dump and panic

The boot cases also check the exception round-trip self-test and wait for 300
timer ticks. The `data-abort` case sets a flag word at the base of RAM with
QEMU's `-device loader`, which the kernel reads at boot (`arch_test_flags()`).

Serial output for each case is saved to `build/test-<case>.log`. To record
QEMU's interrupt trace as well, run `python3 tools/run_tests.py --qemu-log`.

## Debugging

```sh
make debug      # terminal 1: QEMU halted, GDB stub on :1234
make gdb        # terminal 2: attach, with breakpoints on _start and kernel_main
```

## Layout

```
arch/arm64/        boot.S, vectors.S, selftest.S, linker.ld,
                   uart.c, cpu.c, traps.c, gic.c, timer.c
arch/arm64/include/asm/   arm64-only headers (system registers, MMIO, addresses)
include/kernel/    portable headers; arch.h is the architecture interface
kernel/            portable kernel code (main, printf, string, clock, panic)
user/              user programs (milestone 5)
tools/             test runner, platform checker, GDB script
docs/DESIGN.md     design decisions and trade-offs
```

Start with `arch/arm64/boot.S`, then `kernel/main.c`. For interrupts, read
`arch/arm64/vectors.S`, then `traps.c`, `gic.c` and `timer.c`.
