// the arm runtime (rp2040, stm32u5): the functions the compiler calls (ac636n links compiler-rt) and the
// platform functions of noxx and coop
#include <coop/platform.hpp>
#include <hal/time.hpp>
#include <noxx/bits.hpp>
#include <noxx/platform.hpp>

#include "console.hpp"

namespace {
constexpr auto clz(const uint num) -> int {
    return int(noxx::msb(num));
}

constexpr auto clz(const u64 num) -> int {
    return num >> 32 ? clz(uint(num >> 32)) : clz(uint(num)) + 32;
}

// restoring long division, leaves the remainder in numerator
template <class T>
constexpr auto udivmod(T& numerator, const T denominator) -> T {
    if(denominator == 0 || numerator < denominator) {
        return 0;
    }
    auto quotient = T(0);
    for(auto i = clz(denominator) - clz(numerator); i >= 0; i -= 1) {
        const auto u = denominator << i;
        if(numerator >= u) {
            numerator -= u;
            quotient |= T(1) << i;
        }
    }
    return quotient;
}

template <class T>
constexpr auto check(T numerator, const T denominator, const T quotient, const T remainder) -> bool {
    return udivmod(numerator, denominator) == quotient && numerator == remainder;
}
static_assert(check(8u, 4u, 2u, 0u));
static_assert(check(9u, 4u, 2u, 1u));
static_assert(check(1u, 2u, 0u, 1u));
static_assert(check(128u, 2u, 64u, 0u));
static_assert(check(u64(1) << 40 | 5, u64(1) << 20, u64(1) << 20, u64(5)));
} // namespace

