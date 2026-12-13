// shared by the firmware (startup.cpp) and the bootloader (boot.cpp)
#pragma once
#include <noxx/int.hpp>

// clk_peri runs from clk_sys, 100MHz after init_system()
constexpr auto clk_peri_hz = u32(100'000'000);

// the reset handler, startup.cpp or boot.cpp
extern "C" [[noreturn]] auto entry() -> void;

// memory, vector table, leds, clocks, the console on the uart, usb
auto init_system() -> void;
auto unreset(u32 reset_num) -> void;
