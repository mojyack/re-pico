# board configuration: make -f make/<soc>.mk CONFIG=configs/<board>
ifeq ($(CONFIG),)
ifneq ($(MAKECMDGOALS),clean)
$(error set CONFIG=configs/<board>)
endif
endif
OUT := build/$(notdir $(CONFIG))

CC      := clang --target=arm-none-eabi
CXX     := clang++ --target=arm-none-eabi
LD      := ld.lld
OBJCOPY := llvm-objcopy

CONFIG_FLAGS := -include $(CONFIG)/config.h -include src/config-defaults.h

CFLAGS += -Oz -nostdinc -Isrc $(CONFIG_FLAGS) -Wundef -ffunction-sections -MMD -MP -flto
CXXFLAGS += $(CFLAGS) -std=c++23 -fno-exceptions -fno-rtti -fno-use-cxa-atexit
LDFLAGS += -nostdlib --gc-sections

# CONFIG_* macros as make variables (string quotes stripped), regenerated and reloaded by make
ifneq ($(CONFIG),)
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

# halow firmware blob

ifeq ($(CONFIG_HALOW),1)
# self-describing store image (src/halow/fw-store.hpp), flashed with the bootloader
$(OUT)/halow-fw-store.bin: tools/generate-halow-fw.py $(CONFIG_HALOW_FW) $(CONFIG_HALOW_BCF)
	mkdir -p $(OUT)
	python3 tools/generate-halow-fw.py $(CONFIG_HALOW_FW) $(CONFIG_HALOW_BCF) $(CONFIG_HALOW_BCF_COUNTRY) $@
endif

# halow s1g regulatory channel tables

REGDB_SRC := ref/mm-iot-cmsis/mmregdb/mmregdb.c

$(addprefix $(OUT)/halow-regdb, .hpp .cpp): tools/generate-halow-regdb.py $(REGDB_SRC)
	mkdir -p $(OUT)
	python3 tools/generate-halow-regdb.py $(REGDB_SRC) $(addprefix $(OUT)/halow-regdb, .hpp .cpp)

$(OUT)/halow/scan.o: src/halow/scan.cpp $(OUT)/halow-regdb.hpp

$(OUT)/halow/connect.o: src/halow/connect.cpp $(OUT)/halow-regdb.hpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# -MMD generated header dependencies
-include $(shell find $(OUT) -type f -name '*.d' 2>/dev/null)
