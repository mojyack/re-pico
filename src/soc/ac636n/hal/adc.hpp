// the saradc (10 bits), sampled by polling. pin channels 0-14 (the sdk's AD_CH_PA0 ... AD_CH_DM, e.g. 9 = PB7),
// the pmu's voltages through the mux (channel 15, P3_ANA_CON4). volts = raw * vbg_mv() / raw vbg.
#pragma once
#include <noxx/int.hpp>

namespace adc {
enum class Pmu : u8 {
    Vbg = 0, // the band gap reference
    Vdc13,
    Sysvdd,
    Vtemp,
    Progf,
    Vbat,  // vbat / 4
    Ldo5v, // ldo5v / 4
    Wvdd,
};

// the average of count samples (the pin set up as an analog input before)
auto sample(u8 channel, u8 count) -> u16;
auto sample(Pmu pmu, u8 count) -> u16;

// the band gap in mv: 1168 +- 3.2 mv per step of the trim from the efuse (the sdk's adc_value_to_voltage)
// trim: bits 0-4 the steps, bit 5 the sign (1 = below)
auto set_vbg_trim(u8 trim) -> void;
auto vbg_mv() -> u32;
auto to_mv(u32 raw, u32 raw_vbg) -> u32;
} // namespace adc
