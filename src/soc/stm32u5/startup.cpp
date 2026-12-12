#include <app.hpp>
#include <console-io.hpp>
#include <hal/led.hpp>
#include <hal/rng.hpp>
#include <noxx/array.hpp>
#include <noxx/malloc.hpp>
#if CONFIG_HALOW
#include <net/packet.hpp>
#endif

#include "hal/time.hpp"
#include "hal/uart.hpp"
#include "hw/nvic.hpp"
#include "hw/scb.hpp"
#include "system.hpp"
#if CONFIG_HALOW
#include "halow.hpp"
#endif

// from link.ld
extern "C" noxx::Array<void*, 16 + u32(hw::nvic::IRQ::LpUart1) + 1> vector;
extern u32                                                          heap_start;
extern u32                                                          stack_top;
extern u32                                                          bss_start;
extern u32                                                          bss_end;
extern u32                                                          data_start;
extern u32                                                          data_end;
extern u32                                                          data_load;
extern void (*init_array_start[])();
extern void (*init_array_end[])();

namespace {
auto entry() -> void {
    for(auto i = u32(0); i < &bss_end - &bss_start; i += 1) {
        (&bss_start)[i] = 0;
    }
    for(auto i = u32(0); i < &data_end - &data_start; i += 1) {
        (&data_start)[i] = (&data_load)[i];
    }
    for(auto init = init_array_start; init != init_array_end; init += 1) {
        (*init)();
    }
    SCB_REGS.vector_table_offset = u32(usize(&vector[0]));       // flash or SRAM, per link script
    const auto heap_end          = (usize)&stack_top - 8 * 1024; // 8KB for stack
    noxx::set_heap(&heap_start, heap_end - (usize)&heap_start);
    led::init();
    led::set(led::Id::Activity, true);
    init_system();
    uart::init(CONFIG_UART_BAUD);
    console::attach_uart(con);
    time::start_systick();
    rng::init();
#if CONFIG_HALOW
    net::packet_pool_init();
#endif

    con.print_blocking("ready\n");
    while(true) {
        app_main();
    }
}
} // namespace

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
