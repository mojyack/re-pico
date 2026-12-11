// coop platform functions for the host tests (coop's freestanding mode)
#include <chrono>
#include <thread>

#include <coop/platform.hpp>

namespace coop {
namespace {
const auto base = std::chrono::steady_clock::now();
} // namespace

auto now_us() -> u64 {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - base).count();
}

// no interrupts on the host: sleep until the deadline, at most 1 ms so that waited events are polled
auto idle(const u64 deadline) -> void {
    const auto now = now_us();
    if(now < deadline) {
        std::this_thread::sleep_for(std::chrono::microseconds(deadline - now < 1000 ? deadline - now : 1000));
    }
}
} // namespace coop
