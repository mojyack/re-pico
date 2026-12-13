// a ws2812-type led chain (CONFIG_AC636N_LED_CHAIN): data on PC5 driven by SPI1 (its "B" pins,
// IOMAP CON1 bit 4) with dma, one spi byte per led bit (0x7c = 1, 0x60 = 0, msb first, ~5-8 MHz),
// power switched by CONFIG_AC636N_LED_CHAIN_POWER. bytes in wire order (g, r, b per led), always
// the whole chain (CONFIG_AC636N_LED_CHAIN_COUNT): leds that got no frame after power-up show garbage.
// the stock firmware's set-up (hanlinyue-freex DESIGN.md §10.1).
#pragma once
#include <noxx/int.hpp>

namespace led_chain {
constexpr auto max_leds = 8;

// power on and send the frame (count * 3 bytes; leds past count dark), blocks while the dma runs (< 0.5 ms)
auto send(const u8* grb, usize count) -> void;
// dark, power off
auto off() -> void;
} // namespace led_chain
