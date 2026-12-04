# arm64-kernel

A small, readable bare-metal kernel for 64-bit ARM (AArch64), written in C and
assembly and run on QEMU's `virt` machine.

The aim is a kernel you can read in an afternoon. It should still be
correct. In about 3,500 lines it boots from EL2 or EL1, handles exceptions and
interrupts (GICv2, generic timer), runs preemptively scheduled kernel threads,
turns on the MMU with per-section permissions, and runs several isolated
user programs at EL0 that talk to it through `svc` system calls. One of them
deliberately touches kernel memory and is killed while the rest carry on.
Every feature is checked by an automated boot test in CI.

## Status

| Milestone | What | State |
|---|---|---|
| 1 | Boot, EL2→EL1 drop, PL011 UART, `kprintf` | ✅ done |
| 2 | Exception vectors, GICv2, 100 Hz generic timer | ✅ done |
| 3 | Kernel threads, preemptive round-robin scheduler | ✅ done |
| 4 | Page allocator, 4 KB page tables, MMU, per-process address spaces | ✅ done |
| 5 | EL0 user processes, ELF loader, `svc` syscalls | ✅ done |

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
qemu-system-aarch64 -M virt -cpu cortex-a72 -m 128M -nographic -nic none -kernel build/kernel.elf
```

## Sample output

A full boot under `make run-el2`. The `[user N]` lines come from programs
running at EL0, and their order varies from run to run.

```
========================================
  arm64-kernel v1.0 (AArch64, QEMU virt)
========================================
[boot] entered at EL2, now running at EL1
[boot] CPU: Cortex-A72 (MIDR_EL1=0x410fd083)
[boot] counter frequency: 62500000 Hz
[test] kprintf: -42 42 0xdeadbeef CAFE [    7] [7    ] [-0007] k ok %
[test] kprintf: -9000000000 fedcba9876543210 0x40080000
[test] ksnprintf: "truncate-me-123" len=17
[trap] exception vectors installed at 0x40080800
[test] brk round trip: x0-x30 preserved, handler result returned in x0
[mmu] on: 39-bit VA, 4 KiB pages; kernel text R-X 0x40080000-0x40085000, rodata R-- to 0x4008e000, data RW- to 0x4009d000
[mem] page allocator: 32611 free pages (130444 KiB) at 0x4009d000-0x48000000
[gic] GICv2 at 0x8000000/0x8010000: 288 interrupt IDs, enabled
[timer] virtual timer at 100 Hz (625000 counter ticks per period)
[timer] 100 Hz tick OK: sleep(500 ms) took 50 ticks, 501 ms
[boot] milestone 2 OK
[sched] preemption OK: 3 busy threads finished without yielding (6 context switches)
[sched] sleep/join OK: woke in order 20 40 60 ms, exit statuses returned by join
[boot] milestone 3 OK
[mem] page allocator OK: single and contiguous pages, zeroed, all freed
[mem] address spaces OK: VA 0x80000000 reads 0xaaaa0000aaaa0000 in one space and 0xbbbb0000bbbb0000 in the other
[boot] milestone 4 OK
[proc] started pid 8 (counter)
[proc] started pid 9 (counter)
[proc] started pid 10 (primes)
[proc] started pid 11 (fault)
[user 8] counter: step 1 of 3
[user 10] primes: counting primes below 400000
[user 11] fault: write() from kernel memory returned -14
[user 11] fault: now storing to kernel memory at 0x40080000
[proc] pid 11 (fault) killed: data abort from lower EL (permission fault, level 3), write at 0x40080000, pc 0x8000007c
[user 8] counter: step 2 of 3
[user 9] counter: step 1 of 3
[user 8] counter: step 3 of 3
[user 9] counter: step 2 of 3
[user 9] counter: step 3 of 3
[proc] pid 8 (counter) exited with status 0, preempted 0 times
[proc] pid 9 (counter) exited with status 0, preempted 1 times
[user 10] primes: found 33860
[proc] pid 10 (primes) exited with status 33860, preempted 5 times
[proc] pid 11 (fault) exited with status -1, preempted 0 times
[proc] all processes reaped, no pages leaked
[boot] milestone 5 OK
[boot] all milestones passed; idling
```

An unexpected exception *in the kernel* prints a decoded dump and panics.
This is the `data-abort` test, a deliberate near-NULL read:

```
*** Unhandled exception: Synchronous (EL1h) ***
  ESR_EL1  = 0x0000000096000006  EC=0x25 (data abort, same EL), IL=1, ISS=0x0000006
            FSC=0x06 (translation fault, level 2), read
  ELR_EL1  = 0x000000004008114c  (faulting/return address)
  FAR_EL1  = 0x0000000000000010  (fault address; valid for aborts)
  SPSR_EL1 = 0x00000000600003c5  (EL1h, DAIF=DAIF)
  ...
