# ble bring-up in the ram run (make send): connectable advertising, a connection as the peripheral and a
# small gatt server, watched from a host (btmon, bluetoothctl). the run takes the usb over from the rom and
# ends in the download mode (read the log with tools/ac636n/ram.py log). needs a config with CONFIG_APP
# "ac636n-ble-test"
OBJS-1 += $(OUT)/apps/ac636n-ble-test/main.o \
		  $(OUT)/soc/ac636n/hal/bt-rf.o \
		  $(OUT)/soc/ac636n/hal/ble.o \
		  $(OUT)/ble/host.o \
		  $(OUT)/ble/sec.o \
		  $(OUT)/ble/smp.o \
		  $(OUT)/crypto/p256.o \
		  $(OUT)/crypto/p256-field.o \
		  $(OUT)/soc/ac636n/hal/rng.o \
		  $(OUT)/crypto/sha256.o \
		  $(OUT)/crypto/hmac-sha256.o \
		  $(OUT)/crypto/hmac-drbg.o \
		  $(OUT)/crypto/aes.o \
		  $(OUT)/crypto/aes-cmac.o \
		  $(OUT)/soc/ac636n/hal/adc.o \
		  $(OUT)/apps/keyboard/ble-store.o \
		  $(OUT)/apps/keyboard/store-flash.o \
		  $(OUT)/freex/crc.o \
		  $(OUT)/freex/store.o \
		  $(OUT)/noxx/malloc.o \
		  $(OUT)/noxx/string.o \
		  $(OUT)/noxx/string-view.o
