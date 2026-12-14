# ac636n: copies the core / interrupt / clock / timer registers, the rom's vector table and p33 bytes to
# rom_state (read it with tools/ac636n/ram.py read). changes nothing. needs a config with
# CONFIG_APP "ac636n-rom-state", results in docs/ac636n-rom-state.md
OBJS-1 += $(OUT)/apps/ac636n-rom-state/main.o \
		  $(OUT)/noxx/malloc.o
