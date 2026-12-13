#pragma once
#include <hal/usb.hpp>

namespace usb {
// the pull-up off, then 100 ms for the host to notice the detach (before a reset or a jump)
auto disconnect() -> void;
} // namespace usb
