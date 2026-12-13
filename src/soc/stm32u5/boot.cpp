#include <bootloader.hpp>

#include "hal/time.hpp"
#include "hal/uart.hpp"
#include "system.hpp"

namespace {
constexpr auto fw_load_base  = usize(0x20000000);
constexpr auto fw_load_size  = usize(400 * 1024);
constexpr auto comp_buf_base = usize(0x20064000);
constexpr auto comp_buf_size = usize(336 * 1024);
static_assert(fw_load_base + fw_load_size == comp_buf_base);
static_assert(comp_buf_base + comp_buf_size == 0x200b8000); // = ORIGIN(sram) of link-boot.ld
} // namespace

auto entry() -> void {
    const auto load = noxx::Span<u8>{(u8*)fw_load_base, fw_load_size};
    init_system();
    bootloader::receive(load, {(u8*)comp_buf_base, comp_buf_size});
    uart::deinit();
    time::stop_systick();
    bootloader::launch(load);
}
