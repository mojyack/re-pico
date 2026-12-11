#pragma once
#include <noxx/int.hpp>

namespace startup {
// true in the flashed firmware (startup-flash.cpp), false in the ram run (startup.cpp)
extern bool from_flash;

// what the flashed firmware's early start-up saw (all 0 in the ram run)
struct BootInfo {
    u32  unhealthy; // the crash counter at this boot, this boot included
    u32  boots;
    bool keep_valid; // the kept record was there
    bool usb;        // usb power
    bool key;        // the boot key held
    bool requested;  // the previous boot asked for the download mode
};
auto boot_info() -> BootInfo;

// called by the idle loop (coop::idle): clears the watchdog and marks the boot healthy after a while
// (the flashed firmware, nothing in the ram run)
auto service(u64 now) -> void;

// the ram run: leave the rom for good (its usb is taken over), continue in fn on an own stack.
// service() clears the watchdog from then on. the way back: boot::enter_download_mode() (ram kept)
// or a reset (the flashed firmware).
[[noreturn]] auto take_over(void (*fn)()) -> void;
} // namespace startup
