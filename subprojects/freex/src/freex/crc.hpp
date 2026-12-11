#pragma once
#include <noxx/span.hpp>

namespace freex {
// crc-16/ccitt-false (the protocol frames)
constexpr auto crc16_init = u16(0xffff);
auto           crc16(u16 crc, noxx::Span<const u8> data) -> u16;

// crc-32 (iso-hdlc, zlib's); crc32(crc32(0, a), b) == crc32(0, a + b)
auto crc32(u32 crc, noxx::Span<const u8> data) -> u32;
} // namespace freex
