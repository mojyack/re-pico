#pragma once
#include <noxx/int.hpp>

// the bluetooth blocks, not in the sdk's br25.h: addresses from btctrler.a (var/BLE-NOTES.md).
// the register names are not known, they are named by offset.
namespace hw::bt {
// le baseband control
constexpr auto ble_base = u32(0x1c'8000);
// br/edr baseband (bt_rf_init sets bits 30-31 of the first register)
constexpr auto bredr_base = u32(0x1c'0000);
// modem / digital rf, agc, the le exchange memory window
constexpr auto mdm_base = u32(0x1c'fc00);

inline auto reg(const u32 addr) -> v32& {
    return *reinterpret_cast<v32*>(addr);
}
inline auto ble(const u32 off) -> v32& {
    return reg(ble_base + off);
}
inline auto mdm(const u32 off) -> v32& {
    return reg(mdm_base + off);
}

namespace ble_reg {
constexpr auto con0       = u32(0x00);
constexpr auto anchor_cmd = u32(0x1c); // idx << 10 | hw id << 4 | 5 (write) / 2 (read)
constexpr auto anchor_wr  = u32(0x20);
constexpr auto anchor_rd  = u32(0x24);
constexpr auto irq_en     = u32(0x28); // bit id: event, bit id + 8: rx
constexpr auto irq_clr    = u32(0x2c); // write 1 to clear
constexpr auto irq_pnd    = u32(0x30);
constexpr auto status     = u32(0x38); // bit 1: busy (ble_hw_disable waits for 0)
constexpr auto irq_en2    = u32(0x4c);
} // namespace ble_reg

namespace mdm_reg {
constexpr auto pll_table = u32(0x88); // address of the pll configuration table in ram
constexpr auto ble_base  = u32(0x84); // le exchange memory start
constexpr auto ble_end   = u32(0xbc); // le exchange memory end
constexpr auto agc_data  = u32(0x19c);
} // namespace mdm_reg
} // namespace hw::bt
