#pragma once
#include <noxx/int.hpp>
#include <noxx/span.hpp>

namespace rng {
// enable the hardware TRNG (kernel clock + peripheral) or seed the generator. idempotent.
auto init() -> void;

// fill out with random bytes (seeding the generator first if init() was not called). returns false on a
// persistent RNG fault (seed/clock error that does not clear after a reseed).
auto fill(noxx::Span<u8> out) -> bool;
} // namespace rng
