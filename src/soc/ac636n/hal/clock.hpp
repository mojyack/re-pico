// clocks: left as uboot (flash) or the mask rom (ram run) set them, measured against the crystal
#pragma once
#include <noxx/int.hpp>

namespace clock {
// the lsb clock (the peripherals' bus: timers with source 0, spi), measured once against TIMER0 (osc)
auto lsb_hz() -> u32;
} // namespace clock
