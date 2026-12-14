# the first flashed firmware on the free3 (P3): the safety net, the watchdog, idle sleep, a blinking led,
# a software way into the download mode (k1 + k2 held 2 s). the log stays in ram (tools/ac636n/ram.py log)
OBJS-1 += $(OUT)/apps/ac636n-flash-test/main.o \
		  $(OUT)/noxx/malloc.o \
		  $(OUT)/noxx/string.o \
		  $(OUT)/noxx/string-view.o
