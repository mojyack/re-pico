// watchdog (p33 WDT_CON): bits 0-3 timeout, bit 4 enable, bit 5 interrupt instead of reset, bit 6 clear.
// the mask rom's download mode runs it with 4 s.
#pragma once
#include <noxx/int.hpp>

namespace wdt {
// timeout = 1 ms << value
enum class Timeout : u8 {
    Ms1   = 0x0,
    Ms16  = 0x4,
    Ms256 = 0x8,
    S1    = 0xa,
    S2    = 0xb,
    S4    = 0xc,
    S8    = 0xd,
    S16   = 0xe,
    S32   = 0xf,
};

auto clear() -> void;
auto enable(Timeout timeout) -> void;
auto disable() -> void;
// raw WDT_CON, to save and restore the rom's setting
auto get_config() -> u8;
auto set_config(u8 config) -> void;
} // namespace wdt
