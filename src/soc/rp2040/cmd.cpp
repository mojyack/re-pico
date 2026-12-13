#include <cmd/cmd.hpp>
#include <console.hpp>
#include <coop/promise.hpp>
#include <noxx/array.hpp>
#include <noxx/charconv.hpp>
#if CONFIG_USB
#include <hal/usb.hpp>
#endif

#include "hal/gpio.hpp"
#include "hw/rom.hpp"

#include <noxx/assert.hpp>

namespace cmd {
namespace {
auto bootsel(Args /*args*/) -> coop::Async<bool> {
#if CONFIG_USB
    usb::disconnect();
#endif
    ((hw::rom::reset_to_usb_boot*)hw::rom::lookup_func(hw::rom::code::reset_to_usb_boot))(0, 0);
    co_return true;
}

auto version(Args /*args*/) -> coop::Async<bool> {
    constexpr auto error_value = false;

    const auto copyright = (const char*)hw::rom::lookup_data(hw::rom::code::copyright_string);
    co_ensure(co_await con.printf<"{}\nrom version {}\n">(copyright, ROM.version));
    co_return true;
}

auto gpio_cmd(const Args args) -> coop::Async<bool> {
    constexpr auto error_value = false;
    constexpr auto usage       = "usage: gpio PIN 0|1|read";

    co_ensure(args.size() == 3, usage);
    co_unwrap(pin, noxx::from_chars<u8>(args[1]));
    co_ensure(pin < 30);
    if(args[2] == "read") {
        gpio::configure({pin}, gpio::Mode::Input);
        co_ensure(co_await con.printf<"pin {} {}\n">(pin, gpio::get({pin})));
        co_return true;
    }
    co_ensure(args[2] == "0" || args[2] == "1", usage);
    const auto on = args[2] == "1";
    gpio::enable({pin});
    gpio::set({pin}, on);
    gpio::configure({pin}, gpio::Mode::Output);
    co_ensure(co_await con.printf<"pin {} {}\n">(pin, on ? "set" : "cleared"));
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
