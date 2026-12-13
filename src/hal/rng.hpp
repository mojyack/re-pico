#pragma once
#include <noxx/int.hpp>
#include <noxx/span.hpp>

namespace rng {
// enable the hardware TRNG (stm32u5, called by the startup code) or seed the generator (ac636n). idempotent.
auto init() -> void;

// fill out with random bytes, after init(). returns false on a persistent RNG fault (seed/clock error that does
// not clear after a reseed).
auto fill(noxx::Span<u8> out) -> bool;
} // namespace rng
