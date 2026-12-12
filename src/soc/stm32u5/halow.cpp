#include <coop/ext-event.hpp>
#include <hal/time.hpp>
#include <noxx/array.hpp>
#include <noxx/macros/join.hpp>

#include "../../halow/halow.hpp"
#include "../../halow/platform.hpp"
#include "hal/gpio.hpp"
#include "halow.hpp"
#include "hw/exti.hpp"
#include "hw/nvic.hpp"
#include "hw/rcc.hpp"
#include "hw/spi.hpp"

#include <noxx/assert.hpp>

namespace {
const auto lines = noxx::Array<gpio::Line, u8(halow::Pin::Mosi) + 1>{{
    [u8(halow::Pin::Reset)] = CONFIG_HALOW_PIN_RESET,
    [u8(halow::Pin::Wake)]  = CONFIG_HALOW_PIN_WAKE,
    [u8(halow::Pin::Busy)]  = CONFIG_HALOW_PIN_BUSY,
    [u8(halow::Pin::Irq)]   = CONFIG_HALOW_PIN_IRQ,
    [u8(halow::Pin::Cs)]    = CONFIG_HALOW_PIN_CS,
    [u8(halow::Pin::Sck)]   = CONFIG_HALOW_PIN_SCK,
    [u8(halow::Pin::Miso)]  = CONFIG_HALOW_PIN_MISO,
    [u8(halow::Pin::Mosi)]  = CONFIG_HALOW_PIN_MOSI,
}};
} // namespace

// platform callbacks
namespace halow {
auto get_gpio_line(const Pin pin) -> const gpio::Line& {
    return lines[u8(pin)];
}
} // namespace halow

auto prepare_pins_for_halow() -> bool {
    constexpr auto error_value = false;

    // enable gpio clocks
    for(const auto& line : lines.data) {
        gpio::enable(line);
    }

    // route the chip irq line (active low) to its EXTI line on the falling edge.
    // the line is level-asserted; halow::ChipIrqEvent::available() samples the
    // pin, the edge interrupt only kicks the runner out of its idle loop
    constexpr auto irq = CONFIG_HALOW_PIN_IRQ;

    EXTI_REGS.ext_int_select[irq.pin / 4] = (EXTI_REGS.ext_int_select[irq.pin / 4] & ~hw::exti::port_mask(irq.pin)) |
                                            hw::exti::port(irq.pin, u32(irq.port)); // hw::exti::Port matches gpio::Port
    EXTI_REGS.falling_trigger |= 1 << irq.pin;
    EXTI_REGS.falling_pending = 1 << irq.pin;
    EXTI_REGS.int_mask |= 1 << irq.pin;
    NVIC_REGS.set_enable[halow_exti_irq / 32] = 1 << (halow_exti_irq % 32);

    RCC_REGS.apb1_enable1 |= hw::rcc::APB1Enable1::SPI2;
    RCC_REGS.clock_config1 = (RCC_REGS.clock_config1 & ~hw::rcc::ClockConfig1::SPI2Source) |
                             hw::rcc::ClockConfig1::SPI2Source.SysClk;

    // spi pins
    const auto spi_lines = noxx::to_array<gpio::Line>({CONFIG_HALOW_PIN_SCK, CONFIG_HALOW_PIN_MISO, CONFIG_HALOW_PIN_MOSI});
    for(const auto& line : spi_lines.data) {
        gpio::configure_alt(line, CONFIG_HALOW_SPI_AF);
        gpio::configure(line, gpio::Speed::VeryHigh);
    }

    // mode 0, msb first, 8-bit frames, software cs, kernel clock / 8 = 20MHz
    SPI2_REGS.config1  = COMBINE(hw::spi::Config1, ::DataSize(8 - 1), ::BaudRate(2));
    SPI2_REGS.config2  = COMBINE(hw::spi::Config2, ::Master, ::SoftSS, ::KeepAF);
    SPI2_REGS.control2 = 0; // endless transfer
    SPI2_REGS.control1 = hw::spi::Control1::InternalSS;
    // enabling right after configuration raises a spurious mode fault, let the SS state settle
    for(auto i = 0; i < 3; i += 1) {
        time::delay(10);
        SPI2_REGS.int_clear = hw::spi::Status::ModeFault;
        SPI2_REGS.config2 |= hw::spi::Config2::Master;
        SPI2_REGS.control1 |= hw::spi::Control1::Enable;
        SPI2_REGS.control1 |= hw::spi::Control1::MasterStart;
        if(!(SPI2_REGS.status & hw::spi::Status::ModeFault)) {
            return true;
        }
    }
    ensure(false); // spi stuck in mode fault
    return false;
}

extern "C" auto halow_irq_handler() -> void {
    EXTI_REGS.falling_pending = 1 << lines[u8(halow::Pin::Irq)].pin;
    halow::chip_irq_event.notify();
}
