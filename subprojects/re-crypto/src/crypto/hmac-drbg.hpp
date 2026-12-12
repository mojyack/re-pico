// HMAC_DRBG with SHA-256 (NIST SP 800-90A 10.1.2), without reseeding and additional input
#pragma once
#include "hmac-sha256.hpp"

namespace crypto {
struct HmacDrbg {
    Sha256::Digest key;
    Sha256::Digest value;

    // seed: the entropy input, the nonce and the personalization string concatenated
    auto instantiate(noxx::Span<const u8> seed) -> void;
    auto generate(noxx::Span<u8> out) -> void;

  private:
    auto update(noxx::Span<const u8> data) -> void;
};
} // namespace crypto
