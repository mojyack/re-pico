#include "clock.hpp"
#include "../hw/timer.hpp"
#include "time.hpp"

namespace clock {
namespace {
auto lsb = u32(0);
} // namespace

auto lsb_hz() -> u32 {
    if(lsb != 0) {
        return lsb;
    }
    // TIMER2: source lsb (0), no divider, 10 ms of TIMER0
    auto& t          = TIMER2_REGS;
    t.con            = 1 << 14;
    t.cnt            = 0;
    t.prd            = 0xffff'ffff;
    t.con            = 1;
    const auto start = time::now();
    while(time::now() - start < 10'000) {
    }
    const auto n = t.cnt;
    t.con        = 1 << 14;
    // round to 100 kHz
    lsb = (n + 500) / 1000 * 100'000;
    return lsb;
}
} // namespace clock
