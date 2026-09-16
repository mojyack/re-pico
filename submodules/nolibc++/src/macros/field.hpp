#pragma once
#include "../bits.hpp"
#include "for-each.hpp"

namespace noxx {
constexpr auto v = [] {struct S{enum : u8 {A = 1, B, C};}; return S(); }();
static_assert(v.A == 1);

template <u32 Mask>
struct Field {
    INLINE static constexpr auto extract(const u32 reg) -> u32 {
        return (reg & Mask) >> lsb(Mask);
    }

    INLINE constexpr static auto operator()(const u32 val) -> u32 {
        return val << lsb(Mask);
    }

    constexpr operator u32() const {
        return Mask;
    }
};
} // namespace noxx

#define FIELD_ENUM_SHIFT(mask, name, val) name = u32(((val) << noxx::lsb(mask)) & mask),

#define FIELD(Mask, ...)                                                                     \
    [] {                                                                                     \
        struct Field : noxx::Field<Mask> {                                                   \
            __VA_OPT__(enum : u32{NOXX_FOR_EACH_PAIR(FIELD_ENUM_SHIFT, Mask, __VA_ARGS__)};) \
            using noxx::Field<Mask>::Field; /* inherit constructor */                        \
        };                                                                                   \
        return Field();                                                                      \
    }()
