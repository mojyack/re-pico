# ac636n pmu checks in the ram run (make send), results in the log: efuse pages, p33 registers, adc
# (vbg, vbat, ldo5v, the free3's slide switch). needs a config with CONFIG_APP "ac636n-power-test"
OBJS-1 += $(OUT)/apps/ac636n-power-test/main.o \
		  $(OUT)/soc/ac636n/hal/adc.o \
		  $(OUT)/soc/ac636n/hal/power.o \
		  $(OUT)/noxx/malloc.o \
		  $(OUT)/noxx/string.o \
		  $(OUT)/noxx/string-view.o
