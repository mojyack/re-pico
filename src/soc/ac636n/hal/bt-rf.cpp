#include "bt-rf.hpp"
#include "../hw/ana.hpp"
#include "../hw/bt.hpp"
#include "../hw/clock.hpp"
#include "../hw/wl.hpp"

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
u8 bank_limit[64];

// the pll's frequency table read by the hardware through mdm 0x88 (rf.pll_config_tab): 81 entries of
// {bank << 2 | 0x200 or 0x600, int << 20 | frac >> 4, 0x124} for 2400.5 + i MHz
u32 pll_table[243];

// the agc table (btagc.c agc_tlb), written to the modem from the last entry down, low word first
constexpr u64 agc_table[64] = {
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
};

constexpr u32 txpwr_table[10] = {0x73a2d1, 0x73a2d1, 0x73a2d1, 0x73a2d1, 0x73a2d1,
                                 0x73a2d1, 0x73a2d1, 0x73a2d1, 0x73a2d1, 0x73a2d1};
constexpr u32 txset_table[10] = {0xf006f2, 0xf00ef2, 0xf01ef2, 0xf03ef2, 0xf07ef2,
                                 0xf0fef2, 0xf1fef2, 0xf3fef2, 0xf7fef2, 0xfffef2};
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
    mdm(hw::bt::mdm_reg::pll_table) = u32(reinterpret_cast<usize>(pll_table));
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

auto analog_init_all() -> void {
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
    // sdk: set_bt_trim_mode(0) (trims from its vm, or measured), freq_2_cap: not ported
    analog_init(true);
    pll_config_init();
    // sdk: clk_set_default_osc_cap(): the crystal's load caps (WLA_CON8) are left as they are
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

auto init() -> void {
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
    analog_init_all();
    hw::bt::reg(hw::bt::bredr_base) = hw::bt::reg(hw::bt::bredr_base) | 0xc000'0000;
    spin(delay_sys * 10);
}
} // namespace bt_rf
