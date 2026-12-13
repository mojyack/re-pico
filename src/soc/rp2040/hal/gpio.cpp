#include "gpio.hpp"
#include "../hw/io-bank0.hpp"
#include "../hw/resets.hpp"
#include "../hw/sio.hpp"
#include "../system.hpp"

namespace gpio {
auto enable(const Line& line) -> void {
    unreset(hw::resets::ResetNum::IOBank0);
    IO_BANK0_REGS.status_control[line.pin].control = hw::iobank0::GPIOControl::FuncSelect(hw::iobank0::GPIOControlFuncSelect::SIO);
}

auto set(const Line& line, const bool value) -> void {
    if(value) {
        SIO_REGS.gpio_out_set = 1 << line.pin;
    } else {
        SIO_REGS.gpio_out_clear = 1 << line.pin;
    }
}

auto get(const Line& line) -> bool {
    return SIO_REGS.gpio_in & (1 << line.pin);
}

auto configure(const Line& line, const Mode mode) -> void {
    // only input and output, the peripheral function is selected per peripheral
    if(mode == Mode::Output) {
        SIO_REGS.gpio_out_en_set = 1 << line.pin;
    } else {
        SIO_REGS.gpio_out_en_clear = 1 << line.pin;
    }
}
} // namespace gpio
