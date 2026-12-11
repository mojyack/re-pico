// the le security functions: the link layer's encryption (core 6.E: e, aes-ccm of data pdus) and the
// secure connections functions of smp (core 3.H 2.2.5-2.2.8). keys and values are msb first (the spec's
// notation, reversed from the pdus' byte order).
#pragma once
#include "../crypto/aes.hpp"

namespace ble::sec {
using Block = crypto::Aes128::Block;

// the security function e: aes-128
auto e(const Block& key, const Block& in) -> Block;

// the ccm nonce of a data pdu: the 39-bit packet counter, the direction bit (1: central to peripheral),
// iv (ivm then ivs, lsb first as in LL_ENC_REQ / RSP)
auto nonce(u64 counter, bool from_central, const u8 (&iv)[8], u8 (&out)[13]) -> void;
// the payload in place, the mic appended (len + 4 bytes); aad: the header's llid
auto ccm_encrypt(const crypto::Aes128& aes, const u8 (&nonce)[13], u8 aad, u8* data, usize len) -> void;
// data: the payload and the mic (len includes it), decrypted in place. false: the mic does not match
auto ccm_decrypt(const crypto::Aes128& aes, const u8 (&nonce)[13], u8 aad, u8* data, usize len) -> bool;

// f4(u, v, x, z): u, v 256 bits
auto f4(const u8 (&u)[32], const u8 (&v)[32], const Block& x, u8 z) -> Block;
// f5(w, n1, n2, a1, a2): w 256 bits (the dhkey), a1 / a2 the address type then the address
auto f5(const u8 (&w)[32], const Block& n1, const Block& n2, const u8 (&a1)[7], const u8 (&a2)[7], Block& mac_key,
        Block& ltk) -> void;
// f6(w, n1, n2, r, io_cap, a1, a2)
auto f6(const Block& w, const Block& n1, const Block& n2, const Block& r, const u8 (&io_cap)[3], const u8 (&a1)[7],
        const u8 (&a2)[7]) -> Block;
} // namespace ble::sec
