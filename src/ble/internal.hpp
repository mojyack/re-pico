// shared by host.cpp and smp.cpp
#pragma once
#include <noxx/format.hpp>
#include <noxx/platform.hpp>

#include "host.hpp"

namespace ble::host::detail {
extern Config config;

auto now_ms() -> u32;
auto l2cap_send(u16 cid, const u8* data, usize len) -> bool;

template <noxx::comptime::String str, class... Args>
auto log(const Args&... args) -> void {
    if constexpr(CONFIG_BLE_LOG) {
        auto s = noxx::format<str>(args...);
        if(s && s->append('\0')) {
            noxx::console_out(s->data());
        }
    }
}
} // namespace ble::host::detail
