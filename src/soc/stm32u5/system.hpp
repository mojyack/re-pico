// shared by the firmware (startup.cpp) and the bootloader (boot.cpp)
#pragma once

// the reset handler, startup.cpp or boot.cpp
extern "C" [[noreturn]] auto entry() -> void;

// memory, vector table, leds, clocks, the console on the uart, systick
auto init_system() -> void;
