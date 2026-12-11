#pragma once

namespace usb {
auto init() -> void;
auto deinit() -> void;
} // namespace usb

extern "C" auto usb_control_irq_handler() -> void; // rx/tx interrupt
