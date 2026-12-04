# Makefile for arm64-kernel
#
#   make                 build build/kernel.elf
#   make run             boot in QEMU (entered at EL1). Quit: Ctrl-A then X
#   make run-el2         boot with virtualization on (entered at EL2)
#   make test            boot headless and check the serial output
#   make debug           start QEMU halted, waiting for GDB on :1234
#   make gdb             attach GDB to a `make debug` session
#   make check-platform  verify platform.h against QEMU's device tree
#   make disasm          disassemble the kernel into build/kernel.lst

ARCH := arm64

# Pick the first cross toolchain found; override with CROSS_COMPILE=...
CROSS_COMPILE ?= $(shell for p in aarch64-none-elf- aarch64-elf- aarch64-linux-gnu-; do \
                   command -v $${p}gcc >/dev/null 2>&1 && { echo $$p; break; }; done)
ifeq ($(CROSS_COMPILE),)
$(error No AArch64 cross compiler found (tried aarch64-none-elf-, aarch64-elf-, aarch64-linux-gnu-))
endif

CC      := $(CROSS_COMPILE)gcc
OBJDUMP := $(CROSS_COMPILE)objdump
GDB     ?= $(shell for g in gdb-multiarch aarch64-elf-gdb aarch64-none-elf-gdb; do \
             command -v $$g >/dev/null 2>&1 && { echo $$g; break; }; done)
QEMU    ?= qemu-system-aarch64
PYTHON  ?= python3

BUILD   := build
KERNEL  := $(BUILD)/kernel.elf
LDSCRIPT := arch/$(ARCH)/linker.ld

# Required by the project rules: freestanding C11, no libc, no FP/SIMD regs.
CFLAGS_REQUIRED := -std=c11 -ffreestanding -nostdlib -mgeneral-regs-only \
                   -Wall -Wextra -Werror

# Why each extra flag is here:
#   -mstrict-align       with the MMU off all memory is Device type, where an
#                        unaligned access faults; never let GCC emit one
#   -fno-tree-loop-distribute-patterns
#                        stop GCC turning our memset loop into a memset call
#   -mno-outline-atomics don't call libgcc helpers for atomics (Linux toolchains)
#   -fno-pie             we're linked at a fixed address
#   -fno-omit-frame-pointer  keep x29 frame chain for backtraces
COMMON_FLAGS := -mcpu=cortex-a72 -O2 -g \
                -mstrict-align -fno-tree-loop-distribute-patterns \
                -mno-outline-atomics -fno-pie -fno-stack-protector \
                -fno-omit-frame-pointer -fno-asynchronous-unwind-tables \
                -fno-unwind-tables \
                -Iinclude -Iarch/$(ARCH)/include -MMD -MP

CFLAGS  := $(CFLAGS_REQUIRED) $(COMMON_FLAGS)
ASFLAGS := -ffreestanding -nostdlib -Wall -Wextra -Werror $(COMMON_FLAGS)
LDFLAGS := -nostdlib -static -no-pie -T $(LDSCRIPT) \
           -Wl,--build-id=none -Wl,-Map=$(BUILD)/kernel.map

SRCS := $(wildcard arch/$(ARCH)/*.S arch/$(ARCH)/*.c kernel/*.c) user/programs.S
OBJS := $(patsubst %,$(BUILD)/%.o,$(SRCS))

# User programs: static ELF executables, embedded in the kernel by
# user/programs.S. Their C library reuses the kernel's formatter and
# string routines (built separately, with user flags, under build/u/).
USER_PROGS   := counter primes fault
USER_ELFS    := $(patsubst %,$(BUILD)/user/%.elf,$(USER_PROGS))
USER_LIB_SRC := user/lib/crt0.S user/lib/ulib.c kernel/format.c kernel/string.c
USER_LIB_OBJ := $(patsubst %,$(BUILD)/u/%.o,$(USER_LIB_SRC))
USER_CFLAGS  := $(CFLAGS_REQUIRED) $(COMMON_FLAGS) -Iuser/include
USER_ASFLAGS := $(ASFLAGS) -Iuser/include
USER_LDFLAGS := -nostdlib -static -no-pie -T user/user.ld -Wl,--build-id=none \
                -Wl,-z,max-page-size=4096 -Wl,-s

QEMU_MACHINE ?= virt
QEMU_FLAGS = -M $(QEMU_MACHINE) -cpu cortex-a72 -m 128M -nographic -nic none -kernel $(KERNEL)

.PHONY: all run run-el2 test debug gdb check-platform disasm clean

all: $(KERNEL)

$(KERNEL): $(OBJS) $(LDSCRIPT)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) -lgcc

$(BUILD)/%.c.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

# programs.S .incbin's the user ELF files.
$(BUILD)/user/programs.S.o: $(USER_ELFS)

$(BUILD)/user/%.elf: $(BUILD)/u/user/%.c.o $(USER_LIB_OBJ) user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_LDFLAGS) -o $@ $< $(USER_LIB_OBJ) -lgcc

$(BUILD)/u/%.c.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -c $< -o $@

$(BUILD)/u/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(USER_ASFLAGS) -c $< -o $@

run: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS)

run-el2: QEMU_MACHINE = virt,virtualization=on
run-el2: run

test: $(KERNEL)
	$(PYTHON) tools/run_tests.py --kernel $(KERNEL) --qemu $(QEMU)

debug: $(KERNEL)
	$(QEMU) $(QEMU_FLAGS) -s -S

gdb: $(KERNEL)
	$(GDB) -q -x tools/gdbinit $(KERNEL)

check-platform:
	$(PYTHON) tools/check_platform.py --qemu $(QEMU) --header arch/$(ARCH)/include/asm/platform.h

disasm: $(KERNEL)
	$(OBJDUMP) -d -S $(KERNEL) > $(BUILD)/kernel.lst
	@echo "wrote $(BUILD)/kernel.lst"

clean:
	rm -rf $(BUILD)

USER_MAIN_OBJ := $(patsubst %,$(BUILD)/u/user/%.c.o,$(USER_PROGS))
.SECONDARY: $(USER_MAIN_OBJ)    # keep them: make would delete intermediates

-include $(OBJS:.o=.d) $(USER_LIB_OBJ:.o=.d) $(USER_MAIN_OBJ:.o=.d)
