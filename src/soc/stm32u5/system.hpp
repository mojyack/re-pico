// common routines between firmware and bootloader
#pragma once
#include <console.hpp>

auto init_system() -> void;
auto wait_for_bit(cv32& reg, const u32 mask) -> void;

inline auto con = console::Console();
