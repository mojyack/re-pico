// the ble data in its own a/b store (freex::Store in CONFIG_KB_BLE_SECTOR_A / B), apart from the often
// saved state: the radio's trims (the bonds come with smp). no keyboard.hpp, the ble test app links it too.
#pragma once
#include "../../src/soc/ac636n/hal/bt-rf.hpp"

namespace kb::ble_store {
// load the record; buf: scratch of freex::store_max_data bytes
auto init(u8* buf) -> void;

// set the adc's band gap trim and bt_rf::init with the stored trims if they were measured on this chip
// (the flash's unique id) with this band gap trim; otherwise measure them and store them.
// vbg_trim < 0: not known (the ram run): any stored band gap trim is taken, a measure is not stored
auto rf_init(int vbg_trim) -> const bt_rf::Trim&;
} // namespace kb::ble_store
