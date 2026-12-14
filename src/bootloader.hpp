// the bootloader of rp2040 and stm32u5 (src/soc/<soc>/boot.cpp): receives the ram firmware on the console
// (the uart, the usb cdc while configured; tools/uart/send-firmware.py) and jumps to it
#pragma once
#include <noxx/span.hpp>

namespace bootloader {
// receives images into comp until one inflates into load
auto receive(noxx::Span<u8> load, noxx::Span<u8> comp) -> void;
// jumps to the vector table at the start of load
[[noreturn]] auto launch(noxx::Span<u8> load) -> void;
} // namespace bootloader
