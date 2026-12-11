// ac636n hal checks in the ram run: time against the usb frame counter, the TIMER0 overflow and its
// interrupt, an interrupt from TIMER1 next to the rom's usb interrupt, the watchdog
#include <app.hpp>
#include <hal/time.hpp>
#include <noxx/format.hpp>
#include <noxx/platform.hpp>

#include "../../src/soc/ac636n/hal/p33.hpp"
#include "../../src/soc/ac636n/hal/time.hpp"
#include "../../src/soc/ac636n/hal/wdt.hpp"
#include "../../src/soc/ac636n/hw/rom.hpp"
#include "../../src/soc/ac636n/hw/timer.hpp"
#include "../../src/soc/ac636n/irq.hpp"

namespace {
template <noxx::comptime::String str, class... Args>
auto print(const Args&... args) -> void {
    auto s = noxx::format<str>(args...);
    if(s && s->append('\0')) {
        noxx::console_out(s->data());
    }
}

// low byte of the usb frame number (the host's sof, 1 ms). the high byte is not latched with it.
auto frame() -> u32 {
    return musb_read_usb(0x0c);
}

auto wait_frames(u32 n) -> void {
    auto last = frame();
    while(n > 0) {
        const auto f = frame();
        if(f != last) {
            last = f;
            n -= 1;
        }
    }
}

auto check_clock() -> void {
    wait_frames(1);
    const auto a = time::now();
    wait_frames(1000);
    const auto b = time::now();
    print<"clock: 1000 frames = {} us\n">(u32(b - a));
}

auto check_overflow() -> void {
    // 30 ms before the wrap
    {
        const auto lock = irq::Lock();
        TIMER0_REGS.cnt = u32(0xffff'ffff - 30'000 * time::ticks_per_us);
    }
    const auto a = time::now();
    time::delay(10'000);
    const auto b = time::now();
    // let the interrupt count it (no now() during the wrap)
    wait_frames(40);
    const auto c      = time::now();
    const auto expect = (u64(1) << 32) / time::ticks_per_us;
    print<"overflow: before {} us to wrap, after {} us past it\n">(u32(expect - b), u32(c - expect));
    print<"overflow: {}\n">(a < b && b < expect && c > expect && c - b < 60'000 ? "ok" : "failed");
}

volatile u32 timer1_count;

[[gnu::interrupt]] auto timer1_isr() -> void {
    TIMER1_REGS.con |= 1 << 14;
    timer1_count = timer1_count + 1;
}

auto check_irq() -> void {
    auto& t      = TIMER1_REGS;
    t.con        = 1 << 14;
    t.cnt        = 0;
    t.prd        = 3000; // 1 ms at osc / 8
    timer1_count = 0;
    irq::install(irq::index::timer1, 0, timer1_isr);
    t.con = 1 | 2 << 2 | 5 << 4;
    wait_frames(100);
    const auto n = timer1_count;
    t.con        = 1 << 14;
    irq::uninstall(irq::index::timer1);
    print<"irq: timer1 {} in 100 frames\n">(n);
}

auto check_wdt() -> void {
    const auto rom = wdt::get_config();
    wdt::enable(wdt::Timeout::S1);
    const auto set = p33::read(p33::reg::wdt_con);
    // 2.5 s with a clear every 200 ms, a reset here kills the run
    for(auto i = 0; i < 12; i += 1) {
        time::delay(200'000);
        wdt::clear();
    }
    wdt::set_config(rom);
    print<"wdt: rom {} 1s {} restored {}\n">(rom, set, p33::read(p33::reg::wdt_con));
}
} // namespace

auto app_main() -> void {
    check_clock();
    check_overflow();
    check_irq();
    check_wdt();
}
