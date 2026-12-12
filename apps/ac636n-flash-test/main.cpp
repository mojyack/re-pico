// the first flashed firmware (P3), see app.mk. without usb: nothing to talk to, the led and the log show
// what happens. m1 (the led chain's 4th) blinks green, fast for the first 10 s (not healthy yet), then slow.
// k1 + k2 held 2 s: reset into the download mode (needs usb power, else a normal boot).
#include <app.hpp>
#include <coop/promise.hpp>
#include <coop/runner.hpp>
#include <coop/timer.hpp>
#include <noxx/array.hpp>

#include "../../src/soc/ac636n/boot.hpp"
#include "../../src/soc/ac636n/hal/gpio.hpp"
#include "../../src/soc/ac636n/hal/led-chain.hpp"
#include "../../src/soc/ac636n/hal/time.hpp"
#include "../../src/soc/ac636n/print.hpp"

namespace {
constexpr auto key1 = GPIO_LINE(B, 3);
constexpr auto key2 = GPIO_LINE(B, 1);

auto blink() -> coop::Async<void> {
    constexpr auto m1 = 3;
    auto           on = false;
    while(true) {
        on         = !on;
        auto frame = noxx::Array<u8, led_chain::max_leds * 3>();
        if(on) {
            frame[m1 * 3] = 16; // g
        }
        led_chain::send(frame.data, CONFIG_AC636N_LED_CHAIN_COUNT);
        co_await coop::sleep_us(time::now() < 10'000'000 ? 125'000 : 500'000);
    }
}

auto keys() -> coop::Async<void> {
    constexpr auto both = noxx::to_array<gpio::Line>({key1, key2});
    for(const auto& key : both.data) {
        gpio::configure(key, gpio::Pull::Up);
        gpio::configure(key, gpio::Mode::Input);
    }
    auto held_since = u64(0);
    while(true) {
        co_await coop::sleep_us(20'000);
        if(gpio::get(key1) || gpio::get(key2)) {
            held_since = 0;
            continue;
        }
        const auto now = time::now();
        if(held_since == 0) {
            held_since = now;
            print<"keys: k1 + k2 at {} ms\n">(u32(now / 1000));
        } else if(now - held_since >= 2'000'000) {
            print<"keys: download request\n">();
            led_chain::off();
            boot::reset_to_download_mode();
        }
    }
}

#if defined(AC636N_FLASH_TEST_HANG)
// the watchdog check: a hang 3 s after the boot (interrupts off, no idle), before the boot is healthy.
// expected: watchdog resets, the 4th boot enters the download mode (crash counter)
auto hang() -> coop::Async<void> {
    co_await coop::sleep_us(3'000'000);
    print<"hang: now\n">();
    asm volatile("cli");
    while(true) {
    }
}
#endif

auto report() -> coop::Async<void> {
    co_await coop::sleep_us(15'000'000);
    const auto s = time::sleep_stats();
    print<"idle: {} sleeps, {} ms asleep in 15 s\n">(s.sleeps, u32(s.slept_us / 1000));
    const auto k = boot::keep_get();
    print<"record: unhealthy {} boots {} request {x}\n">(k.unhealthy, k.boots, k.request);
}
} // namespace

auto app_main() -> void {
    auto runner = coop::Runner();
    runner.push_task(blink());
    runner.push_task(keys());
    runner.push_task(report());
#if defined(AC636N_FLASH_TEST_HANG)
    runner.push_task(hang());
#endif
    runner.run();
}
