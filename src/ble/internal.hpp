// shared by host.cpp and smp.cpp
#pragma once
#include <print.hpp>

#include "host.hpp"

namespace ble::host::detail {
extern Config config;

auto now_ms() -> u32;
auto smp_send(noxx::Span<const u8> data) -> bool;

template <noxx::comptime::String str, class... Args>
auto log(const Args&... args) -> void {
    if constexpr(CONFIG_BLE_LOG) {
        print<str>(args...);
    }
}
} // namespace ble::host::detail
