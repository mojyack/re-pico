// watchdog (p33 WDT_CON): bits 0-3 timeout, bit 4 enable, bit 5 interrupt instead of reset, bit 6 clear.
// the mask rom's download mode runs it with 4 s.
#pragma once
#include <noxx/int.hpp>

namespace wdt {
// timeout = 1 ms << value
enum class Timeout : u8 {
    S1 = 0xa,
    S8 = 0xd,
};

auto clear() -> void;
auto enable(Timeout timeout) -> void;
// raw WDT_CON, to save and restore the rom's setting
auto get_config() -> u8;
auto set_config(u8 config) -> void;
} // namespace wdt
