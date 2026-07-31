#include <abi.hpp>
#include <hal/time.hpp>
#include <hal/uart.hpp>
#include <hal/usb.hpp>
#include <noxx/bits.hpp>
#include <noxx/macros/join.hpp>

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

auto gpio_en(const u32 pin) -> void {
    unreset(hw::resets::ResetNum::IOBank0);
    IO_BANK0_REGS.status_control[pin].control = hw::iobank0::GPIOControl::FuncSelect(hw::iobank0::GPIOControlFuncSelect::SIO);
    SIO_REGS.gpio_out_en_set                  = 1 << pin;
}

auto gpio_set(const u32 pin, const bool on) -> void {
    if(on) {
        SIO_REGS.gpio_out_set = 1 << pin;
    } else {
        SIO_REGS.gpio_out_clear = 1 << pin;
    }
}

auto init_system() -> void {
    // enable xosc
    XOSC_REGS.control = COMBINE(hw::xosc::Control, ::Enable.Enable, ::FreqRange._1p15MHz);
    wait_for_bit(XOSC_REGS.status, hw::xosc::Status::Stable);
    // enable system pll
    unreset(hw::resets::ResetNum::PLLSys);
    PLL_SYS_REGS.feedback_div     = 100; // VCO clock = 12MHz * 100 = 1.2GHz
    PLL_SYS_REGS_CLEAR.power_down = COMBINE(hw::pll::PowerDown, ::Core(1), ::VCO(1));
    wait_for_bit(PLL_SYS_REGS.control_and_status, hw::pll::ControlAndStatus::Lock);
    PLL_SYS_REGS.primary          = COMBINE(hw::pll::Primary, ::Postdiv1(6), ::Postdiv2(2)); // 1.2GHz / 6 / 2 = 100MHz
    PLL_SYS_REGS_CLEAR.power_down = hw::pll::PowerDown::Postdiv(1);
    // enable usb pll
    unreset(hw::resets::ResetNum::PLLUSB);
    PLL_USB_REGS.feedback_div     = 40; // VCO clock = 12MHz * 40 = 480MHz
    PLL_USB_REGS_CLEAR.power_down = COMBINE(hw::pll::PowerDown, ::Core(1), ::VCO(1));
    wait_for_bit(PLL_USB_REGS.control_and_status, hw::pll::ControlAndStatus::Lock);
    PLL_USB_REGS.primary          = COMBINE(hw::pll::Primary, ::Postdiv1(5), ::Postdiv2(2)); // 480MHz / 5 / 2 = 48MHz
    PLL_USB_REGS_CLEAR.power_down = hw::pll::PowerDown::Postdiv(1);
    // setup clock generators
    CLOCKS_REGS_SET.clock_ref.control = hw::clocks::RefClockControl::Source(hw::clocks::RefClockSource::XOSC);
    wait_for_bit(CLOCKS_REGS.clock_ref.selected, 1 << hw::clocks::RefClockSource::XOSC);
    CLOCKS_REGS_SET.clock_sys.control = hw::clocks::SysClockControl::Source(hw::clocks::SysClockSource::Aux);
    wait_for_bit(CLOCKS_REGS.clock_sys.selected, 1 << hw::clocks::SysClockSource::Aux);
    CLOCKS_REGS_SET.clock_usb.control = COMBINE(hw::clocks::USBClockControl, ::Enable(1), ::AuxSource(hw::clocks::USBClockAuxSource::PLLUSB));
    // stop rosc
    ROSC_REGS_SET.control = hw::rosc::Control::Enable.Disable;
    // enable 64-bit timer
    WATCHDOG_REGS_SET.tick = hw::wd::Tick::Cycles(12); // 1us = 12cycles / 12MHz
    unreset(hw::resets::ResetNum::Timer);
}

auto switch_console(const bool acm) -> void {
    if(acm) {
        con.read        = usb::read;
        con.write       = usb::write;
        con.read_event  = &usb::read_event;
        con.write_event = &usb::write_event;
    } else {
        con.read        = uart::read;
        con.write       = uart::write;
        con.read_event  = &uart::read_event;
        con.write_event = &uart::write_event;
    }
}

// builtins override
extern "C" {
auto __aeabi_memcpy(void* dest, const void* src, usize size) -> void {
    hw::rom::memcpy((u8*)dest, (u8*)src, size);
}

auto __aeabi_memcpy4(void* dest, const void* src, usize size) -> void {
    hw::rom::memcpy44((u8*)dest, (u8*)src, size);
}

auto __aeabi_memset(void* dest, usize size, int value) -> void {
    hw::rom::memset((u8*)dest, value, size);
}

auto __aeabi_memset4(void* dest, usize size, int value) -> void {
    hw::rom::memset4((u8*)dest, value, size);
}
}

// noxx support
namespace noxx {
auto console_out(const char* ptr) -> bool {
    con.print_blocking(ptr);
    return true;
}

auto memcpy(void* dest, const void* src, usize size) -> void {
    __aeabi_memcpy(dest, src, size);
}

auto memset(void* dest, const u8 c, usize size) -> void {
    __aeabi_memset(dest, size, c);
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

auto strlen(const char* const str) -> usize {
    return ::strlen(str);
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
