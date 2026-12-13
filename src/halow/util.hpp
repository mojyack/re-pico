#pragma once
#include <noxx/format.hpp>
#include <noxx/int.hpp>

namespace halow {
template <noxx::comptime::String str, class... Args>
auto log(const Args&... args) -> void {
    auto raw = noxx::format<str>(noxx::move(args)...);
    if(raw) {
        noxx::console_out((*raw).data());
    }
}
} // namespace halow
