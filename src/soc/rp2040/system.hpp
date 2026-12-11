#pragma once
#include <console.hpp>

auto wait_for_bit(cv32& reg, u32 mask) -> void;
auto unreset(u32 reset_num) -> void;
auto init_system() -> void;

inline auto con = console::Console();

auto switch_console(bool acm) -> void;

// gpio
auto gpio_en(u32 pin) -> void;
auto gpio_set(u32 pin, bool on) -> void;

constexpr auto led_pin = u32(25); // on-board led (gpio25)