PANIC: unhandled synchronous exception
```

## Testing

`make test` runs `tools/run_tests.py`. Each case boots QEMU headless and
waits for a list of lines that must appear in order. The kernel checks itself
and panics if a check fails, so every `... OK` line means something. Output
from the concurrent user programs varies in order, so those lines only have to
appear somewhere, and a regex checks that the CPU-bound program was really
preempted at EL0. A case fails on a timeout (10 s by default), on early QEMU
exit, or on forbidden output such as `PANIC`.

- `boot-el1`: default machine, kernel entered at EL1; all five milestones
- `boot-el2`: `virtualization=on`, so the kernel enters at EL2 and must drop to EL1
- `boot-smp4`: four CPUs; the banner must appear exactly once
- `data-abort`: the kernel reads address `0x10` on purpose and must print a
  decoded exception dump and panic. The runner sets a flag word at the base
  of RAM with QEMU's `-device loader`, and the kernel reads it at boot
  (`arch_test_flags()`).

What the boot cases check, by milestone:

| | Check |
|---|---|
| 2 | `brk` round trip preserves x0–x30; `sleep(500 ms)` takes 50 ticks of the 100 Hz timer |
| 3 | three threads that never yield all finish (only possible with preemption); sleepers wake in deadline order; `join` returns exit statuses |
| 4 | allocator accounting; the same VA reads different data in two address spaces; teardown frees every page |
| 5 | four processes run concurrently; `write()` of a kernel pointer returns `-EFAULT`; a store to kernel memory kills only that process; exit statuses; no leaked pages |

Serial output for each case is saved to `build/test-<case>.log`. To record
QEMU's interrupt trace as well, run `python3 tools/run_tests.py --qemu-log`.

## Debugging

```sh
make debug      # terminal 1: QEMU halted, GDB stub on :1234
make gdb        # terminal 2: attach, with breakpoints on _start and kernel_main
```

## Layout

```
arch/arm64/        boot.S       entry, EL2->EL1 drop, stack, .bss
                   vectors.S    exception vectors, trap frame, entering EL0
                   switch.S     thread context switch
                   selftest.S   exception round-trip test
                   mmu.c        page tables, MMU, address spaces
                   traps.c      exception dispatch, dumps, user faults
                   gic.c, timer.c, uart.c, cpu.c, thread.c, linker.ld
arch/arm64/include/asm/   arm64-only headers (system registers, MMU, trap frame)
include/kernel/    portable headers; arch.h is the architecture interface
kernel/            portable code: main, thread (scheduler), page (allocator),
                   proc, elf, syscall, selftest, clock, panic, printf/format
user/              user programs (counter, primes, fault), crt0 and C library,
                   user.ld, programs.S (embeds them in the kernel)
tools/             test runner, platform checker, GDB script
docs/DESIGN.md     design decisions and trade-offs, milestone by milestone
```

Suggested reading order:

1. `arch/arm64/boot.S`, then `kernel/main.c`
2. `arch/arm64/vectors.S`, then `traps.c`, `gic.c`, `timer.c`
3. `arch/arm64/switch.S`, then `kernel/thread.c`
4. `arch/arm64/mmu.c`, then `kernel/page.c`
5. `kernel/proc.c`, `kernel/elf.c`, `kernel/syscall.c`, then `user/`
