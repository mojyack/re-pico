#pragma once
#include <noxx/array.hpp>

#include <noxx/bytes-alias.hpp>

namespace crypto {
struct Sha256 {
    bytes_alias(Block, 64);
    bytes_alias(Digest, 32);

    // fractional parts of the square roots of the first 8 primes
    u32   state[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    Block buf;
    usize buf_used = 0;
    u64   total    = 0;

    auto update(noxx::Span<const u8> data) -> void;
    auto finish(DigestMutRef digest) -> void;
};

auto sha256(noxx::Span<const u8> data, Sha256::DigestMutRef digest) -> void;
} // namespace crypto

#include <noxx/bytes-alias.hpp>
