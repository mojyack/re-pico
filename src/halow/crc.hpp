#pragma once
#include <noxx/array.hpp>
#include <noxx/int.hpp>

namespace halow {
// sd crc7 (poly x^7+x^3+1), matches morselib morse_crc7_sd
constexpr auto crc7(const u8* const data, const usize size) -> u8 {
    auto crc = u8(0);
    for(auto i = usize(0); i < size; i += 1) {
        crc = u8((crc << 1) ^ data[i]);
        for(auto b = 0; b < 8; b += 1) {
            crc = (crc & 0x80) ? u8((crc << 1) ^ 0x12) : u8(crc << 1);
        }
        crc >>= 1;
    }
    return crc;
}

// crc16 xmodem (poly 0x1021), matches morselib morse_crc16_xmodem
constexpr auto crc16(const u8* const data, const usize size) -> u16 {
    auto crc = u16(0);
    for(auto i = usize(0); i < size; i += 1) {
        crc ^= u16(data[i]) << 8;
        for(auto b = 0; b < 8; b += 1) {
            crc = (crc & 0x8000) ? u16((crc << 1) ^ 0x1021) : u16(crc << 1);
        }
    }
    return crc;
}

static_assert(crc7(noxx::to_array<u8>({0x40, 0, 0, 0, 0}).data, 5) == 0x4a); // known CMD0 crc
} // namespace halow
