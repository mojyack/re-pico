SOC := rp2040

# toolchain
CC      := clang --target=arm-none-eabi
CXX     := clang++ --target=arm-none-eabi
LD      := ld.lld
OBJCOPY := llvm-objcopy

include make/common.mk
$(call require-config,CONFIG_SOC_RP2040)

.DEFAULT_GOAL := $(OUT)/firmware.uf2

CFLAGS += -mcpu=cortex-m0 -Wno-atomic-alignment -Wno-c99-designator

# firmware objects, shared by flash and ram link variants (boot2 is flash-only)
OBJS-1 += $(OUT)/soc/rp2040/startup.o \
		  $(OUT)/soc/rp2040/atomic.o \
		  $(OUT)/soc/rp2040/system.o \
		  $(OUT)/soc/rp2040/hal/gpio.o \
		  $(OUT)/soc/rp2040/hal/led.o \
		  $(OUT)/soc/rp2040/hal/time.o \
		  $(OUT)/soc/rp2040/hal/uart.o
OBJS-$(CONFIG_USB) += $(OUT)/soc/rp2040/hal/usb.o
OBJS-1 += $(OUT)/soc/rp2040/hw/rom.o \
		  $(OUT)/coop/runner.o \
		  $(OUT)/noxx/malloc.o \
		  $(OUT)/noxx/string.o \
		  $(OUT)/noxx/string-view.o \
		  $(OUT)/abi.o \
		  $(OUT)/console.o \
		  $(OUT)/serial.o \
		  $(OUT)/split.o

# firmware images

# flash variant
$(OUT)/firmware.elf: $(OUT)/soc/rp2040/link.ld $(OUT)/soc/rp2040/boot2.o $(OBJS-1)
	$(LD) $(LDFLAGS) -T $^ -o $@

ifeq ($(CONFIG_BOOTLOADER),1)
# ram variant (downloaded to SRAM by the bootloader)
$(OUT)/firmware-ram.elf: $(OUT)/soc/rp2040/link-ram.ld $(OBJS-1)
	$(LD) $(LDFLAGS) -T $^ -o $@

# bootloader
$(OUT)/boot.elf: $(OUT)/soc/rp2040/link-boot.ld \
				 $(OUT)/soc/rp2040/boot2.o \
				 $(OUT)/soc/rp2040/boot.o \
				 $(OUT)/soc/rp2040/system.o \
				 $(OUT)/soc/rp2040/atomic.o \
				 $(OUT)/soc/rp2040/hal/gpio.o \
				 $(OUT)/soc/rp2040/hal/led.o \
				 $(OUT)/soc/rp2040/hal/time.o \
				 $(OUT)/soc/rp2040/hal/uart.o \
				 $(OUT)/soc/rp2040/hal/usb.o \
				 $(OUT)/soc/rp2040/hw/rom.o \
				 $(OUT)/coop/runner.o \
				 $(OUT)/noxx/string.o \
				 $(OUT)/noxx/string-view.o \
				 $(OUT)/abi.o \
				 $(OUT)/console.o \
				 $(OUT)/inflate.o \
				 $(OUT)/serial.o
	$(LD) $(LDFLAGS) -T $^ -o $@
endif

# flash images carry the boot2 crc and are packed into uf2
$(OUT)/%-crc.bin: $(OUT)/%.bin
	tools/crc/crc $< $@

$(OUT)/%.uf2: $(OUT)/%-crc.bin
	python tools/uf2/utils/uf2conv.py -b 0x10000000 -f 0xe48bff56 -c $< -o $@

# custom commands
.PHONY: flash

# flash firmware
flash: $(OUT)/firmware.uf2
	picotool load -x $<

ifeq ($(CONFIG_BOOTLOADER),1)
# flash bootloader
.PHONY: flash-boot
flash-boot: $(OUT)/boot.uf2
	picotool load -x $<
endif
