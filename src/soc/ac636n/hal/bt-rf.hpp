#pragma once
#include <noxx/int.hpp>

// the bluetooth radio: the analog part (WLA_CON*), the pll and the modem. ported from the sdk's
// btctrler.a (RF.c bt_rf_init, analog.c, btagc.c), notes in var/BLE-NOTES.md.
// not ported yet: the tx / rx dc and iq trims and the ldo trim (the sdk measures them once and keeps them in
// its vm), the crystal's frequency offset, the temperature pll drift.
namespace bt_rf {
// power the radio up and calibrate the pll (some ms)
auto init() -> void;

// the vco bank for a frequency in 1 MHz steps from 2280 MHz (u8: f - 2280 = (f + 24) mod 256)
auto pll_bank(u8 freq) -> u8;

// the tx power registers of the le descriptor for a level 0..9 (the sdk's TXPWR_table / TXSET_table)
auto tx_power(u8 level) -> u32;
auto tx_set(u8 level) -> u32;
} // namespace bt_rf
