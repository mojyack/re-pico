#include <bootloader.hpp>

#include "hal/uart.hpp"
#include "hal/usb.hpp"
#include "system.hpp"

// the bootloader listens on both the uart and the usb cdc
static_assert(CONFIG_USB_CDC);

namespace {
constexpr auto fw_load_base  = usize(0x20000000);
constexpr auto fw_load_size  = usize(192 * 1024);
constexpr auto comp_buf_base = usize(0x20030000);
constexpr auto comp_buf_size = usize(48 * 1024);
static_assert(fw_load_base + fw_load_size == comp_buf_base);
static_assert(comp_buf_base + comp_buf_size == 0x2003c000); // = ORIGIN(sram) of link-boot.ld
} // namespace

auto entry() -> void {
    const auto load = noxx::Span<u8>{(u8*)fw_load_base, fw_load_size};
    init_system();
    bootloader::receive(load, {(u8*)comp_buf_base, comp_buf_size});
    uart::deinit();
    usb::disconnect();
    usb::deinit();
    bootloader::launch(load);
}
