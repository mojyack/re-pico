// the safety net of the flashed firmware (ways back into the mask rom's usb download mode), the
// hanlinyue-freex design (DESIGN.md §4.1):
// - the rom's long-press reset (PINR, 8 s) moves from PB1 (a key) to the power button,
// - the boot key (CONFIG_AC636N_BOOT_KEY + the power button held while usb power is present),
// - the crash counter (boots in a row that did not become healthy) in a record kept across resets,
// - a request of the previous boot.
// the rom is always entered from the next boot's early start-up: entered from the running firmware, its
// usb loader failed (freex sessions 6-7).
#pragma once
#include "hal/gpio.hpp"

namespace boot {
// p33 PINR: reset after the line is held low for 8 s. pull-up and input first, then the pin, then
// PINR_CON (the sdk's gpio_longpress_pin0_reset_config(pin, 8, 0))
auto set_pinr(const gpio::Line& line) -> void;
// raw PORT_SEL10 / PINR_CON, to check and restore (the rom: 0x11 / 0x31, PB1)
auto get_pinr_raw() -> u16;
auto set_pinr_raw(u16 sel_con) -> void;

// usb power (LDO5V detection, enabled first if it is off)
auto usb_power() -> bool;

// all lines low (pull-ups on) in two samples 2 ms apart
auto keys_held(const gpio::Line* lines, usize count) -> bool;

// kept across resets (chip_reset, the watchdog, the rom's download mode) at a fixed address, outside
// bss. garbage after a power loss, the magic and the check catch that.
struct Keep {
    u32 magic;
    u32 unhealthy; // boots in a row that did not become healthy, this one included
    u32 boots;     // boots since the record was created
    u32 request;   // Request
    u32 check;
};

enum class Request : u32 {
    None     = 0,
    Download = 0x444c'4d44, // "DMLD": enter the rom's download mode
};

auto keep_valid() -> bool;
auto keep_get() -> Keep;
auto keep_store(u32 unhealthy, u32 boots, Request request) -> void;

// nvram boot state "usb soft key", then a soft reset: the rom waits for the host. runs from ram.
// only from the early start-up (see above).
[[noreturn]] auto enter_download_mode() -> void;
// p33 reset (the rom's chip_reset)
[[noreturn]] auto reset() -> void;
// store a download request and reset, the next boot enters the download mode (with usb power)
[[noreturn]] auto reset_to_download_mode() -> void;
} // namespace boot
