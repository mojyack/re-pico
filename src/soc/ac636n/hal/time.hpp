#pragma once
#include <hal/time.hpp>

// TIMER0 counts the 24 MHz crystal (source osc) / 8 from time::init(). the overflow (every 1431 s)
// is counted by its interrupt or by now(), whichever sees the pending bit first.
namespace time {
constexpr auto ticks_per_us = u32(3);

auto init() -> void;
// stop TIMER0 (before ram_entry returns to the rom)
auto deinit() -> void;
} // namespace time
