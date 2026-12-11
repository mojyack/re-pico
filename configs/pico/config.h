// Raspberry Pi Pico
#define CONFIG_SOC_RP2040 1

// on-board led
#define CONFIG_LED_FAULT    GPIO_LINE(25)
#define CONFIG_LED_ACTIVITY GPIO_LINE(25)

// console on uart0, switched to usb cdc when configured
#define CONFIG_UART      1
#define CONFIG_UART_TX   GPIO_LINE(0)
#define CONFIG_UART_RX   GPIO_LINE(1)
#define CONFIG_UART_BAUD 921600

#define CONFIG_USB              1
#define CONFIG_USB_CDC          1
#define CONFIG_USB_VID          0x2e8a // raspberry pi
#define CONFIG_USB_PID          0x000a // pico cdc
#define CONFIG_USB_MANUFACTURER "mojyack"
#define CONFIG_USB_PRODUCT      "re-pico CDC"

#define CONFIG_APP "shell"

// build the uart bootloader (make flash-boot) and the ram firmware for it (make send)
#define CONFIG_BOOTLOADER 1
