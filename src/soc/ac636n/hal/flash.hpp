// raw access to the spi nor flash behind the sfc (the jieli sdk's cpu.a vm.c, read from its bitcode):
// the sfc is suspended, SPI0 talks to the flash on the sfc's pins, then the sfc resumes. addresses are flash offsets; no sfc decryption either way (mapped reads below the vm
// start are decrypted, so they are not used for data).
// each call runs from ram with interrupts off; the flash cannot be read through the sfc meanwhile, so
// read buffers must be in ram (program() copies its data). the sfc's cache is not dropped: written
// ranges must not be read mapped.
#pragma once
#include <noxx/int.hpp>

namespace flash {
constexpr auto sector_size = u32(4096);
constexpr auto page_size   = u32(256);
constexpr auto uid_size    = usize(16);

auto read(u32 addr, u8* buf, usize size) -> void;
// the 4 KiB sector at addr (aligned); false: still busy after the timeout
auto erase_sector(u32 addr) -> bool;
// page program, split at page boundaries
auto program(u32 addr, const u8* data, usize size) -> bool;
// unique id (0x4b)
auto read_uid(u8* uid) -> void;
// jedec id (0x9f): manufacturer << 16 | type << 8 | capacity (log2 of the size)
auto read_id() -> u32;

// for checks
struct State {
    u32 sfc_con;
    u32 sfc_baud;
    u32 sfc_base;
    u32 spi_con;
    u32 spi_baud;
    u32 iomap_con1;
    u32 port;
};
auto state() -> State;
} // namespace flash
