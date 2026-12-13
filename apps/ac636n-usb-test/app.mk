# the usb device on the free3 (P4): cdc-acm with a subset of the freex protocol (fxctl info, echo, reboot,
# download, hid) and hid (the freex report map, k1 types "a"). the ram run takes the usb over from the
# rom (startup::take_over) and ends in the download mode again, the log stays in ram.
OBJS-1 += $(OUT)/apps/ac636n-usb-test/main.o \
		  $(OUT)/apps/keyboard/hid-report.o \
		  $(OUT)/freex/crc.o \
		  $(OUT)/noxx/malloc.o \
		  $(OUT)/noxx/string.o \
		  $(OUT)/noxx/string-view.o
