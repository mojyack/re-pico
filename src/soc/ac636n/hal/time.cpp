#include "time.hpp"
#include "../hw/timer.hpp"
#include "../irq.hpp"

namespace time {
namespace {
// TIMERx CON (the sdk's irflt.c, handshake_timer.c; sources and dividers measured)
constexpr auto con_mode_count = u32(1);      // bits 0-1: 1 = count up to PRD
constexpr auto con_source_osc = u32(2 << 2); // bits 2-3: 0 = lsb (sys), 2 = osc 24 MHz, 3 = 18 MHz
constexpr auto con_div8       = u32(5 << 4); // bits 4-7: 0 1, 1 4, 2 16, 3 64, 4 2, 5 8, 6 32, 7 128 (+8: * 256)
constexpr auto con_clear      = u32(1 << 14);
constexpr auto con_pending    = u32(1 << 15);

constexpr auto max_sleep_us = u64(1'000'000);

volatile auto high = u32(0); // overflows of TIMER0

// call with interrupts disabled
auto count_overflow() -> void {
    auto& t = TIMER0_REGS;
    if(t.con & con_pending) {
        t.con |= con_clear;
        high = high + 1;
    }
}

[[gnu::interrupt]] auto timer0_isr() -> void {
    count_overflow();
}

auto          stats            = SleepStats();
auto          timer1_installed = false;
volatile auto woken            = false; // wake() since the last sleep ended

[[gnu::interrupt]] auto timer1_isr() -> void {
    TIMER1_REGS.con |= con_clear;
}
} // namespace

auto init() -> void {
    auto& t = TIMER0_REGS;
    t.con   = con_clear;
    t.cnt   = 0;
    t.prd   = 0xffff'ffff;
    high    = 0;
    irq::install(irq::index::timer0, 0, timer0_isr);
    t.con = con_mode_count | con_source_osc | con_div8;
}

auto deinit() -> void {
    TIMER0_REGS.con = con_clear;
}

auto now() -> u64 {
    const auto lock = irq::Lock();
    count_overflow();
    auto low = TIMER0_REGS.cnt;
    // wrapped after the check above
    if(TIMER0_REGS.con & con_pending) {
        count_overflow();
        low = TIMER0_REGS.cnt;
    }
    return (u64(high) << 32 | low) / ticks_per_us;
}

auto sleep_until(const u64 deadline) -> void {
    const auto start = now();
    if(deadline <= start) {
        return;
    }
    const auto wait = deadline - start < max_sleep_us ? deadline - start : max_sleep_us;
    auto&      t    = TIMER1_REGS;
    t.con           = con_clear;
    t.cnt           = 0;
    t.prd           = u32(wait * ticks_per_us);
    if(!timer1_installed) {
        irq::install(irq::index::timer1, 0, timer1_isr);
        timer1_installed = true;
    }
    t.con = con_mode_count | con_source_osc | con_div8;
    // a wake() from here on shortens the running TIMER1, one before is seen here
    if(!woken) {
        asm volatile("idle");
    }
    t.con = con_clear;
    woken = false;
    stats.sleeps += 1;
    stats.slept_us += now() - start;
}

auto wake() -> void {
    woken   = true;
    auto& t = TIMER1_REGS;
    if((t.con & 3) == con_mode_count) {
        t.prd = t.cnt + 30; // 10 us from now
    }
}

auto sleep_stats() -> SleepStats {
    return stats;
}

auto delay(const u64 us) -> void {
    const auto until = now() + us;
    while(now() < until) {
    }
}
} // namespace time
