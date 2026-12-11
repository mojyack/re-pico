#include "wdt.hpp"
#include "p33.hpp"

namespace wdt {
namespace {
constexpr auto bit_enable = u8(1 << 4);
constexpr auto bit_clear  = u8(1 << 6);
} // namespace

auto clear() -> void {
    p33::set_bits(p33::reg::wdt_con, bit_clear);
}

auto enable(const Timeout timeout) -> void {
    set_config(u8(timeout) | bit_enable);
}

auto disable() -> void {
    p33::write(p33::reg::wdt_con, 0);
}

auto get_config() -> u8 {
    return p33::read(p33::reg::wdt_con) & ~bit_clear;
}

auto set_config(const u8 config) -> void {
    // change the timeout while it is stopped, as the sdk's wdt_init
    p33::clear_bits(p33::reg::wdt_con, bit_enable);
    p33::write(p33::reg::wdt_con, 0);
    p33::write(p33::reg::wdt_con, config & ~(bit_enable | bit_clear));
    if(config & bit_enable) {
        p33::set_bits(p33::reg::wdt_con, bit_enable | bit_clear);
    }
}
} // namespace wdt
