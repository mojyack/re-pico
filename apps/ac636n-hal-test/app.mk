# ac636n hal checks in the ram run (make send), results in the log. needs a config with
# CONFIG_APP "ac636n-hal-test" (expected output in docs/ac636n-rom-state.md)
OBJS-1 += $(OUT)/apps/ac636n-hal-test/main.o \
		  $(OUT)/noxx/malloc.o \
		  $(OUT)/noxx/string.o \
		  $(OUT)/noxx/string-view.o
