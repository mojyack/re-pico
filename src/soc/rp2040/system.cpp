#include <abi.hpp>
#include <console-io.hpp>
#include <hal/led.hpp>
#include <hal/system.hpp>
#include <hal/time.hpp>
#include <hal/usb.hpp>
#include <noxx/array.hpp>
#include <noxx/macros/join.hpp>

#include "hal/uart.hpp"
#include "hw/clocks.hpp"
#include "hw/m0plus.hpp"
#include "hw/pll.hpp"
#include "hw/resets.hpp"
#include "hw/rom.hpp"
#include "hw/rosc.hpp"
#include "hw/wd.hpp"
#include "hw/xosc.hpp"
#include "system.hpp"

extern "C" noxx::Array<void*, 48> vector; // at the bottom

// from the link script
extern u32 stack_top;
extern u32 bss_start;
extern u32 bss_end;
extern u32 data_start;
extern u32 data_end;
extern u32 data_load;

namespace {
auto wait_for_bit(cv32& reg, const u32 mask) -> void {
    while(!(reg & mask)) {
    }
}

// clang may optimize the loops below to __aeabi_memclr/__aeabi_memcpy,
// however hw::rom::memcpy is not available yet.
__attribute__((optnone)) auto init_memory() -> void {
    for(auto i = u32(0); i < &bss_end - &bss_start; i += 1) {
        (&bss_start)[i] = 0;
    }
    for(auto i = u32(0); i < &data_end - &data_start; i += 1) {
        (&data_start)[i] = (&data_load)[i];
    }
}
} // namespace

auto unreset(const u32 reset_num) -> void {
    RESETS_REGS_CLEAR.reset = reset_num;
    wait_for_bit(RESETS_REGS.reset_done, reset_num);
}

namespace sys {
auto reboot() -> void {
#if CONFIG_USB
    usb::disconnect();
#endif
    M0PLUS_REGS.app_int_and_reset_control = COMBINE(hw::m0plus::AppIntAndResetControl, ::VECTKey(0x05fa), ::SysResetReq(1));
    while(true) {
    }
}
} // namespace sys

auto init_system() -> void {
    init_memory();
    // boot2 sets it for the flash images, the bootloader does not for the ram firmware
    M0PLUS_REGS.vector_table_offset = u32(usize(&vector[0]));
    led::init();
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
    uart::init();
    console::attach_uart(con);
#if CONFIG_USB
    usb::init();
#endif
}

// builtins override
extern "C" {
auto __aeabi_memcpy(void* dest, const void* src, usize size) -> void {
    hw::rom::memcpy((u8*)dest, (const u8*)src, size);
}

auto __aeabi_memcpy4(void* dest, const void* src, usize size) -> void {
    hw::rom::memcpy44((u8*)dest, (const u8*)src, size);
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

// no sleep yet: the runner polls the timers and the waited events in a busy loop
auto idle(const u64 /*deadline*/) -> void {
}
} // namespace coop

extern "C" {
[[noreturn]] auto default_int_handler() -> void {
    led::init();
    while(true) {
        for(auto i = 0; i < 300000; i += 1) {
            led::set(led::Id::Fault, true);
        }
        for(auto i = 0; i < 300000; i += 1) {
            led::set(led::Id::Fault, false);
        }
    }
}

// drivers override these, the ones not linked fall back to default_int_handler
// internal interruptions
__attribute__((weak, alias("default_int_handler"))) auto nmi_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto hard_fault_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto sv_call_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto pend_sv_call_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto systick_handler() -> void;
// external interruptions
__attribute__((weak, alias("default_int_handler"))) auto timer_irq_0_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto timer_irq_1_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto timer_irq_2_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto timer_irq_3_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto pwm_irq_wrap_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto usb_control_irq_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto xip_irq_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto pio_0_irq_0_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto pio_0_irq_1_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto pio_1_irq_0_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto pio_1_irq_1_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto dma_irq_0_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto dma_irq_1_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto io_irq_bank_0_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto io_irq_qspi_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto sio_irq_proc_0_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto sio_irq_proc_1_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto clocks_irq_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto spi_0_irq_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto spi_1_irq_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto uart_0_irq_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto uart_1_irq_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto adc_irq_fifo_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto i2c_0_irq_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto i2c_1_irq_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto rtc_irq_handler() -> void;

__attribute__((used, section(".vector"))) auto vector = noxx::Array<void*, 48>{{
    // internal
    (void*)&stack_top,
    (void*)&entry,
    (void*)&nmi_handler,
    (void*)&hard_fault_handler,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    (void*)&sv_call_handler,
    nullptr,
    nullptr,
    (void*)&pend_sv_call_handler,
    (void*)&systick_handler,
    // external
    (void*)&timer_irq_0_handler,
    (void*)&timer_irq_1_handler,
    (void*)&timer_irq_2_handler,
    (void*)&timer_irq_3_handler,
    (void*)&pwm_irq_wrap_handler,
    (void*)&usb_control_irq_handler,
    (void*)&xip_irq_handler,
    (void*)&pio_0_irq_0_handler,
    (void*)&pio_0_irq_1_handler,
    (void*)&pio_1_irq_0_handler,
    (void*)&pio_1_irq_1_handler,
    (void*)&dma_irq_0_handler,
    (void*)&dma_irq_1_handler,
    (void*)&io_irq_bank_0_handler,
    (void*)&io_irq_qspi_handler,
    (void*)&sio_irq_proc_0_handler,
    (void*)&sio_irq_proc_1_handler,
    (void*)&clocks_irq_handler,
    (void*)&spi_0_irq_handler,
    (void*)&spi_1_irq_handler,
    (void*)&uart_0_irq_handler,
    (void*)&uart_1_irq_handler,
    (void*)&adc_irq_fifo_handler,
    (void*)&i2c_0_irq_handler,
    (void*)&i2c_1_irq_handler,
    (void*)&rtc_irq_handler,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
}};
}
