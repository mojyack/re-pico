// the freex keyboard on re-pico (subprojects/freex): the shared state of the app's parts
#pragma once
#include <coop/promise.hpp>
#include <freex/config.hpp>
#include <freex/engine.hpp>
#include <freex/hid.hpp>
#include <freex/lights.hpp>
#include <freex/proto.hpp>
#include <noxx/array.hpp>

#include "../../src/soc/ac636n/hal/gpio.hpp"
#include "ble-store.hpp"

#ifndef CONFIG_KB_SLIDE
#define CONFIG_KB_SLIDE 0
#endif

namespace kb {
constexpr auto fw_version   = u16(0x0100);
constexpr auto info_version = u8(4);
constexpr auto scan_ms      = u32(10);
// idle (nothing held or pending, the leds off for scan_idle_after_ms): the scan every idle_scan_ms,
// a key edge (port wake-up interrupt) or protocol data makes it fast again at once. the idle scan
// only catches the slide switch, usb power going and the timeouts (hanlinyue-freex DESIGN.md §11).
constexpr auto idle_scan_ms       = u32(CONFIG_KB_SLIDE ? 500 : 1000);
constexpr auto scan_idle_after_ms = u32(100);
// the battery level (LightsShot::Battery) stays this long after usb power came / the key of the rest was released
constexpr auto level_show_ms = u32(1200);
// host slots: usb, then the ble slots (P6); each keeps its own profile
constexpr auto ble_slots = ble_store::slots;
static_assert(!CONFIG_KB_SLIDE || ble_slots == 3, "the slide switch picks one of 3 ble slots");
constexpr auto host_usb   = u8(0);
constexpr auto host_count = 1 + ble_slots;

// the key lines in KeyBit order: the power button, k1..k3 (active low)
constexpr auto key_lines = noxx::to_array<gpio::Line>({
    CONFIG_KB_PIN_POWER,
    CONFIG_KB_PIN_K1,
    CONFIG_KB_PIN_K2,
#if CONFIG_KB_KEYS > 2
    CONFIG_KB_PIN_K3,
#endif
});

// the size of each hid report by its id (freex::HidReport, 0: none)
constexpr auto hid_report_sizes = noxx::to_array<u8>({0, freex::hid_keyboard_size, freex::hid_consumer_size, freex::hid_mouse_size,
                                                      freex::hid_absolute_size, freex::hid_touch_size});
static_assert(hid_report_sizes.size() == freex::HidReport::Count);

// the protocol's responses on their way out: whole frames or nothing
template <usize size>
struct TxRing {
    noxx::Array<u8, size> buf;
    usize                 head = 0; // next write
    usize                 tail = 0; // next read

    auto used() const -> usize {
        return (head + size - tail) % size;
    }

    auto push(const noxx::Span<const u8> frame) -> bool {
        if(frame.size() > size - 1 - used()) {
            return false;
        }
        for(auto i = usize(0); i < frame.size(); i += 1) {
            buf[head] = frame[i];
            head      = (head + 1) % size;
        }
        return true;
    }

    // the bytes waiting, up to the end of the buffer
    auto front() const -> noxx::Span<const u8> {
        return {buf.data + tail, (head >= tail ? head : size) - tail};
    }

    auto pop(const usize n) -> void {
        tail = (tail + n) % size;
    }

