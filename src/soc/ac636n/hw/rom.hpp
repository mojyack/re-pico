// mask rom functions (addresses in rom.ld)
#pragma once
#include <noxx/int.hpp>

extern "C" {
auto memcpy(void* dest, const void* src, usize size) -> void*;
auto memmove(void* dest, const void* src, usize size) -> void*;
auto memcmp(const void* a, const void* b, usize size) -> int;
auto memset(void* dest, int c, usize size) -> void*;
auto strlen(const char* str) -> usize;

// p33 (power / analog registers, behind a spi), addresses are P3_* of the sdk's power/p33.h
auto p33_tx_1byte(u16 addr, u8 data) -> void;
auto p33_rx_1byte(u16 addr) -> u8;
auto p33_or_1byte(u16 addr, u8 data) -> void;
auto p33_and_1byte(u16 addr, u8 data) -> void;

// clears the watchdog (p33 WDT_CON bit 6)
auto wdt_clr() -> void;

// cli / sti with a nesting counter (the rom's, at 0x31c84)
auto local_irq_disable_rom() -> void;
auto local_irq_enable_rom() -> void;

// usb controller register (musb index), not in the entry list
auto musb_read_usb(u32 index) -> u32;
}
