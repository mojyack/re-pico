#pragma once
#include <noxx/int.hpp>

// board status leds, CONFIG_LED_FAULT, CONFIG_LED_ACTIVITY and CONFIG_LED_READY.
// the board may lack some of them or share one line between them, missing ones are ignored.
namespace led {
enum class Id : u8 {
    Fault,
    Activity,
    Ready,
};

// configure the leds as outputs
auto init() -> void;
auto set(Id id, bool on) -> void;
} // namespace led
