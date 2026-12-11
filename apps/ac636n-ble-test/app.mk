# ble bring-up in the ram run (make send): radio init and non-connectable advertising for a few seconds,
# watched from a host (btmon / bluetoothctl scan on). needs a config with CONFIG_APP "ac636n-ble-test"
OBJS-1 += $(OUT)/apps/ac636n-ble-test/main.o \
		  $(OUT)/soc/ac636n/hal/bt-rf.o \
		  $(OUT)/noxx/malloc.o \
		  $(OUT)/noxx/string.o \
		  $(OUT)/noxx/string-view.o
