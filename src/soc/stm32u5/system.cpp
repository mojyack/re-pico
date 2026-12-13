#include <abi.hpp>
#include <console-io.hpp>
#include <hal/led.hpp>
#include <hal/system.hpp>
#include <noxx/array.hpp>
#include <noxx/macros/join.hpp>

#include "hal/time.hpp"
#include "hal/uart.hpp"
#include "hw/flash.hpp"
#include "hw/nvic.hpp"
#include "hw/pwr.hpp"
#include "hw/rcc.hpp"
#include "hw/scb.hpp"
#include "system.hpp"
#if CONFIG_HALOW
#include "halow.hpp"
#endif

extern "C" noxx::Array<void*, 16 + u32(hw::nvic::IRQ::LpUart1) + 1> vector; // at the bottom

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
} // namespace

namespace sys {
auto reboot() -> void {
    SCB_REGS.app_int_control = COMBINE(hw::scb::AppIntControl, ::VectKey.Key, ::SysResetReq(1));
    while(true) {
    }
}
} // namespace sys

auto init_system() -> void {
    for(auto i = u32(0); i < &bss_end - &bss_start; i += 1) {
        (&bss_start)[i] = 0;
    }
    for(auto i = u32(0); i < &data_end - &data_start; i += 1) {
        (&data_start)[i] = (&data_load)[i];
    }
    SCB_REGS.vector_table_offset = u32(usize(&vector[0])); // flash or sram, per link script
    led::init();
    // revert to reset clock so that PLL1 can be reconfigured. no-op on cold boot.
    RCC_REGS.config1 = hw::rcc::Config1::SysClockSource.MSIS;
    while(hw::rcc::Config1::SysClockStatus.extract(RCC_REGS.config1) != hw::rcc::Config1::SysClockSource.MSIS) {
    }
    RCC_REGS.control &= ~hw::rcc::Control::PLL1On;
    // PLL registers are write-protected until the PLL actually stops
    while(RCC_REGS.control & hw::rcc::Control::PLL1Ready) {
    }
    // raise core voltage to range 1 (required for 160MHz)
    RCC_REGS.ahb3_enable |= hw::rcc::AHB3Enable::PWR;
    PWR_REGS.voltage_scaling = hw::pwr::VoltageScaling::VOS.Range1;
    wait_for_bit(PWR_REGS.voltage_scaling, hw::pwr::VoltageScaling::VOSReady);
    // 4 wait states for 160MHz at voltage range 1
    FLASH_REGS.access_control = hw::flash::AccessControl::Latency(4);
    while(hw::flash::AccessControl::Latency.extract(FLASH_REGS.access_control) != 4) {
    }
    // configure system pll input (MSIS is 4MHz at reset), which also clocks the EPOD booster
    RCC_REGS.pll1_config = COMBINE(hw::rcc::PLL1Config, ::Source.MSIS, ::InputRange._4to8MHz, ::M(1 - 1), ::MBoost(0 /*EPOD input = 4MHz*/));
    // enable the EPOD booster (required for >55MHz)
    PWR_REGS.voltage_scaling |= hw::pwr::VoltageScaling::BoostEnable(1);
    wait_for_bit(PWR_REGS.voltage_scaling, hw::pwr::VoltageScaling::BoostReady);
    RCC_REGS.pll1_dividers = COMBINE(hw::rcc::PLL1Dividers,
                                     ::N(80 - 1), // VCO = 4MHz * 80 = 320MHz
                                     ::P(2 - 1),
                                     ::Q(2 - 1),
                                     ::R(2 - 1), // sysclk = 320MHz / 2 = 160MHz
    );
    RCC_REGS.pll1_config |= hw::rcc::PLL1Config::REnable(1);
    RCC_REGS.control |= hw::rcc::Control::PLL1On;
    wait_for_bit(RCC_REGS.control, hw::rcc::Control::PLL1Ready);
    // switch sysclk to pll (AHB/APB dividers stay at /1)
    RCC_REGS.config1 = hw::rcc::Config1::SysClockSource.PLL1R;
    while(hw::rcc::Config1::SysClockStatus.extract(RCC_REGS.config1) != hw::rcc::Config1::SysClockSource.PLL1R) {
    }
    uart::init();
    console::attach_uart(con);
    time::start_systick();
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
        for(auto i = 0; i < 500000; i += 1) {
            led::set(led::Id::Fault, true);
        }
        for(auto i = 0; i < 500000; i += 1) {
            led::set(led::Id::Fault, false);
        }
    }
}

// drivers override these, the ones not linked fall back to default_int_handler
// internal interruptions
__attribute__((weak, alias("default_int_handler"))) auto nmi_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto hard_fault_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto mem_manage_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto bus_fault_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto usage_fault_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto secure_fault_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto sv_call_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto debug_monitor_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto pend_sv_call_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto systick_handler() -> void;
// external interruptions
__attribute__((weak, alias("default_int_handler"))) auto lpuart1_irq_handler() -> void;
__attribute__((weak, alias("default_int_handler"))) auto halow_irq_handler() -> void;

__attribute__((used, section(".vector"))) auto vector = noxx::Array<void*, 16 + u32(hw::nvic::IRQ::LpUart1) + 1>{{
    (void*)&stack_top,
    (void*)&entry,
    (void*)&nmi_handler,
    (void*)&hard_fault_handler,
    (void*)&mem_manage_handler,
    (void*)&bus_fault_handler,
    (void*)&usage_fault_handler,
    (void*)&secure_fault_handler,
    nullptr,
    nullptr,
    nullptr,
    (void*)&sv_call_handler,
    (void*)&debug_monitor_handler,
    nullptr,
    (void*)&pend_sv_call_handler,
    (void*)&systick_handler,
#if CONFIG_HALOW
    [16 + halow_exti_irq] = (void*)&halow_irq_handler, // exti line follows CONFIG_HALOW_PIN_IRQ
#endif
    [16 + u32(hw::nvic::IRQ::LpUart1)] = (void*)&lpuart1_irq_handler,
}};
}
