# the freex keyboard (subprojects/freex) on the free3: the configuration protocol on usb cdc-acm
# (subprojects/freex/tools: fxctl.py, the web ui), hid reports, keys, leds, the config and state stores
# in the flash, power (usb power, charger, battery, slide switch, usb rest, soft-off), ble (hid over gatt,
# the protocol on the vendor service, slots, bonds). from the flash only (make builds app.bin; make flash): the
# ram image (112 KiB) had no room left for the heap since p-256 was made fast, main.cpp has no ram run path
AC636N_FLASH_ONLY := 1
OBJS-1 += $(OUT)/apps/keyboard/main.o \
		  $(OUT)/apps/keyboard/keys.o \
		  $(OUT)/apps/keyboard/leds.o \
		  $(OUT)/apps/keyboard/persist.o \
		  $(OUT)/apps/keyboard/power.o \
		  $(OUT)/soc/ac636n/hal/adc.o \
		  $(OUT)/soc/ac636n/hal/power.o \
		  $(OUT)/apps/keyboard/hid-report.o \
		  $(OUT)/apps/keyboard/bt.o \
		  $(OUT)/apps/keyboard/ble-store.o \
		  $(OUT)/apps/keyboard/store-flash.o \
		  $(OUT)/soc/ac636n/hal/bt-rf.o \
		  $(OUT)/soc/ac636n/hal/ble.o \
		  $(OUT)/soc/ac636n/hal/rng.o \
		  $(OUT)/ble/host.o \
		  $(OUT)/ble/sec.o \
		  $(OUT)/ble/smp.o \
		  $(OUT)/crypto/p256.o \
		  $(OUT)/crypto/p256-field.o \
		  $(OUT)/crypto/aes.o \
		  $(OUT)/crypto/aes-cmac.o \
		  $(OUT)/crypto/sha256.o \
		  $(OUT)/crypto/hmac-sha256.o \
		  $(OUT)/crypto/hmac-drbg.o \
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
