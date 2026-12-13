// formatted output to noxx::console_out (the console on rp2040 / stm32u5, the result block's log on ac636n)
#pragma once
#include <noxx/format.hpp>
#include <noxx/platform.hpp>

template <noxx::comptime::String str, class... Args>
auto print(const Args&... args) -> void {
    if(const auto s = noxx::format<str>(args...)) {
        noxx::console_out(s->data()); // noxx::String keeps a terminating 0
    }
}
