#include "gpio.hpp"
#include "../hw/gpio.hpp"
#include "../hw/rcc.hpp"

namespace gpio {
namespace {
auto regs(const Line& line) -> hw::gpio::Regs& {
    return GPIO_REGS(u32(line.port));
}

auto set_two_bits(v32& reg, const u8 pin, const u32 value) -> void {
    reg = (reg & ~hw::gpio::two_bits_mask(pin)) | hw::gpio::two_bits(pin, value);
}
} // namespace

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

// gpio::Mode, Pull and Speed are the register values (hw::gpio::Mode, Pull, Speed)
auto configure(const Line& line, const Mode mode) -> void {
    set_two_bits(regs(line).mode, line.pin, u32(mode));
}

auto configure(const Line& line, const Pull pull) -> void {
    set_two_bits(regs(line).pull, line.pin, u32(pull));
}

auto configure(const Line& line, const Speed speed) -> void {
    set_two_bits(regs(line).output_speed, line.pin, u32(speed));
}

auto configure_alt(const Line& line, const u8 af) -> void {
    auto& afr = regs(line).alt_function[line.pin / 8];
    afr       = (afr & ~hw::gpio::alt_function_mask(line.pin)) | hw::gpio::alt_function(line.pin, af);
    configure(line, Mode::Alternate);
}
} // namespace gpio
