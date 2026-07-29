#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

// STM32U5 true random number generator (RM0456 §33)
namespace hw::rng {
struct Regs {
    v32  control; // 0x00
    v32  status;  // 0x04
    cv32 data;    // 0x08
};

struct Control {
    constexpr static auto RngEn      = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100); // bit 2
    constexpr static auto ClkErrEn   = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000); // bit 5, clock error detection (0 = enabled)
    constexpr static auto ConfigLock = FIELD(0b0000'0000'0000'0000'1000'0000'0000'0000); // bit 15
};

struct Status {
    constexpr static auto DataReady  = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001); // bit 0
    constexpr static auto ClockErr   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010); // bit 1
    constexpr static auto SeedErr    = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100); // bit 2
    constexpr static auto ClkErrInt  = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000); // bit 5
    constexpr static auto SeedErrInt = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000); // bit 6
};
} // namespace hw::rng

#define RNG_REGS (*(hw::rng::Regs*)(RNG_BASE))
