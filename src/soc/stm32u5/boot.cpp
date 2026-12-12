#include <hal/uart.hpp>
#include <inflate.hpp>
#include <noxx/array.hpp>
#include <noxx/bits.hpp>

#include "hal/time.hpp"
#include "hal/uart.hpp"
#include "hw/nvic.hpp"
#include "hw/scb.hpp"
#include "hw/usart.hpp"
#include "system.hpp"
#include <hal/led.hpp>

#include <noxx/assert.hpp>

// from link-boot.ld
extern "C" noxx::Array<void*, 16 + u32(hw::nvic::IRQ::LpUart1) + 1> vector;
extern u32                                                          bss_start;
extern u32                                                          bss_end;
extern u32                                                          data_start;
extern u32                                                          data_end;
extern u32                                                          data_load;
extern u32                                                          stack_top;

namespace {
constexpr auto fw_load_base  = usize(0x20000000);
constexpr auto fw_load_size  = usize(400 * 1024);
constexpr auto comp_buf_base = usize(0x20064000);
constexpr auto comp_buf_size = usize(336 * 1024);
static_assert(fw_load_base + fw_load_size == comp_buf_base);
static_assert(comp_buf_base + comp_buf_size == 0x200b8000); // = ORIGIN(sram) of link-boot.ld

auto get_u32() -> u32 {
    auto buf = noxx::Array<u8, 4>();
    serial::read_blocking(con.read, buf);
    return u32(buf[0]) << 0 | u32(buf[1]) << 8 | u32(buf[2]) << 16 | u32(buf[3]) << 24;
}

auto get_u8() -> u8 {
    auto buf = noxx::Array<u8, 1>();
    serial::read_blocking(con.read, buf);
    return buf[0];
}

auto crc32(noxx::Span<u8> buf) -> u32 {
    auto crc = u32(0xffffffff);
    for(auto i = u32(0); i < buf.size(); i += 1) {
        crc ^= buf[i];
        for(auto k = u32(0); k < 8; k += 1) {
            crc = (crc >> 1) ^ (u32(0xedb88320) & (~(crc & 1) + 1)); // reflected CRC-32 poly
        }
    }
    return ~crc;
}

// block until the 4-byte frame magic "RPBL" arrives
auto wait_for_magic() -> void {
    constexpr auto magic = noxx::Array<u8, 4>{'R', 'P', 'B', 'L'};

    auto matched = u32(0);
    while(matched < 4) {
        const auto c = get_u8();
        if(c == magic[matched]) {
            matched += 1;
        } else {
            matched = c == magic[0] ? 1 : 0;
        }
    }
}

[[noreturn]] auto launch(const usize base) -> void {
    const auto sp = ((u32*)base)[0];
    const auto pc = ((u32*)base)[1];
    asm volatile("msr msp, %0\n"
                 "bx %1\n"
                 :
                 : "r"(sp), "r"(pc)
                 : "memory");
    __builtin_unreachable();
}

[[noreturn]] auto entry() -> void {
    for(auto i = u32(0); i < &bss_end - &bss_start; i += 1) {
        (&bss_start)[i] = 0;
    }
    for(auto i = u32(0); i < &data_end - &data_start; i += 1) {
        (&data_start)[i] = (&data_load)[i];
    }
    SCB_REGS.vector_table_offset = u32(usize(&vector[0]));
    led::init();
    init_system();
    uart::init(CONFIG_UART_BAUD);
    con.read        = uart::read;
    con.write       = uart::write;
    con.read_event  = &uart::read_event;
    con.write_event = &uart::write_event;
    time::start_systick();

    while(true) {
#pragma push_macro("error_act");
#define error_act                   \
    led::set(led::Id::Fault, true); \
    continue;

        led::set(led::Id::Fault, false);
        led::set(led::Id::Activity, false);
        led::set(led::Id::Ready, true);
        con.print_blocking("\nbootloader\n");

        wait_for_magic();
        led::set(led::Id::Ready, false);
        led::set(led::Id::Activity, true); // receiving
        const auto comp_len = get_u32();
        const auto orig_len = get_u32();
        const auto want_crc = get_u32();
        ensure(comp_len <= comp_buf_size && orig_len <= fw_load_size, "image too large");
        auto comp = noxx::Span<u8>{(u8*)comp_buf_base, comp_len};
        serial::read_blocking(con.read, comp);
        led::set(led::Id::Activity, false);
        ensure(crc32(comp) == want_crc, "crc mismatch");
        con.print_blocking("decompressing\n");
        ensure(inflate(comp, {(u8*)fw_load_base, orig_len}), "inflate failed");
        con.print_blocking("jumping to firmware\n");
        wait_for_bit(LPUART1_REGS.status, hw::usart::Status::TXComplete);
        uart::deinit();
        time::stop_systick();
        launch(fw_load_base);
#pragma pop_macro("error_act")
    }
}
} // namespace

extern "C" {
[[noreturn]] auto default_int_handler() -> void {
    // fast red blink signals a fault in the bootloader
    while(true) {
        for(auto i = 0; i < 300000; i += 1) {
            led::set(led::Id::Fault, true);
        }
        for(auto i = 0; i < 300000; i += 1) {
            led::set(led::Id::Fault, false);
        }
    }
}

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
    [16 + u32(hw::nvic::IRQ::LpUart1)] = (void*)&lpuart1_irq_handler,
}};
}
