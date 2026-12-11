#include "sec.hpp"
#include <noxx/array.hpp>

#include "../crypto/aes-cmac.hpp"

namespace ble::sec {
namespace {
auto copy(u8* const dst, const u8* const src, const usize n) -> u8* {
    __builtin_memcpy(dst, src, n);
    return dst + n;
}

auto cmac(const Block& key, const u8* const data, const usize len) -> Block {
    const auto aes = crypto::Aes128(key);
    auto       mac = Block();
    crypto::aes_cmac(aes, {data, len}, mac);
    return mac;
}

// ccm with a 4-byte mic and one byte of additional data (core 6.E 1, rfc 3610 with l = 2)
auto ccm_mic(const crypto::Aes128& aes, const u8 (&nonce)[13], const u8 aad, const u8* const pt, const usize len)
    -> Block {
    auto x = Block();
    // b0: flags (adata, m = 4, l = 2), nonce, length
    x[0] = 0x49;
    __builtin_memcpy(x.data + 1, nonce, 13);
    x[14] = u8(len >> 8);
    x[15] = u8(len);
    aes.encrypt_block(x, x);
    // b1: the additional data's length (1) and the byte, zero padded
    x[0] ^= 0;
    x[1] ^= 1;
    x[2] ^= aad;
    aes.encrypt_block(x, x);
    for(auto off = usize(0); off < len; off += 16) {
        for(auto i = usize(0); i < 16 && off + i < len; i += 1) {
            x[i] ^= pt[off + i];
        }
        aes.encrypt_block(x, x);
    }
    return x;
}

// a_i: flags (l = 2), nonce, counter i
auto ccm_ctr(const crypto::Aes128& aes, const u8 (&nonce)[13], const u16 i) -> Block {
    auto a = Block();
    a[0]   = 0x01;
    __builtin_memcpy(a.data + 1, nonce, 13);
    a[14] = u8(i >> 8);
    a[15] = u8(i);
    aes.encrypt_block(a, a);
    return a;
}

auto ccm_crypt(const crypto::Aes128& aes, const u8 (&nonce)[13], u8* const data, const usize len) -> void {
    for(auto off = usize(0); off < len; off += 16) {
        const auto s = ccm_ctr(aes, nonce, u16(off / 16 + 1));
        for(auto i = usize(0); i < 16 && off + i < len; i += 1) {
            data[off + i] ^= s[i];
        }
    }
}
} // namespace

auto e(const Block& key, const Block& in) -> Block {
    const auto aes = crypto::Aes128(key);
    auto       out = Block();
    aes.encrypt_block(in, out);
    return out;
}

auto nonce(const u64 counter, const bool from_central, const u8 (&iv)[8], u8 (&out)[13]) -> void {
    for(auto i = 0; i < 5; i += 1) {
        out[i] = u8(counter >> (i * 8));
    }
    out[4] = u8((out[4] & 0x7f) | (from_central ? 0x80 : 0));
    __builtin_memcpy(out + 5, iv, 8);
}

auto ccm_encrypt(const crypto::Aes128& aes, const u8 (&nonce)[13], const u8 aad, u8* const data, const usize len)
    -> void {
    const auto mic = ccm_mic(aes, nonce, aad, data, len);
    const auto s0  = ccm_ctr(aes, nonce, 0);
    ccm_crypt(aes, nonce, data, len);
    for(auto i = 0; i < 4; i += 1) {
        data[len + i] = u8(mic[i] ^ s0[i]);
    }
}

auto ccm_decrypt(const crypto::Aes128& aes, const u8 (&nonce)[13], const u8 aad, u8* const data, const usize len)
    -> bool {
    if(len < 4) {
        return false;
    }
    const auto n = len - 4;
    ccm_crypt(aes, nonce, data, n);
    const auto mic  = ccm_mic(aes, nonce, aad, data, n);
    const auto s0   = ccm_ctr(aes, nonce, 0);
    auto       diff = u8(0);
    for(auto i = usize(0); i < 4; i += 1) {
        diff |= u8(data[n + i] ^ mic[i] ^ s0[i]);
    }
    return diff == 0;
}

auto f4(const u8 (&u)[32], const u8 (&v)[32], const Block& x, const u8 z) -> Block {
    auto m = noxx::Array<u8, 65>::uninit();
    auto p = copy(m.data, u, 32);
    p      = copy(p, v, 32);
    *p     = z;
    return cmac(x, m.data, m.size());
}

auto f5(const u8 (&w)[32], const Block& n1, const Block& n2, const u8 (&a1)[7], const u8 (&a2)[7], Block& mac_key,
        Block& ltk) -> void {
    constexpr auto salt = Block{{0x6c, 0x88, 0x83, 0x91, 0xaa, 0xf5, 0xa5, 0x38, 0x60, 0x37, 0x0b, 0xdb, 0x5a, 0x60,
                                 0x83, 0xbe}};
    const auto     t    = cmac(salt, w, 32);
    // counter, keyid "btle", n1, n2, a1, a2, length 256
    auto m  = noxx::Array<u8, 53>::uninit();
    auto p  = m.data + 1;
    p       = copy(p, reinterpret_cast<const u8*>("btle"), 4);
    p       = copy(p, n1.data, 16);
    p       = copy(p, n2.data, 16);
    p       = copy(p, a1, 7);
    p       = copy(p, a2, 7);
    p[0]    = 0x01;
    p[1]    = 0x00;
    m[0]    = 0;
    mac_key = cmac(t, m.data, m.size());
    m[0]    = 1;
    ltk     = cmac(t, m.data, m.size());
}

auto f6(const Block& w, const Block& n1, const Block& n2, const Block& r, const u8 (&io_cap)[3], const u8 (&a1)[7],
        const u8 (&a2)[7]) -> Block {
    auto m = noxx::Array<u8, 65>::uninit();
    auto p = copy(m.data, n1.data, 16);
    p      = copy(p, n2.data, 16);
    p      = copy(p, r.data, 16);
    p      = copy(p, io_cap, 3);
    p      = copy(p, a1, 7);
    copy(p, a2, 7);
    return cmac(w, m.data, m.size());
}
} // namespace ble::sec
