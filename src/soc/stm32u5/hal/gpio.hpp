#pragma once
#include <hal/gpio.hpp>

#include "../hw/gpio.hpp"

namespace gpio {
enum class Port : u8 {
    A = 0,
    B,
    C,
    D,
    E,
    F,
    G,
    H,
    I,
};

struct Line {
    Port port;
    u8   pin;
};

// matches hw::gpio::Speed
enum class Speed : u8 {
    Low = 0,
    Medium,
    High,
    VeryHigh,
};

inline auto regs(const Line& line) -> hw::gpio::Regs& {
    return *(hw::gpio::Regs*)(GPIOA_BASE + (GPIOB_BASE - GPIOA_BASE) * u32(line.port));
}

// switch the line to the alternate function af
auto configure_alt(const Line& line, u8 af) -> void;
auto configure(const Line& line, Speed speed) -> void;
} // namespace gpio

// pin notation in config.h, e.g. GPIO_LINE(B, 15) for PB15
#define GPIO_LINE(port, pin) (::gpio::Line{::gpio::Port::port, pin})
