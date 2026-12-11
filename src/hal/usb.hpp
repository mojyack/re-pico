// usb device (src/usb/device.cpp over the soc driver): cdc-acm (CONFIG_USB_CDC) and hid (CONFIG_USB_HID)
#pragma once
#include <coop/ext-event-pre.hpp>
#include <noxx/span.hpp>

namespace usb {
auto init() -> void;
auto deinit() -> void;
auto disconnect() -> void;

auto current_config() -> u8; // 0: unconfigured

#if CONFIG_USB_SERIAL
constexpr auto serial_number_max = usize(32);
// provided by the app: the serial number (ascii, up to serial_number_max characters), read by init()
auto serial_number() -> const char*;
#endif

// control events
enum class Event : u8 {
    None,
    Configured,
    Deconfigured,
};

auto pop_event() -> Event;
auto event_available() -> bool;

struct ControlEvent : coop::ExtEvent {
    auto available() const -> bool override {
        return event_available();
    }
};

inline auto control_event = ControlEvent();

#if CONFIG_USB_CDC
// cdc-acm, non-blocking read/write; returns 0 when not ready
auto read(noxx::Span<u8> buf) -> usize;
auto write(noxx::Span<const u8> buf) -> usize;

// async facilities
auto read_available() -> bool;
auto write_available() -> bool;

struct ReadEvent : coop::ExtEvent {
    auto available() const -> bool override {
        return read_available();
    }
};

struct WriteEvent : coop::ExtEvent {
    auto available() const -> bool override {
        return write_available();
    }
};

inline auto read_event  = ReadEvent();
inline auto write_event = WriteEvent();
#endif
} // namespace usb

#if CONFIG_USB_HID
namespace usb::hid {
// one input report (with its report id if the descriptor uses ids, up to 64 bytes) on the interrupt
// endpoint. false while the previous one is pending or the device is not configured.
auto send(noxx::Span<const u8> report) -> bool;
auto send_available() -> bool;

struct SendEvent : coop::ExtEvent {
    auto available() const -> bool override {
        return send_available();
    }
};

inline auto send_event = SendEvent();

// provided by the app.
auto report_descriptor() -> noxx::Span<const u8>;
// get_report request (ReportType of usb/hid.hpp), in the usb interrupt. returns the length, 0 to stall
auto get_report(u8 type, u8 id, noxx::Span<u8> buf) -> usize;
// set_report request (e.g. the keyboard leds), in the usb interrupt
auto set_report(u8 type, u8 id, noxx::Span<const u8> data) -> void;
} // namespace usb::hid
#endif
