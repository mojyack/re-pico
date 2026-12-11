// hid report state shared by every source of key presses
//
// several actions may hold the same usage / modifier / button at once (two keys bound to shift, a
// macro and a key): everything is reference counted and released only when the last holder lets go.
// every change produces one report through platform::hid_send(), so a press and a release that
// follow each other directly (a tap) are two reports and the host always sees the press.
//
// lost reports: platform::hid_send() returns false when a report could not be queued / sent. the
// report types that carry a state (everything except the relative movement) are then marked
// pending, and flush() sends their current state again. a lost release therefore never leaves
// a key stuck on the host once the platform flushes (it does so on every tick while pending).
#pragma once
#include <noxx/array.hpp>
#include <noxx/span.hpp>

namespace freex {
// report ids, sizes without the id byte
struct HidReport {
    enum : u8 {
        Keyboard = 1, // modifiers, reserved, 6 usages
        Consumer = 2, // one 16-bit usage
        Mouse    = 3, // buttons, x 16, y 16, wheel 8, ac pan 8
        Absolute = 4, // buttons, x 16, y 16 (0..32767)
        Touch    = 5, // tip switch (bit 0), contact id, x 16, y 16, contact count
        Count,
    };
};

constexpr auto hid_keyboard_size = 8;
constexpr auto hid_consumer_size = 2;
constexpr auto hid_mouse_size    = 7;
constexpr auto hid_absolute_size = 5;
constexpr auto hid_touch_size    = 7;
constexpr auto hid_max_size      = 8;

constexpr auto hid_keys          = 6;
constexpr auto hid_consumers     = 4; // held at once; the newest one is reported
constexpr auto hid_mouse_buttons = 5;
constexpr auto hid_abs_max       = u16(32767); // absolute pointer and touch coordinates: 0..hid_abs_max

// keyboard usages 0xe0-0xe7 are the modifiers (bit n = 0xe0 + n)
constexpr auto hid_usage_left_ctrl = u8(0xe0);

struct HidSlot {
    u16 usage = 0;
    u8  count = 0;
};

struct Hid {
    noxx::Array<u8, 8>                  modifier_count   = {};
    noxx::Array<HidSlot, hid_keys>      keys             = {}; // in press order
    noxx::Array<HidSlot, hid_consumers> consumers        = {}; // in press order
    noxx::Array<u8, hid_mouse_buttons>  button_count     = {};
    noxx::Array<u8, hid_mouse_buttons>  abs_button_count = {};
    u16                                 abs_x            = 0; // last absolute position
    u16                                 abs_y            = 0;
    u8                                  touch_count      = 0; // holders of the (single) contact
    u16                                 touch_x          = 0; // last contact position
    u16                                 touch_y          = 0;
    u8                                  pending          = 0; // bit n: report id n lost, state to send again
    u32                                 dropped          = 0; // presses that found no free slot (more than 6 keys ...)
    u32                                 lost             = 0; // reports the platform could not send

    // usage 0: modifiers only
    auto key(u8 usage, u8 modifiers, bool down) -> void;
    auto consumer(u16 usage, bool down) -> void;
    auto buttons(u8 mask, bool down) -> void;
    // relative movement: one report with the current buttons
    auto move(i16 dx, i16 dy, i8 wheel, i8 pan) -> void;
    // absolute pointer: move (one report with the current buttons, if the position changed), buttons
    auto abs_move(u16 x, u16 y) -> void;
    auto abs_buttons(u8 mask, bool down) -> void;
    // touch screen, one contact: down = one more holder (the contact moves to x, y), up = one less
    // (the contact lifts at its last position when the last holder lets go)
    auto touch(bool down, u16 x, u16 y) -> void;
    // move the contact if it is down (a swipe)
    auto touch_move(u16 x, u16 y) -> void;
    // release everything that is held (one report per report type that changes)
    auto release_all() -> void;
    // send the current state of every report type whose last report was lost; true if nothing is pending
    auto flush() -> bool;

    // the current reports (also what the last platform::hid_send carried)
    auto keyboard_report() const -> noxx::Array<u8, hid_keyboard_size>;
    auto consumer_report() const -> noxx::Array<u8, hid_consumer_size>;

  private:
    auto slot_press(noxx::Span<HidSlot> slots, u16 usage) -> bool;
    auto modifier_mask() const -> u8;
    auto button_mask() const -> u8;
    auto abs_button_mask() const -> u8;
    auto send(u8 id, noxx::Span<const u8> report, bool state) -> void;
    auto send_keyboard() -> void;
    auto send_consumer() -> void;
    auto send_mouse(i16 dx, i16 dy, i8 wheel, i8 pan) -> void;
    auto send_absolute() -> void;
    auto send_touch() -> void;
};

namespace platform {
// false: the report was not sent (no host, queue full, timeout)
auto hid_send(u8 report_id, noxx::Span<const u8> report) -> bool;
} // namespace platform
} // namespace freex
