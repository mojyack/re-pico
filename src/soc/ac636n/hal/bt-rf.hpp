#pragma once
#include <noxx/int.hpp>

// the bluetooth radio: the analog part (WLA_CON*), the pll and the modem. ported from the sdk's
// btctrler.a (RF.c bt_rf_init, analog.c, btagc.c), notes in var/BLE-NOTES.md.
// not ported: the crystal's frequency offset (a factory value the sdk reads from its btif, 0 without it),
// the temperature pll drift.
namespace bt_rf {
// the measured trims (the sdk's trim_info + ldo_trim_res, kept in its vm as item 93 in this layout)
struct [[gnu::packed]] Trim {
    // modem: tx dc offsets i / q, tx iq gain (puk1 / puk2) and phase (psk3), rx dc steps i / q (WLA_CON1),
    // rx iq gain and phase
    i16 tx_dc_i, tx_dc_q, tx_puk1, tx_puk2, tx_psk3, rx_dc_i, rx_dc_q, rx_puk2, rx_psk3;
    // the levels of the ldos: charge pump, divider, vco 1, vco 2, crystal, rx adc, rx adc reference, mixer
    u8 ldo[8];
    u8 ldo_en; // bit n: ldo[n] is used (in its range)
};
static_assert(sizeof(Trim) == 27);

// power the radio up, calibrate the pll and apply the trims: stored (from an earlier init) or measured now
// (stored = nullptr). returns the trims in use, to be kept by the caller. tens of ms; the adc is used when
// measuring (its band gap trim must be set before)
auto init(const Trim* stored = nullptr) -> const Trim&;

// the vco bank for a frequency in 1 MHz steps from 2280 MHz (u8: f - 2280 = (f + 24) mod 256)
auto pll_bank(u8 freq) -> u8;

// the tx power registers of the le descriptor for a level 0..9 (the sdk's TXPWR_table / TXSET_table)
auto tx_power(u8 level) -> u32;
auto tx_set(u8 level) -> u32;
} // namespace bt_rf
