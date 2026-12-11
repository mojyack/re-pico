#pragma once
#include <hal/time.hpp>

// TIMER0 counts the 24 MHz crystal (source osc) / 8 from time::init(). the overflow (every 1431 s)
// is counted by its interrupt or by now(), whichever sees the pending bit first.
namespace time {
constexpr auto ticks_per_us = u32(3);

auto init() -> void;
// stop TIMER0 (before ram_entry returns to the rom)
auto deinit() -> void;

// sleep (the idle instruction) until the deadline or an interrupt, at most max_sleep_us. TIMER1 wakes
// the core periodically: an interrupt just before the idle instruction (its event already handled)
// delays the wake-up by up to max_sleep_us. call with interrupts enabled (a masked idle never wakes).
// not in the ram run: idle reset the core in the rom's download mode (pi32v2-isa GAPS.md, FM1).
constexpr auto max_sleep_us = u64(10'000);
auto           sleep_until(u64 deadline) -> void;

struct SleepStats {
    u32 sleeps;
    u64 slept_us;
};
auto sleep_stats() -> SleepStats;
} // namespace time
