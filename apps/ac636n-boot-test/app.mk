# ac636n safety net checks in the ram run (make send), results in the log. needs a config with
# CONFIG_APP "ac636n-boot-test" and AC636N_BOOT_TEST_* (apps/ac636n-boot-test/main.cpp)
OBJS-1 += $(OUT)/apps/ac636n-boot-test/main.o \
		  $(OUT)/noxx/malloc.o \
		  $(OUT)/noxx/string.o \
		  $(OUT)/noxx/string-view.o
