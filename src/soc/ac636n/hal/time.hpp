#pragma once
#include <hal/time.hpp>

// TIMER0 counts the 24 MHz crystal (source osc) / 8 from time::init(). the overflow (every 1431 s)
// is counted by its interrupt or by now(), whichever sees the pending bit first.
namespace time {
constexpr auto ticks_per_us = u32(3);

auto init() -> void;
// stop TIMER0 (before ram_entry returns to the rom; irq::restore() puts its vector back)
auto deinit() -> void;

// sleep (the idle instruction) until the deadline or an interrupt. an interrupt
// that wakes a task (an ExtEvent) must call wake(): one just before the idle instruction (after the
// runner looked at its events) would otherwise be seen only at the deadline. call with interrupts
// enabled (a masked idle never wakes). at most 1 s. not in the ram run: idle reset the core in the rom's
// download mode (pi32v2-isa GAPS.md, FM1).
auto sleep_until(u64 deadline) -> void;
// from an interrupt handler: the sleep in progress or the next one ends at once
auto wake() -> void;

struct SleepStats {
    u32 sleeps;
    u64 slept_us;
};
auto sleep_stats() -> SleepStats;
} // namespace time
