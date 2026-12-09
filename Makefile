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

# Guest code generation (Phase 8). ISA_EXT is appended to -march (e.g. _zba_zbb_zbs; the VP implements
# Zba/Zbb/Zbs), OPT is the optimisation level of the Quake build. VARIANT=name builds to build/rv<XLEN>-name
# so that variants can be compared side by side.
ISA_EXT ?= _zba_zbb_zbs
OPT     ?= -O3
VARIANT ?=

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
  MARCH := rv32imafdc_zicsr_zifencei$(ISA_EXT)
  # The Arch Linux toolchain only ships an rv32imafc/ilp32f newlib; the course
  # toolchain also has rv32imafdc/ilp32d. Pick the best available ABI.
  ifneq ($(shell $(CC) -print-multi-lib 2>/dev/null | grep -c '^rv32imafdc/ilp32d'),0)
    MABI ?= ilp32d
  else
    MABI ?= ilp32f
  endif
  VP    := linux32-sc-vp
else ifeq ($(XLEN),64)
  MARCH := rv64imafdc_zicsr_zifencei$(ISA_EXT)
  MABI  := lp64d
  VP    := linux64-sc-vp
else
  $(error XLEN must be 32 or 64)
endif

# FASTMATH=0: link newlib's libm floor/ceil/sqrt instead of apps/quake/fastmath.c (for comparisons);
# that build goes to build/rv<XLEN>-libm/
FASTMATH ?= 1
BUILD   := build/rv$(XLEN)$(if $(filter 0,$(FASTMATH)),-libm)$(if $(filter 0,$(FASTRENDER)),-ref)$(if $(VARIANT),-$(VARIANT))
VP_DIR  := third_party/riscv-vp-plusplus
VP_BIN  := $(VP_DIR)/vp/build/bin

ARCHFLAGS := -march=$(MARCH) -mabi=$(MABI) -mcmodel=medany
CFLAGS    := $(ARCHFLAGS) -O2 -g -std=gnu11 -Wall -Wextra -ffunction-sections -fdata-sections -Ibsp
ASFLAGS   := $(ARCHFLAGS) -g -Ibsp
# (recursive '=' so that $@ is expanded per target)
LDFLAGS    = $(ARCHFLAGS) -nostartfiles -nostdlib -T bsp/link.ld -Wl,--gc-sections -Wl,--no-warn-rwx-segments \
             -Wl,-Map=$@.map
LDLIBS    := -Wl,--start-group -lc -lm -lgcc -Wl,--end-group

BSP_SRCS  := bsp/crt0.S bsp/bsp.c bsp/syscalls.c bsp/mramfs.c bsp/trap.c
BSP_OBJS  := $(patsubst %,$(BUILD)/%.o,$(BSP_SRCS))

HELLO_OBJS := $(BUILD)/apps/hello/main.c.o

# ---- Quake (quakegeneric engine + our platform layer) ----
QG_DIR    := third_party/quakegeneric/source
# engine objects as listed in quakegeneric's makefile, without sys_null (replaced by apps/quake/sys_vp.c)
QG_ENGINE := $(filter-out sys_null.o,$(shell sed -n '/^OBJS =/,/^$$/p' $(QG_DIR)/makefile \
               | tr -d '\\' | tr ' \t' '\n\n' | grep 'OBJEXT' | sed 's/$$(OBJEXT)/.o/'))
