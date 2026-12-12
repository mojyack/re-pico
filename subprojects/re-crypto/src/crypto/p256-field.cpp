// the p-256 field, built for speed (-O2: the scalar multiplications spend their time here). montgomery
// multiplication with the reduction steps of p's special form (no multiplications); the running sum in
// registers (memory accesses are slow on the AC636N)
#include <noxx/array.hpp>

#include "p256-field.hpp"

namespace crypto::p256::field {
namespace {
constexpr auto p  = Bn256{{0xffffffff, 0xffffffff, 0xffffffff, 0, 0, 0, 1, 0xffffffff}};
constexpr auto rr = Bn256{{3, 0, 0xffffffff, 0xfffffffb, 0xfffffffe, 0xffffffff, 0xfffffffd, 4}}; // r^2 mod p

// r = a - p if a + top 2^256 >= p (a + top 2^256 < 2p), in constant time
auto sub_p_if_ge(Bn256& r, const Bn256& a, const u32 top) -> void {
    auto s      = Bn256();
    auto borrow = u64(0);
    for(auto i = 0; i < 8; i += 1) {
        const auto v = u64(a.w[i]) - p.w[i] - borrow;
        s.w[i]       = u32(v);
        borrow       = v >> 63;
    }
    const auto mask = u32(0) - (top | u32(borrow ^ 1));
    for(auto i = 0; i < 8; i += 1) {
        r.w[i] = (a.w[i] & ~mask) | (s.w[i] & mask);
    }
}

// t = (t + m p) / 2^32 with m = t[0] (-p^-1 mod 2^32 = 1): m p = m (2^256 - 2^224 + 2^192 + 2^96 - 1) adds -m at
// word 0 (cancels t[0]), m at 3 and 6 and m (2^32 - 1) at 7. t (10 words) stays in registers
auto reduce_step(noxx::Array<u32, 10>& t) -> void {
    const auto m = u64(t[0]);
    // the sum stays below 2^64: (2^32 - 1)^2 + 2^32 - 1 + 2
    auto c = u64(t[1]);
    t[0]   = u32(c);
    c      = (c >> 32) + t[2];
    t[1]   = u32(c);
    c      = (c >> 32) + t[3] + m;
    t[2]   = u32(c);
    c      = (c >> 32) + t[4];
    t[3]   = u32(c);
    c      = (c >> 32) + t[5];
    t[4]   = u32(c);
    c      = (c >> 32) + t[6] + m;
    t[5]   = u32(c);
    c      = (c >> 32) + t[7] + ((m << 32) - m);
    t[6]   = u32(c);
    c      = (c >> 32) + t[8];
    t[7]   = u32(c);
    c      = (c >> 32) + t[9];
    t[8]   = u32(c);
    t[9]   = u32(c >> 32);
}

auto result(const noxx::Array<u32, 10>& t) -> Bn256 {
    auto r = Bn256();
    for(auto i = 0; i < 8; i += 1) {
        r.w[i] = t[usize(i)];
    }
    sub_p_if_ge(r, r, t[8]);
    return r;
}
} // namespace

// a b / r mod p (cios: a product row, then a reduction step)
auto mul(const Bn256& a, const Bn256& b) -> Bn256 {
    auto t = noxx::Array<u32, 10>();
    for(auto i = 0; i < 8; i += 1) {
        auto carry = u64(0);
        for(auto j = 0; j < 8; j += 1) {
            const auto v = u64(a.w[i]) * b.w[j] + t[usize(j)] + carry;
            t[usize(j)]  = u32(v);
            carry        = v >> 32;
        }
        const auto v = u64(t[8]) + carry;
        t[8]         = u32(v);
        t[9] += u32(v >> 32);
        reduce_step(t);
    }
    return result(t);
}

// a dedicated squaring is 10 % faster for 1 KiB more
auto sqr(const Bn256& a) -> Bn256 {
    return mul(a, a);
}

auto add(const Bn256& a, const Bn256& b) -> Bn256 {
    auto r     = Bn256();
    auto carry = u64(0);
    for(auto i = 0; i < 8; i += 1) {
        const auto v = u64(a.w[i]) + b.w[i] + carry;
        r.w[i]       = u32(v);
        carry        = v >> 32;
    }
    sub_p_if_ge(r, r, u32(carry));
    return r;
}

auto sub(const Bn256& a, const Bn256& b) -> Bn256 {
    auto r      = Bn256();
    auto borrow = u64(0);
    for(auto i = 0; i < 8; i += 1) {
        const auto v = u64(a.w[i]) - b.w[i] - borrow;
        r.w[i]       = u32(v);
        borrow       = v >> 63;
    }
    // + p if it went below 0
    const auto mask  = u32(0) - u32(borrow);
    auto       carry = u64(0);
    for(auto i = 0; i < 8; i += 1) {
        const auto v = u64(r.w[i]) + (p.w[i] & mask) + carry;
        r.w[i]       = u32(v);
        carry        = v >> 32;
    }
    return r;
}

auto to_mont(const Bn256& a) -> Bn256 {
    return mul(a, rr);
}

auto from_mont(const Bn256& a) -> Bn256 {
    return mul(a, Bn256{{1}});
}
} // namespace crypto::p256::field
