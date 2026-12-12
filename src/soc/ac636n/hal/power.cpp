#include <noxx/array.hpp>

#include "../hw/adc.hpp"
#include "../hw/clock.hpp"
#include "../hw/dsp.hpp"
#include "../hw/iomap.hpp"
#include "../hw/p33.hpp"
#include "../hw/sfc.hpp"
#include "../hw/system.hpp"
#include "../hw/usb-io.hpp"
#include "../hw/usb.hpp"
#include "../irq.hpp"
#include "p33.hpp"
#include "power.hpp"
#include "time.hpp"

#define RAM [[gnu::section(".ram_code"), gnu::noinline]]

namespace power {
namespace {
// P3_LDO5V_CON / P3_LVCMP_CON / P3_L5DEM_CON
namespace det {
constexpr auto en          = u8(1 << 0);
constexpr auto edge_fall   = u8(1 << 1);
constexpr auto edge_wkup   = u8(1 << 3);
constexpr auto cmp_sel     = u8(1 << 4); // LVCMP: the comparator against VBAT (COMPH)
constexpr auto level       = u8(1 << 5);
constexpr auto pending_clr = u8(1 << 6);
} // namespace det

// P3_CHG_WKUP
namespace chg_wkup {
constexpr auto level_det   = u8(1 << 0);
constexpr auto edge_det    = u8(1 << 1);
constexpr auto en          = u8(1 << 4);
constexpr auto pending_clr = u8(1 << 6);
} // namespace chg_wkup

constexpr auto charger_en    = u8(1 << 0);
constexpr auto charger_bg_en = u8(1 << 1);
constexpr auto full_v_4202   = u8(8);

constexpr auto port_flt_2ms = u8(7);

// IOMAP CON1 bit 5: the flash on port b (the sdk's spi_get_port())
constexpr auto iomap1_flash_port_b = u32(1 << 5);
constexpr auto cache_idle          = u32(1 << 5);
constexpr auto sfc_busy            = u32(1 << 31);
constexpr auto sfc_enable          = u32(1 << 0);
// P33 PMU_CON (the cpu side of the p33 interface)
constexpr auto pmu_con_flash_power = u32(1 << 14);
constexpr auto pmu_con_soft_off    = u32(1 << 4);
// CLOCK PWR_CON bit 2: power down the core
constexpr auto pwr_con_off = u32(1 << 2);

// P33 RTC_CON (the cpu side): bit 0 a p33 wake-up pending (P3_WKUP_SRC), bit 4 its interrupt enable,
// bits 5-7 other pendings, cleared by bits 13-15
constexpr auto rtc_con_wkup_pending = u32(1 << 0);
constexpr auto rtc_con_wkup_ie      = u32(1 << 4);
constexpr auto irq_wakeup           = u8(10);
constexpr auto irq_wakeup_priority  = u8(1);

auto          reason       = WakeReason();
auto          charger_cc   = u8(14); // 300 mA
auto          wake_handler = WakeHandler();
volatile auto wake_count   = u32(0);

auto port_regs(const u32 port) -> hw::port_flash::Regs& {
    return *(hw::port_flash::Regs*)(PORTA_BASE + (PORTB_BASE - PORTA_BASE) * port);
}

auto io_number(const gpio::Line& line) -> u8 {
    return u8(u32(line.port) * 16 + line.pin);
}

auto flash_port_b() -> bool {
    return IOMAP_REGS.con1 & iomap1_flash_port_b;
}

RAM auto ram_delay(const u32 loops) -> void {
    for(auto i = u32(0); i < loops; i += 1) {
        asm volatile("nop");
    }
}

RAM auto ram_input(hw::port_flash::Regs& r, const u32 mask) -> void {
    r.pu   = r.pu & ~mask;
    r.pd   = r.pd & ~mask;
    r.die  = r.die & ~mask;
    r.dieh = r.dieh & ~mask;
    r.dir  = r.dir | mask;
}

RAM auto ram_zero(const u32 addr) -> void {
    *(v32*)addr = 0;
}

// the sdk's close_all_analog()
RAM auto close_all_analog() -> void {
    CLOCK_REGS.clk_con0 = CLOCK_REGS.clk_con0 | 3;
    CLOCK_REGS.clk_con0 = CLOCK_REGS.clk_con0 & ~u32(1 << 8);
    for(auto addr = u32(ANA_BASE); addr < ANA_BASE + 244; addr += 4) {
        ram_zero(addr);
    }
    if((SYSTEM_REGS.chip_id & 14) > 5) {
        auto& r = *(v32*)(ANA_BASE + 0xe0);
        r       = r | 32;
        r       = r & ~u32(0x7c0);
    }
    ADC_REGS.con        = 0;
    ADC_REGS.con        = 0;
    USB_REGS.con0       = 0;
    CLOCK_REGS.pll_con  = 0;
    CLOCK_REGS.pll_con1 = 0;
    p33::write(p33::reg::lrc_con0, 0);
    p33::write(p33::reg::lrc_con1, 0);
}

// the sdk's close_flash(): the sfc off, the flash's pins released, its power pin (PD4) low for a while.
// the flash: clk PD0, do PD1, power PD4; port a: cs PD3, di PD2; port b: cs PC1, di PC2
RAM auto close_flash(const bool port_b) -> void {
    while(!(DSP_REGS.con & cache_idle)) {
    }
    while(SFC_REGS.con & sfc_busy) {
    }
    SFC_REGS.con     = SFC_REGS.con & ~sfc_enable;
    P33_REGS.pmu_con = P33_REGS.pmu_con & ~pmu_con_flash_power;
    auto&      d     = PORTD_REGS;
    auto&      r     = port_b ? PORTC_REGS : PORTD_REGS;
    const auto cs    = port_b ? u32(1 << 1) : u32(1 << 3);
    ram_input(d, 3);
    ram_input(r, 1 << 2);
    ram_input(r, cs);
    r.pu  = r.pu | cs;
    d.out = d.out & ~u32(1 << 4);
    d.dir = d.dir & ~u32(1 << 4);
    ram_delay(5000);
    r.pu = r.pu & ~cs;
    ram_input(d, 1 << 4);
}

[[noreturn]] RAM auto ram_off(const bool port_b) -> void {
    auto count = u32(0);
    while(true) {
        close_all_analog();
        close_flash(port_b);
        ram_zero(SPI0_BASE);
        ram_zero(SPI1_BASE);
        ram_zero(SPI2_BASE);
        ram_zero(SD0_BASE);
        ram_zero(SD0_BASE + 4);
        ram_zero(SD0_BASE + 8);
        ram_zero(SD1_BASE);
        ram_zero(SD1_BASE + 4);
        ram_zero(SD1_BASE + 8);
        ram_zero(IIC_BASE);
        ram_zero(IIC_BASE + 12);
        ram_zero(PLED_BASE);
        p33::write(p33::reg::ana_lat, 0xff);
        p33::write(p33::reg::wkup_cpnd, 0xff);
        P33_REGS.pmu_con   = P33_REGS.pmu_con | pmu_con_soft_off;
        CLOCK_REGS.pwr_con = CLOCK_REGS.pwr_con | pwr_con_off;
        count += 1;
        if(count > 100) {
            p33::set_bits(p33::reg::pr_pwr, 0x10); // reset
        }
    }
}

// the sdk's board_set_soft_poweroff(): every pin an input without pulls but the protected ones
auto pins_off(const gpio::Line* const wake, const usize wake_count, const gpio::Line* const keep,
              const usize keep_count) -> void {
    auto off     = noxx::to_array<u32>({0xffff, 0xffff, 0xffff, 0xffff});
    auto protect = [&off](const gpio::Line& line) { off[u32(line.port)] &= ~(1u << line.pin); };
    // the flash: power PD4, clk PD0, do PD1; port a: cs PD3, di PD2; port b: cs PC1, di PC2
    protect({gpio::Port::D, 0});
    protect({gpio::Port::D, 1});
    protect({gpio::Port::D, 4});
    if(flash_port_b()) {
        protect({gpio::Port::C, 1});
        protect({gpio::Port::C, 2});
    } else {
        protect({gpio::Port::D, 2});
        protect({gpio::Port::D, 3});
    }
    for(auto i = usize(0); i < wake_count; i += 1) {
        protect(wake[i]);
    }
    for(auto i = usize(0); i < keep_count; i += 1) {
        protect(keep[i]);
    }
    for(auto port = u32(0); port < 4; port += 1) {
        auto& r = port_regs(port);
        r.dir   = r.dir | off[port];
        r.pu    = r.pu & ~off[port];
        r.pd    = r.pd & ~off[port];
        r.die   = r.die & ~off[port];
        r.dieh  = r.dieh & ~off[port];
    }
    // usb dp / dm as inputs without pulls (usb_iomode(1), then the gpio settings)
    namespace io     = hw::usb_io::con0;
    USB_IO_REGS.con0 = USB_IO_REGS.con0 | io::io_mode | (1 << 8);
    USB_REGS.con0    = USB_REGS.con0 & ~u32(1);
    USB_IO_REGS.con0 = USB_IO_REGS.con0 & ~(io::dp_pu | io::dm_pu | io::dp_pd | io::dm_pd);
    USB_IO_REGS.con0 = USB_IO_REGS.con0 | (1 << 2) | (1 << 3);
    USB_IO_REGS.con0 = USB_IO_REGS.con0 & ~(io::dp_die | io::dm_die | (1 << 13) | (1 << 14));
}

// __hw_power_set_wakeup_IO(): falling edge, pull-up, filter
auto wake_port(const u8 index, const gpio::Line& line) -> void {
    auto&      r    = gpio::regs(line);
    const auto mask = 1u << line.pin;
    r.dir           = r.dir | mask;
    r.dieh          = r.dieh | mask;
    r.pu            = r.pu | mask;
    r.pd            = r.pd & ~mask;
    const auto bit  = u8(1 << index);
    p33::set_bits(p33::reg::wkup_edge, bit);
    p33::set_bits(p33::reg::wkup_cpnd, bit);
    p33::set_bits(p33::reg::wkup_en, bit);
    p33::set_bits(p33::reg::wkup_flen, bit);
    p33::set_field(p33::reg::port_sel10 + index, 0, 6, io_number(line));
    p33::set_field(p33::reg::port_flt, 0, 3, port_flt_2ms);
}

// the plug-in / plug-out edges wake (the sdk's charge_init, the edges as its ldo5v_detect() leaves them)
auto ldo5v_wake_edges() -> void {
    p33::set_field(p33::reg::ldo5v_con, 1, 1, ldo5v() ? 1 : 0);
    p33::set_field(p33::reg::lvcmp_con, 1, 1, 0);
    p33::set_field(p33::reg::lvcmp_con, 1, 1, lvcmp() ? 1 : 0);
    p33::set_bits(p33::reg::ldo5v_con, det::pending_clr);
    p33::set_bits(p33::reg::lvcmp_con, det::pending_clr);
}

// power_wakeup_exit(): the pending wake-ups cleared
auto clear_wake_pending() -> void {
    const auto src = p33::read(p33::reg::wkup_src);
    if(src & 2) {
        const auto pnd = p33::read(p33::reg::wkup_pnd);
        for(auto i = 0; i < 8; i += 1) {
            if(pnd & (1 << i)) {
                p33::write(p33::reg::wkup_cpnd, u8(1 << i));
            }
        }
    }
    if(src & 8) {
        const auto sub = p33::read(p33::reg::wkup_sub);
        if(sub & 1) {
            p33::set_bits(p33::reg::lvcmp_con, det::pending_clr);
        }
        if(sub & 2) {
            p33::set_bits(p33::reg::ldo5v_con, det::pending_clr);
        }
        if(sub & 4) {
            p33::set_bits(p33::reg::l5dem_con, det::pending_clr);
        }
    }
}
// the sdk's wakeup_irq_handler() / __hw_wakeup_source(): every pending source cleared
[[gnu::interrupt]] auto wakeup_isr() -> void {
    auto& con = P33_REGS.rtc_con;
    if(con & rtc_con_wkup_pending) {
        const auto src = p33::read(p33::reg::wkup_src);
        if(src & 2) {
            const auto pnd = p33::read(p33::reg::wkup_pnd);
            if(pnd != 0) {
                p33::write(p33::reg::wkup_cpnd, pnd);
            }
        }
        if(src & 8) {
            const auto sub = p33::read(p33::reg::wkup_sub);
            if(sub & 1) {
                p33::set_bits(p33::reg::lvcmp_con, det::pending_clr);
            }
            if(sub & 2) {
                p33::set_bits(p33::reg::ldo5v_con, det::pending_clr);
            }
            if(sub & 4) {
                p33::set_bits(p33::reg::l5dem_con, det::pending_clr);
            }
        }
        if(src & 0x40) {
            // the charger's full flag: as the sdk, cleared and its detection off (soft_off() has it off)
            p33::set_bits(p33::reg::chg_wkup, chg_wkup::pending_clr);
            p33::clear_bits(p33::reg::chg_wkup, chg_wkup::edge_det | chg_wkup::level_det);
        }
    }
    for(auto bit = 5; bit < 8; bit += 1) {
        if(con & (1u << bit)) {
            con = con | 1u << (bit + 8);
        }
    }
    wake_count = wake_count + 1;
    time::wake();
    if(wake_handler != nullptr) {
        wake_handler();
    }
}
} // namespace

auto wake_irq_enable(const gpio::Line* const lines, const usize count, const WakeHandler handler) -> void {
    wake_handler = handler;
    p33::write(p33::reg::wkup_en, 0);
    for(auto i = usize(0); i < count && i < 8; i += 1) {
        wake_port(u8(i), lines[i]);
    }
    irq::install(irq_wakeup, irq_wakeup_priority, wakeup_isr);
    P33_REGS.rtc_con = P33_REGS.rtc_con | rtc_con_wkup_ie;
}

auto wake_irq_disable() -> void {
    irq::uninstall(irq_wakeup);
    P33_REGS.rtc_con = P33_REGS.rtc_con & ~rtc_con_wkup_ie;
    p33::write(p33::reg::wkup_en, 0);
    p33::write(p33::reg::wkup_cpnd, 0xff);
}

auto wake_irq_count() -> u32 {
    return wake_count;
}

auto efuse_page(const u8 page) -> u32 {
    auto value = u32(0);
    for(auto i = 0; i < 4; i += 1) {
        p33::write(p33::reg::efuse_con0, u8(page << 6));
        p33::write(p33::reg::efuse_con1, u8(i << 2 | 0x82));
        time::delay(50);
        value |= u32(p33::read(p33::reg::efuse_rdat)) << (i * 8);
        p33::clear_bits(p33::reg::efuse_con1, 2);
    }
    return value;
}

auto init() -> void {
    reason = {
        .src = p33::read(p33::reg::wkup_src),
        .pnd = p33::read(p33::reg::wkup_pnd),
        .sub = p33::read(p33::reg::wkup_sub),
        .rst = p33::read(p33::reg::rst_src),
    };
    // what a soft-off leaves in the p33 domain, a wake-up boot does not reset it: the analog latch
    // (P3_ANA_LAT, power_wakeup_init(); the adc reads 0 while it is set), ANA_CON1 bits 3-5 (power_init())
    p33::write(p33::reg::ana_lat, 0);
    p33::clear_bits(p33::reg::ana_con1, 0x38);
    // the port wake-ups of a soft-off off again
    p33::write(p33::reg::wkup_en, 0);
    p33::write(p33::reg::wkup_cpnd, 0xff);
    // charge_init(): LDO5V (rising edge: plugged in) and LVCMP, no load on LDO5V
    p33::set_field(0x0c, 0, 1, 0); // P3_L5V_CON0: the 100k pull-down off
    p33::set_field(p33::reg::ldo5v_con, 0, 1, 1);
    p33::set_field(p33::reg::ldo5v_con, 1, 1, 0);
    p33::set_bits(p33::reg::ldo5v_con, det::pending_clr);
    p33::set_field(p33::reg::ldo5v_con, 3, 1, 1);
    p33::set_field(p33::reg::lvcmp_con, 0, 1, 1);
    p33::set_field(p33::reg::lvcmp_con, 1, 1, 0);
    p33::set_bits(p33::reg::lvcmp_con, det::pending_clr);
    p33::set_field(p33::reg::lvcmp_con, 3, 1, 1);
    p33::set_field(p33::reg::lvcmp_con, 4, 1, 1);
}

auto ldo5v() -> bool {
    return p33::read(p33::reg::ldo5v_con) & det::level;
}

auto lvcmp() -> bool {
    const auto con = p33::read(p33::reg::lvcmp_con);
    return ((con & det::level) != 0) != ((con & det::edge_fall) != 0);
}

auto charger_init(const ChargerConfig& config, const u8 vbat_trim) -> void {
    // charge_config(): the efuse step for 4.202 V, the others relative to it
    const auto base = vbat_trim == 0xf ? full_v_4202 : vbat_trim;
    auto       step = i32(base) + i32(config.full_v) - i32(full_v_4202);
    step            = step < 0 ? 0 : step > 15 ? 15
                                               : step;
    p33::set_field(p33::reg::chg_con1, 0, 4, u8(step));
    p33::set_field(p33::reg::chg_con2, 4, 3, config.full_ma);
    p33::set_field(p33::reg::chg_con1, 4, 4, 0);
    charger_stop();
    charger_cc = config.ma;
}

auto charger_start(const bool trickle) -> void {
    // the full flag as a wake-up source (only read here, there is no interrupt for it)
    p33::set_field(p33::reg::chg_wkup, 5, 1, 0);
    p33::set_field(p33::reg::chg_wkup, 2, 2, 0);
    p33::set_bits(p33::reg::chg_wkup, chg_wkup::edge_det | chg_wkup::level_det | chg_wkup::en | chg_wkup::pending_clr);
    charger_set_trickle(trickle);
    p33::set_bits(p33::reg::chg_con0, charger_bg_en);
    p33::set_bits(p33::reg::chg_con0, charger_en);
}

auto charger_set_trickle(const bool trickle) -> void {
    p33::set_field(p33::reg::chg_con1, 4, 4, trickle ? 0 : charger_cc);
}

auto charger_stop() -> void {
    p33::clear_bits(p33::reg::chg_wkup, chg_wkup::en | chg_wkup::edge_det | chg_wkup::level_det);
    p33::clear_bits(p33::reg::chg_con0, charger_bg_en | charger_en);
    p33::set_bits(p33::reg::chg_wkup, chg_wkup::pending_clr);
}

auto charger_on() -> bool {
    return p33::read(p33::reg::chg_con0) & charger_en;
}

auto charger_full_flag() -> bool {
    return p33::read(p33::reg::chg_read) & 1;
}

auto wake_reason() -> WakeReason {
    return reason;
}

auto soft_off(const gpio::Line* const wake, const usize wake_count, const gpio::Line* const keep, const usize keep_count) -> void {
    local_irq_disable_rom();
    irq::uninstall(irq_wakeup);
    // the charger and its full flag as a wake-up source off (its level would wake at once)
    charger_stop();
    // __hw_enter_soft_poweroff() with the sdk's power_hdl as freex had it: ldo15 mode, no timed
    // wake-up, no virtual rtc
    p33::set_bits(p33::reg::ana_con0, 4);
    pins_off(wake, wake_count, keep, keep_count);
    p33::write(p33::reg::rtc_osl_con, 0);
    p33::write(p33::reg::wkup_en, 0);
    for(auto i = usize(0); i < wake_count && i < 8; i += 1) {
        wake_port(u8(i), wake[i]);
    }
    P33_REGS.rtc_con = P33_REGS.rtc_con | 0x10;
    ldo5v_wake_edges();
    p33::clear_bits(p33::reg::ana_con2, 0x10);
    p33::clear_bits(p33::reg::wdt_con, 0x10);
    p33::clear_bits(p33::reg::vld_keep, 4);
    p33::clear_bits(p33::reg::ana_con2, 8);
    p33::set_field(p33::reg::pmu_con2, 7, 1, p33::read(p33::reg::vlvd_con) & 1);
    p33::clear_bits(p33::reg::vlvd_con, 1);
    p33::set_field(p33::reg::lvcmp_con, 4, 1, 1);
    p33::write(p33::reg::ana_keep, 0);
    p33::clear_bits(p33::reg::vld_keep, 0x10);
    p33::write(p33::reg::lp_tmr0_con, 0);
    p33::write(p33::reg::lp_tmr1_con, 0);
    constexpr auto lp_prp = noxx::to_array<u8>({0x00, 0x02, 0x11, 0x11, 0x33, 0x03}); // P3_LP_PRP0 .. P3_LP_STB6
    for(auto i = u16(0); i < lp_prp.size(); i += 1) {
        p33::write(p33::reg::lp_prp0 + i, lp_prp[i]);
    }
    p33::set_bits(p33::reg::ivs_set, 0x20); // RESET_MASK_SW(0)
    p33::set_bits(p33::reg::ana_con2, 0x20);
    p33::set_bits(p33::reg::ana_con1, 0x10);
    p33::clear_bits(p33::reg::pmu_con0, 1);
    p33::set_bits(p33::reg::pmu_con0, 1);
    p33::set_bits(p33::reg::pmu_con0, 2);
    p33::set_bits(p33::reg::ana_con0, 0x80);
    p33::write(p33::reg::pmu_con1, 0x30);
    p33::write(p33::reg::lp_tmr0_clk, 0);
    p33::set_bits(p33::reg::pmu_con4, 1);
    p33::write(p33::reg::osl_con, 0); // close_32K(0)
    p33::set_field(p33::reg::ana_con4, 1, 3, 0);
    p33::clear_bits(p33::reg::ana_con4, 1);
    p33::set_field(p33::reg::ana_con2, 1, 1, 0);
    p33::clear_bits(p33::reg::ana_con1, 8);
    clear_wake_pending();
    // charge_check_wakeup_is_set_ok(): an LDO5V edge that does not fit its level would never come
    const auto l5 = p33::read(p33::reg::ldo5v_con);
    if((l5 & det::en) && (l5 & det::edge_wkup) && (((l5 & det::edge_fall) != 0) != ((l5 & det::level) != 0))) {
        p33::set_bits(p33::reg::pr_pwr, 0x10);
    }
    ram_off(flash_port_b());
}
} // namespace power
