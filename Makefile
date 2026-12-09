# Top-level build for the bare-metal software.
#
#   make hello              build apps/hello for RV32 (default)
#   make hello XLEN=64      build for RV64
#   make vp                 build RISC-V VP++ (release)
#   make run-hello          run apps/hello on the VP (VNC on port 5900)
#
# Toolchain prefix: auto-detected (Arch: riscv64-elf-, course toolchain: riscv64-unknown-elf-),
# override with CROSS=...

XLEN ?= 32

ifeq ($(origin CROSS), undefined)
  ifneq ($(shell command -v riscv64-elf-gcc 2>/dev/null),)
    CROSS := riscv64-elf-
  else ifneq ($(shell command -v riscv64-unknown-elf-gcc 2>/dev/null),)
    CROSS := riscv64-unknown-elf-
  else
    CROSS := riscv64-elf-
  endif
endif

CC      := $(CROSS)gcc
OBJDUMP := $(CROSS)objdump
SIZE    := $(CROSS)size

ifeq ($(XLEN),32)
  MARCH := rv32imafdc_zicsr_zifencei
  # The Arch Linux toolchain only ships an rv32imafc/ilp32f newlib; the course
  # toolchain also has rv32imafdc/ilp32d. Pick the best available ABI.
  ifneq ($(shell $(CC) -print-multi-lib 2>/dev/null | grep -c '^rv32imafdc/ilp32d'),0)
    MABI ?= ilp32d
  else
    MABI ?= ilp32f
  endif
  VP    := linux32-sc-vp
else ifeq ($(XLEN),64)
  MARCH := rv64imafdc_zicsr_zifencei
  MABI  := lp64d
  VP    := linux64-sc-vp
else
  $(error XLEN must be 32 or 64)
endif

BUILD   := build/rv$(XLEN)
VP_DIR  := third_party/riscv-vp-plusplus
VP_BIN  := $(VP_DIR)/vp/build/bin

ARCHFLAGS := -march=$(MARCH) -mabi=$(MABI) -mcmodel=medany
CFLAGS    := $(ARCHFLAGS) -O2 -g -std=gnu11 -Wall -Wextra -ffunction-sections -fdata-sections -Ibsp
ASFLAGS   := $(ARCHFLAGS) -g -Ibsp
# (recursive '=' so that $@ is expanded per target)
LDFLAGS    = $(ARCHFLAGS) -nostartfiles -nostdlib -T bsp/link.ld -Wl,--gc-sections -Wl,--no-warn-rwx-segments \
             -Wl,-Map=$@.map
LDLIBS    := -Wl,--start-group -lc -lm -lgcc -Wl,--end-group

BSP_SRCS  := bsp/crt0.S bsp/bsp.c bsp/syscalls.c
BSP_OBJS  := $(patsubst %,$(BUILD)/%.o,$(BSP_SRCS))

HELLO_OBJS := $(BUILD)/apps/hello/main.c.o

.PHONY: all hello vp run-hello clean disasm-hello

all: hello

hello: $(BUILD)/hello.elf

$(BUILD)/hello.elf: $(BSP_OBJS) $(HELLO_OBJS) bsp/link.ld
	$(CC) $(LDFLAGS) -o $@ $(BSP_OBJS) $(HELLO_OBJS) $(LDLIBS)
	$(SIZE) $@

$(BUILD)/%.c.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -c -o $@ $<

$(BUILD)/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -MMD -c -o $@ $<

disasm-hello: $(BUILD)/hello.elf
	$(OBJDUMP) -d $< > $(BUILD)/hello.dis

vp:
	scripts/build-vp.sh

run-hello: $(BUILD)/hello.elf
	scripts/run-vp.sh --xlen $(XLEN) $<

clean:
	rm -rf build

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)
