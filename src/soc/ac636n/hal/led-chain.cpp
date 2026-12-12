#include <noxx/array.hpp>

#include "../hw/iomap.hpp"
#include "../hw/port-flash.hpp"
#include "../hw/spi.hpp"
#include "clock.hpp"
#include "gpio.hpp"
#include "led-chain.hpp"
#include "time.hpp"

#if CONFIG_AC636N_LED_CHAIN
namespace led_chain {
namespace {
constexpr auto data_line = GPIO_LINE(C, 5);
// SPI1 CON: bit 0 enable, bit 5 data on the falling edge (stock), bit 14 clears the pending bit 15
constexpr auto spi_con     = u32(0x4021);
constexpr auto spi_pending = u32(1 << 15);
// zero bytes before the frame (the latch / reset gap, > 80 us at up to 8 MHz) and after it
constexpr auto gap_bytes  = 96;
constexpr auto tail_bytes = 8;

auto buffer  = noxx::Array<u8, gap_bytes + max_leds * 24 + tail_bytes>();
auto powered = false;

auto init_spi() -> void {
    // data low as a plain output first
    gpio::set(data_line, false);
    gpio::configure(data_line, gpio::Pull::None);
    gpio::configure(data_line, gpio::Mode::Output);
    IOMAP_REGS.con1 = IOMAP_REGS.con1 | 1 << 4;
    auto& spi       = SPI1_REGS;
    spi.con         = spi_con;
    // spi clock = lsb / (baud + 1), at most 8 MHz
    const auto lsb = clock::lsb_hz();
    spi.baud       = (lsb + 8'000'000 - 1) / 8'000'000 - 1;
}
} // namespace

auto send(const u8* const grb, usize count) -> void {
    if(count > max_leds) {
        count = max_leds;
    }
    if(!powered) {
        init_spi();
        constexpr auto power = CONFIG_AC636N_LED_CHAIN_POWER;
        gpio::configure(power, gpio::Pull::None);
        gpio::set(power, true);
        gpio::configure(power, gpio::Mode::Output);
        time::delay(2000);
        powered = true;
    }
    auto n = 0;
    for(; n < gap_bytes; n += 1) {
        buffer[n] = 0;
    }
    for(auto i = usize(0); i < usize(CONFIG_AC636N_LED_CHAIN_COUNT) * 3; i += 1) {
        const auto byte = i < count * 3 ? grb[i] : u8(0);
        for(auto bit = 7; bit >= 0; bit -= 1) {
            buffer[n] = byte >> bit & 1 ? 0x7c : 0x60;
            n += 1;
        }
    }
    for(auto i = 0; i < tail_bytes; i += 1) {
        buffer[n] = 0;
        n += 1;
    }
    auto& spi        = SPI1_REGS;
    spi.adr          = u32(buffer.data);
    spi.cnt          = u32(n);
    const auto start = time::now();
    while(!(spi.con & spi_pending) && time::now() - start < 10'000) {
    }
    spi.con = spi_con;
}

auto off() -> void {
    const auto dark = noxx::Array<u8, max_leds * 3>();
    send(dark.data, max_leds);
    gpio::set(CONFIG_AC636N_LED_CHAIN_POWER, false);
    SPI1_REGS.con = 0x4000;
    SPI1_REGS.con = 0;
    powered       = false;
}
} // namespace led_chain
#endif
