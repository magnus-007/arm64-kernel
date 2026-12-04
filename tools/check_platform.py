#!/usr/bin/env python3
"""Check platform.h against the device tree QEMU actually generates.

Asks QEMU to dump its `virt` device tree, decompiles it with dtc, and
compares each device's base address (and RAM size, UART clock) with the
#defines in arch/arm64/include/asm/platform.h.

Standard library only; needs qemu-system-aarch64 and dtc on PATH.
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile


def parse_header(path):
    """Return {NAME: int} for every `#define NAME 0x...` / decimal value."""
    defines = {}
    with open(path) as f:
        for m in re.finditer(r"^#define\s+(\w+)\s+(0x[0-9a-fA-F]+|\d+)\b",
                             f.read(), re.M):
            defines[m.group(1)] = int(m.group(2), 0)
    return defines


def parse_dts(text):
    """Return {node-name: {property: [cells as ints]}} for a flat view of the
    tree. Only properties whose value is a cell list <...> are kept."""
    nodes = {}
    stack = []
    for line in text.splitlines():
        line = line.strip()
        m = re.match(r"^([\w,.\-@]+)\s*\{$", line)
        if m:
            stack.append(m.group(1))
            nodes.setdefault(m.group(1), {})
            continue
        if line == "};":
            if stack:
                stack.pop()
            continue
        m = re.match(r"^([\w,#\-]+)\s*=\s*<([^>]*)>;$", line)
        if m and stack:
            cells = [int(c, 0) for c in m.group(2).split()]
            nodes[stack[-1]][m.group(1)] = cells
    return nodes


def reg_pairs(cells):
    """Split a reg property with 2 address cells + 2 size cells into
    (address, size) tuples — the layout QEMU's virt uses at the top level."""
    out = []
    for i in range(0, len(cells), 4):
        addr = (cells[i] << 32) | cells[i + 1]
        size = (cells[i + 2] << 32) | cells[i + 3]
        out.append((addr, size))
    return out


def find_node(nodes, prefix):
    for name, props in nodes.items():
        if name.startswith(prefix):
            return name, props
    sys.exit("device tree has no node starting with %r" % prefix)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--qemu", default="qemu-system-aarch64")
    parser.add_argument("--header",
                        default="arch/arm64/include/asm/platform.h")
    args = parser.parse_args()

    with tempfile.TemporaryDirectory() as tmp:
        dtb = os.path.join(tmp, "virt.dtb")
        subprocess.run([args.qemu, "-M", "virt,dumpdtb=" + dtb,
                        "-cpu", "cortex-a72", "-m", "128M", "-nographic", "-nic", "none"],
                       check=True, timeout=10, stdin=subprocess.DEVNULL,
                       stdout=subprocess.DEVNULL)
        dts = subprocess.run(["dtc", "-q", "-I", "dtb", "-O", "dts", dtb],
                             check=True, capture_output=True, text=True,
                             timeout=10).stdout

    nodes = parse_dts(dts)
    hdr = parse_header(args.header)

    mem = reg_pairs(find_node(nodes, "memory@")[1]["reg"])[0]
    uart = reg_pairs(find_node(nodes, "pl011@")[1]["reg"])[0]
    gic = reg_pairs(find_node(nodes, "intc@")[1]["reg"])
    clk = find_node(nodes, "apb-pclk")[1]["clock-frequency"][0]

    checks = [
        ("RAM_BASE", mem[0]),
        ("RAM_SIZE", mem[1]),
        ("UART0_BASE", uart[0]),
        ("UART0_CLK_HZ", clk),
        ("GICD_BASE", gic[0][0]),
        ("GICC_BASE", gic[1][0]),
    ]

    failed = 0
    for name, actual in checks:
        expected = hdr.get(name)
        ok = expected == actual
        failed += not ok
        print("%s  %-14s header=%-12s dtb=%s" % (
            "OK  " if ok else "FAIL", name,
            "missing" if expected is None else hex(expected), hex(actual)))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
