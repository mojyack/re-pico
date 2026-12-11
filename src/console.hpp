#pragma once
#include <coop/ext-event-pre.hpp>
#include <coop/generator.hpp>
#include <noxx/comptime-string.hpp>
#include <noxx/format.hpp>
#include <noxx/string-view.hpp>
#include <noxx/string.hpp>

#include "serial.hpp"

#include <noxx/assert.hpp>

namespace console {
struct Console {
    serial::ReadFn  read;
    serial::WriteFn write;
    coop::ExtEvent* read_event;
    coop::ExtEvent* write_event;

    auto print_blocking(noxx::StringView str) -> void;
    auto print(noxx::StringView str) -> coop::Async<void>;
    auto read_line() -> coop::Async<noxx::Optional<noxx::String>>;

    template <noxx::comptime::String str, class... Args>
    auto printf_blocking(const Args&... args) -> bool {
        constexpr auto error_value = false;
        unwrap(raw, noxx::format<str>(noxx::move(args)...));
        print_blocking(raw.data());
        return true;
    }

    template <noxx::comptime::String str, class... Args>
    auto printf(const Args&... args) -> coop::Async<bool> {
        constexpr auto error_value = false;
        co_unwrap(raw, noxx::format<str>(noxx::move(args)...));
        co_await print(raw.data());
        co_return true;
    }
};
} // namespace console

// the system console, attached to a device by the startup code or the app
inline auto con = console::Console();

#include <noxx/assert.hpp>
