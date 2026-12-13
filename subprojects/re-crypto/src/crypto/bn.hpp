#pragma once
#include <noxx/span.hpp>

namespace crypto {
// 256-bit unsigned integer, little-endian 32-bit limbs (w[0] = least significant)
struct Bn256 {
    u32 w[8] = {};

    static constexpr auto from_u32(const u32 v) -> Bn256 {
        auto r = Bn256();
        r.w[0] = v;
        return r;
    }

    // 32-byte big-endian octet string (wire format)
    static constexpr auto from_be_bytes(const u8* const bytes) -> Bn256 {
        auto r = Bn256();
        for(auto i = usize(0); i < 8; i += 1) {
            const auto b = bytes + (7 - i) * 4;
            r.w[i]       = u32(b[0]) << 24 | u32(b[1]) << 16 | u32(b[2]) << 8 | u32(b[3]);
        }
        return r;
    }

    constexpr auto to_be_bytes(u8* const bytes) const -> void {
        for(auto i = usize(0); i < 8; i += 1) {
            auto b = bytes + (7 - i) * 4;
            b[0]   = u8(w[i] >> 24);
            b[1]   = u8(w[i] >> 16);
            b[2]   = u8(w[i] >> 8);
            b[3]   = u8(w[i]);
        }
    }

    constexpr auto is_zero() const -> bool {
        auto acc = u32(0);
        for(auto i = usize(0); i < 8; i += 1) {
            acc |= w[i];
        }
        return acc == 0;
    }

    constexpr auto bit(const usize i) const -> u32 {
        return (w[i / 32] >> (i % 32)) & 1;
    }

    constexpr auto operator==(const Bn256&) const -> bool = default;
};

// r = a + b, returns carry
constexpr auto bn_add(Bn256& r, const Bn256& a, const Bn256& b) -> u32 {
    auto carry = u64(0);
    for(auto i = usize(0); i < 8; i += 1) {
        const auto v = u64(a.w[i]) + b.w[i] + carry;
        r.w[i]       = u32(v);
        carry        = v >> 32;
    }
    return u32(carry);
}

// r = a - b, returns borrow
constexpr auto bn_sub(Bn256& r, const Bn256& a, const Bn256& b) -> u32 {
    auto borrow = u64(0);
    for(auto i = usize(0); i < 8; i += 1) {
        const auto v = u64(a.w[i]) - b.w[i] - borrow;
        r.w[i]       = u32(v);
        borrow       = (v >> 32) & 1;
    }
    return u32(borrow);
}

// -1 if a < b, 0 if a == b, 1 if a > b (not constant-time)
constexpr auto bn_cmp(const Bn256& a, const Bn256& b) -> int {
    for(auto i = usize(8); i > 0; i -= 1) {
        if(a.w[i - 1] != b.w[i - 1]) {
            return a.w[i - 1] < b.w[i - 1] ? -1 : 1;
        }
    }
    return 0;
}

// r = v if mask == 0xffffffff, unchanged if mask == 0
constexpr auto bn_cond_assign(Bn256& r, const Bn256& v, const u32 mask) -> void {
    for(auto i = usize(0); i < 8; i += 1) {
        r.w[i] = (r.w[i] & ~mask) | (v.w[i] & mask);
    }
}

// (a + b) mod m; requires a, b < m
constexpr auto bn_mod_add(const Bn256& a, const Bn256& b, const Bn256& m) -> Bn256 {
    auto       r      = Bn256();
    const auto carry  = bn_add(r, a, b);
    auto       s      = Bn256();
    const auto borrow = bn_sub(s, r, m);
    // subtract m if the sum overflowed 2^256 or reached m
    bn_cond_assign(r, s, u32(0) - (carry | (borrow ^ 1)));
    return r;
}

constexpr auto bn_rshift1(const Bn256& a) -> Bn256 {
    auto r = Bn256();
    for(auto i = usize(0); i < 8; i += 1) {
        r.w[i] = a.w[i] >> 1;
        if(i < 7) {
            r.w[i] |= a.w[i + 1] << 31;
        }
    }
    return r;
}

// reduce a big-endian octet string of any length modulo m (binary long division)
constexpr auto bn_mod_bytes(const noxx::Span<const u8> be, const Bn256& m) -> Bn256 {
    auto r = Bn256();
    for(auto i = usize(0); i < be.size() * 8; i += 1) {
        // r = (r << 1) | the next bit
        const auto carry = r.w[7] >> 31;
        for(auto j = usize(7); j > 0; j -= 1) {
            r.w[j] = (r.w[j] << 1) | (r.w[j - 1] >> 31);
        }
        r.w[0]            = (r.w[0] << 1) | (u32(be[i / 8] >> (7 - i % 8)) & 1);
        auto       s      = Bn256();
        const auto borrow = bn_sub(s, r, m);
        bn_cond_assign(r, s, u32(0) - (carry | (borrow ^ 1)));
    }
    return r;
}
} // namespace crypto
