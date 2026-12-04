#!/usr/bin/env python3
"""Boot the kernel in QEMU and check its serial output.

Each test case boots QEMU headless and waits for a list of expected lines,
which must appear in order. Output from concurrently running user programs
interleaves differently from run to run, so a case can also list lines that
must appear somewhere ("expect_anywhere") and regular expressions some line
must match ("expect_regex"); both are checked once the ordered list is done.
A case fails if:
  * QEMU prints a forbidden pattern (e.g. a kernel panic),
  * QEMU exits before every expected line has appeared, or
  * the timeout expires.

The full serial output of each case is saved to build/test-<name>.log.
Pass --qemu-log to also record QEMU's interrupt/guest-error trace.

Standard library only; works with Python 3.9+.
"""

import argparse
import os
import re
import selectors
import subprocess
import sys
import time

BANNER = "arm64-kernel v1.0"


def boot_lines(entry_el):
    """Lines every boot must print, in order."""
    return [
        BANNER,
        "[boot] entered at EL%d, now running at EL1" % entry_el,
        "[boot] CPU: Cortex-A72",
        "[test] kprintf: -42 42 0xdeadbeef CAFE [    7] [7    ] [-0007] k ok %",
        "[test] kprintf: -9000000000 fedcba9876543210 0x40080000",
        '[test] ksnprintf: "truncate-me-123" len=17',
        "[trap] exception vectors installed at 0x",
        "[test] brk round trip: x0-x30 preserved, handler result returned in x0",
        "[mmu] on: 39-bit VA, 4 KiB pages; kernel text R-X 0x40080000-",
        "[mem] page allocator: ",
        "[gic] GICv2 at 0x8000000/0x8010000",
    ]


def milestone_lines():
    """Lines printed by the init thread's checks, milestone by milestone.
    The kernel panics if a check fails, so each "OK" line is meaningful."""
    return [
        # 2: exceptions, GIC, timer
        "[timer] virtual timer at 100 Hz",
        "[timer] 100 Hz tick OK: sleep(500 ms) took",
        "[boot] milestone 2 OK",
        # 3: threads
        "[sched] preemption OK: 3 busy threads finished without yielding",
        "[sched] sleep/join OK: woke in order 20 40 60 ms",
        "[boot] milestone 3 OK",
        # 4: memory
        "[mem] page allocator OK",
        "[mem] address spaces OK: VA 0x80000000 reads 0xaaaa0000aaaa0000 "
        "in one space and 0xbbbb0000bbbb0000 in the other",
        "[boot] milestone 4 OK",
        # 5: user mode (lines printed by init, so their order is fixed)
        "[proc] started pid 8 (counter)",
        "[proc] started pid 9 (counter)",
        "[proc] started pid 10 (primes)",
        "[proc] started pid 11 (fault)",
        "[proc] pid 8 (counter) exited with status 0",
        "[proc] pid 9 (counter) exited with status 0",
        "[proc] pid 10 (primes) exited with status 33860",
        "[proc] pid 11 (fault) exited with status -1",
        "[proc] all processes reaped, no pages leaked",
        "[boot] milestone 5 OK",
    ]


# Printed by the user programs themselves, in an order that varies.
USER_LINES = [
    "[user 8] counter: step 1 of 3",
    "[user 8] counter: step 3 of 3",
    "[user 9] counter: step 1 of 3",
    "[user 9] counter: step 3 of 3",
    "[user 10] primes: found 33860",
    "[user 11] fault: write() from kernel memory returned -14",
    "[proc] pid 11 (fault) killed: data abort from lower EL "
    "(permission fault, level 3), write at 0x40080000",
]

USER_REGEX = [
    # The CPU-bound program must have been preempted at EL0 at least once.
    r"\(primes\) exited with status 33860, preempted [1-9]\d* times",
]


# Store a word at the base of RAM before boot (see asm/platform.h):
# magic 0x7e57 in the top half, TESTF_* flags in the bottom half.
def test_flags(flags):
    return ["-device", "loader,addr=0x40000000,data=0x%08x,data-len=4"
            % (0x7e570000 | flags)]


TESTF_DATA_ABORT = 1 << 0


CASES = [
    {
        "name": "boot-el1",
        "machine": "virt",
        "expect": boot_lines(1) + milestone_lines(),
        "expect_anywhere": USER_LINES,
        "expect_regex": USER_REGEX,
    },
    {
        # virtualization=on starts the CPU at EL2; boot.S must drop to EL1.
        "name": "boot-el2",
        "machine": "virt,virtualization=on",
        "expect": boot_lines(2) + milestone_lines(),
        "expect_anywhere": USER_LINES,
        "expect_regex": USER_REGEX,
    },
    {
        # Four CPUs: the banner must still be printed exactly once.
        "name": "boot-smp4",
        "machine": "virt",
        "extra": ["-smp", "4"],
        "expect": boot_lines(1) + milestone_lines(),
        "expect_anywhere": USER_LINES,
        "expect_once": [BANNER],
    },
    {
        # A deliberate data abort must produce a decoded register dump and a
        # panic, so here the panic is expected rather than forbidden.
        "name": "data-abort",
        "machine": "virt",
        "extra": test_flags(TESTF_DATA_ABORT),
        "expect": boot_lines(1) + [
            "[test] reading an invalid address on purpose",
            "*** Unhandled exception: Synchronous (EL1h) ***",
            "EC=0x25 (data abort, same EL)",
            "FSC=0x06 (translation fault, level 2), read",
            "FAR_EL1  = 0x0000000000000010",
            "SPSR_EL1 = ",
            "x30 = ",
            "PANIC: unhandled synchronous exception",
        ],
        # The fault comes before threads start; nothing after it may run.
        "forbidden": ["[boot] milestone 2 OK"],
    },
]

