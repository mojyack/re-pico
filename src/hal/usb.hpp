#pragma once
#include <coop/ext-event-pre.hpp>
#include <noxx/span.hpp>

namespace usb {
// non-blocking read/write; returns 0 when not ready
auto read(noxx::Span<u8> buf) -> usize;
auto write(noxx::Span<const u8> buf) -> usize;

auto current_config() -> u8; // 0: unconfigured
auto disconnect() -> void;

// control events
enum class Event : u8 {
    None,
    Configured,
    Deconfigured,
};

auto pop_event() -> Event;

// async facilities
auto read_available() -> bool;
auto write_available() -> bool;
auto event_available() -> bool;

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

struct ControlEvent : coop::ExtEvent {
    auto available() const -> bool override {
        return event_available();
    }
};

inline auto read_event    = ReadEvent();
inline auto write_event   = WriteEvent();
inline auto control_event = ControlEvent();
} // namespace usb
