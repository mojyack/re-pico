// ac636n pmu checks in the ram run: efuse pages, p33 registers, adc channels
#include <app.hpp>
#include <hal/time.hpp>
#include <noxx/format.hpp>
#include <noxx/platform.hpp>

#include "../../src/soc/ac636n/hal/adc.hpp"
#include "../../src/soc/ac636n/hal/gpio.hpp"
#include "../../src/soc/ac636n/hal/p33.hpp"
#include "../../src/soc/ac636n/hal/power.hpp"

namespace {
template <noxx::comptime::String str, class... Args>
auto print(const Args&... args) -> void {
    auto s = noxx::format<str>(args...);
    if(s && s->append('\0')) {
        noxx::console_out(s->data());
    }
}

auto dump_p33(const u16 from, const u16 to) -> void {
    for(auto row = from; row < to; row += 16) {
        print<"p33 {02x}:">(row);
        for(auto i = 0; i < 16; i += 1) {
            print<" {02x}">(p33::read(u16(row + i)));
        }
        print<"\n">();
    }
}
} // namespace

auto app_main() -> void {
    for(auto page = u8(0); page < 4; page += 1) {
        print<"efuse page {}: {08x}\n">(page, power::efuse_page(page));
    }
    dump_p33(0x00, 0x40);
    dump_p33(0x80, 0xd0);

    print<"charger on {} (chg_con0 {02x})\n">(power::charger_on(), p33::read(p33::reg::chg_con0));
    power::charger_stop();
    time::delay(300'000);
    for(auto i = 0; i < 3; i += 1) {
        print<"vbg {} vbat {} vbg {} ldo5v {} wvdd {}\n">(adc::sample(adc::Pmu::Vbg, 4), adc::sample(adc::Pmu::Vbat, 4),
                                                          adc::sample(adc::Pmu::Vbg, 4), adc::sample(adc::Pmu::Ldo5v, 4),
                                                          adc::sample(adc::Pmu::Wvdd, 4));
    }
    const auto t0  = time::now();
    const auto vbg = adc::sample(adc::Pmu::Vbg, 8);
    const auto t1  = time::now();
    const auto vb  = adc::sample(adc::Pmu::Vbat, 8);
    const auto l5  = adc::sample(adc::Pmu::Ldo5v, 8);
    print<"adc: vbg {} ({} us for 8), vbat {} ({} mv untrimmed), ldo5v {} ({} mv)\n">(vbg, u32(t1 - t0), vb,
                                                                                      adc::to_mv(vb, vbg) * 4, l5,
                                                                                      adc::to_mv(l5, vbg) * 4);
    // slide switch: PB6 drives the divider, PB7 = channel 9
    constexpr auto supply = GPIO_LINE(B, 6);
    constexpr auto slide  = GPIO_LINE(B, 7);
    gpio::set(supply, true);
    gpio::configure(supply, gpio::Mode::Output);
    gpio::configure(slide, gpio::Mode::Analog);
    time::delay(1000);
    const auto t2 = time::now();
    const auto s  = adc::sample(9, 1);
    const auto t3 = time::now();
    print<"slide: {} ({} us for 1)\n">(s, u32(t3 - t2));
    power::init();
    print<"ldo5v {} lvcmp {} charger on {} full {} wake src {02x} pnd {02x} sub {02x}\n">(
        power::ldo5v(), power::lvcmp(), power::charger_on(), power::charger_full_flag(), power::wake_reason().src,
        power::wake_reason().pnd, power::wake_reason().sub);
}
