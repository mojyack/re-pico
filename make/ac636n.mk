SOC := ac636n

# toolchain: github.com/jvitkauskas/pi32v2-llvm (23.1.7-2)
PI32V2  ?= ref/pi32v2-llvm-23.1.7-2
CC      := $(PI32V2)/bin/clang --target=pi32v2
CXX     := $(PI32V2)/bin/clang++ --target=pi32v2
LD      := $(PI32V2)/bin/ld.lld
OBJCOPY := $(PI32V2)/bin/llvm-objcopy
BUILTINS := $(PI32V2)/lib/clang/23/lib/pi32v2/libclang_rt.builtins.a

include make/common.mk
$(call require-config,CONFIG_SOC_AC636N)

.DEFAULT_GOAL := $(OUT)/firmware-ram.elf

# the fork emits wrong code without a diagnostic in these cases (hanlinyue-freex sessions/024/fork-issues.md),
# keep all of them:
# - no -enable-ipra: drops the save of rets in functions that make calls (they return into themselves)
# - no inlining at link time: the inliner ignores sections (ram code inlined into flash code)
# - no switch lookup tables: they go to .rodata (flash), read by ram code
# - functions in ram sections must also be noinline in the sources (the compile-time inliner has the same issue)
NO_SWITCH_TABLES := -mllvm -switch-to-lookup=false
CFLAGS += -mcpu=r3 $(NO_SWITCH_TABLES)
LDFLAGS += --plugin-opt=mcpu=r3 \
		   -mllvm=-switch-to-lookup=false \
		   -mllvm=-cgscc-inline-replay=/dev/null \
		   -mllvm=-cgscc-inline-replay-fallback=NeverInline \
		   -mllvm=-cgscc-inline-replay-scope=Module

OBJS-1 += $(OUT)/soc/ac636n/startup.o \
		  $(OUT)/soc/ac636n/system.o \
		  $(OUT)/soc/ac636n/irq.o \
		  $(OUT)/soc/ac636n/hal/gpio.o \
		  $(OUT)/soc/ac636n/hal/led.o \
		  $(OUT)/soc/ac636n/hal/time.o \
		  $(OUT)/soc/ac636n/hal/wdt.o

# ram image, run in the mask rom's download mode
$(OUT)/firmware-ram.elf: $(OUT)/soc/ac636n/link-ram.ld $(OBJS-1)
	$(LD) $(LDFLAGS) -T $^ $(BUILTINS) -o $@

# the linker script includes rom.ld
$(OUT)/soc/ac636n/link-ram.ld: src/soc/ac636n/rom.ld

# run the ram image: make DEVICE=/dev/sdX send (the rom's usb msd "UBOOT1.00", needs root)
JLUT ?= /tmp/re-pico/jlut
PYTHON ?= /tmp/re-pico/venv/bin/python3
.PHONY: send
send: $(OUT)/firmware-ram.elf
	@test -n "$(DEVICE)" || { echo "set DEVICE=<block device of the mask rom download mode>"; exit 1; }
	doas env PYTHONDONTWRITEBYTECODE=1 JLUT=$(JLUT) $(PYTHON) tools/ac636n-ram.py --device $(DEVICE) run $<
