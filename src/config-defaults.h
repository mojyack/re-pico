// defaults and sanity checks of the board configuration (configs/<board>/config.h).
// force-included into every source after config.h.
// feature flags are always defined to 0 or 1, test them with #if, not #ifdef.
#pragma once

// optional values (pins, addresses) are tested with #if defined(...)

// soc
#ifndef CONFIG_SOC_STM32U5
#define CONFIG_SOC_STM32U5 0
#endif
#ifndef CONFIG_SOC_RP2040
#define CONFIG_SOC_RP2040 0
#endif
#ifndef CONFIG_SOC_AC636N
#define CONFIG_SOC_AC636N 0
#endif
#if CONFIG_SOC_STM32U5 + CONFIG_SOC_RP2040 + CONFIG_SOC_AC636N != 1
#error "select exactly one CONFIG_SOC_*"
#endif

// app (apps/<CONFIG_APP>)
#if !defined(CONFIG_APP)
#error "CONFIG_APP is required"
#endif

// uart bootloader (src/soc/<soc>/boot.cpp), the firmware is downloaded to ram with make send
#ifndef CONFIG_BOOTLOADER
#define CONFIG_BOOTLOADER 0
#endif

#if CONFIG_BOOTLOADER && CONFIG_SOC_AC636N
#error "CONFIG_BOOTLOADER is not supported on ac636n (the mask rom download mode is used)"
#endif

// ac636n: the flashed firmware (make image, make flash), with the safety net of src/soc/ac636n/boot.hpp
#ifndef CONFIG_AC636N_FLASH
#define CONFIG_AC636N_FLASH 0
#endif
#if CONFIG_AC636N_FLASH && !CONFIG_SOC_AC636N
#error "CONFIG_AC636N_FLASH is for ac636n"
#endif
#if CONFIG_AC636N_FLASH && (!defined(CONFIG_AC636N_PINR_KEY) || !defined(CONFIG_AC636N_BOOT_KEY) || !defined(CONFIG_AC636N_VM_START))
#error "CONFIG_AC636N_FLASH requires CONFIG_AC636N_PINR_KEY, CONFIG_AC636N_BOOT_KEY and CONFIG_AC636N_VM_START"
#endif

// the crystal's load capacitors (WLA_CON8, 0..15 each side), the sdk's clk_init_osc_cap() of the board
#ifndef CONFIG_AC636N_OSC_CAP
#define CONFIG_AC636N_OSC_CAP 10
#endif

#ifndef CONFIG_AC636N_LED_CHAIN
#define CONFIG_AC636N_LED_CHAIN 0
#endif
#if CONFIG_AC636N_LED_CHAIN && (!defined(CONFIG_AC636N_LED_CHAIN_POWER) || !defined(CONFIG_AC636N_LED_CHAIN_COUNT))
#error "CONFIG_AC636N_LED_CHAIN requires CONFIG_AC636N_LED_CHAIN_POWER and CONFIG_AC636N_LED_CHAIN_COUNT"
#endif

// console uart
#ifndef CONFIG_UART
#define CONFIG_UART 0
#endif
#if (CONFIG_SOC_STM32U5 || CONFIG_SOC_RP2040) && !CONFIG_UART
#error "CONFIG_UART is required on stm32u5 and rp2040 (the console and the bootloader use it)"
#endif
#if CONFIG_UART && CONFIG_SOC_AC636N
#error "CONFIG_UART is not supported on ac636n yet"
#endif
#if CONFIG_UART && (!defined(CONFIG_UART_TX) || !defined(CONFIG_UART_RX) || !defined(CONFIG_UART_BAUD))
#error "CONFIG_UART requires CONFIG_UART_TX, CONFIG_UART_RX and CONFIG_UART_BAUD"
#endif
#if CONFIG_UART && CONFIG_SOC_STM32U5 && !defined(CONFIG_UART_AF)
#error "CONFIG_UART_AF is required on stm32u5"
#endif

// usb device
#ifndef CONFIG_USB
#define CONFIG_USB 0
#endif
#ifndef CONFIG_USB_CDC
#define CONFIG_USB_CDC 0
#endif
#if CONFIG_USB_CDC && !CONFIG_USB
#error "CONFIG_USB_CDC requires CONFIG_USB"
#endif
#ifndef CONFIG_USB_HID
#define CONFIG_USB_HID 0
#endif
#if CONFIG_USB_HID && !CONFIG_USB
#error "CONFIG_USB_HID requires CONFIG_USB"
#endif
#ifndef CONFIG_USB_SERIAL
#define CONFIG_USB_SERIAL 0
#endif
#if CONFIG_USB_SERIAL && !CONFIG_USB
#error "CONFIG_USB_SERIAL requires CONFIG_USB"
#endif
#if CONFIG_USB && CONFIG_SOC_STM32U5
#error "CONFIG_USB is not supported on stm32u5"
#endif
#if CONFIG_USB && (!defined(CONFIG_USB_VID) || !defined(CONFIG_USB_PID) || !defined(CONFIG_USB_MANUFACTURER) || !defined(CONFIG_USB_PRODUCT))
#error "CONFIG_USB requires CONFIG_USB_VID, CONFIG_USB_PID, CONFIG_USB_MANUFACTURER and CONFIG_USB_PRODUCT"
#endif

// ble host (src/ble/host.cpp): log lines to the console
#ifndef CONFIG_BLE_LOG
#define CONFIG_BLE_LOG 0
#endif

// halow (mm8108 over spi)
#ifndef CONFIG_HALOW
#define CONFIG_HALOW 0
#endif
#if CONFIG_HALOW
#if !CONFIG_SOC_STM32U5
#error "CONFIG_HALOW is only supported on stm32u5"
#endif
#if !defined(CONFIG_HALOW_PIN_RESET) || !defined(CONFIG_HALOW_PIN_WAKE) || !defined(CONFIG_HALOW_PIN_BUSY) || !defined(CONFIG_HALOW_PIN_IRQ) || \
    !defined(CONFIG_HALOW_PIN_CS) || !defined(CONFIG_HALOW_PIN_SCK) || !defined(CONFIG_HALOW_PIN_MISO) || !defined(CONFIG_HALOW_PIN_MOSI) ||    \
    !defined(CONFIG_HALOW_SPI_AF)
#error "CONFIG_HALOW requires CONFIG_HALOW_PIN_* and CONFIG_HALOW_SPI_AF"
#endif
#if !defined(CONFIG_HALOW_FW_STORE_ADDR) || !defined(CONFIG_HALOW_FW) || !defined(CONFIG_HALOW_BCF) || !defined(CONFIG_HALOW_BCF_COUNTRY)
#error "CONFIG_HALOW requires CONFIG_HALOW_FW_STORE_ADDR, CONFIG_HALOW_FW, CONFIG_HALOW_BCF and CONFIG_HALOW_BCF_COUNTRY"
#endif
#endif

// ip stack
#ifndef CONFIG_NET
#define CONFIG_NET 0
#endif
#if CONFIG_HALOW && !CONFIG_NET
#error "CONFIG_HALOW requires CONFIG_NET (the halow driver is a net::NetIf)"
#endif
