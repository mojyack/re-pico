// ac636n hal checks in the ram run. the config selects the checks:
// - default: time against the usb frame counter, the TIMER0 overflow and its interrupt, an interrupt
//   from TIMER1 next to the rom's usb interrupt, the watchdog, the free3's keys and pulls
// - AC636N_HAL_TEST_LED_IDLE: the lsb clock, the led chain, the idle instruction
// - AC636N_HAL_TEST_KEYS: the free3's keys pressed during 3 s
#include <app.hpp>
#include <hal/time.hpp>
#include <noxx/array.hpp>

#include "../../src/soc/ac636n/hal/clock.hpp"
#include "../../src/soc/ac636n/hal/gpio.hpp"
#include "../../src/soc/ac636n/hal/led-chain.hpp"
#include "../../src/soc/ac636n/hal/p33.hpp"
#include "../../src/soc/ac636n/hal/time.hpp"
#include "../../src/soc/ac636n/hal/wdt.hpp"
#include "../../src/soc/ac636n/hw/rom.hpp"
#include "../../src/soc/ac636n/hw/timer.hpp"
#include "../../src/soc/ac636n/irq.hpp"
#include "../../src/soc/ac636n/print.hpp"

namespace {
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

volatile auto timer1_count = u32(0);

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
// free3, active low
constexpr auto keys      = noxx::to_array<gpio::Line>({GPIO_LINE(A, 5), GPIO_LINE(B, 3), GPIO_LINE(B, 1), GPIO_LINE(A, 6)});
constexpr auto key_names = noxx::to_array<const char*>({"power", "k1", "k2", "k3"});

struct Saved {
    u32 out, dir, die, pu, pd;
};

auto save(const hw::port_flash::Regs& r) -> Saved {
    return {r.out, r.dir, r.die, r.pu, r.pd};
}

auto restore(hw::port_flash::Regs& r, const Saved& s) -> void {
    r.out = s.out;
    r.pu  = s.pu;
    r.pd  = s.pd;
    r.die = s.die;
    r.dir = s.dir;
}

auto configure_keys() -> void {
    for(const auto& key : keys.data) {
        gpio::configure(key, gpio::Pull::Up);
        gpio::configure(key, gpio::Mode::Input);
    }
    time::delay(1000);
}

// the keys (released) and the pulls, the ports are restored afterwards
auto check_gpio() -> void {
    const auto save_a = save(PORTA_REGS);
    const auto save_b = save(PORTB_REGS);
    print<"gpio: rom porta dir {x} die {x} pu {x} portb dir {x} die {x} pu {x} out {x}\n">(
        u32(save_a.dir), u32(save_a.die), u32(save_a.pu), u32(save_b.dir), u32(save_b.die), u32(save_b.pu), u32(save_b.out));

    configure_keys();
    print<"gpio: keys power {} k1 {} k2 {} k3 {}\n">(gpio::get(keys[0]), gpio::get(keys[1]), gpio::get(keys[2]), gpio::get(keys[3]));

    // pb2 (led power) with the pulls only: it reads 0 as an output even when driven high
    constexpr auto led_power = GPIO_LINE(B, 2);
    gpio::configure(led_power, gpio::Mode::Input);
    gpio::configure(led_power, gpio::Pull::Up);
    time::delay(1000);
    const auto pu = gpio::get(led_power);
    gpio::configure(led_power, gpio::Pull::Down);
    time::delay(1000);
    const auto pd = gpio::get(led_power);
    gpio::configure(led_power, gpio::Pull::None);
    print<"gpio: pb2 pull-up {} pull-down {}\n">(pu, pd);

    restore(PORTA_REGS, save_a);
    restore(PORTB_REGS, save_b);
}

// poll the keys for 3 s and report which went low (press them during the run).
// pb1 is the rom's pinr key (reset after 8 s held), a short press is safe.
auto check_keys() -> void {
    const auto save_a = save(PORTA_REGS);
    const auto save_b = save(PORTB_REGS);

    configure_keys();
    auto low_ms = noxx::Array<u32, keys.size()>();
    for(auto ms = 0; ms < 3000; ms += 1) {
        time::delay(1000);
        for(auto i = 0u; i < keys.size(); i += 1) {
            if(!gpio::get(keys[i])) {
                low_ms[i] += 1;
            }
        }
        if(ms % 500 == 0) {
            wdt::clear();
        }
    }
    for(auto i = 0u; i < keys.size(); i += 1) {
        print<"keys: {} low {} ms\n">(key_names[i], low_ms[i]);
    }

    restore(PORTA_REGS, save_a);
    restore(PORTB_REGS, save_b);
}

// the lsb clock, the led chain (m1 green for 1 s, then dark) and the idle instruction (TIMER1 wakes it)
auto check_led_idle() -> void {
    print<"clock: lsb {} Hz\n">(clock::lsb_hz());
#if CONFIG_AC636N_LED_CHAIN
    // m1 is the 4th, the leds after it dark
    constexpr auto m1    = 3;
    auto           frame = noxx::Array<u8, (m1 + 1) * 3>();
    frame[m1 * 3]        = 16;
    led_chain::send(frame.data, m1 + 1);
    time::delay(1'000'000);
    led_chain::off();
#endif
    const auto start = time::now();
    for(auto i = 0; i < 100; i += 1) {
        time::sleep_until(time::now() + 5'000);
    }
    const auto s = time::sleep_stats();
    print<"idle: {} sleeps, {} us asleep, {} us total\n">(s.sleeps, u32(s.slept_us), u32(time::now() - start));
    irq::uninstall(irq::index::timer1);
}
} // namespace

auto app_main() -> void {
#if defined(AC636N_HAL_TEST_LED_IDLE)
    check_led_idle();
#elif defined(AC636N_HAL_TEST_KEYS)
    check_keys();
#else
    check_clock();
    check_overflow();
    check_irq();
    check_wdt();
    check_gpio();
#endif
}