# Any of these in the output fails the case immediately, unless the case
# gives its own "forbidden" list.
FORBIDDEN = ["PANIC", "Unhandled exception"]


def qemu_command(args, case):
    cmd = [
        args.qemu,
        "-M", case["machine"],
        "-cpu", "cortex-a72",
        "-m", "128M",
        "-nographic",
        "-nic", "none",     # no NIC: avoids needing its boot ROM
        "-kernel", args.kernel,
    ]
    cmd += case.get("extra", [])
    if args.qemu_log:
        log = os.path.join(args.build_dir, "qemu-%s.log" % case["name"])
        cmd += ["-d", "int,guest_errors", "-D", log]
    return cmd


def run_case(args, case):
    """Run one case. Returns (passed, reason, output)."""
    proc = subprocess.Popen(
        qemu_command(args, case),
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    sel = selectors.DefaultSelector()
    sel.register(proc.stdout, selectors.EVENT_READ)

    expect = list(case["expect"])
    output = ""
    pending = ""        # bytes after the last newline, not yet a full line
    deadline = time.monotonic() + args.timeout
    result = None

    try:
        while result is None:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                result = (False, "timeout after %ss, still waiting for: %r"
                          % (args.timeout, expect[0]))
                break
            if not sel.select(timeout=min(remaining, 0.2)):
                continue
            chunk = os.read(proc.stdout.fileno(), 4096)
            if not chunk:
                result = (False, "QEMU exited (code %s), still waiting for: %r"
                          % (proc.wait(), expect[0]))
                break
            text = chunk.decode("utf-8", errors="replace").replace("\r", "")
            output += text
            pending += text

            # Match complete lines only, so a line split across reads is
            # never checked half-way through.
            *lines, pending = pending.split("\n")
            for line in lines:
                for bad in case.get("forbidden", FORBIDDEN):
                    if bad in line:
                        result = (False, "forbidden output: %r" % line)
                if result is None and expect and expect[0] in line:
                    expect.pop(0)
                if result is None and not expect:
                    # Give stray output (e.g. a duplicate banner from a
                    # secondary CPU) a moment to show up before stopping.
                    time.sleep(args.settle)
                    output += read_available(proc)
                    result = (True, "ok")
                    break
    finally:
        proc.kill()
        proc.wait()
        sel.close()

    passed, reason = result
    if passed:
        for line in case.get("expect_once", []):
            count = output.count(line)
            if count != 1:
                passed, reason = False, "%r printed %d times" % (line, count)
        for line in case.get("expect_anywhere", []):
            if line not in output:
                passed, reason = False, "never printed: %r" % line
        for pattern in case.get("expect_regex", []):
            if not re.search(pattern, output):
                passed, reason = False, "no line matches: %r" % pattern
    return passed, reason, output


def read_available(proc):
    """Read whatever output is already buffered, without blocking."""
    sel = selectors.DefaultSelector()
    sel.register(proc.stdout, selectors.EVENT_READ)
    data = b""
    while sel.select(timeout=0):
        chunk = os.read(proc.stdout.fileno(), 4096)
        if not chunk:
            break
        data += chunk
    sel.close()
    return data.decode("utf-8", errors="replace").replace("\r", "")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--kernel", default="build/kernel.elf")
    parser.add_argument("--qemu", default="qemu-system-aarch64")
    parser.add_argument("--build-dir", default="build")
    parser.add_argument("--timeout", type=float, default=10.0,
                        help="seconds per case (default 10)")
    parser.add_argument("--settle", type=float, default=0.3,
                        help="seconds to keep reading after the last match")
    parser.add_argument("--qemu-log", action="store_true",
                        help="record -d int,guest_errors to build/qemu-<case>.log")
    parser.add_argument("cases", nargs="*", help="case names (default: all)")
    args = parser.parse_args()

    selected = [c for c in CASES if not args.cases or c["name"] in args.cases]
    if not selected:
        sys.exit("no matching test cases")

    failures = 0
    for case in selected:
        start = time.monotonic()
        passed, reason, output = run_case(args, case)
        elapsed = time.monotonic() - start

        log = os.path.join(args.build_dir, "test-%s.log" % case["name"])
        with open(log, "w") as f:
            f.write(output)

        status = "PASS" if passed else "FAIL"
        print("%s  %-12s %5.2fs  %s" % (status, case["name"], elapsed,
                                         "" if passed else reason))
        if not passed:
            failures += 1
            print("      serial output saved to %s; last lines:" % log)
            for line in output.strip().splitlines()[-10:]:
                print("      | " + line)

    print("%d/%d passed" % (len(selected) - failures, len(selected)))
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
