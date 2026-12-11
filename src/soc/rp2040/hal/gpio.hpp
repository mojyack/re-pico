#pragma once
#include <hal/gpio.hpp>

namespace gpio {
struct Line {
    u8 pin;
};
} // namespace gpio

// pin notation in config.h, e.g. GPIO_LINE(25) for GPIO25
#define GPIO_LINE(pin) (::gpio::Line{pin})
