#pragma once
#include <cond-event.hpp>
#include <noxx/span.hpp>

namespace uart {
// non-blocking read/write; returns 0 when not ready
auto read(noxx::Span<u8> buf) -> usize;
auto write(noxx::Span<const u8> buf) -> usize;

// async facilities
auto read_available() -> bool;
auto write_available() -> bool;

inline auto read_event  = CondEvent<read_available>();
inline auto write_event = CondEvent<write_available>();
} // namespace uart
