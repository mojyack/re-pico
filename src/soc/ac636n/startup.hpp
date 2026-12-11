#pragma once
#include <noxx/int.hpp>

namespace startup {
// true in the flashed firmware (startup-flash.cpp), false in the ram run (startup.cpp)
extern bool from_flash;

// called by the idle loop (coop::idle): clears the watchdog and marks the boot healthy after a while
// (the flashed firmware, nothing in the ram run)
auto service(u64 now) -> void;
} // namespace startup
