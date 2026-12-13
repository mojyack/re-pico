#pragma once
#include <noxx/int.hpp>

namespace time {
auto now() -> u64;

inline auto delay(const u64 us) -> void {
    const auto until = now() + us;
    while(now() < until) {
    }
}
} // namespace time