# Modified copies of engine files in apps/quake/engine/ replace the originals (Phase 8 in plan.md):
#   d_scan.c, r_surf.c   faster inner loops (bit-exact); FASTRENDER=0 uses the original files for comparisons
#   vid_null.c           run-time resolution (-qgres)
#   d_edge.c, d_surf.c   span unit hooks (-qgspan)
FASTRENDER ?= 1
QG_FAST_FILES := d_scan.c r_surf.c
QG_OVERRIDE := $(filter-out $(if $(filter 0,$(FASTRENDER)),$(QG_FAST_FILES)),$(notdir $(wildcard apps/quake/engine/*.c)))
QG_SRCS   := $(patsubst %.o,$(QG_DIR)/%.c,$(filter-out $(QG_OVERRIDE:.c=.o),$(QG_ENGINE))) \
             $(addprefix apps/quake/engine/,$(QG_OVERRIDE))
QUAKE_SRCS := apps/quake/qg_vp.c apps/quake/sys_vp.c apps/quake/spanunit.c $(if $(filter 0,$(FASTMATH)),,apps/quake/fastmath.c)
QUAKE_OBJS := $(patsubst %,$(BUILD)/%.o,$(QG_SRCS) $(QUAKE_SRCS))
# legacy code: no strict aliasing, common symbols, no warnings for the engine itself
# -ffp-contract=off: no fused multiply-add, so that the span unit (C++ on the host) computes bit-exactly
# the same texture coordinates as the engine's C code
QUAKE_CFLAGS := $(ARCHFLAGS) $(OPT) -g -std=gnu99 -fno-strict-aliasing -fcommon -ffunction-sections \
                -fdata-sections -ffp-contract=off -Ibsp -Iapps/quake -I$(QG_DIR)

# rebuild everything when the compiler flags change (OPT, ISA_EXT, FASTMATH, ...)
FLAGS_STAMP := $(BUILD)/.flags
FLAGS_NOW   := $(CC) $(CFLAGS) | $(QUAKE_CFLAGS) | $(QG_MATH_DEFS) | $(ASFLAGS)
$(FLAGS_STAMP): FORCE
	@mkdir -p $(dir $@)
	@echo '$(FLAGS_NOW)' | cmp -s - $@ || echo '$(FLAGS_NOW)' > $@
FORCE:

.PHONY: FORCE all hello quake mathtest run-mathtest vp run-hello run-quake clean disasm-hello data-shareware data-full

all: hello quake

hello: $(BUILD)/hello.elf

$(BUILD)/hello.elf: $(BSP_OBJS) $(HELLO_OBJS) bsp/link.ld
	$(CC) $(LDFLAGS) -o $@ $(BSP_OBJS) $(HELLO_OBJS) $(LDLIBS)
	$(SIZE) $@

# fastmath.c compiled with fm_ prefixes, compared bit by bit with newlib's libm on the VP
MATHTEST_OBJS := $(BUILD)/apps/mathtest/main.c.o $(BUILD)/apps/mathtest/fastmath_fm.o
FM_RENAME := -Dfloor=fm_floor -Dceil=fm_ceil -Dsqrt=fm_sqrt -Dfloorf=fm_floorf -Dceilf=fm_ceilf -Dsqrtf=fm_sqrtf

mathtest: $(BUILD)/mathtest.elf

$(BUILD)/apps/mathtest/fastmath_fm.o: apps/quake/fastmath.c $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -fno-builtin $(FM_RENAME) -c -o $@ $<

$(BUILD)/mathtest.elf: $(BSP_OBJS) $(MATHTEST_OBJS) bsp/link.ld
	$(CC) $(LDFLAGS) -o $@ $(BSP_OBJS) $(MATHTEST_OBJS) $(LDLIBS)

run-mathtest: $(BUILD)/mathtest.elf
	scripts/run-vp.sh --xlen $(XLEN) --fast $< --vnc-port 5960

quake: $(BUILD)/quake.elf

$(BUILD)/quake.elf: $(BSP_OBJS) $(QUAKE_OBJS) bsp/link.ld
	$(CC) $(LDFLAGS) -o $@ $(BSP_OBJS) $(QUAKE_OBJS) $(LDLIBS)
	$(SIZE) $@

# FASTMATH=1: the engine calls the hardware-double sin/cos of apps/quake/fastmath.c
QG_MATH_DEFS := $(if $(filter 0,$(FASTMATH)),,-Dsin=qg_sin -Dcos=qg_cos)

$(BUILD)/$(QG_DIR)/%.c.o: $(QG_DIR)/%.c $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(QUAKE_CFLAGS) $(QG_MATH_DEFS) -w -MMD -c -o $@ $<

$(BUILD)/apps/quake/engine/%.c.o: apps/quake/engine/%.c $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(QUAKE_CFLAGS) $(QG_MATH_DEFS) -w -MMD -c -o $@ $<

$(BUILD)/apps/quake/%.c.o: apps/quake/%.c $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(QUAKE_CFLAGS) -Wall -MMD -c -o $@ $<

$(BUILD)/%.c.o: %.c $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -c -o $@ $<

$(BUILD)/%.S.o: %.S $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -MMD -c -o $@ $<

disasm-hello: $(BUILD)/hello.elf
	$(OBJDUMP) -d $< > $(BUILD)/hello.dis

vp:
	scripts/build-vp.sh

run-hello: $(BUILD)/hello.elf
	scripts/run-vp.sh --xlen $(XLEN) $<

# ---- game data images (QVFS, mapped into the MRAM) ----
# Paths to the original game files; override on the command line if needed.
QUAKE_FULL      ?= $(HOME)/Games/Heroic/Quake/Id1
# The shareware PAK0.PAK (v1.06) is byte-identical to the PAK0.PAK of the full version,
# so the full version's directory is used if no separate shareware directory exists.
QUAKE_SHAREWARE ?= $(if $(wildcard $(HOME)/Games/Quake-Shareware/ID1/PAK0.PAK),$(HOME)/Games/Quake-Shareware/ID1,$(QUAKE_FULL))
# extra command line for Quake (stored as quake.args in the image)
QUAKE_ARGS      ?=

data-shareware: build/data/shareware.img
data-full: build/data/full.img

build/data/shareware.img: scripts/mkimage.py
	@mkdir -p $(dir $@)
	scripts/mkimage.py $@ id1/pak0.pak=$(QUAKE_SHAREWARE)/PAK0.PAK 'quake.args=@$(QUAKE_ARGS)'

build/data/full.img: scripts/mkimage.py
	@mkdir -p $(dir $@)
	scripts/mkimage.py $@ id1/pak0.pak=$(QUAKE_FULL)/PAK0.PAK id1/pak1.pak=$(QUAKE_FULL)/PAK1.PAK \
		'quake.args=@$(QUAKE_ARGS)'

# GAME=shareware|full ; the image is always regenerated (the VP modifies it)
# QUANTUM=<ns>: TLM global quantum (VP default 10 ns; 100000 gives ~5x faster simulation)
# VP_ARGS=...: extra VP options, e.g. VP_ARGS='--vnc-port 5901'
GAME ?= shareware
run-quake: $(BUILD)/quake.elf
	@rm -f build/data/$(GAME).img
	$(MAKE) --no-print-directory build/data/$(GAME).img QUAKE_ARGS='$(QUAKE_ARGS)'
	scripts/run-vp.sh --xlen $(XLEN) --fast --mram build/data/$(GAME).img $< $(if $(QUANTUM),--tlm-global-quantum $(QUANTUM)) $(VP_ARGS)

clean:
	rm -rf build

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)
