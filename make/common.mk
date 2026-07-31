CC      := clang --target=arm-none-eabi
CXX     := clang++ --target=arm-none-eabi
LD      := ld.lld
OBJCOPY := llvm-objcopy

CFLAGS += -Oz -nostdinc -Isrc -ffunction-sections -MMD -MP -flto
CXXFLAGS += $(CFLAGS) -std=c++23 -fno-exceptions -fno-rtti -fno-use-cxa-atexit
LDFLAGS += -nostdlib --gc-sections

# common rules

.PHONY: clean

clean:
	rm -rf build

$(OUT)/%.bin: $(OUT)/%.elf
	$(OBJCOPY) -O binary $< $@

$(OUT)/%.o: src/%.cpp
	mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# halow firmware blob

FW_ELF      := ref/morse-firmware/firmware/mm8108b2-rl.bin
BCF_ELF     := ref/morse-firmware/bcf/morsemicro/bcf_mf15457.bin
BCF_COUNTRY := JP

# self-describing store image (src/halow/fw-store.hpp), flashed with the bootloader
$(OUT)/halow-fw-store.bin: tools/generate-halow-fw.py $(FW_ELF) $(BCF_ELF)
	mkdir -p $(OUT)
	python3 tools/generate-halow-fw.py $(FW_ELF) $(BCF_ELF) $(BCF_COUNTRY) $@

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
