#include <noxx/algorithm.hpp>
#include <noxx/assert.hpp>
#include <noxx/endian.hpp>

#include "crc.hpp"
#include "store.hpp"

namespace freex {
namespace {
// wrap-safe a newer than b
auto newer(const u32 a, const u32 b) -> bool {
    return i32(a - b) > 0;
}

// compare flash with data
auto verify(const u32 addr, const noxx::Span<const u8> data) -> bool {
    constexpr auto error_value = false;

    auto chunk = noxx::Array<u8, 64>();
    for(auto off = usize(0); off < data.size(); off += chunk.size()) {
        const auto n = noxx::min(data.size() - off, chunk.size());
        ensure(platform::flash_read(addr + u32(off), {chunk.data, n}));
        ensure(noxx::memcmp(chunk.data, data.data + off, n) == 0, "verify");
    }
    return true;
}
} // namespace

auto Store::init(const u32 addr_a, const u32 addr_b) -> void {
    *this = Store();
    addr  = {addr_a, addr_b};
}

auto Store::read_record(const int slot, u8* const buf, u32& seq) -> int {
    constexpr auto error_value = -1;

    auto head = noxx::Array<u8, store_header_size>();
    ensure(platform::flash_read(addr[slot], head));
    const auto size = noxx::load_le<u16>(head.data + 8);
    if(noxx::load_le<u32>(head.data) != store_magic || size > store_max_data || noxx::load_le<u16>(head.data + 10) != 0) {
        return -1;
    }
    ensure(platform::flash_read(addr[slot] + store_header_size, {buf, size}));
    if(crc32(crc32(0, {head.data, 12}), {buf, size}) != noxx::load_le<u32>(head.data + 12)) {
        return -1;
    }
    seq = noxx::load_le<u32>(head.data + 4);
    return size;
}

auto Store::scan(u8* const buf) -> int {
    auto intact = noxx::Array<bool, 2>();
    auto seq    = noxx::Array<u32, 2>{0, 0};
    for(auto s = 0; s < 2; s += 1) {
        intact[s] = read_record(s, buf, seq[s]) >= 0;
    }
    const auto first = intact[1] && (!intact[0] || newer(seq[1], seq[0])) ? 1 : 0;
    in_use           = 0;
    newest           = intact[first] ? u8(first + 1) : 0;
    highest          = intact[first] ? seq[first] : 0;
    return first;
}

auto Store::save(const noxx::Span<const u8> data) -> bool {
    constexpr auto error_value = false;

    ensure(data.size() <= store_max_data);
    // keep the record in use; with none in use, the newest intact (but not accepted) record
    const auto keep   = in_use != 0 ? in_use : newest; // slot + 1, 0: none
    const auto target = keep == 1 ? 1 : 0;
    const auto seq    = highest + 1;
    const auto base   = addr[target];
    auto       head   = noxx::Array<u8, store_header_size>();
    noxx::store_le<u32>(head.data, store_magic);
    noxx::store_le<u32>(head.data + 4, seq);
    noxx::store_le<u16>(head.data + 8, u16(data.size()));
    noxx::store_le<u16>(head.data + 10, 0);
    noxx::store_le<u32>(head.data + 12, crc32(crc32(0, {head.data, 12}), data));

    // the target is no longer intact from here on
    ensure(platform::flash_erase(base));
    ensure(platform::flash_write(base + store_header_size, data));
    ensure(platform::flash_write(base, head));
    ensure(verify(base, head));
    ensure(verify(base + store_header_size, data));
    in_use   = u8(target + 1);
    newest   = in_use;
    sequence = seq;
    highest  = seq;
    return true;
}

auto Store::erase() -> bool {
    constexpr auto error_value = false;

    const auto first = active() >= 0 ? 1 - active() : 0;
    in_use           = 0;
    newest           = 0;
    ensure(platform::flash_erase(addr[first]));
    ensure(platform::flash_erase(addr[1 - first]));
    return true;
}
} // namespace freex
