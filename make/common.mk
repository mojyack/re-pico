# board configuration: make -f make/<soc>.mk CONFIG=configs/<board>
ifneq ($(MAKECMDGOALS),clean)
ifeq ($(CONFIG),)
$(error set CONFIG=configs/<board>)
endif
endif
OUT := build/$(notdir $(CONFIG))

# the soc makefile sets the toolchain (CC, CXX, LD, OBJCOPY) before including this
ifeq ($(origin CXX),default)
$(error make/<soc>.mk must set the toolchain)
endif

CONFIG_FLAGS := -include $(CONFIG)/config.h -include src/config-defaults.h

CFLAGS += -Oz -nostdinc -Isrc $(CONFIG_FLAGS) -DCOOP_FREESTANDING -Wundef -ffunction-sections -MMD -MP -flto
CXXFLAGS += $(CFLAGS) -std=c++23 -fno-exceptions -fno-rtti -fno-use-cxa-atexit
# the p-256 field for speed (2.4-3x -Oz on the AC636N; a pairing waits for the scalar multiplications)
$(OUT)/crypto/p256-field.o: CXXFLAGS += -O2
LDFLAGS += -nostdlib --gc-sections

# CONFIG_* macros as make variables (string quotes stripped), regenerated and reloaded by make
$(OUT)/config.mk: $(CONFIG)/config.h src/config-defaults.h make/common.mk
	mkdir -p $(OUT)
	$(CC) -E -dM -nostdinc $(CONFIG_FLAGS) -x c /dev/null | \
		sed -n -e 's/^#define \(CONFIG_[A-Za-z0-9_]*\) "\(.*\)"$$/\1 := \2/p' -e t \
		       -e 's/^#define \(CONFIG_[A-Za-z0-9_]*\) \(.*\)$$/\1 := \2/p' > $@.tmp
	echo "CONFIG_LOADED := 1" >> $@.tmp
	mv $@.tmp $@

ifneq ($(MAKECMDGOALS),clean)
include $(OUT)/config.mk
endif

# $(call require-config,CONFIG_X): fail unless CONFIG_X is 1 (checked once config.mk is loaded)
require-config = $(if $(CONFIG_LOADED),$(if $(filter 1,$($(1))),,$(error $(CONFIG)/config.h: $(1) must be 1)))

# common rules

.PHONY: clean

clean:
	rm -rf build

$(OUT)/%.bin: $(OUT)/%.elf
	$(OBJCOPY) -O binary $< $@

# linker scripts can use CONFIG_* macros
$(OUT)/%.ld: src/%.ld $(OUT)/config.mk
	mkdir -p $(dir $@)
	$(CC) -E -P -x c -nostdinc $(CONFIG_FLAGS) $< -o $@

$(OUT)/%.o: src/%.cpp
	mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/apps/%.o: apps/%.cpp
	mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# objects of soc independent features
OBJS-$(CONFIG_HALOW) += \
		  $(OUT)/halow/halow.o \
		  $(OUT)/halow/firmware.o \
		  $(OUT)/inflate.o \
		  $(OUT)/freex/crc.o \
		  $(OUT)/halow/host-table.o \
		  $(OUT)/halow/command.o \
		  $(OUT)/halow/yaps.o \
		  $(OUT)/halow/scan.o \
		  $(OUT)/halow/connect.o \
		  $(OUT)/halow/netif.o \
		  $(OUT)/halow-regdb.o \
		  $(OUT)/connect/sae.o \
		  $(OUT)/connect/eapol.o \
		  $(OUT)/crypto/sha256.o \
		  $(OUT)/crypto/hmac-sha256.o \
		  $(OUT)/crypto/kdf.o \
		  $(OUT)/crypto/aes.o \
		  $(OUT)/crypto/aes-cmac.o \
		  $(OUT)/crypto/aes-keywrap.o \
		  $(OUT)/crypto/p256.o \
		  $(OUT)/crypto/p256-field.o
OBJS-$(CONFIG_NET) += \
		  $(OUT)/net/packet.o \
		  $(OUT)/net/ip.o \
		  $(OUT)/net/arp.o \
		  $(OUT)/net/icmp.o \
		  $(OUT)/net/udp.o \
		  $(OUT)/net/dhcp.o \
		  $(OUT)/net/tcp.o \
		  $(OUT)/net/stack.o

# the app adds its objects to OBJS-1
ifneq ($(CONFIG_LOADED),)
include apps/$(CONFIG_APP)/app.mk
endif

# uart bootloader (src/soc/<soc>/boot.cpp): send the ram firmware with make SERIAL=/dev/... send
ifeq ($(CONFIG_BOOTLOADER),1)
# its soc independent objects
BOOT_OBJS := $(OUT)/bootloader.o $(OUT)/inflate.o $(OUT)/freex/crc.o

.PHONY: send
send: $(OUT)/firmware-ram.bin
	@test -n "$(SERIAL)" || { echo "set SERIAL=<port of the bootloader>"; exit 1; }
	python3 tools/uart/send-firmware.py -p $(SERIAL) -b $(CONFIG_UART_BAUD) $<
endif

# halow firmware blob

ifeq ($(CONFIG_HALOW),1)
# self-describing store image (src/halow/fw-store.hpp), flashed with the bootloader
$(OUT)/halow-fw-store.bin: tools/halow/generate-fw.py $(CONFIG_HALOW_FW) $(CONFIG_HALOW_BCF)
	mkdir -p $(OUT)
	python3 tools/halow/generate-fw.py $(CONFIG_HALOW_FW) $(CONFIG_HALOW_BCF) $(CONFIG_HALOW_BCF_COUNTRY) $@
endif

# halow s1g regulatory channel tables

# MorseMicro/mm-iot-cmsis, fetched to var/ by tools/halow/setup.sh
REGDB_SRC := var/mm-iot-cmsis/mmregdb/mmregdb.c

$(addprefix $(OUT)/halow-regdb, .hpp .cpp): tools/halow/generate-regdb.py $(REGDB_SRC)
	mkdir -p $(OUT)
	python3 tools/halow/generate-regdb.py $(REGDB_SRC) $(addprefix $(OUT)/halow-regdb, .hpp .cpp)

# the objects that include it, for the first build (-MMD records it after that)
$(OUT)/halow/scan.o $(OUT)/halow/connect.o $(OUT)/cmd/halow.o: $(OUT)/halow-regdb.hpp

# -MMD generated header dependencies
-include $(shell find $(OUT) -type f -name '*.d' 2>/dev/null)
