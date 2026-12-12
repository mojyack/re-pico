// src/ble/sec.cpp: core 3.H appendix d (f4, f5, f6), the core 6.C sample data (e, ccm) and longer ccm
// pdus checked with pycryptodome
#include <stdio.h>

#include "../src/ble/sec.hpp"
#include "util.hpp"

namespace {
using ble::sec::Block;

template <usize n>
auto bytes(const char* const hex) -> noxx::Array<u8, n> {
    auto a = noxx::Array<u8, n>();
    test::from_hex(hex, a);
    return a;
}

auto block(const char* const hex) -> Block {
    auto b = Block();
    test::from_hex(hex, {b.data, sizeof(b.data)});
    return b;
}

auto check(const char* const name, const bool ok) -> bool {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    return ok;
}

auto check(const char* const name, const Block& got, const char* const want) -> bool {
    return check(name, test::matches({got.data, sizeof(got.data)}, want));
}

auto f4f5f6() -> bool {
    const auto u  = bytes<32>("20b003d2f297be2c5e2c83a7e9f9a5b9eff49111acf4fddbcc0301480e359de6");
    const auto v  = bytes<32>("55188b3d32f6bb9a900afcfbeed4e72a59cb9ac2f19d7cfb6b4fdd49f47fc5fd");
    const auto w  = bytes<32>("ec0234a357c8ad05341010a60a397d9b99796b13b4f866f1868d34f373bfa698");
    const auto a1 = bytes<7>("0056123737bfce");
    const auto a2 = bytes<7>("00a713702dcfc1");
    const auto io = bytes<3>("010102");
    const auto n1 = block("d5cb8454d177733effffb2ec712baeab");
    const auto n2 = block("a6e8e7cc25a75f6e216583f7ff3dc4cf");
    auto       ok = check("f4", ble::sec::f4(u.data, v.data, n1, 0), "f2c916f107a9bd1cf1eda1bea974872d");
    auto       mk = Block(), ltk = Block();
    ble::sec::f5(w.data, n1, n2, a1.data, a2.data, mk, ltk);
    ok &= check("f5 mackey", mk, "2965f176a1084a02fd3f6a20ce636e20");
    ok &= check("f5 ltk", ltk, "6986791169d7cd23980522b594750a38");
    const auto r = block("12a3343bb453bb5408da42d20c2d0fc8");
    ok &= check("f6", ble::sec::f6(mk, n1, n2, r, io.data, a1.data, a2.data), "e3c473989cd0e8c5d26c0b09da958f61");
    return ok;
}

struct Pdu {
    const char* name;
    u64         counter;
    bool        from_central;
    u8          llid;
    u8          len;
    const char* encrypted; // payload bytes 0, 1, ... (or 0x06 for one byte), then the mic
};

constexpr auto pdus = noxx::to_array<Pdu>({
    {"ccm 6.C central", 0, true, 3, 1, "9fcda7f448"},
    {"ccm 6.C peripheral", 0, false, 3, 1, "a34c13a415"},
    {"ccm 27 bytes", 0x123456789a, true, 2, 27, "ac04b98c9c49f808a24fa7c35286640a25e5e139440a895e096942bc9368a8"},
    {"ccm 17 bytes", 5, false, 1, 17, "7cf71c6e5eba6923d131f7a00a8009d8462bf0dbdc"},
});

using Buf = noxx::Array<u8, 31>;

// a changed copy of an encrypted pdu does not decrypt
auto rejected(const crypto::Aes128& aes, const u8 (&nonce)[13], const u8 llid, const Buf& data, const usize len,
              const int flip) -> bool {
    auto copy = data;
    if(flip >= 0) {
        copy[usize(flip)] ^= 0x01;
    }
    return !ble::sec::ccm_decrypt(aes, nonce, llid, copy.data, len);
}

auto ccm() -> bool {
    const auto sk  = ble::sec::e(block("4C68384139F574D836BCF34E9DFB01BF"), block("0213243546576879ACBDCEDFE0F10213"));
    auto       ok  = check("e (sk)", sk, "99ad1b5226a37e3e058e3b8e27c2c666");
    const auto aes = crypto::Aes128(sk);
    const auto iv  = bytes<8>("24ABDCBABEBAAFDE");
    for(const auto& p : pdus.data) {
        auto plain = Buf();
        for(auto i = 0; i < p.len; i += 1) {
            plain[usize(i)] = p.len == 1 ? 0x06 : u8(i);
        }
        auto data  = plain;
        auto nonce = noxx::Array<u8, 13>();
        ble::sec::nonce(p.counter, p.from_central, iv.data, nonce.data);
        ble::sec::ccm_encrypt(aes, nonce.data, p.llid, data.data, p.len);
        const auto len = usize(p.len + 4);
        ok &= check(p.name, test::matches({data.data, len}, p.encrypted));
        const auto encrypted = data;
        const auto good      = ble::sec::ccm_decrypt(aes, nonce.data, p.llid, data.data, len);
        ok &= check("  decrypt", good && __builtin_memcmp(data.data, plain.data, p.len) == 0);
        // a flipped bit in the payload or in the mic, another llid, another counter
        auto bad = rejected(aes, nonce.data, p.llid, encrypted, len, 0);
        bad &= rejected(aes, nonce.data, p.llid, encrypted, len, int(len - 1));
        bad &= rejected(aes, nonce.data, p.llid ^ 1, encrypted, len, -1);
        auto other = noxx::Array<u8, 13>();
        ble::sec::nonce(p.counter + 1, p.from_central, iv.data, other.data);
        bad &= rejected(aes, other.data, p.llid, encrypted, len, -1);
        ok &= check("  bad mic", bad);
    }
    return ok;
}
} // namespace

auto main() -> int {
    auto ok = f4f5f6();
    ok &= ccm();
    return ok ? 0 : 1;
}