extern "C" {
auto __aeabi_uidiv(uint numerator, const uint denominator) -> uint {
    return udivmod(numerator, denominator);
}

auto __aeabi_idiv(const int numerator, const int denominator) -> int {
    const auto quotient = __aeabi_uidiv(numerator < 0 ? -numerator : numerator, denominator < 0 ? -denominator : denominator);
    return (numerator < 0) != (denominator < 0) ? -int(quotient) : int(quotient);
}

// returns {quotient, remainder} in {r0, r1}
auto __aeabi_uidivmod(uint numerator, const uint denominator) -> u64 {
    const auto quotient = udivmod(numerator, denominator);
    return quotient | u64(numerator) << 32;
}

auto __aeabi_idivmod(const int numerator, const int denominator) -> u64 {
    const auto quotient = __aeabi_idiv(numerator, denominator);
    return u32(quotient) | u64(u32(numerator - quotient * denominator)) << 32;
}

// 64-bit unsigned division (compiler-rt name): returns the quotient and, when remainder is non-null,
// stores the remainder
__attribute__((used)) auto __udivmoddi4(u64 numerator, const u64 denominator, u64* const remainder) -> u64 {
    const auto quotient = udivmod(numerator, denominator);
    if(remainder != nullptr) {
        *remainder = numerator;
    }
    return quotient;
}

// __aeabi_uldivmod returns {quotient, remainder} in {r0:r1, r2:r3} -- a register
// convention C++ can't express -- so marshal it around __udivmoddi4 in asm. the
// remainder pointer is the (stack-passed) third argument. Thumb-1 clean (M0/M33).
[[gnu::naked]] auto __aeabi_uldivmod(u64 /*numerator*/, u64 /*denominator*/) -> u64 {
    asm volatile(
        "push {r6, lr}\n"
        "sub  sp, sp, #16\n"
        "add  r6, sp, #8\n"   // r6 = &remainder
        "str  r6, [sp]\n"     // pass it as the 3rd arg (r0:r1, r2:r3 hold the operands)
        "bl   __udivmoddi4\n" // quotient -> r0:r1
        "ldr  r2, [sp, #8]\n" // remainder -> r2:r3
        "ldr  r3, [sp, #12]\n"
        "add  sp, sp, #16\n"
        "pop  {r6, pc}\n");
}

// unaligned access helpers (RTABI), emitted for cortex-m0 which can't access unaligned words.
// written in asm since the byte accesses in C could be merged back into these calls. Thumb-1 clean.
[[gnu::naked]] __attribute__((used)) auto __aeabi_uread4(const void* /*address*/) -> int {
    asm volatile(
        "ldrb r1, [r0, #3]\n"
        "lsls r1, r1, #8\n"
        "ldrb r2, [r0, #2]\n"
        "orrs r1, r2\n"
        "lsls r1, r1, #8\n"
        "ldrb r2, [r0, #1]\n"
        "orrs r1, r2\n"
        "lsls r1, r1, #8\n"
        "ldrb r2, [r0, #0]\n"
        "orrs r1, r2\n"
        "movs r0, r1\n"
        "bx   lr\n");
}

[[gnu::naked]] __attribute__((used)) auto __aeabi_uread8(const void* /*address*/) -> i64 {
    asm volatile(
        "push {r4, lr}\n"
        "movs r4, r0\n"
        "adds r0, r4, #4\n"
        "bl   __aeabi_uread4\n"
        "push {r0}\n"
        "movs r0, r4\n"
        "bl   __aeabi_uread4\n"
        "pop  {r1}\n"
        "pop  {r4, pc}\n");
}

[[gnu::naked]] __attribute__((used)) auto __aeabi_uwrite4(int /*value*/, void* /*address*/) -> int {
    asm volatile(
        "strb r0, [r1, #0]\n"
        "lsrs r2, r0, #8\n"
        "strb r2, [r1, #1]\n"
        "lsrs r2, r0, #16\n"
        "strb r2, [r1, #2]\n"
        "lsrs r2, r0, #24\n"
        "strb r2, [r1, #3]\n"
        "bx   lr\n");
}

[[gnu::naked]] __attribute__((used)) auto __aeabi_uwrite8(i64 /*value*/, void* /*address*/) -> i64 {
    asm volatile(
        "strb r0, [r2, #0]\n"
        "lsrs r3, r0, #8\n"
        "strb r3, [r2, #1]\n"
        "lsrs r3, r0, #16\n"
        "strb r3, [r2, #2]\n"
        "lsrs r3, r0, #24\n"
        "strb r3, [r2, #3]\n"
        "strb r1, [r2, #4]\n"
        "lsrs r3, r1, #8\n"
        "strb r3, [r2, #5]\n"
        "lsrs r3, r1, #16\n"
        "strb r3, [r2, #6]\n"
        "lsrs r3, r1, #24\n"
        "strb r3, [r2, #7]\n"
        "bx   lr\n");
}

// memcpy, memcpy4, memset and memset4 are weak: rp2040 replaces them with the rom's
__attribute__((used)) auto __aeabi_memcpy8(void* dest, const void* src, usize size) -> void {
    auto d = (u64*)dest;
    auto s = (const u64*)src;
    while(size >= 32) {
        d[0] = s[0];
        d[1] = s[1];
        d[2] = s[2];
        d[3] = s[3];
        d += 4;
        s += 4;
        size -= 32;
    }
    while(size >= 8) {
        d[0] = s[0];
        d += 1;
        s += 1;
        size -= 8;
    }
    auto d8 = (u8*)d;
    auto s8 = (const u8*)s;
    while(size > 0) {
        *d8 = *s8;
        d8 += 1;
        s8 += 1;
        size -= 1;
    }
}

__attribute__((used, weak)) auto __aeabi_memcpy4(void* dest, const void* src, usize size) -> void {
    auto d32 = (u32*)dest;
    auto s32 = (const u32*)src;
    if((usize(d32) & 7) == (usize(s32) & 7)) {
        if(size >= 4 && (usize(d32) & 7) != 0) {
            *d32 = *s32;
            d32 += 1;
            s32 += 1;
            size -= 4;
        }
        __aeabi_memcpy8(d32, s32, size);
        return;
    }

    while(size >= 16) {
        d32[0] = s32[0];
        d32[1] = s32[1];
        d32[2] = s32[2];
        d32[3] = s32[3];
        d32 += 4;
        s32 += 4;
        size -= 16;
    }
    while(size >= 4) {
        *d32 = *s32;
        d32 += 1;
        s32 += 1;
        size -= 4;
    }
    auto d8 = (u8*)d32;
    auto s8 = (const u8*)s32;
    while(size > 0) {
        *d8 = *s8;
        d8 += 1;
        s8 += 1;
        size -= 1;
    }
}

__attribute__((used, weak)) auto __aeabi_memcpy(void* dest, const void* src, usize size) -> void {
    auto d8 = (u8*)dest;
    auto s8 = (const u8*)src;
    if((usize(d8) & 3) == (usize(s8) & 3)) {
        while(size > 0 && (usize(d8) & 3) != 0) {
            *d8 = *s8;
            d8 += 1;
            s8 += 1;
            size -= 1;
        }
        __aeabi_memcpy4(d8, s8, size);
        return;
    }

    while(size > 0) {
        *d8 = *s8;
        d8 += 1;
        s8 += 1;
        size -= 1;
    }
}

__attribute__((used)) auto __aeabi_memset8(void* dest, usize size, int value) -> void {
    auto       d = (u64*)dest;
    const auto v = u64(u8(value)) * 0x0101010101010101ULL;
    while(size >= 32) {
        d[0] = v;
        d[1] = v;
        d[2] = v;
        d[3] = v;
        d += 4;
        size -= 32;
    }
    while(size >= 8) {
        d[0] = v;
        d += 1;
        size -= 8;
    }
    auto d8 = (u8*)d;
    while(size > 0) {
        *d8 = u8(value);
        d8 += 1;
        size -= 1;
    }
}

__attribute__((used, weak)) auto __aeabi_memset4(void* dest, usize size, int value) -> void {
    auto d = (u32*)dest;
    if(size >= 4 && (usize(d) & 7) != 0) {
        *d = u32(u8(value)) * 0x01010101;
        d += 1;
        size -= 4;
    }
    __aeabi_memset8(d, size, value);
}

__attribute__((used, weak)) auto __aeabi_memset(void* dest, usize size, int value) -> void {
    auto d = (u8*)dest;
    while(size > 0 && (usize(d) & 3) != 0) {
        *d = u8(value);
        d += 1;
        size -= 1;
    }
    __aeabi_memset4(d, size, value);
}

__attribute__((used)) auto __aeabi_memclr(void* dest, usize size) -> void {
    __aeabi_memset(dest, size, 0);
}

__attribute__((used)) auto __aeabi_memclr4(void* dest, usize size) -> void {
    __aeabi_memclr(dest, size);
}

__attribute__((used)) auto __aeabi_memclr8(void* dest, usize size) -> void {
    __aeabi_memclr(dest, size);
}

__attribute__((used)) auto __aeabi_llsr(u64 value, int shift) -> u64 {
    shift &= 255;
    if(shift >= 64) {
        return 0;
    }
    const auto high = u32(value >> 32);
    const auto low  = u32(value);
    if(shift >= 32) {
        return u64(high >> (shift - 32));
    }
    if(shift == 0) {
        return value;
    }
    return (u64(high >> shift) << 32) | (low >> shift) | (u64(high << (32 - shift)));
}

__attribute__((used)) auto __aeabi_llsl(u64 value, int shift) -> u64 {
    shift &= 255;
    if(shift >= 64) {
        return 0;
    }
    const auto high = u32(value >> 32);
    const auto low  = u32(value);
    if(shift >= 32) {
        return u64(low << (shift - 32)) << 32;
    }
    if(shift == 0) {
        return value;
    }
    return (u64((high << shift) | (low >> (32 - shift))) << 32) | (low << shift);
}

__attribute__((used)) auto strlen(const char* str) -> usize {
    auto len = usize(0);
    while(str[len] != '\0') {
        len += 1;
    }
    return len;
}

auto atexit(void (*)()) -> int {
    return 0;
}
}

namespace noxx {
auto console_out(const char* ptr) -> bool {
    con.print_blocking(ptr);
    return true;
}

auto memcpy(void* dest, const void* src, usize size) -> void {
    __aeabi_memcpy(dest, src, size);
}

auto memset(void* dest, const u8 c, usize size) -> void {
    __aeabi_memset(dest, size, c);
}

auto memcmp(const void* a, const void* b, usize size) -> int {
    for(auto i = usize(0); i < size; i += 1) {
        const auto x = ((const u8*)a)[i];
        const auto y = ((const u8*)b)[i];
        if(x != y) {
            return x < y ? -1 : 1;
        }
    }
    return 0;
}

auto strlen(const char* const str) -> usize {
    return ::strlen(str);
}
} // namespace noxx

namespace coop {
auto now_us() -> u64 {
    return time::now();
}

// no sleep yet: the runner polls the timers and the waited events in a busy loop
auto idle(const u64 /*deadline*/) -> void {
}
} // namespace coop
