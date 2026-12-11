#include <coop/platform.hpp>
#include <noxx/platform.hpp>

#include "hal/time.hpp"

#include "hw/rom.hpp"
#include "result.hpp"

// noxx support
namespace noxx {
auto console_out(const char* ptr) -> bool {
    for(; *ptr != '\0'; ptr += 1) {
        const auto n = ram_result.log_length;
        if(n < result::log_size) {
            ram_result.log[n] = *ptr;
        }
        ram_result.log_length = n + 1;
    }
    return true;
}

auto memcpy(void* dest, const void* src, usize size) -> void {
    ::memcpy(dest, src, size);
}

auto memset(void* dest, const u8 c, usize size) -> void {
    ::memset(dest, c, size);
}

auto memcmp(const void* a, const void* b, usize size) -> int {
    return ::memcmp(a, b, size);
}

auto strlen(const char* const str) -> usize {
    return ::strlen(str);
}
} // namespace noxx

// coop support
namespace coop {
auto now_us() -> u64 {
    return time::now();
}

// no sleep yet: the runner polls the timers and the waited events in a busy loop
auto idle(const u64 /*deadline*/) -> void {
}
} // namespace coop
