#include <noxx/array.hpp>

#include "../hw/ana.hpp"
#include "../hw/bt.hpp"
#include "../hw/clock.hpp"
#include "../hw/wl.hpp"
#include "../irq.hpp"
#include "adc.hpp"
#include "bt-rf.hpp"
#include "p33.hpp"

namespace bt_rf {
namespace {
using hw::bt::mdm;

// the sdk's delay(): a nop loop (its unit is the loop, not a time)
[[gnu::noinline]] auto spin(u32 count) -> void {
    while(count != 0) {
        asm volatile("nop");
        count -= 1;
    }
}

// rf.delay_sys / rf.fdv50 of the sdk (bt_rf_init sets delay_sys to 24)
constexpr auto delay_sys = u32(24);
constexpr auto fdv50     = u32(85);

auto ana(const u32 n) -> v32& {
    return (&ANA_REGS.wla_con0)[n];
}

// the vco bank boundaries: [i] = the lowest frequency of bank [63] + 1 - i, [63] = the middle bank | 15
auto bank_limit = noxx::Array<u8, 64>();

// the pll's frequency table read by the hardware through mdm 0x88 (rf.pll_config_tab): 81 entries of
// {bank << 2 | 0x200 or 0x600, int << 20 | frac >> 4, 0x124} for 2400.5 + i MHz
auto pll_table = noxx::Array<u32, 243>();

// the agc table (btagc.c agc_tlb), written to the modem from the last entry down, low word first
constexpr auto agc_table = noxx::Array<u64, 64>{{
    0x00000000001f,
    0x0000000007e0,
    0xfffffffff800,
    0x2ca289248207,
    0x1c6185144103,
    0x0c2081041000,
    0x00000003efbd,
    0xf7cf3befaeb9,
    0xe78e37df6db5,
    0xd74d33cf2cb1,
    0x75d75d75d75d,
    0x75d75d75d75d,
    0x75d75d75d75d,
    0x75d75d75d75d,
    0x75d208208208,
    0x208104104104,
    0x104041041041,
    0x041000000000,
    0x75d75d75d75d,
    0x75d75d75d75d,
    0x75d75d75d75d,
    0x75d75d75d75d,
    0x75d1c61440c2,
    0x0401c61440c2,
    0x0401c61440c2,
    0x040000000000,
    0x75d75d75d75d,
    0x75d75d75d75d,
    0x75d75d75d75d,
    0x75d75d75d75d,
    0x75d0c30c30c3,
    0x0c30c30c30c3,
    0x0c3000000000,
    0x000040000000,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2bffe0,
    0x00000f2affe0,
    0x00000f29ffe0,
    0x00000f28ffe0,
    0x00000f27ffe3,
    0x00000f26fee5,
    0x00000f25fde7,
    0x00000f24fce9,
    0x00000f23fbeb,
    0x00000f22faed,
    0x00000f21f9ef,
    0x00000f20f8f1,
}};

constexpr auto txpwr_table = noxx::Array<u32, 10>{{0x73a2d1, 0x73a2d1, 0x73a2d1, 0x73a2d1, 0x73a2d1,
                                                   0x73a2d1, 0x73a2d1, 0x73a2d1, 0x73a2d1, 0x73a2d1}};
constexpr auto txset_table = noxx::Array<u32, 10>{{0xf006f2, 0xf00ef2, 0xf01ef2, 0xf03ef2, 0xf07ef2,
                                                   0xf0fef2, 0xf1fef2, 0xf3fef2, 0xf7fef2, 0xfffef2}};
// the sdk's bt_get_pwr_max_level for BT_NORMAL
constexpr auto max_level = u8(9);

// 2400.5 + i MHz / 24 MHz in 24 bit fixed point, rounded (bt_frac_pll_frac_48m / bt_frac_pll_int_48m)
constexpr auto pll_ratio(const u32 i) -> u32 {
    return ((u64(4801 + 2 * i) << 23) + 12) / 24;
}
static_assert((pll_ratio(0) & 0xff'ffff) == 349525 && (pll_ratio(2) & 0xff'ffff) == 1747627);
static_assert(pll_ratio(23) >> 24 == 100 && pll_ratio(24) >> 24 == 101 && pll_ratio(80) >> 24 == 103);

auto analog_init(const bool on) -> void {
    ana(20) = on ? 0x7eb5'fffe : 0;
    ana(21) = on ? 103 : 128;
}

auto mdm_set_timer() -> void {
    mdm(0x9c) = (mdm(0x9c) & ~0xfu) | 8;
    mdm(0x98) = (mdm(0x98) & ~0xffu) | 54;
    mdm(0x98) = (mdm(0x98) & ~0xff'0000u) | 0x36'0000;
    mdm(0x98) = (mdm(0x98) & ~0xff00u) | 0x200;
    mdm(0x98) = (mdm(0x98) & 0xff'ffff) | 0x200'0000;
    mdm(0x9c) = mdm(0x9c) & ~0xff'0000u;
    mdm(0x9c) = mdm(0x9c) & 0xff'ffff;
    spin(10);
    mdm(0xa0) = mdm(0xa0) & ~0xffu;
    mdm(0xa0) = mdm(0xa0) & ~0xff00u;
}

auto mdm_init() -> void {
    mdm_set_timer();
    mdm(0x48) = 185;
    mdm(0x00) = 0x0cff'd144;
    mdm(0x04) = 0x6e00'3cde;
    mdm(0x08) = 0x0010'0000; // 0x3210'0000 for the single carrier test
    mdm(0x0c) = 0x8080'8080;
    mdm(0x10) = 0x8000'7878;
    mdm(0x14) = 0x1064'0080;
    mdm(0x18) = 0;
    mdm(0x1c) = 0;
    mdm(0x20) = 0x3655'5537;
    mdm(0x24) = 0x0c6d'a040; // fm tx mode off
    mdm(0x28) = 0xb605'c820;
}

auto analog_part_init() -> void {
    ana(21) = ana(21) | 0x80;
    ana(0)  = 0x0011'03e5;
    ana(1)  = 0x4c14'0000;
    ana(2)  = 0x0f41'7c00;
    ana(3)  = 0x7400'ca3c;
    ana(4)  = 33;
    ana(5)  = 0x08b4'03cc;
    ana(6)  = 0x1fff'd5e7;
    ana(7)  = 0x0100'0000;
    ana(9)  = ana(9) | 0x0a58'20e0;
    ana(10) = 0x06b4'010e;
}

// pll frequency f (0.1 MHz) as integer (con12 bits 18-29) and fraction (con13 bits 0-23) of 24 MHz
auto set_freq(const u32 f10) -> void {
    const auto n    = f10 / 240;
    const auto frac = u32((u64(f10 % 240) << 24) / 240);
    ana(12)         = ana(12) & ~0x3ffc'0000u;
    ana(13)         = ana(13) & 0xff00'0000;
    ana(12)         = ana(12) | (n << 18 & 0x3ffc'0000);
    ana(13)         = ana(13) | (frac & 0xff'ffff);
}

auto set_bank(const u32 bank) -> void {
    ana(11) = ana(11) & ~0x1fc0'0000u;
    ana(11) = ana(11) | (bank << 22 & 0x1fc0'0000);
}

// restart the pll and read its 2 bit comparator (WLA_CON30 bits 1-2)
auto pll_compare() -> u32 {
    ana(9) = ana(9) & ~0x80u;
    spin(delay_sys * 5);
    ana(9) = ana(9) | 0x80;
    spin(delay_sys * 60);
    const auto r = ana(30) | ana(30) | ana(30);
    return r >> 1 & 3;
}

auto midbank() -> u32 {
    auto cap_l = u32(0);
    auto cap_h = u32(0);
    auto cap_m = u32(0);
    for(auto cap = u32(7); cap < 120; cap += 16) {
        for(auto i = 0; i < 3; i += 1) {
            set_bank(i == 0 ? cap : i == 1 ? cap - 7
                                           : cap + 8);
            const auto r                      = pll_compare();
            (i == 0 ? cap_m : i == 1 ? cap_l
                                     : cap_h) = r;
        }
        if(cap_h != cap_m || cap_l != cap_m) {
            return cap;
        }
    }
    return cap_l; // as the sdk does
}

auto bank_scan(const u32 freq) -> u8 {
    ana(11) = 0x0dd4'6524;
    ana(12) = 0x0180'0377;
    ana(13) = ana(13) | 0xb5'5555;
    ana(10) = ana(10) | 32;
    ana(21) = (ana(21) & ~0x380u) | 0x80;
    ana(12) = (ana(12) & ~0x3ffc'0000u) | 0x17c'0000; // 95 * 24 = 2280 MHz
    ana(13) = ana(13) & 0xff00'0000;

    bank_limit[63] = u8(midbank() | 15);

    auto prev_h = u32(0);
    auto prev_l = u32(0);
    for(auto i = 0; i < 63; i += 1) {
        set_bank(u32(bank_limit[63] - i));
        auto dat   = prev_l;
        auto dat_l = prev_l;
        auto dat_h = u32(0);
        while(true) {
            set_freq(dat * 10 + 22800);
            const auto r = pll_compare();
            if(r == 1) {
                dat_h = dat;
                break;
            }
            const auto next = dat + 1;
            if(r == 2) {
                if(next > 240) {
                    dat_h = 240;
                    dat_l = 240;
                    break;
                }
                dat_l = dat;
                dat   = next;
            } else {
                if(next > 240) {
                    dat_h = 240;
                    break;
                }
                dat = next;
            }
        }
        bank_limit[i] = u8((prev_h + 3 + dat_l) >> 1);
        prev_h        = dat_h;
        prev_l        = dat_l;
    }

    set_freq(freq * 10);
    const auto bank = pll_bank(u8(freq + 24));
    set_bank(bank);
    ana(10) = ana(10) & ~32u;
    return bank;
}

auto pll_config_init() -> void {
    mdm(hw::bt::mdm_reg::pll_table) = u32(reinterpret_cast<usize>(pll_table.data));
    for(auto i = u32(0); i < 81; i += 1) {
        const auto bank  = u32(pll_bank(u8(120 + i)));
        auto       ratio = pll_ratio(i);
        auto       n     = ratio >> 24;
        auto       frac  = ratio & 0xff'ffff;
        if(frac - 0x40'0000 > 0x7f'ffff) {
            pll_table[i * 3] = bank << 2 | 0x200;
        } else {
            pll_table[i * 3] = bank << 2 | 0x600;
            if(frac < 0x80'0000) {
                n -= 1;
                frac += 0x80'0000;
            } else {
                frac -= 0x80'0000;
            }
        }
        pll_table[i * 3 + 1] = n << 20 | frac >> 4;
        pll_table[i * 3 + 2] = 0x124;
    }
}

auto agc_init() -> void {
    mdm(0x50)  = mdm(0x50) | 64;
    mdm(0x198) = 0;
    for(auto i = 63; i >= 0; i -= 1) {
        mdm(0x19c) = u32(agc_table[i]);
        mdm(0x19c) = u32(agc_table[i] >> 32);
    }
    mdm(0x20)  = (mdm(0x20) & 0x3fff'ffff) | 0x8000'0000;
    mdm(0x180) = 0xf'0088;
    mdm(0x184) = 0x2070'dd14;
    mdm(0x188) = 0x2070'dd55;
    mdm(0x18c) = 0x2070'dd00;
    mdm(0x190) = 0;
    mdm(0x194) = 0;
    spin(100);
    mdm(0x180) = mdm(0x180) | 1;
    mdm(0x50)  = mdm(0x50) & ~64u;
    mdm(0x7c)  = mdm(0x7c) | 1;
}

// ---- trims (analog.c set_bt_trim_mode, bt_ldo_trim)

auto trim = Trim();

auto mset(const u32 off, const u32 bits, const u32 wait = 2) -> void {
    mdm(off) = mdm(off) | bits;
    spin(wait);
}

auto mclr(const u32 off, const u32 bits, const u32 wait = 2) -> void {
    mdm(off) = mdm(off) & ~bits;
    spin(wait);
}

auto touch(v32& reg) -> void {
    reg = reg;
}

// bits 8-23 of a modem result as a signed number
auto s16_of(const u32 v) -> i32 {
    return i32(v << 8) >> 16;
}

// the power of the tone at the modem's tx loopback (mdm 0x1d0 / 0x1d4), after a restart of the measure
auto tx_measure(const u32 wait) -> u32 {
    mdm(0x1c0) = mdm(0x1c0) & ~0x2'0000u;
    spin(wait);
    mdm(0x1c0) = mdm(0x1c0) | 0x2'0000;
    while(mdm(0x1cc) & 0x400'0000) {
    }
    const auto i = s16_of(mdm(0x1d0));
    const auto q = s16_of(mdm(0x1d4));
    return u32(i * i) + u32(q * q);
}

// the same on the rx side (mdm 0x1dc / 0x1e0)
auto rx_measure(const u32 wait) -> u32 {
    mdm(0x1c0) = mdm(0x1c0) & ~0x200'0000u;
    spin(wait);
    mdm(0x1c0) = mdm(0x1c0) | 0x200'0000;
    while(mdm(0x1d8) & 0x400'0000) {
    }
    const auto i = s16_of(mdm(0x1dc));
    const auto q = s16_of(mdm(0x1e0));
    return u32(i * i) + u32(q * q);
}

auto txtrim_analog_init() -> void {
    analog_part_init();
    ana(0) = ana(0) | 0x4'0000;
    ana(1) = ana(1) & ~0x8'0000u;
    ana(2) = ana(2) & ~0x80u;
    ana(2) = ana(2) & ~0x7000u;
    ana(3) = ana(3) & ~1u;
    ana(2) = ana(2) & ~0x100'0000u;
    ana(3) = ana(3) & ~0xf00u;
    ana(3) = ana(3) & ~0x7cu;
    ana(3) = ana(3) & ~0x10'0000u;
    ana(3) = ana(3) & ~0x20'0000u;
    ana(4) = ana(4) & ~8u;
    ana(3) = ana(3) | 0x32'0a00;
    ana(4) = ana(4) | 8;
    ana(3) = ana(3) | 1;
    ana(5) = ana(5) | 3;
    ana(5) = ana(5) | 0x840;
    touch(ana(6));
    ana(7) = ana(7) | 0x1'8001;
}

auto trim_mdm_off() -> void {
    mclr(0xa0, 0x1'0000);
    mclr(0x7c, 2);
    mclr(0x7c, 4);
}

auto trim_mdm_on() -> void {
    mset(0xa0, 0x1'0000);
    mset(0x7c, 2);
    mset(0x7c, 4);
}

// the tx loopback for the tx trims: mdm 0x1c8 gets `con8` first
auto tx_loop_on(const u32 con8) -> void {
    mset(0x1c8, con8);
    mset(0x1c8, 0x200'0000);
}

auto tx_dc_trim() -> void {
    mdm(0x1c8) = 0;
    spin(2);
    mdm(0x1c4) = 0;
    spin(2);
    mdm(0x1c0) = 0;
    spin(2);
    trim_mdm_on();
    tx_loop_on(32);
    spin(2);
    spin(2);
    mset(0x1c0, 32);
    mset(0x1c0, 0x100);
    mclr(0x1c0, 0x200);
    mset(0x1c0, 0xc00);
    mset(0x1c0, 0x1'0000);
    mset(0x1c0, 0x2'0000);
    mset(0x1c0, 0x20'0000);
    mset(0x1c4, 128);
    mset(0x1c4, 64);
    mdm(0x24) = mdm(0x24) | 0x800;
    tx_measure(5);
    // i, q, i, q from the top: offsets -40..39 in mdm 0x08 bits 0-9 (i) / 10-19 (q)
    auto best = i16(0);
    for(auto j = 3; j >= 0; j -= 1) {
        auto min = ~u32(0);
        for(auto i = -40; i < 40; i += 1) {
            const auto v = u32(i) & 0x3ff;
            if(j == 0 || j == 2) {
                mdm(0x08) = (mdm(0x08) & ~0x3ffu) | v;
            } else {
                mdm(0x08) = (mdm(0x08) & ~0xf'fc00u) | v << 10;
                if(j == 3) {
                    mdm(0x08) = mdm(0x08) & ~0x3ffu;
                }
            }
            const auto p = tx_measure(5);
            if(p < min) {
                min  = p;
                best = i16(i);
            }
        }
        const auto v = u32(best) & 0x3ff;
        if(j == 0 || j == 2) {
            mdm(0x08)    = (mdm(0x08) & ~0x3ffu) | v;
            trim.tx_dc_i = best;
        } else {
            mdm(0x08)    = (mdm(0x08) & ~0xf'fc00u) | v << 10;
            trim.tx_dc_q = best;
        }
    }
    trim_mdm_off();
    mdm(0x1c0) = 0;
    mdm(0x1c4) = 0;
    mdm(0x1c8) = 0;
    spin(2);
    mdm(0x24) = mdm(0x24) & ~0x800u;
}

auto tx_iq_trim() -> void {
    txtrim_analog_init();
    mdm(0x1c0) = 0;
    mdm(0x1c4) = 0;
    mdm(0x1c8) = 0;
    trim_mdm_on();
    tx_loop_on(21);
    touch(mdm(0x1c8));
    spin(2);
    touch(mdm(0x1c8));
    spin(2);
    mset(0x1c0, 42);
    mset(0x1c0, 0x100);
    mclr(0x1c0, 0x200);
    mset(0x1c0, 0xc00);
    mset(0x1c0, 0x1'0000);
    mset(0x1c0, 0x2'0000);
    mset(0x1c0, 0x20'0000);
    mset(0x1c4, 128);
    mset(0x1c4, 64);
    mdm(0x24) = mdm(0x24) | 0x800;
    // gain: mdm 0x10 bits 0-7 = 30..89 with bits 8-15 = 0x40
    mdm(0x10) = mdm(0x10) & ~0xff00u;
    mdm(0x10) = mdm(0x10) | 0x4000;
    tx_measure(2);
    auto min  = ~u32(0);
    auto gain = u16(0);
    for(auto i = u32(30); i < 90; i += 1) {
        mdm(0x10)    = (mdm(0x10) & ~0xffu) | i;
        const auto p = tx_measure(2);
        if(p < min) {
            min  = p;
            gain = u16(i);
        }
    }
    mdm(0x10) = (mdm(0x10) & ~0xffu) | gain;
    // phase: bits 16-23 = -30..29
    mdm(0x10) = mdm(0x10) & ~0xff'0000u;
    touch(mdm(0x10));
    min        = ~u32(0);
    auto phase = i16(0);
    for(auto i = -30; i < 30; i += 1) {
        mdm(0x10)    = (mdm(0x10) & ~0xff'0000u) | (u32(i) & 0xff) << 16;
        const auto p = tx_measure(2);
        if(p < min) {
            min   = p;
            phase = i16(i);
        }
    }
    mdm(0x10) = (mdm(0x10) & ~0xff'0000u) | (u32(phase) & 0xff) << 16;
    // the sdk's puk1: 1200 / (10 * (64 / gain or gain / 64)), puk2 = 120
    const auto ratio = gain < 64 ? u16(64 / gain) : u16(gain >> 6);
    const auto puk1  = u16(1200 / (ratio * 10));
    trim.tx_psk3     = phase;
    mdm(0x10)        = (mdm(0x10) & ~0xff00u) | 0x7800;
    mdm(0x10)        = (mdm(0x10) & ~0xffu) | (puk1 & 0xff);
    trim.tx_puk2     = 120;
    trim.tx_puk1     = i16(puk1);
    trim_mdm_off();
    mdm(0x1c0) = 0;
    mdm(0x1c4) = 0;
    mdm(0x1c8) = 0;
    spin(2);
    mdm(0x24) = mdm(0x24) & ~0x800u;
}

// the rx adc's samples (mdm 0xb8 = the buffer, 0xb4 = the capture: bit 21 run, bit 0 the q channel)
alignas(4) auto adc_buf = noxx::Array<u32, 65>();

auto rx_dc_trim() -> void {
    analog_part_init();
    ana(2)    = ana(2) & ~0x7000u;
    ana(2)    = ana(2) | 0x7000;
    ana(3)    = ana(3) & ~0xf00u;
    ana(3)    = ana(3) | 0xa01;
    ana(1)    = ana(1) & ~0x8'0000u;
    ana(2)    = ana(2) | 128;
    ana(2)    = ana(2) & ~0x100'0000u;
    mdm(0x7c) = mdm(0x7c) | 2;
    mdm(0xa0) = mdm(0xa0) | 0x1'0000;
    mdm(0x7c) = mdm(0x7c) | 16;
    touch(mdm(0x24));
    mdm(0x00) = mdm(0x00) & ~0x400'0000u;
    mdm(0xb8) = u32(reinterpret_cast<usize>(adc_buf.data));
    for(auto i = 0; i < 64; i += 1) {
        adc_buf[i] = 0;
    }
    ana(1) = ana(1) & ~0xffu;
    touch(ana(1));
    ana(1) = ana(1) & ~0x1'fe00u;
    touch(ana(1));
    ana(1) = ana(1) & ~0x4'0000u;
    ana(1) = ana(1) | 0x4'0000;
    for(auto i = 0; i < 3; i += 1) {
        mdm(0xb4) = 0x20'0000;
        while(mdm(0xb4) > 0xffff) {
        }
    }
    // WLA_CON1: i steps bits 0-7 (sign bit 8), q steps bits 9-16 (sign bit 17), stepped until the dc is small
    auto count = noxx::Array<u16, 2>();
    for(auto k = u32(0); k < 2; k += 1) {
        const auto sign  = k == 0 ? 0x100u : 0x2'0000u;
        const auto shift = k == 0 ? 0u : 9u;
        for(auto tries = 0;; tries += 1) {
            mdm(0xb4) = k | 0x20'0000;
            while(mdm(0xb4) > 0xffff) {
            }
            auto dc = i32(0);
            for(auto n = 63; n > 0; n -= 1) {
                const auto w = adc_buf[n];
                dc           = i32(u32(dc) * 0xff8 + u32(i32(w << 16) >> 3)) / 0x1000;
                dc           = i32(u32(dc) * 0xff8 + (u32(i32(w) >> 16) << 13)) / 0x1000;
            }
            const auto d   = dc / 128;
            const auto mag = dc < -127 ? -d : d;
            const auto adj = mag > 60 ? 8 : mag > 40 ? 4
                                        : mag > 12   ? 2
                                                     : 1;
            ana(1)         = dc < -127 ? ana(1) | sign : ana(1) & ~sign;
            count[k]       = u16(count[k] + adj);
            ana(1)         = ana(1) & ~(0xffu << shift);
            ana(1)         = ana(1) | (count[k] & 0xffu) << shift;
            if(u32(d * d) < 26) {
                break;
            }
            if(tries > 5000) {
                ana(1) = ana(1) & ~0xffu;
                touch(ana(1));
                ana(1) = ana(1) & ~0x1'fe00u;
                touch(ana(1));
                break;
            }
        }
    }
    trim.rx_dc_i = i16(count[0]);
    trim.rx_dc_q = i16(count[1]);
    ana(1)       = ana(1) & ~0x4'0000u;
    mdm(0x7c)    = mdm(0x7c) & ~2u;
    mdm(0xa0)    = mdm(0xa0) & ~0x1'0000u;
    mdm(0x7c)    = mdm(0x7c) & ~16u;
    mdm(0x00)    = mdm(0x00) | 0x400'0000;
}

auto rx_iq_trim() -> void {
    analog_part_init();
    ana(6)     = ana(6) & ~0x1ff'c000u;
    ana(6)     = ana(6) | 0x4000;
    ana(5)     = ana(5) & ~0x180'0038u;
    ana(5)     = ana(5) | 0x180'0000;
    ana(2)     = ana(2) & ~0x7000u;
    ana(1)     = ana(1) & ~0x3c0'0000u;
    ana(3)     = ana(3) & ~0xffcu;
    ana(2)     = ana(2) | 0x5000;
    ana(1)     = ana(1) | 0x140'0000;
    ana(3)     = ana(3) | 0xa01;
    ana(1)     = ana(1) & ~0x4'0000u;
    ana(1)     = ana(1) | 0x8'0000;
    ana(2)     = ana(2) | 128;
    ana(0)     = ana(0) | 0x4'0000;
    ana(3)     = ana(3) | 0x32'0000;
    ana(4)     = ana(4) | 8;
    ana(5)     = ana(5) | 7;
    ana(5)     = ana(5) | 0x840;
    ana(6)     = ana(6) & ~0x2000u;
    mdm(0x1c8) = 0;
    spin(2);
    mdm(0x1c4) = 0;
    spin(2);
    mdm(0x1c0) = 0;
    spin(2);
    trim_mdm_on();
    mset(0x1c8, 32);
    mset(0x1c8, 0x200'0000);
    mset(0x1c8, 0x1'0000);
    mset(0x1c8, 0x10'0000);
    mset(0x1c0, 32);
    mset(0x1c0, 0x100);
    mclr(0x1c0, 0x200);
    touch(mdm(0x1c0));
    spin(2);
    mset(0x1c0, 0x1'0000);
    mset(0x1c0, 0x2'0000);
    mset(0x1c0, 0x20'0000);
    spin(2);
    mset(0x1c0, 0x100'0000);
    mset(0x1c0, 0x200'0000);
    mset(0x1c0, 0x2000'0000);
    mset(0x1c4, 128);
    mset(0x1c4, 64);
    mdm(0x24) = mdm(0x24) | 0x800;
    mdm(0x10) = (mdm(0x10) & 0xff'ffff) | 0x8000'0000;
    mdm(0x14) = mdm(0x14) & ~0xff00u;
    // gain: mdm 0x14 bits 0-7 = 100..139, the 6th measure of each
    auto min  = ~u32(0);
    auto gain = i16(0);
    for(auto i = u32(100); i < 140; i += 1) {
        mdm(0x14) = (mdm(0x14) & ~0xffu) | i;
        for(auto j = 0; j < 5; j += 1) {
            rx_measure(5);
        }
        const auto iv = s16_of(mdm(0x1dc));
        const auto qv = s16_of(mdm(0x1e0));
        const auto p  = u32(iv * iv) + u32(qv * qv);
        if(p < min) {
            min  = p;
            gain = i16(i);
        }
    }
    mdm(0x14)    = (mdm(0x14) & ~0xffu) | (u32(gain) & 0xff);
    trim.rx_puk2 = gain;
    // phase: bits 8-15 = -20..19, the mean of 5 measures
    mdm(0x14) = mdm(0x14) & ~0xff00u;
    touch(mdm(0x14));
    min        = ~u32(0);
    auto phase = i16(0);
    for(auto i = -20; i < 20; i += 1) {
        mdm(0x14) = (mdm(0x14) & ~0xff00u) | (u32(i) << 8 & 0xff00);
        auto sum  = u32(0);
        for(auto j = 0; j < 5; j += 1) {
            sum += rx_measure(2);
        }
        const auto mean = u32(i32(sum) / 5);
        if(mean < min) {
            min   = mean;
            phase = i16(i);
        }
    }
    mdm(0x14)    = mdm(0x14) & ~0xff00u;
    mdm(0x14)    = mdm(0x14) | (u32(phase) << 8 & 0xff00);
    trim.rx_psk3 = phase;
    trim_mdm_off();
    mclr(0x1c8, 0x300'0000);
    mdm(0x24) = mdm(0x24) & ~0x800u;
}

// reset_trim_info: the modem / WLA_CON1 trims
auto apply_trim() -> void {
    mdm(0x08) = (mdm(0x08) & ~0x3ffu) | (u32(trim.tx_dc_i) & 0x3ff);
    mdm(0x08) = (mdm(0x08) & ~0xf'fc00u) | (u32(trim.tx_dc_q) & 0x3ff) << 10;
    mdm(0x10) = (mdm(0x10) & ~0xffu) | (u32(trim.tx_puk1) & 0xff);
    mdm(0x10) = (mdm(0x10) & ~0xff00u) | (u32(trim.tx_puk2) & 0xff) << 8;
    mdm(0x10) = (mdm(0x10) & ~0xff'0000u) | (u32(trim.tx_psk3) & 0xff) << 16;
    ana(1)    = (ana(1) & ~0xffu) | (u32(trim.rx_dc_i) & 0xff);
    ana(1)    = (ana(1) & ~0x1'fe00u) | (u32(trim.rx_dc_q) & 0xff) << 9;
    mdm(0x14) = (mdm(0x14) & ~0xffu) | (u32(trim.rx_puk2) & 0xff);
    mdm(0x14) = (mdm(0x14) & ~0xff00u) | (u32(trim.rx_psk3) & 0xff) << 8;
}

// the ldo levels: WLA_CON10 (charge pump, divider, vco 1 / 2), WLA_CON8 (crystal), WLA_CON3 (rx adc),
// WLA_CON4 (rx adc reference), WLA_CON6 (mixer)
struct LdoField {
    u8  reg;
    u8  shift;
    u32 mask;
};
constexpr auto ldo_fields = noxx::Array<LdoField, 8>{{
    {10, 18, 0x1c'0000},
    {10, 21, 0xe0'0000},
    {10, 24, 0x700'0000},
    {10, 2, 0x1c},
    {8, 2, 0x8000'000c}, // bits 2-3 and 31
    {3, 24, 0x700'0000},
    {4, 9, 0x600},
    {6, 10, 0x1c00},
}};

// set_ldo_trim_res: not used with more than one level at 0 (not measured)
auto apply_ldo_trim() -> void {
    auto zeros = 0;
    for(const auto l : trim.ldo) {
        zeros += l == 0 ? 1 : 0;
    }
    spin(20);
    if(zeros > 1) {
        return;
    }
    for(auto n = 0; n < 8; n += 1) {
        if(!(trim.ldo_en >> n & 1)) {
            continue;
        }
        const auto& f = ldo_fields[n];
        const auto  l = u32(trim.ldo[n]);
        const auto  v = n == 4 ? (l & 3) << 2 | (l >> 2) << 31 : l << f.shift & f.mask;
        ana(f.reg)    = ana(f.reg) & ~f.mask;
        ana(f.reg)    = ana(f.reg) | v;
    }
}

// BT_CP_EN: which ldo goes to the adc (WLA_CON0 bits 11-13)
auto ldo_select(const u32 sel) -> void {
    ana(0) = (ana(0) & ~0x3800u) | (sel & 7) << 11;
}

// get_ldo_voltage: the selected ldo through the bt mux (WLA_CON4 bit 6) to the adc's channel 15, in mv
auto ldo_mv(const u32 sel, const u16 raw_vbg) -> u32 {
    ldo_select(sel);
    spin(200);
    p33::set_field(p33::reg::ana_con4, 0, 1, 0);
    ana(4) = ana(4) | 0x40;
    return adc::to_mv(adc::sample(15, 5), raw_vbg);
}

// raise a level from 0 until the voltage exceeds `above` mv (7 at most). set(level) sets the registers
template <class Set>
auto ldo_search(const u32 sel, const u16 raw_vbg, const u32 above, const u8 max, Set set) -> u8 {
    auto l = u8(0);
    while(true) {
        set(u32(l));
        spin(10);
        if(ldo_mv(sel, raw_vbg) > above || l == max) {
            return l;
        }
        l += 1;
    }
}

// btpll_trim_en: WLA_CON10 bit 27 on, bits 28-30 = what is measured
auto pll_trim_select(const u32 sel) -> void {
    ana(10) = ana(10) & ~0x7800'0000u;
    ana(10) = ana(10) | (sel != 0 ? 1u << 27 | (sel & 7) << 28 : 0);
}

auto ldo_trim() -> void {
    const auto saved0  = u32(ana(0));
    const auto saved3  = u32(ana(3));
    const auto saved4  = u32(ana(4));
    const auto saved5  = u32(ana(5));
    const auto saved6  = u32(ana(6));
    const auto saved8  = u32(ana(8));
    const auto saved9  = u32(ana(9));
    const auto saved10 = u32(ana(10));
    const auto saved18 = u32(ana(18));
    const auto vdc13   = p33::read(p33::reg::ana_con6);
    for(auto& l : trim.ldo) {
        l = 0;
    }
    trim.ldo_en = 0;
    auto lock   = irq::Lock();
    ldo_select(0);
    const auto raw_vbg = adc::sample(adc::Pmu::Vbg, 5);
    const auto in      = [](const u8 l, const u8 lo, const u8 hi) { return l >= lo && l <= hi; };
    const auto pll_ldo = [&](const u32 n, const u32 sel, const u32 above, const u32 base, const u8 lo, const u8 hi) {
        pll_trim_select(sel);
        const auto& f = ldo_fields[n];
        trim.ldo[n]   = ldo_search(2, raw_vbg, above, 7, [&](const u32 l) {
            ana(10) = ana(10) & ~0x7fc'001cu;
            ana(10) = ana(10) | l << f.shift | base;
        });
        trim.ldo_en |= in(trim.ldo[n], lo, hi) ? 1 << n : 0;
    };
    pll_ldo(0, 2, 1050, 0x6a0'000c, 2, 6);
    pll_ldo(1, 3, 1050, 0x614'000c, 2, 6);
    pll_ldo(2, 4, 1050, 0xb4'000c, 2, 6);
    pll_ldo(3, 5, 850, 0x6b4'0000, 0, 4);
    ana(10) = saved10;
    pll_trim_select(0);
    // the crystal's: sdk values in WLA_CON8 / 9 while measuring
    trim.ldo[4] = ldo_search(1, raw_vbg, 1100, 7, [](const u32 l) {
        ana(8) = 0x376d'5281;
        ana(9) = 0x5000'0702;
        ana(8) = ana(8) & 0x7fff'fff3;
        ana(8) = ana(8) | (l & 3) << 2 | (l >> 2) << 31;
    });
    trim.ldo_en |= in(trim.ldo[4], 3, 7) ? 1 << 4 : 0;
    ana(8) = saved8;
    ana(9) = saved9;
    // the rx adc's and its reference
    const auto rx_adc = [](const u32 con18, const u32 keep3, const u32 con3, const u32 con4) {
        ana(0)  = ana(0) & 0xff00'3fc0;
        ana(18) = ana(18) & ~0x1f'8000u;
        ana(3)  = ana(3) & keep3;
        ana(4)  = ana(4) & ~0x7f8u;
        ana(0)  = ana(0) | 0x27'4025;
        ana(18) = ana(18) | con18;
        ana(3)  = ana(3) | con3;
        ana(4)  = ana(4) | con4;
    };
    trim.ldo[5] = ldo_search(2, raw_vbg, 1100, 7, [&](const u32 l) { rx_adc(0x1d'8000, 0x3801'ffff, l << 24 | 0x4032'0000, 0x358); });
    trim.ldo_en |= in(trim.ldo[5], 3, 7) ? 1 << 5 : 0;
    ana(0)      = saved0;
    ana(3)      = saved3;
    ana(4)      = saved4;
    ana(18)     = saved18;
    trim.ldo[6] = ldo_search(2, raw_vbg, 850, 3, [&](const u32 l) { rx_adc(0x19'8000, 0x3805'ffff, 0x4532'0000, (l << 9 & 0x600) | 88); });
    trim.ldo_en |= 1 << 6;
    ana(0)  = saved0;
    ana(3)  = saved3;
    ana(4)  = saved4;
    ana(18) = saved18;
    // the mixer's, with vdc13 at 1.25 v
    trim.ldo[7] = ldo_search(2, raw_vbg, 980, 7, [](const u32 l) {
        p33::set_field(p33::reg::ana_con6, 0, 3, 4);
        ana(0) = ana(0) & ~0x3'c03fu;
        ana(5) = ana(5) & ~0x1fe0'8803u;
        ana(6) = ana(6) & ~0x3ce0u;
        ana(0) = 0x2'c025;
        ana(5) = 0x8a0'8801;
        ana(6) = (l << 10 & 0x1c00) | 224;
    });
    trim.ldo_en |= in(trim.ldo[7], 3, 7) ? 1 << 7 : 0;
    ana(0) = saved0;
    ana(5) = saved5;
    ana(6) = saved6;
    ldo_select(0);
    // as after a boot with stored trims: the bt mux and vdc13 as before
    ana(4) = ana(4) & ~0x40u;
    p33::write(p33::reg::ana_con6, vdc13);
}

// set_bt_trim_mode
auto trim_init(const Trim* const stored) -> void {
    if(stored != nullptr) {
        trim = *stored;
        apply_trim();
        apply_ldo_trim();
        return;
    }
    txtrim_analog_init();
    tx_dc_trim();
    tx_iq_trim();
    rx_dc_trim();
    rx_iq_trim();
    analog_part_init();
    apply_trim();
    ldo_trim();
    apply_ldo_trim();
}

// clk_set_osc_cap: WLA_CON8 bits 11-14 / 15-18
auto set_osc_cap(const u32 l, const u32 r) -> void {
    ana(8) = ana(8) & ~0x7'f800u;
    ana(8) = ana(8) | (l < 15 ? l : 15) << 11 | (r < 15 ? r : 15) << 15;
}

auto analog_init_all(const Trim* const stored) -> void {
    analog_init(false);
    mdm(0x50) = mdm(0x50) | 64;
    mdm_init();
    analog_part_init();
    ana(13)         = 0x400'0000;
    const auto bank = bank_scan(0x9ac); // 2476 MHz
    ana(11)         = (bank & 127) << 22 | 0x14'6524;
    ana(12)         = 0x019c'0377;
    ana(18)         = 0x0f3d'8000;
    ana(19)         = 0x16c4;
    ana(13)         = ana(13) | 0x25'5555;
    ana(9)          = ana(9) | 32;
    spin(fdv50 * 150);
    ana(9) = ana(9) | 128;
    trim_init(stored);
    analog_init(true);
    pll_config_init();
    set_osc_cap(CONFIG_AC636N_OSC_CAP, CONFIG_AC636N_OSC_CAP);
    agc_init();
}
} // namespace

auto pll_bank(const u8 freq) -> u8 {
    for(auto i = 1; i < 63; i += 1) {
        if(bank_limit[i] > freq) {
            return u8(bank_limit[63] + 1 - i);
        }
    }
    return 0;
}

auto tx_power(const u8 level) -> u32 {
    return txpwr_table[level > max_level ? max_level : level];
}

auto tx_set(const u8 level) -> u32 {
    return txset_table[level > max_level ? max_level : level];
}

auto init(const Trim* const stored) -> const Trim& {
    ana(1) = ana(1) | 1u << 30;
    // fm tx mode off
    auto& clock    = CLOCK_REGS;
    clock.clk_con1 = clock.clk_con1 & ~0xc000u;
    clock.clk_con1 = clock.clk_con1 & ~0xc'0000u;
    clock.clk_con1 = clock.clk_con1 & ~0x30'0000u;
    spin(delay_sys * 10);
    auto& wl = WL_REGS;
    wl.con0  = wl.con0 | 0x80;
    wl.con0  = (wl.con0 & ~0x1f'0000u) | 0xc'0000;
    spin(delay_sys * 10);
    wl.con0 = wl.con0 | 1;
    spin(delay_sys * 10);
    mdm(0x40)                       = mdm(0x40) | 0x400;
    hw::bt::reg(hw::bt::bredr_base) = hw::bt::reg(hw::bt::bredr_base) | 0xc000'0000;
    spin(delay_sys * 10);
    mdm(0x40) = 0xffff;
    mdm(0x40) = mdm(0x40) & ~0x302u;
    mdm(0x78) = 15;
    mdm(0x78) = mdm(0x78) | 0x1f0;
    mdm_init();
    analog_init_all(stored);
    hw::bt::reg(hw::bt::bredr_base) = hw::bt::reg(hw::bt::bredr_base) | 0xc000'0000;
    spin(delay_sys * 10);
    return trim;
}
} // namespace bt_rf
