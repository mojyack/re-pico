// the p-256 field in the montgomery domain (a r mod p, r = 2^256), p256-field.cpp: values < p, results < p.
// self-contained (no inline functions shared with other files: it is built with -O2, they with -Oz)
#pragma once
#include "bn.hpp"

namespace crypto::p256::field {
constexpr auto one = Bn256{{1, 0, 0, 0xffffffff, 0xffffffff, 0xffffffff, 0xfffffffe, 0}}; // r mod p

auto mul(const Bn256& a, const Bn256& b) -> Bn256;
auto sqr(const Bn256& a) -> Bn256;
auto add(const Bn256& a, const Bn256& b) -> Bn256;
auto sub(const Bn256& a, const Bn256& b) -> Bn256;
// a < p in and out of the domain
auto to_mont(const Bn256& a) -> Bn256;
auto from_mont(const Bn256& a) -> Bn256;
} // namespace crypto::p256::field
