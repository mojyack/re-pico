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

# apps too large for a ram image (AC636N_FLASH_ONLY := 1 in their app.mk) build the flashed firmware
.DEFAULT_GOAL := $(if $(AC636N_FLASH_ONLY),$(OUT)/app.bin,$(OUT)/firmware-ram.elf)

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

OBJS-1 += $(OUT)/soc/ac636n/system.o \
		  $(OUT)/soc/ac636n/irq.o \
		  $(OUT)/soc/ac636n/boot.o \
		  $(OUT)/soc/ac636n/hal/clock.o \
		  $(OUT)/soc/ac636n/hal/gpio.o \
		  $(OUT)/soc/ac636n/hal/led.o \
		  $(OUT)/soc/ac636n/hal/led-chain.o \
		  $(OUT)/soc/ac636n/hal/time.o \
		  $(OUT)/soc/ac636n/hal/wdt.o \
		  $(OUT)/soc/ac636n/hal/flash.o
OBJS-$(CONFIG_USB) += $(OUT)/soc/ac636n/hal/usb.o \
		  $(OUT)/usb/device.o

# ram image, run in the mask rom's download mode
$(OUT)/firmware-ram.elf: $(OUT)/soc/ac636n/link-ram.ld $(OUT)/soc/ac636n/startup.o $(OBJS-1)
	$(LD) $(LDFLAGS) -T $^ $(BUILTINS) -o $@

# the linker scripts include rom.ld
$(OUT)/soc/ac636n/link-ram.ld $(OUT)/soc/ac636n/link-flash.ld: src/soc/ac636n/rom.ld

# flashed firmware (CONFIG_AC636N_FLASH): calls between the flash (0x1e00000), ram and the rom reach
# through the 32 MiB wrap, which ld.lld reports as out of range (tools/ac636n-lldlink.py)
$(OUT)/firmware-flash.elf: $(OUT)/soc/ac636n/link-flash.ld $(OUT)/soc/ac636n/startup-flash.o $(OBJS-1) tools/ac636n-lldlink.py
	$(call require-config,CONFIG_AC636N_FLASH)
	python3 tools/ac636n-lldlink.py $(LD) $(LDFLAGS) -T $(filter-out %.py,$^) $(BUILTINS) -o $@

$(OUT)/app.bin: $(OUT)/firmware-flash.elf tools/ac636n-elf2app.py
	python3 tools/ac636n-elf2app.py $< $@

# the bank-1 image from a dump of the device (header, chip key, cfg_tool.bin, resources):
# make image DUMP=<full flash dump>
.PHONY: image
image: $(OUT)/app.bin
	@test -n "$(DUMP)" || { echo "set DUMP=<flash dump of the device>"; exit 1; }
	python3 tools/ac636n-mkimage.py --dump $(DUMP) --app $< -o $(OUT)/image

# run the ram image: make DEVICE=/dev/sdX send (the rom's usb msd "UBOOT1.00", needs root)
JLUT ?= /tmp/re-pico/jlut
PYTHON ?= /tmp/re-pico/venv/bin/python3
.PHONY: send
send: $(if $(AC636N_FLASH_ONLY),,$(OUT)/firmware-ram.elf)
	@test -z "$(AC636N_FLASH_ONLY)" || { echo "$(CONFIG_APP) runs from the flash only (make flash)"; exit 1; }
	@test -n "$(DEVICE)" || { echo "set DEVICE=<block device of the mask rom download mode>"; exit 1; }
	doas env PYTHONDONTWRITEBYTECODE=1 JLUT=$(JLUT) $(PYTHON) tools/ac636n-ram.py --device $(DEVICE) run $(OUT)/firmware-ram.elf

# the log of the flashed firmware's last boot, from the download mode: make DEVICE=/dev/sdX log
.PHONY: log
log: $(OUT)/firmware-flash.elf
	@test -n "$(DEVICE)" || { echo "set DEVICE=<block device of the mask rom download mode>"; exit 1; }
	doas env PYTHONDONTWRITEBYTECODE=1 JLUT=$(JLUT) $(PYTHON) tools/ac636n-ram.py --device $(DEVICE) log $<

# write the flashed firmware (docs/ac636n-flash.md): make DEVICE=/dev/sdX FLASH_DIR=<backups and plan> flash
.PHONY: flash
flash: $(OUT)/app.bin
	@test -n "$(DEVICE)" || { echo "set DEVICE=<block device of the mask rom download mode>"; exit 1; }
	@test -n "$(FLASH_DIR)" || { echo "set FLASH_DIR=<directory for the backups and the plan, kept>"; exit 1; }
	JLUT=$(JLUT) PYTHON=$(PYTHON) tools/ac636n-flash.sh $(DEVICE) $< $(CONFIG_AC636N_VM_START) $(FLASH_DIR)
