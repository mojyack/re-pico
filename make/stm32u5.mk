SOC := stm32u5

include make/common.mk
$(call require-config,CONFIG_SOC_STM32U5)

.DEFAULT_GOAL := $(OUT)/firmware.bin

CFLAGS += -mcpu=cortex-m33 -mfloat-abi=soft -I$(OUT) -Wno-c99-designator

# UART bootloader download settings (see src/soc/stm32u5/boot.cpp, tools/send-firmware.py)
SERIAL ?= /dev/ttyACM0

# firmware objects, shared by flash and ram link variants
OBJS-1 += $(OUT)/soc/stm32u5/startup.o \
		  $(OUT)/soc/stm32u5/system.o \
		  $(OUT)/soc/stm32u5/hal/gpio.o \
		  $(OUT)/soc/stm32u5/hal/led.o \
		  $(OUT)/soc/stm32u5/hal/time.o \
		  $(OUT)/soc/stm32u5/hal/uart.o \
		  $(OUT)/soc/stm32u5/hal/spi.o \
		  $(OUT)/soc/stm32u5/hal/rng.o \
		  $(OUT)/coop/runner.o \
		  $(OUT)/noxx/malloc.o \
		  $(OUT)/noxx/string.o \
		  $(OUT)/noxx/string-view.o \
		  $(OUT)/abi.o \
		  $(OUT)/console.o \
		  $(OUT)/inflate.o \
		  $(OUT)/serial.o \
		  $(OUT)/split.o
OBJS-$(CONFIG_HALOW) += $(OUT)/soc/stm32u5/halow.o

all: $(OUT)/firmware.bin

# firmware images

# flash variant
$(OUT)/firmware.elf: $(OUT)/soc/stm32u5/link.ld $(OBJS-1)
	$(LD) $(LDFLAGS) -T $^ -o $@

# ram variant
$(OUT)/firmware-ram.elf: $(OUT)/soc/stm32u5/link-ram.ld $(OBJS-1)
	$(LD) $(LDFLAGS) -T $^ -o $@

# bootloader
$(OUT)/boot.elf: $(OUT)/soc/stm32u5/link-boot.ld \
				 $(OUT)/soc/stm32u5/boot.o \
				 $(OUT)/soc/stm32u5/system.o \
				 $(OUT)/soc/stm32u5/hal/gpio.o \
				 $(OUT)/soc/stm32u5/hal/led.o \
				 $(OUT)/soc/stm32u5/hal/time.o \
				 $(OUT)/soc/stm32u5/hal/uart.o \
				 $(OUT)/coop/runner.o \
				 $(OUT)/noxx/string-view.o \
				 $(OUT)/noxx/string.o \
				 $(OUT)/abi.o \
				 $(OUT)/console.o \
				 $(OUT)/inflate.o \
				 $(OUT)/serial.o
	$(LD) $(LDFLAGS) -T $^ -o $@

# custom commands
.PHONY: flash flash-boot send

# halow firmware store, written along with the firmware or the bootloader
ifeq ($(CONFIG_HALOW),1)
flash flash-boot: flash-halow-fw-store

.PHONY: flash-halow-fw-store
flash-halow-fw-store: $(OUT)/halow-fw-store.bin
	st-flash write $< $(CONFIG_HALOW_FW_STORE_ADDR)
endif

# flash firmware
flash: $(OUT)/firmware.bin
	st-flash --reset write $< 0x08000000

# flash bootloader
flash-boot: $(OUT)/boot.bin
	st-flash --reset write $< 0x08000000

send: $(OUT)/firmware-ram.bin
	python3 tools/send-firmware.py -p $(SERIAL) -b $(CONFIG_UART_BAUD) $<
