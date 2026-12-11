// MM8108-EKH05: stm32u585 + mm8108 halow module
#define CONFIG_SOC_STM32U5 1

#define CONFIG_HALOW 1
// halow firmware store image (make flash, make flash-boot), below it is the firmware
#define CONFIG_HALOW_FW_STORE_ADDR  0x08040000
#define CONFIG_HALOW_FW             "ref/morse-firmware/firmware/mm8108b2-rl.bin"
#define CONFIG_HALOW_BCF            "ref/morse-firmware/bcf/morsemicro/bcf_mf15457.bin"
#define CONFIG_HALOW_BCF_COUNTRY    "JP"

#define CONFIG_NET 1
