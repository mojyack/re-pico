#include "gpio.hpp"
#include "../irq.hpp"

namespace gpio {
namespace {
// read-modify-write of a port register shared with other lines (and interrupt handlers)
auto modify(v32& reg, const u32 mask, const bool value) -> void {
    const auto lock = irq::Lock();
    reg             = value ? reg | mask : reg & ~mask;
}
} // namespace

auto enable(const Line& /*line*/) -> void {
    // ports are always clocked, the peripheral functions are selected per peripheral
}

auto set(const Line& line, const bool value) -> void {
    modify(regs(line).out, 1u << line.pin, value);
}

auto get(const Line& line) -> bool {
    return regs(line).in & (1u << line.pin);
}

auto configure(const Line& line, const Mode mode) -> void {
    auto&      r    = regs(line);
    const auto mask = 1u << line.pin;
    switch(mode) {
    case Mode::Output:
        modify(r.dir, mask, false);
        break;
    case Mode::Input:
        modify(r.die, mask, true);
        modify(r.dir, mask, true);
        break;
    case Mode::Analog:
        modify(r.dir, mask, true);
        modify(r.die, mask, false);
        modify(r.pu, mask, false);
        modify(r.pd, mask, false);
        break;
    case Mode::Alternate:
        // the direction is set by the peripheral driver
        break;
    }
}

auto configure(const Line& line, const Pull pull) -> void {
    auto&      r    = regs(line);
    const auto mask = 1u << line.pin;
    modify(r.pu, mask, pull == Pull::Up);
    modify(r.pd, mask, pull == Pull::Down);
}
} // namespace gpio
