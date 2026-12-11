#include "crc.hpp"

namespace freex {
auto crc16(u16 crc, const noxx::Span<const u8> data) -> u16 {
    for(auto i = usize(0); i < data.size(); i += 1) {
        crc ^= u16(data[i] << 8);
        for(auto b = 0; b < 8; b += 1) {
            crc = crc & 0x8000 ? u16(crc << 1 ^ 0x1021) : u16(crc << 1);
        }
    }
    return crc;
}

auto crc32(u32 crc, const noxx::Span<const u8> data) -> u32 {
    crc = ~crc;
    for(auto i = usize(0); i < data.size(); i += 1) {
        crc ^= data[i];
        for(auto b = 0; b < 8; b += 1) {
            crc = crc & 1 ? crc >> 1 ^ 0xedb88320u : crc >> 1;
        }
    }
    return ~crc;
}
} // namespace freex
