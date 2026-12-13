#pragma once
#include <hal/gpio.hpp>

#include "../hw/port-flash.hpp"

// ports A-D (PORTx_REGS: OUT, IN, DIR 1 = input, DIE digital input enable, PU, PD).
// port D holds the flash, the usb pins (USB_IO) are not ports.
namespace gpio {
enum class Port : u8 {
    A = 0,
    B,
    C,
    D,
};

struct Line {
    Port port;
    u8   pin;
};

inline auto regs(const Line& line) -> hw::port_flash::Regs& {
    return *(hw::port_flash::Regs*)(PORTA_BASE + (PORTB_BASE - PORTA_BASE) * u32(line.port));
}

// the sdk's io number (IO_PORTx_nn: port * 16 + pin), as the p33 pin selects take it
inline auto io_index(const Line& line) -> u8 {
    return u8(u32(line.port) * 16 + line.pin);
}
} // namespace gpio

// pin notation in config.h, e.g. GPIO_LINE(B, 2) for PB2 (the sdk's IO_PORTB_02)
#define GPIO_LINE(port, pin) (::gpio::Line{::gpio::Port::port, pin})
