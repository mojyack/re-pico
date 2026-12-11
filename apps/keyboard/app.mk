# the freex keyboard (subprojects/freex) on the free3: the configuration protocol on usb cdc-acm
# (subprojects/freex/tools: fxctl.py, the web ui), hid reports, keys, leds, the config and state stores
# in the flash. ble and power come later (var/ROADMAP-KEYBOARD.md P5d-P6)
OBJS-1 += $(OUT)/apps/keyboard/main.o \
		  $(OUT)/apps/keyboard/keys.o \
		  $(OUT)/apps/keyboard/leds.o \
		  $(OUT)/apps/keyboard/persist.o \
		  $(OUT)/apps/keyboard/hid-report.o \
		  $(OUT)/freex/crc.o \
		  $(OUT)/freex/hid.o \
		  $(OUT)/freex/engine.o \
		  $(OUT)/freex/lights.o \
		  $(OUT)/freex/blob.o \
		  $(OUT)/freex/store.o \
		  $(OUT)/freex/config.o \
		  $(OUT)/freex/proto.o \
		  $(OUT)/noxx/malloc.o \
		  $(OUT)/noxx/string.o \
		  $(OUT)/noxx/string-view.o
