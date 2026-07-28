#include <coop/ext-event.hpp>
#include <coop/promise.hpp>

#include "serial.hpp"

namespace serial {
auto read_blocking(const ReadFn read, noxx::Span<u8> buf) -> void {
    while(buf.size() > 0) {
        buf = buf.subspan(read(buf));
    }
}

auto write_blocking(const WriteFn write, noxx::Span<const u8> buf) -> void {
    while(buf.size() > 0) {
        buf = buf.subspan(write(buf));
    }
}

auto read_all(const ReadFn read, coop::ExtEvent& read_event, noxx::Span<u8> buf) -> coop::Async<void> {
    while(buf.size() > 0) {
        co_await coop::wait_for_event(read_event);
        buf = buf.subspan(read(buf));
    }
}

auto write_all(const WriteFn write, coop::ExtEvent& write_event, noxx::Span<const u8> buf) -> coop::Async<void> {
    while(buf.size() > 0) {
        co_await coop::wait_for_event(write_event);
        buf = buf.subspan(write(buf));
    }
}
} // namespace serial
