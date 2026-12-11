// led implementation over the gpio hal.
// include this from a soc source after the soc's hal/gpio.hpp, which defines gpio::Line and GPIO_LINE.
#pragma once
#include "gpio.hpp"
#include "led.hpp"

namespace led {
namespace impl {
inline auto init_line(const gpio::Line& line) -> void {
    gpio::enable(line);
    gpio::set(line, false);
    gpio::configure(line, gpio::Mode::Output);
}
} // namespace impl

auto init() -> void {
#if defined(CONFIG_LED_FAULT)
    impl::init_line(CONFIG_LED_FAULT);
#endif
#if defined(CONFIG_LED_ACTIVITY)
    impl::init_line(CONFIG_LED_ACTIVITY);
#endif
#if defined(CONFIG_LED_READY)
    impl::init_line(CONFIG_LED_READY);
#endif
}

auto set(const Id id, const bool on) -> void {
    switch(id) {
#if defined(CONFIG_LED_FAULT)
    case Id::Fault:
        gpio::set(CONFIG_LED_FAULT, on);
        break;
#endif
#if defined(CONFIG_LED_ACTIVITY)
    case Id::Activity:
        gpio::set(CONFIG_LED_ACTIVITY, on);
        break;
#endif
#if defined(CONFIG_LED_READY)
    case Id::Ready:
        gpio::set(CONFIG_LED_READY, on);
        break;
#endif
    default:
        break;
    }
}
} // namespace led
