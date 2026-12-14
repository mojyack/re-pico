// MM8108-EKH05: stm32u585 + mm8108 halow module
#define CONFIG_SOC_STM32U5 1

// leds
#define CONFIG_LED_FAULT    GPIO_LINE(E, 11) // red
#define CONFIG_LED_ACTIVITY GPIO_LINE(E, 8)  // blue
#define CONFIG_LED_READY    GPIO_LINE(E, 7)  // green

// console on lpuart1 (stlink-v3 virtual com port)
#define CONFIG_UART_TX   GPIO_LINE(C, 1)
#define CONFIG_UART_RX   GPIO_LINE(C, 0)
#define CONFIG_UART_AF   8
#define CONFIG_UART_BAUD 921600

// mm8108 on spi2
#define CONFIG_HALOW           1
#define CONFIG_HALOW_PIN_RESET GPIO_LINE(E, 0)
#define CONFIG_HALOW_PIN_WAKE  GPIO_LINE(D, 0)
#define CONFIG_HALOW_PIN_BUSY  GPIO_LINE(B, 5)
#define CONFIG_HALOW_PIN_IRQ   GPIO_LINE(B, 15)
#define CONFIG_HALOW_PIN_CS    GPIO_LINE(B, 4)
#define CONFIG_HALOW_PIN_SCK   GPIO_LINE(D, 1)
#define CONFIG_HALOW_PIN_MISO  GPIO_LINE(D, 3)
#define CONFIG_HALOW_PIN_MOSI  GPIO_LINE(D, 4)
#define CONFIG_HALOW_SPI_AF    5
// halow firmware store image (make flash, make flash-boot), below it is the firmware
// (MorseMicro/morse-firmware, fetched to var/ by tools/halow/setup.sh)
#define CONFIG_HALOW_FW_STORE_ADDR 0x08040000
#define CONFIG_HALOW_FW            "var/morse-firmware/firmware/mm8108b2-rl.bin"
#define CONFIG_HALOW_BCF           "var/morse-firmware/bcf/morsemicro/bcf_mf15457.bin"
#define CONFIG_HALOW_BCF_COUNTRY   "JP"

#define CONFIG_NET 1

#define CONFIG_APP "shell"

// build the uart bootloader (make flash-boot) and the ram firmware for it (make send)
#define CONFIG_BOOTLOADER 1
