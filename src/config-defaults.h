// defaults and sanity checks of the board configuration (configs/<board>/config.h).
// force-included into every source after config.h.
// feature flags are always defined to 0 or 1, test them with #if, not #ifdef.
#pragma once

// soc
#ifndef CONFIG_SOC_STM32U5
#define CONFIG_SOC_STM32U5 0
#endif
#ifndef CONFIG_SOC_RP2040
#define CONFIG_SOC_RP2040 0
#endif
#if CONFIG_SOC_STM32U5 + CONFIG_SOC_RP2040 != 1
#error "select exactly one CONFIG_SOC_*"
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

// halow (mm8108 over spi)
#ifndef CONFIG_HALOW
#define CONFIG_HALOW 0
#endif
#if CONFIG_HALOW
#if !CONFIG_SOC_STM32U5
#error "CONFIG_HALOW is only supported on stm32u5"
#endif
#if !defined(CONFIG_HALOW_FW_STORE_ADDR) || !defined(CONFIG_HALOW_FW) || !defined(CONFIG_HALOW_BCF) || !defined(CONFIG_HALOW_BCF_COUNTRY)
#error "CONFIG_HALOW requires CONFIG_HALOW_FW_STORE_ADDR, CONFIG_HALOW_FW, CONFIG_HALOW_BCF and CONFIG_HALOW_BCF_COUNTRY"
#endif
#endif

// ip stack over halow
#ifndef CONFIG_NET
#define CONFIG_NET 0
#endif
#if CONFIG_NET && !CONFIG_HALOW
#error "CONFIG_NET requires CONFIG_HALOW"
#endif
