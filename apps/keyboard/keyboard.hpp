// the freex keyboard on re-pico (subprojects/freex): the shared state of the app's parts
#pragma once
#include <freex/config.hpp>
#include <freex/engine.hpp>
#include <freex/hid.hpp>
#include <freex/lights.hpp>
#include <freex/proto.hpp>

namespace kb {
constexpr auto fw_version   = u16(0x0100);
constexpr auto info_version = u8(4);
constexpr auto scan_ms      = u32(10);
// host slots: usb, then the ble slots (P6); each keeps its own profile
constexpr auto ble_slots  = 3;
constexpr auto host_usb   = u8(0);
constexpr auto host_count = 1 + ble_slots;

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
auto usb_power() -> bool;
auto usb_configured() -> bool;
auto output_ready() -> bool;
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

// leds.cpp: lights (the patterns) to the led chain, m4 m3 m2 m1 (k3) k2 k1
namespace leds {
auto init() -> void;
auto tick(u32 now) -> void;
auto powered() -> bool;
// shot / release in ms (0: now)
auto shot(u8 shot, u32 now) -> void;
auto shot_release_in(u32 ms, u32 now) -> void;
auto download(u8 kind) -> void;
auto off() -> void;
// Command::Led
auto request(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8;
} // namespace leds
} // namespace kb
