#include <freex/crc.hpp>
#include <hal/led.hpp>
#include <hal/time.hpp>
#include <noxx/array.hpp>
#include <noxx/endian.hpp>

#include "bootloader.hpp"
#include "console-io.hpp"
#include "inflate.hpp"

#include <noxx/assert.hpp>

namespace bootloader {
namespace {
// block until the 4-byte frame magic "RPBL" arrives
auto wait_for_magic() -> void {
    constexpr auto magic = noxx::Array<u8, 4>{'R', 'P', 'B', 'L'};

    auto matched = u32(0);
    while(matched < 4) {
#if CONFIG_USB_CDC
        // the console follows the usb configuration
        const auto e = usb::pop_event();
        if(e == usb::Event::Configured) {
            console::attach_usb(con);
        } else if(e == usb::Event::Deconfigured) {
            console::attach_uart(con);
        }
#endif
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

// one frame: magic, compressed length, length, crc-32 of the compressed image, the image (deflate)
auto receive_one(const noxx::Span<u8> load, const noxx::Span<u8> comp_buf) -> bool {
    constexpr auto error_value = false;

    wait_for_magic();
    led::set(led::Id::Ready, false);
    led::set(led::Id::Activity, true);
    auto header = noxx::Array<u8, 12>();
    serial::read_blocking(con.read, header);
    const auto comp_len = noxx::load_le<u32>(&header[0]);
    const auto orig_len = noxx::load_le<u32>(&header[4]);
    const auto want_crc = noxx::load_le<u32>(&header[8]);
    ensure(comp_len <= comp_buf.size() && orig_len <= load.size(), "image too large");
    const auto comp = comp_buf.subspan(0, comp_len);
    serial::read_blocking(con.read, comp);
    ensure(freex::crc32(0, comp) == want_crc, "crc mismatch");
    con.print_blocking("decompressing\n");
    ensure(inflate(comp, load.subspan(0, orig_len)), "inflate failed");
    return true;
}
} // namespace

auto receive(const noxx::Span<u8> load, const noxx::Span<u8> comp) -> void {
    while(true) {
        led::set(led::Id::Activity, false);
        led::set(led::Id::Ready, true);
        con.print_blocking("\nbootloader\n");
        if(receive_one(load, comp)) {
            break;
        }
        for(auto k = 0; k < 6; k += 1) {
            led::set(led::Id::Fault, k % 2 == 0);
            time::delay(80'000);
        }
    }
    con.print_blocking("jumping to firmware\n");
}

auto launch(const noxx::Span<u8> load) -> void {
    const auto sp = ((u32*)load.data)[0];
    const auto pc = ((u32*)load.data)[1];
    asm volatile("msr msp, %0\n"
                 "bx %1\n"
                 :
                 : "r"(sp), "r"(pc)
                 : "memory");
    __builtin_unreachable();
}
} // namespace bootloader
