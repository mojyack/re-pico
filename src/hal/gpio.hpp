#pragma once
#include <noxx/int.hpp>

namespace gpio {
struct Line;

enum class Mode : u8 {
    Input = 0,
    Output,
    Alternate,
    Analog,
};

enum class Pull : u8 {
    None = 0,
    Up,
    Down,
};

// make the line usable as a gpio (port clock, pin function)
auto enable(const Line& line) -> void;
auto set(const Line& line, bool value) -> void;
auto get(const Line& line) -> bool;
auto configure(const Line& line, Mode mode) -> void; // rp2040: input or output only
auto configure(const Line& line, Pull pull) -> void; // not on rp2040 (no caller there)
} // namespace gpio
