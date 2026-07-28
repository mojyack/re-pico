#pragma once

namespace usb {
auto init() -> void;
auto deinit() -> void;

auto usb_control_irq_handler() -> void; // rx/tx interrupt
} // namespace usb
