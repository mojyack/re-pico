#include "adc.hpp"
#include "../hw/adc.hpp"
#include "p33.hpp"
#include "time.hpp"

namespace adc {
namespace {
namespace con {
constexpr auto div_96   = u32(0b110);
constexpr auto en       = u32(1 << 4);
constexpr auto start    = u32(1 << 6); // also clears the pending bit
constexpr auto pending  = u32(1 << 7);
constexpr auto delay_15 = u32(0xf << 12); // start-up delay 15 * 8 adc clocks
} // namespace con

constexpr auto mux_channel = u8(15);

auto vbg_trim = u8(0);

// count conversions: their average, each of them in out (if not null)
auto run(const u8 channel, const usize count, u16* const out = nullptr) -> u16 {
    auto& adc = ADC_REGS;
    adc.con   = 0;
    adc.con   = con::div_96 | con::delay_15 | u32(channel) << 8;
    adc.con   = adc.con | con::en;
    adc.con   = adc.con | con::start;
    // the first result after the start-up is dropped
    auto sum = u32(0);
    for(auto i = usize(0); i <= count; i += 1) {
        while(!(adc.con & con::pending)) {
        }
        if(i != 0) {
            const auto v = u16(adc.res & 0x3ff);
            sum += v;
            if(out != nullptr) {
                out[i - 1] = v;
            }
        }
        adc.con = adc.con | con::start;
    }
    while(!(adc.con & con::pending)) {
    }
    adc.con = con::start;
    adc.con = 0;
    return u16(sum / count);
}

auto pmu_run(const Pmu pmu, const usize count, u16* const out) -> u16 {
    // adc_pmu_detect_en(): ANA_CON2 bit 1 (needed for the band gap; left on as the sdk does)
    p33::set_field(p33::reg::ana_con2, 1, 1, 1);
    const auto saved = p33::read(p33::reg::ana_con4);
    p33::write(p33::reg::ana_con4, u8((saved & ~0x0f) | 1 | u8(pmu) << 1));
    time::delay(100);
    const auto raw = run(mux_channel, count, out);
    p33::write(p33::reg::ana_con4, saved);
    return raw;
}
} // namespace

auto sample(const u8 channel, const u8 count) -> u16 {
    return run(channel, count);
}

auto sample(const Pmu pmu, const u8 count) -> u16 {
    return pmu_run(pmu, count, nullptr);
}

auto samples(const Pmu pmu, const noxx::Span<u16> out) -> void {
    pmu_run(pmu, out.size(), out.data);
}

auto set_vbg_trim(const u8 trim) -> void {
    vbg_trim = trim;
}

auto vbg_mv() -> u32 {
    // 1168 +- steps * 3.2 (the sdk computes it in float and truncates)
    const auto steps = u32(vbg_trim & 0x1f) * 32;
    return vbg_trim & 0x20 ? (11680 - steps) / 10 : (11680 + steps) / 10;
}

auto to_mv(const u32 raw, const u32 raw_vbg) -> u32 {
    return raw_vbg == 0 ? 0 : raw * vbg_mv() / raw_vbg;
}
} // namespace adc
