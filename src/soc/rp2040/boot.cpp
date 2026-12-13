#include <console-io.hpp>
#include <hal/led.hpp>
#include <hal/time.hpp>
#include <hal/usb.hpp>
#include <inflate.hpp>
#include <noxx/array.hpp>
#include <noxx/endian.hpp>

#include "hal/uart.hpp"
#include "system.hpp"

#include <noxx/assert.hpp>

// the bootloader listens on both the uart and the usb cdc
static_assert(CONFIG_USB_CDC);

namespace {
constexpr auto fw_load_base  = usize(0x20000000);
constexpr auto fw_load_size  = usize(192 * 1024);
constexpr auto comp_buf_base = usize(0x20030000);
constexpr auto comp_buf_size = usize(48 * 1024);
static_assert(fw_load_base + fw_load_size == comp_buf_base);
static_assert(comp_buf_base + comp_buf_size == 0x2003c000); // = ORIGIN(sram) of link-boot.ld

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
        const auto e = usb::pop_event();
        if(e == usb::Event::Configured) {
            console::attach_usb(con);
        } else if(e == usb::Event::Deconfigured) {
            console::attach_uart(con);
        }

        auto buf = noxx::Array<u8, 1>();
        if(con.read(buf) == 0) {
            continue;
        }
        const auto c = buf[0];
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

// one image from the host, inflated to fw_load_base
auto receive() -> bool {
    constexpr auto error_value = false;

    wait_for_magic();
    led::set(led::Id::Ready, false);
    led::set(led::Id::Activity, true);
    auto header = noxx::Array<u8, 12>();
    serial::read_blocking(con.read, header);
    const auto comp_len = noxx::load_le<u32>(&header[0]);
    const auto orig_len = noxx::load_le<u32>(&header[4]);
    const auto want_crc = noxx::load_le<u32>(&header[8]);
    ensure(comp_len <= comp_buf_size && orig_len <= fw_load_size, "image too large");
    auto comp = noxx::Span<u8>{(u8*)comp_buf_base, comp_len};
    serial::read_blocking(con.read, comp);
    ensure(crc32(comp) == want_crc, "crc mismatch");
    con.print_blocking("decompressing\n");
    ensure(inflate(comp, {(u8*)fw_load_base, orig_len}), "inflate failed");
    return true;
}
} // namespace

auto entry() -> void {
    init_system();
    while(true) {
        led::set(led::Id::Activity, false);
        led::set(led::Id::Ready, true);
        con.print_blocking("\nbootloader\n");
        if(receive()) {
            break;
        }
        for(auto k = 0; k < 6; k += 1) {
            led::set(led::Id::Fault, k % 2 == 0);
            time::delay(80'000);
        }
    }
    con.print_blocking("jumping to firmware\n");
    uart::deinit();
    usb::disconnect();
    usb::deinit();
    launch(fw_load_base);
}
