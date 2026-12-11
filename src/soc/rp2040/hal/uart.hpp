#pragma once
#include <noxx/int.hpp>

namespace uart {
auto init(uint baud_rate) -> void;
auto deinit() -> void;
} // namespace uart

extern "C" auto uart_0_irq_handler() -> void; // rx/tx interrupt
