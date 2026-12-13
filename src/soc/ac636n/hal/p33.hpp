// p33: power / analog registers behind a spi, accessed through the mask rom's functions.
// addresses are P3_* of the sdk's include_lib/driver/cpu/br25/asm/power/p33.h
#pragma once
#include "../hw/rom.hpp"

namespace p33 {
namespace reg {
constexpr auto ana_con0    = u16(0x00);
constexpr auto ana_con1    = u16(0x01);
constexpr auto ana_con2    = u16(0x02);
constexpr auto ana_con4    = u16(0x04); // bit 0 pmu to the adc mux, bits 1-3 the pmu channel
constexpr auto ana_con6    = u16(0x06); // bits 0-2 vdc13 (1.05 v + 0.05 v steps)
constexpr auto l5v_con0    = u16(0x0c); // bit 0 the 100k pull-down of LDO5V
constexpr auto vlvd_con    = u16(0x11);
constexpr auto rst_src     = u16(0x12);
constexpr auto lrc_con0    = u16(0x13);
constexpr auto lrc_con1    = u16(0x14);
constexpr auto ana_keep    = u16(0x16);
constexpr auto vld_keep    = u16(0x17);
constexpr auto chg_wkup    = u16(0x18);
constexpr auto chg_read    = u16(0x19); // bit 0 the charger's full flag
constexpr auto chg_con0    = u16(0x1a); // bit 0 charger on, bit 1 its band gap
constexpr auto chg_con1    = u16(0x1b); // bits 0-3 full voltage, 4-7 current
constexpr auto chg_con2    = u16(0x1c); // bits 4-6 end-of-charge current
constexpr auto pmu_con0    = u16(0x30);
constexpr auto pmu_con1    = u16(0x31);
constexpr auto pmu_con2    = u16(0x32);
constexpr auto pmu_con4    = u16(0x34);
constexpr auto lp_prp0     = u16(0x36);
constexpr auto lp_tmr0_clk = u16(0x54);
constexpr auto lp_tmr0_con = u16(0x58);
constexpr auto lp_tmr1_con = u16(0x59);
constexpr auto ivs_set     = u16(0x72);
constexpr auto wdt_con     = u16(0x80);
constexpr auto wkup_en     = u16(0x90);
constexpr auto wkup_edge   = u16(0x91); // 1 = falling
constexpr auto wkup_cpnd   = u16(0x92);
constexpr auto wkup_pnd    = u16(0x93);
constexpr auto pinr_con    = u16(0x94);
constexpr auto wkup_flen   = u16(0x95);
constexpr auto pr_pwr      = u16(0xa0);
constexpr auto ldo5v_con   = u16(0xa1);
constexpr auto lvcmp_con   = u16(0xa2);
constexpr auto l5dem_con   = u16(0xa3);
constexpr auto osl_con     = u16(0xa5);
constexpr auto wkup_src    = u16(0xa8);
constexpr auto wkup_sub    = u16(0xa9);
constexpr auto port_flt    = u16(0xaa);
constexpr auto ana_lat     = u16(0xaf);
constexpr auto efuse_con0  = u16(0xb0);
constexpr auto efuse_con1  = u16(0xb1);
constexpr auto efuse_rdat  = u16(0xb2);
constexpr auto port_sel10  = u16(0xc0);   // 0xc0 + n: the pin of port wake-up n (sel10 is also the pinr pin)
constexpr auto rtc_osl_con = u16(0x80a5); // the rtc's register space
} // namespace reg

inline auto read(const u16 addr) -> u8 {
    return p33_rx_1byte(addr);
}

inline auto write(const u16 addr, const u8 data) -> void {
    p33_tx_1byte(addr, data);
}

inline auto set_bits(const u16 addr, const u8 bits) -> void {
    p33_or_1byte(addr, bits);
}

inline auto clear_bits(const u16 addr, const u8 bits) -> void {
    p33_and_1byte(addr, u8(~bits));
}

// bits start..start + len - 1 = value
inline auto set_field(const u16 addr, const u8 start, const u8 len, const u8 value) -> void {
    P33_CON_SET(addr, start, len, value);
}
} // namespace p33
