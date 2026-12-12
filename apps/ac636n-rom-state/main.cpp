// snapshot of the mask rom's state in the download mode, read back by the host
#include <app.hpp>
#include <noxx/array.hpp>
#include <noxx/platform.hpp>

#include "../../src/soc/ac636n/hw/rom.hpp"

struct RomState {
    u32 icfg, psr, sp, ssp, usp, rets;
    u32 q32dsp[0x1e8 / 4]; // 0x10f000
    u32 clock[0x5c / 4];   // 0x1e0000
    u32 timer[6][4];       // 0x1e0400 + 0x100 * n
    u32 chip_id;           // 0x1e0200
    u32 vectors[64];       // 0x31f00
    u8  p33[256];          // p33 0x00-0xff
};

extern "C" {
auto rom_state = RomState();
}

namespace {
auto copy(u32* dest, const usize addr, const usize words) -> void {
    for(auto i = 0u; i < words; i += 1) {
        dest[i] = *(volatile u32*)(addr + i * 4);
    }
}
} // namespace

auto app_main() -> void {
    auto& s = rom_state;
    asm volatile("%0 = icfg" : "=r"(s.icfg));
    asm volatile("%0 = psr" : "=r"(s.psr));
    asm volatile("%0 = sp" : "=r"(s.sp));
    asm volatile("%0 = ssp" : "=r"(s.ssp));
    asm volatile("%0 = usp" : "=r"(s.usp));
    asm volatile("%0 = rets" : "=r"(s.rets));
    copy(s.q32dsp, 0x10f000, sizeof(s.q32dsp) / 4);
    copy(s.clock, 0x1e0000, sizeof(s.clock) / 4);
    for(auto n = 0; n < 6; n += 1) {
        copy(s.timer[n], 0x1e0400 + 0x100 * n, 4);
    }
    copy(&s.chip_id, 0x1e0200, 1);
    copy(s.vectors, 0x31f00, 64);
    // only the registers named in the sdk's p33.h
    constexpr auto ranges = noxx::to_array<noxx::Array<u8, 2>>({{0x00, 0x1d}, {0x30, 0x3b}, {0x40, 0x4f}, {0x54, 0x65}, {0x70, 0x75}, {0x80, 0x80}, {0x90, 0x97}, {0xa0, 0xb2}, {0xc0, 0xc7}});
    for(const auto& r : ranges.data) {
        for(auto i = r[0]; i <= r[1]; i += 1) {
            s.p33[i] = p33_rx_1byte(u16(i));
        }
    }
    noxx::console_out("dumped\n");
}
