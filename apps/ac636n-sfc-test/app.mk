# raw flash access checks in the ram run (make send), results in the log. needs a config with
# CONFIG_APP "ac636n-sfc-test"; with "#define SFC_TEST_SECTOR <addr>" in the config it also erases and
# programs that sector, then writes its contents back
OBJS-1 += $(OUT)/apps/ac636n-sfc-test/main.o \
		  $(OUT)/noxx/malloc.o \
		  $(OUT)/noxx/string.o \
		  $(OUT)/noxx/string-view.o
