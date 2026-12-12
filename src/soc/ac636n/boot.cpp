#include "boot.hpp"
#include "hal/p33.hpp"
#include "hw/clock.hpp"
#include "hw/debug.hpp"
#include "hw/dsp.hpp"
#include "hw/q32dsp.hpp"
#include "hw/rom.hpp"

namespace boot {
namespace {
// p33 registers (the sdk's power/p33.h)
constexpr auto reg_ldo5v_con   = u16(0xa1); // bit 0 detector enable, bit 5 usb power (LDO5V_DET)
constexpr auto reg_port_sel10  = u16(0xc0); // PINR pin: port * 16 + pin (PA0 = 0, PB0 = 16)
constexpr auto pinr_con_8s_low = u8(0x31);  // enable, low level, 8 s (time << 4 | level << 2 | 1)

constexpr auto keep_magic = u32(0x5250'4b31); // "RPK1"

// the sdk's UPGRADE_USB_SOFT_KEY
constexpr auto boot_state_usb_soft_key = u32(2);

// at a fixed address (0x31ac0, the linker script's .boot_keep, as hanlinyue-freex), not cleared at start-up.
// volatile: the compiler must not assume the start value (lto shrank the magic into a flag otherwise)
[[gnu::section(".boot_keep")]] volatile auto keep = Keep();

auto check_of(const u32 magic, const u32 unhealthy, const u32 boots, const u32 request) -> u32 {
    return ~(magic ^ unhealthy ^ (boots << 1) ^ (request << 2));
}

// "at least" a few ms at any clock uboot or the rom leaves (tens of MHz)
auto early_delay() -> void {
    for(volatile auto i = 0; i < 20'000; i += 1) {
    }
}

auto pull_up_input(const gpio::Line& line) -> void {
    auto&      r    = gpio::regs(line);
    const auto mask = 1u << line.pin;
    r.pd            = r.pd & ~mask;
    r.pu            = r.pu | mask;
    r.die           = r.die | mask;
    r.dir           = r.dir | mask;
}

auto low(const gpio::Line& line) -> bool {
    return !(gpio::regs(line).in & (1u << line.pin));
}

// the sdk's debug.c ram_protect_close(): no write limits, pc limits or stack limits.
// the debug unit's registers are written in its write window (wr_en bit 0)
[[gnu::section(".ram_code"), gnu::noinline]] auto ram_protect_close() -> void {
    auto& debug = DEBUG_REGS;
    while(!(debug.wr_en & 1)) {
        debug.wr_en = 0xe7;
    }
    DSP_REGS.con          = DSP_REGS.con & 0x80ff'ffff;
    debug.dsp_bf_con      = 0;
    Q32DSP_REGS.emu_con   = 3;
    debug.cpu_pc_liml0    = 0;
    debug.cpu_pc_limh0    = 0x1ff'ffff;
    debug.cpu_pc_liml1    = 0;
    debug.cpu_pc_limh1    = 0x1ff'ffff;
    Q32DSP_REGS.emu_usp_h = 0x1ff'ffff;
    Q32DSP_REGS.emu_usp_l = 0;
    Q32DSP_REGS.emu_ssp_h = 0x1ff'ffff;
    Q32DSP_REGS.emu_ssp_l = 0;
    while(debug.wr_en & 1) {
        debug.wr_en = 0xe7;
    }
}
} // namespace

auto set_pinr(const gpio::Line& line) -> void {
    pull_up_input(line);
    p33::write(reg_port_sel10, u8(u32(line.port) * 16 + line.pin));
    p33::write(p33::reg::pinr_con, pinr_con_8s_low);
}

auto get_pinr_raw() -> u16 {
    return u16(p33::read(reg_port_sel10) << 8 | p33::read(p33::reg::pinr_con));
}

auto set_pinr_raw(const u16 sel_con) -> void {
    p33::write(reg_port_sel10, u8(sel_con >> 8));
    p33::write(p33::reg::pinr_con, u8(sel_con));
}

auto usb_power() -> bool {
    if(!(p33::read(reg_ldo5v_con) & 1)) {
        p33::set_bits(reg_ldo5v_con, 1);
        early_delay();
    }
    return p33::read(reg_ldo5v_con) & (1 << 5);
}

auto keys_held(const gpio::Line* const lines, const usize count) -> bool {
    for(auto i = usize(0); i < count; i += 1) {
        pull_up_input(lines[i]);
    }
    for(auto sample = 0; sample < 2; sample += 1) {
        early_delay();
        for(auto i = usize(0); i < count; i += 1) {
            if(!low(lines[i])) {
                return false;
            }
        }
    }
    return true;
}

auto keep_valid() -> bool {
    return keep.magic == keep_magic && keep.check == check_of(keep.magic, keep.unhealthy, keep.boots, keep.request);
}

auto keep_get() -> Keep {
    return Keep{keep.magic, keep.unhealthy, keep.boots, keep.request, keep.check};
}

auto keep_store(const u32 unhealthy, const u32 boots, const Request request) -> void {
    keep.magic     = keep_magic;
    keep.unhealthy = unhealthy;
    keep.boots     = boots;
    keep.request   = u32(request);
    keep.check     = check_of(keep_magic, unhealthy, boots, u32(request));
}

// the sdk's go_mask_usb_updata() (msd_upgrade.c). from ram: the flash may not be readable on the way
[[gnu::section(".ram_code"), gnu::noinline]] auto enter_download_mode() -> void {
    asm volatile("cli");
    ram_protect_close();
    // hw_mmu_disable()
    *(volatile u32*)0x10'0200 = *(volatile u32*)0x10'0200 & ~u32(1);
    nvram_set_boot_state(boot_state_usb_soft_key);
    CLOCK_REGS.pwr_con = CLOCK_REGS.pwr_con | 1 << 4;
    while(true) {
    }
}

auto reset() -> void {
    chip_reset();
}

auto reset_to_download_mode() -> void {
    // the record must be valid, or the next boot would not see the request
    const auto valid = keep_valid();
    keep_store(valid ? keep.unhealthy : 0, valid ? keep.boots : 0, Request::Download);
    reset();
}
} // namespace boot
