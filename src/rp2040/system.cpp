#include <noxx/bits.hpp>
#include <print.hpp>
#include <hal/time.hpp>

#include "hw/clocks.hpp"
#include "hw/io-bank0.hpp"
#include "hw/pll.hpp"
#include "hw/resets.hpp"
#include "hw/rom.hpp"
#include "hw/rosc.hpp"
#include "hw/sio.hpp"
#include "hw/wd.hpp"
#include "hw/xosc.hpp"
#include "system.hpp"

auto wait_for_bit(cv32& reg, const u32 mask) -> void {
    while(!(reg & mask)) {
    }
}

auto unreset(const u32 reset_num) -> void {
    RESETS_REGS_CLEAR.reset = reset_num;
    wait_for_bit(RESETS_REGS.reset_done, reset_num);
}

auto enable_led() -> void {
    unreset(hw::resets::ResetNum::IOBank0);
    IO_BANK0_REGS.status_control[led_pin].control = BF(hw::iobank0::GPIOControl::FuncSelect, hw::iobank0::GPIOControlFuncSelect::SIO);
    SIO_REGS.gpio_out_en_set                      = 1 << led_pin;
}

auto led(const bool on) -> void {
    if(on) {
        SIO_REGS.gpio_out_set = 1 << led_pin;
    } else {
        SIO_REGS.gpio_out_clear = 1 << led_pin;
    }
}

auto init_system() -> void {
    // enable xosc
    XOSC_REGS.control =
        BF(hw::xosc::Control::Enable, hw::xosc::ControlEnable::Enable) |
        BF(hw::xosc::Control::FreqRange, hw::xosc::ControlFreqRange::_1p15MHz);
    wait_for_bit(XOSC_REGS.status, hw::xosc::Status::Stable);
    // enable system pll
    unreset(hw::resets::ResetNum::PLLSys);
    PLL_SYS_REGS.feedback_div     = 100; // VCO clock = 12MHz * 100 = 1.2GHz
    PLL_SYS_REGS_CLEAR.power_down = BF(hw::pll::PowerDown::Core, 1) | BF(hw::pll::PowerDown::VCO, 1);
    wait_for_bit(PLL_SYS_REGS.control_and_status, hw::pll::ControlAndStatus::Lock);
    PLL_SYS_REGS.primary          = BF(hw::pll::Primary::Postdiv1, 6) | BF(hw::pll::Primary::Postdiv2, 2); // 1.2GHz / 6 / 2 = 100MHz
    PLL_SYS_REGS_CLEAR.power_down = BF(hw::pll::PowerDown::Postdiv, 1);
    // setup clock generators
    CLOCKS_REGS_SET.clock_ref.control = BF(hw::clocks::RefClockControl::Source, hw::clocks::RefClockSource::XOSC);
    wait_for_bit(CLOCKS_REGS.clock_ref.selected, 1 << hw::clocks::RefClockSource::XOSC);
    CLOCKS_REGS_SET.clock_sys.control = BF(hw::clocks::SysClockControl::Source, hw::clocks::SysClockSource::Aux);
    wait_for_bit(CLOCKS_REGS.clock_sys.selected, 1 << hw::clocks::SysClockSource::Aux);
    // stop rosc
    ROSC_REGS_SET.control = BF(hw::rosc::Control::Enable, hw::rosc::ControlEnable::Disable);
    // enable 64-bit timer
    WATCHDOG_REGS_SET.tick = BF(hw::wd::Tick::Cycles, 12); // 1us = 12cycles / 12MHz
    unreset(hw::resets::ResetNum::Timer);
}

// noxx support
namespace noxx {
auto console_out(const char* ptr) -> bool {
    print_blocking(ptr);
    return true;
}

auto memcpy(void* dest, const void* src, usize size) -> void {
    hw::rom::memcpy((u8*)dest, (u8*)src, size);
}

auto memset(void* dest, const u8 c, usize size) -> void {
    hw::rom::memset((u8*)dest, c, size);
}

auto memcmp(const void* a, const void* b, usize size) -> int {
    for(auto i = usize(0); i < size; i += 1) {
        const auto x = ((const u8*)a)[i];
        const auto y = ((const u8*)b)[i];
        if(x != y) {
            return x < y ? -1 : 1;
        }
    }
    return 0;
}
} // namespace noxx

// coop support
namespace coop {
auto now_us() -> u64 {
    return time::now();
}

auto sleep_until(u64 time) -> void {
    while(time::now() < time) {
    }
}
} // namespace coop
