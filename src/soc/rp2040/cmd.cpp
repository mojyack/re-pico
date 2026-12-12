#include <cmd/cmd.hpp>
#include <console.hpp>
#include <coop/promise.hpp>
#include <hal/time.hpp>
#include <noxx/array.hpp>
#include <noxx/charconv.hpp>
#if CONFIG_USB
#include <hal/usb.hpp>
#endif

#include "hal/gpio.hpp"
#include "hw/rom.hpp"
#include "hw/sio.hpp"

#include <noxx/assert.hpp>

namespace cmd {
namespace {
auto bootsel(Args /*args*/) -> coop::Async<bool> {
#if CONFIG_USB
    usb::disconnect();
    time::delay(100'000);
#endif
    ((hw::rom::reset_to_usb_boot*)hw::rom::lookup_func(hw::rom::code::reset_to_usb_boot))(0, 0);
    co_return true;
}

auto version(Args /*args*/) -> coop::Async<bool> {
    constexpr auto error_value = false;

    co_await con.print((const char*)hw::rom::lookup_data(hw::rom::code::copyright_string));
    co_await con.print("\n");
    co_ensure(co_await con.printf<"rom version {}\n">(ROM.version));
    co_return true;
}

auto gpio_cmd(const Args args) -> coop::Async<bool> {
    constexpr auto error_value = false;

    co_ensure(args.size() == 3, "usage: gpio PIN 0|1|read");
    co_unwrap(pin, noxx::from_chars<u8>(args[1]));
    co_ensure(pin < 30);
    if(args[2] == "0" || args[2] == "1") {
        const auto dis = args[2] == "0";
        gpio::enable({pin});
        gpio::set({pin}, !dis);
        gpio::configure({pin}, gpio::Mode::Output);
        co_ensure(co_await con.printf<"pin {} {}\n">(pin, dis ? "cleared" : "set"));
    } else if(args[2] == "read") {
        gpio::configure({pin}, gpio::Mode::Input);
        co_ensure(co_await con.printf<"pin {} {}\n">(pin, gpio::get({pin})));
        co_await con.printf<"debug: {b}">(u32(SIO_REGS.gpio_in));
    }
    co_return true;
}

const auto commands = noxx::to_array<Command>({
    {"bootsel", "  bootsel           reboot into usb bootloader\n", bootsel},
    {"version", "  version           print rom version and copyright\n", version},
    {"gpio", "  gpio PIN 0|1|read set/clear/read gpio\n", gpio_cmd},
});
} // namespace

const auto soc_table = Table(commands);
} // namespace cmd
