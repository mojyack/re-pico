#pragma once
#include <coop/ext-event-pre.hpp>
#include <coop/generator.hpp>
#include <noxx/span.hpp>

namespace serial {
using ReadFn  = usize (*)(noxx::Span<u8> buf);
using WriteFn = usize (*)(noxx::Span<const u8> buf);

auto read_blocking(ReadFn read, noxx::Span<u8> buf) -> void;
auto write_blocking(WriteFn write, noxx::Span<const u8> buf) -> void;
auto read_all(ReadFn read, coop::ExtEvent& read_event, noxx::Span<u8> buf) -> coop::Async<void>;
auto write_all(WriteFn write, coop::ExtEvent& write_event, noxx::Span<const u8> buf) -> coop::Async<void>;
} // namespace serial
