// p33: power / analog registers behind a spi, accessed through the mask rom's functions.
// addresses are P3_* of the sdk's include_lib/driver/cpu/br25/asm/power/p33.h
#pragma once
#include "../hw/rom.hpp"

namespace p33 {
namespace reg {
constexpr auto wdt_con  = u16(0x80);
constexpr auto pinr_con = u16(0x94);
} // namespace reg

inline auto read(const u16 addr) -> u8 {
    return p33_rx_1byte(addr);
}

inline auto write(const u16 addr, const u8 data) -> void {
    p33_tx_1byte(addr, data);
}

inline auto set_bits(const u16 addr, const u8 bits) -> void {
    p33_or_1byte(addr, bits);
}

inline auto clear_bits(const u16 addr, const u8 bits) -> void {
    p33_and_1byte(addr, u8(~bits));
}
} // namespace p33
