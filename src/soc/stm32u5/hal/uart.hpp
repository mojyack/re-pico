#pragma once

namespace uart {
// lpuart1 on CONFIG_UART_TX/RX at CONFIG_UART_BAUD
auto init() -> void;
// waits for the transmitter to drain
auto deinit() -> void;
} // namespace uart
