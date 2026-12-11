#include "gpio.hpp"
#include "../hw/rcc.hpp"

namespace gpio {
auto enable(const Line& line) -> void {
    // AHB2ENR1 bits 0..8 are GPIOA..GPIOI
    RCC_REGS.ahb2_enable1 |= u32(hw::rcc::AHB2Enable1::GPIOA) << u32(line.port);
    (void)RCC_REGS.ahb2_enable1;
}

auto set(const Line& line, const bool value) -> void {
    regs(line).bit_set_reset = 1 << (line.pin + (value ? 0 : 16));
}

auto get(const Line& line) -> bool {
    return regs(line).input_data & (1 << line.pin);
}

auto configure(const Line& line, const Mode mode) -> void {
    // gpio::Mode matches to hw::gpio::Mode, no enum convesion
    auto& r = regs(line);
    r.mode  = (r.mode & ~hw::gpio::mode_mask(line.pin)) | hw::gpio::mode(line.pin, u32(mode));
}

auto configure(const Line& line, const Pull pull) -> void {
    // gpio::Pull matches to hw::gpio::Pull, no enum convesion
    auto& r = regs(line);
    r.pull  = (r.pull & ~hw::gpio::mode_mask(line.pin)) | hw::gpio::mode(line.pin, u32(pull));
}

auto configure(const Line& line, const Speed speed) -> void {
    auto& r        = regs(line);
    r.output_speed = (r.output_speed & ~hw::gpio::mode_mask(line.pin)) | hw::gpio::mode(line.pin, u32(speed));
}

auto configure_alt(const Line& line, const u8 af) -> void {
    auto& r   = regs(line);
    auto& afr = r.alt_function[line.pin / 8];
    afr       = (afr & ~hw::gpio::alt_function_mask(line.pin)) | hw::gpio::alt_function(line.pin, af);
    configure(line, Mode::Alternate);
}
} // namespace gpio