    auto clear() -> void {
        tail = head;
    }
};

inline auto hid    = freex::Hid();
inline auto engine = freex::Engine();
inline auto config = freex::Config();
inline auto lights = freex::Lights();
inline auto proto  = freex::Proto();

// host slots and their profiles
inline auto host          = host_usb;
inline auto host_profiles = noxx::Array<u8, host_count>();
// the body colour, kept for the host tools (Command::Body)
inline auto body = u8(0);
// the ble slot in use (P6)
inline auto ble_slot = u8(0);

auto now_ms() -> u32;

// main.cpp
// a host is there for the reports (usb configured or ble encrypted): the longer idle time
auto host_connected() -> bool;
// the scan runs at once (from the tasks and interrupts)
auto scan_wake_up() -> void;
// protocol bytes from the ble vendor service: fed to its parser, the responses go back over ble
auto proto_from_ble(freex::Proto& proto, noxx::Span<const u8> data) -> void;
// the base profile changed: remember it for the current host
auto host_profile_note() -> void;

// persist.cpp: the small state in the flash (host_profiles, the brightness, body, ble_slot)
namespace persist {
auto init() -> void;
// something changed: stored a few seconds later
auto changed(u32 now) -> void;
auto tick(u32 now) -> void;
// store a pending change now (before a reset)
auto flush() -> bool;
// store at once
auto save_now() -> bool;
// the profiles of the host slots as stored
auto stored_profiles() -> noxx::Span<const u8>;
} // namespace persist

// power.cpp: usb power, the charger, the battery, the slide switch, the idle time, the usb rest, soft-off
namespace power {
auto init(u32 now) -> void;
// every scan: the usb power detection, the slide switch, once a second the rest
auto tick(u32 now) -> void;
// usb power is there (debounced): the usb device is up
auto usb_power() -> bool;
auto battery_mv() -> u16;
auto battery_pct() -> u8;
auto charge_state() -> u8; // freex::LightsCharge
// info: bit 0 usb power, 1 the charger's full flag, 2 the charger on, 3 the usb rest
auto flags() -> u8;
auto slide_raw() -> u16;
// the slide switch has been read (or there is none)
auto slide_known() -> bool;
// a key edge: the idle time starts again
auto activity() -> void;
// the scan has to stay fast: usb power or the slide switch changing, a soft-off coming
auto busy() -> bool;
// the key lines (and plugging in) wake the chip: handler from the interrupt
auto wake_init(void (*handler)()) -> void;
// the usb rest (with usb power instead of the soft-off): dark, keys only show the battery level
auto rest() -> bool;
auto rest_enter() -> void;
auto rest_exit(u32 now) -> void;
// the power-off bar, then the soft-off (none if usb power came meanwhile)
auto power_off_later(u32 now) -> void;
// soft-off, also with usb power
[[noreturn]] auto off_now() -> void;
} // namespace power

// keys.cpp: the scan of the keys and the power button gestures
struct KeyBit {
    enum : u8 {
        Power = 1 << 0,
        K1    = 1 << 1, // k1..k3: engine keys 0..2
    };
};
auto keys_init() -> void;
auto keys_scan(u32 now) -> void;
auto keys_state() -> u8; // KeyBit
// a fast scan is needed (keys held, gestures, the brightness mode)
auto keys_busy() -> bool;
// the usb rest begins: the brightness mode ends, no gesture in progress
auto keys_rest() -> void;

// leds.cpp: lights (the patterns) to the led chain, m4 m3 m2 m1 (k3) k2 k1
namespace leds {
auto tick(u32 now) -> void;
auto powered() -> bool;
// shot / release in ms (0: now)
auto shot(u8 shot, u32 now) -> void;
auto shot_release_in(u32 ms, u32 now) -> void;
auto download() -> void;
auto off() -> void;
// Command::Led
auto request(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8;
} // namespace leds
// bt.cpp: ble (the radio comes up the first time it is enabled)
namespace bt {
auto task() -> coop::Async<void>;
// the output is ble (and not in the usb rest): advertising / connected, else nothing
auto set_enabled(bool on) -> void;
auto set_slot(u8 slot) -> void;
auto current_slot() -> u8;
// forget the current slot's host, accept a new one
auto pair() -> void;
// connected and encrypted
auto ready() -> bool;
// advertising for a new host (the lights' pairing wait)
auto pairing_wait() -> bool;
// LightsShot::Connected / Paired once after an encryption, else None
auto take_shot() -> u8;
// a report (id first) as a notification. false: not now (not ready, the queue full)
auto hid_send(noxx::Span<const u8> report) -> bool;
// a protocol frame for the vendor service's notifications
auto proto_send(noxx::Span<const u8> frame) -> void;
// the Command::Ble status record
auto status(noxx::SpanWriter& out, bool output_ble, bool forced) -> bool;
} // namespace bt
} // namespace kb
