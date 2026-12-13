// a/b record store in two flash sectors, flash access through platform::flash_*
//
// record at the start of a sector (little endian):
//   u32 magic "FXST" | u32 sequence | u16 data size | u16 0 | u32 crc-32 (header bytes 0-11, then the data)
//   data
// the newer valid record (sequence, wrap-safe) wins. a save goes to the sector that does not hold the
// record in use: erase, data, header last, read back. a power loss during a save leaves the previous
// record in use.
#pragma once
#include <noxx/array.hpp>

namespace freex {
constexpr auto store_sector      = 4096;
constexpr auto store_header_size = 16;
constexpr auto store_max_data    = store_sector - store_header_size;
constexpr auto store_magic       = u32(0x54535846); // "FXST"

struct Store {
    noxx::Array<u32, 2> addr     = {}; // sector addresses
    u8                  in_use   = 0;  // slot + 1 of the record in use, 0: none (zero-initialized as a global)
    u8                  newest   = 0;  // slot + 1 of the intact record with the highest sequence, 0: none
    u32                 sequence = 0;  // of the record in use; the next save uses the highest seen + 1
    u32                 highest  = 0;  // highest sequence of any intact record

    auto init(u32 addr_a, u32 addr_b) -> void;
    // slot of the record in use, -1: none
    auto active() const -> int {
        return int(in_use) - 1;
    }
    // load the newest intact and accepted record into buf (store_max_data bytes); returns its size,
    // 0 if there is none (active() = -1). accept(Span<const u8> data) -> bool: false tries the older record
    template <class Accept>
    auto load(u8* buf, Accept&& accept) -> usize;
    // save data as the new record (not into the sector in use); on success it is the record in use
    auto save(noxx::Span<const u8> data) -> bool;
    // erase both sectors (the one not in use first); no record in use afterwards
    auto erase() -> bool;

  private:
    // read and check the record of a slot into buf; returns the data size, -1 if not intact
    auto read_record(int slot, u8* buf, u32& sequence) -> int;
    // check both records (buf: scratch), set newest / highest, clear in_use; returns the slot to try first
    auto scan(u8* buf) -> int;
};

template <class Accept>
auto Store::load(u8* const buf, Accept&& accept) -> usize {
    const auto first = scan(buf);
    for(auto i = 0; i < 2; i += 1) {
        const auto slot = first ^ i;
        auto       seq  = u32(0);
        const auto size = read_record(slot, buf, seq);
        if(size < 0 || !accept(noxx::Span<const u8>{buf, usize(size)})) {
            continue;
        }
        in_use   = u8(slot + 1);
        sequence = seq;
        return usize(size);
    }
    return 0;
}

namespace platform {
auto flash_read(u32 addr, noxx::Span<u8> buf) -> bool;
auto flash_erase(u32 addr) -> bool; // one store_sector sector
auto flash_write(u32 addr, noxx::Span<const u8> data) -> bool;
} // namespace platform
} // namespace freex
