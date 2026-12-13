// the ble data in its own a/b store (freex::Store in CONFIG_KB_BLE_SECTOR_A / B), apart from the often
// saved state: the radio's trims (the bonds come with smp). no keyboard.hpp, the ble test app links it too.
#pragma once
#include "../../src/ble/host.hpp"
#include "../../src/soc/ac636n/hal/bt-rf.hpp"

// the ble slots (each its own address and bond): free3 3 by the slide switch, free2 1
#ifndef CONFIG_KB_BLE_SLOTS
#define CONFIG_KB_BLE_SLOTS 3
#endif

namespace kb::ble_store {
// load the record; buf: scratch of freex::store_max_data bytes
auto init(u8* buf) -> void;

// set the adc's band gap trim and bt_rf::init with the stored trims if they were measured on this chip
// (the flash's unique id) with this band gap trim; otherwise measure them and store them.
// vbg_trim < 0: not known (the ram run, no boot info from uboot): any stored band gap trim is taken, a measure is not stored
auto rf_init(int vbg_trim) -> const bt_rf::Trim&;

constexpr auto slots = CONFIG_KB_BLE_SLOTS;
static_assert(slots >= 1 && slots <= 3);
// the bond of a slot, nullptr: none
auto bond(u8 slot) -> const ble::host::Bond*;
// replace the bond of a slot (stored at once)
auto save_bond(u8 slot, const ble::host::Bond& bond) -> bool;
// remove the bond of a slot (stored at once)
auto forget_bond(u8 slot) -> bool;
} // namespace kb::ble_store
