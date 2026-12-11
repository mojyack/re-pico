// the pmu: efuse, usb power (LDO5V / LVCMP detection), the internal charger, soft-off with port wake-up.
// register sequences from the sdk's cpu/br25/charge.c and the ir of cpu.a (power_hw.c, power_wakeup.c,
// efuse.c), notes in docs/ac636n-power.md
#pragma once
#include "gpio.hpp"

namespace power {
// one 32-bit page of the efuse (p33_rd_page)
auto efuse_page(u8 page) -> u32;

// LDO5V and LVCMP detection (enabled by init()), raw levels
auto init() -> void;
auto ldo5v() -> bool; // LDO5V above the plug-out level (~0.6 V)
auto lvcmp() -> bool; // LDO5V above VBAT

// the charger: full voltage step (0-15, 8 = 4.202 V; the step of the efuse's vbat trim is 4.202 V),
// the end-of-charge current step (0-7, 7 = 30 mA), the constant current step (0-15, 14 = 300 mA)
struct ChargerConfig {
    u8 full_v;
    u8 full_ma;
    u8 ma;
};
// vbat_trim: the efuse's step for 4.202 V (0xf: untrimmed)
auto charger_init(const ChargerConfig& config, u8 vbat_trim) -> void;
// the current step: the configured one, or 20 mA while VBAT is below 3 V
auto charger_start(bool trickle) -> void;
auto charger_set_trickle(bool trickle) -> void;
auto charger_stop() -> void;
auto charger_on() -> bool;
auto charger_full_flag() -> bool;

// the wake-up source of this boot (P3_WKUP_SRC, P3_WKUP_PND, P3_WKUP_SUB) and the reset source
// (P3_RST_SRC), read by init()
struct WakeReason {
    u8 src;
    u8 pnd;
    u8 sub;
    u8 rst;
};
auto wake_reason() -> WakeReason;

// the port wake-ups as an interrupt while running (irq 10, the sdk's wakeup_irq_handler): the lines
// as for soft_off() (input, pull-up, falling edge, 2 ms filter; wake-up n = lines[n], so the pinr pin
// first), also the LDO5V / LVCMP edges of init() (plugging in). the handler runs in the interrupt.
// soft_off() turns it off.
using WakeHandler = void (*)();
auto wake_irq_enable(const gpio::Line* lines, usize count, WakeHandler handler) -> void;
auto wake_irq_disable() -> void;
// wake-up interrupts so far (diagnostics)
auto wake_irq_count() -> u32;

// soft-off: every pin high-impedance but the flash, the wake-up lines (input, pull-up, falling edge,
// 2 ms filter) and keep (left as they are, e.g. an output held low); also wakes on an LDO5V edge
// (plugging in, or out with usb power). the chip boots from the start on a wake-up. at most 8 lines.
[[noreturn]] auto soft_off(const gpio::Line* wake, usize wake_count, const gpio::Line* keep, usize keep_count) -> void;
} // namespace power
