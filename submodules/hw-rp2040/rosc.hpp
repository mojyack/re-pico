#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::rosc {
// control

struct Control {
    constexpr static auto FreqRange = FIELD(0b0000'0000'0000'0000'0000'1111'1111'1111,
                                            Low, 0xfa4,
                                            Medium, 0xfa5,
                                            High, 0xfa7,
                                            Toohigh, 0xfa6, );
    constexpr static auto Enable    = FIELD(0b0000'0000'1111'1111'1111'0000'0000'0000,
                                            Disable, 0xd1e,
                                            Enable, 0xfab, );
};

// freq a

struct FreqA {
    constexpr static auto DS0      = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0111);
    constexpr static auto DS1      = FIELD(0b0000'0000'0000'0000'0000'0000'0111'0000);
    constexpr static auto DS2      = FIELD(0b0000'0000'0000'0000'0000'0111'0000'0000);
    constexpr static auto DS3      = FIELD(0b0000'0000'0000'0000'0111'0000'0000'0000);
    constexpr static auto Password = FIELD(0b1111'1111'1111'1111'0000'0000'0000'0000,
                                           Password, 0x9696, );
};

// freq b

struct FreqB {
    constexpr static auto DS4      = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0111);
    constexpr static auto DS5      = FIELD(0b0000'0000'0000'0000'0000'0000'0111'0000);
    constexpr static auto DS6      = FIELD(0b0000'0000'0000'0000'0000'0111'0000'0000);
    constexpr static auto DS7      = FIELD(0b0000'0000'0000'0000'0111'0000'0000'0000);
    constexpr static auto Password = FIELD(0b1111'1111'1111'1111'0000'0000'0000'0000,
                                           Password, 0x9696, );
};

// dormant
struct Dormant {
    enum : u32 {
        Dormant_ = 0x636f6d61,
        Wake     = 0x77616b65,
    };
};

// phase
struct PhasePassword {
    enum : u32 {
        Password = 0xaa,
    };
};

struct Phase {
    constexpr static auto Shift  = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0011);
    constexpr static auto Flip   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto Enable = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto Passwd = FIELD(0b0000'0000'0000'0000'0000'1111'1111'0000);
};

// status
struct Status {
    constexpr static auto Enabled    = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto DivRunning = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
    constexpr static auto BadWrite   = FIELD(0b0000'0001'0000'0000'0000'0000'0000'0000);
    constexpr static auto Stable     = FIELD(0b1000'0000'0000'0000'0000'0000'0000'0000);
};

struct Regs {
    v32  control;
    v32  freqa;
    v32  freqb;
    v32  dormant;
    v32  div;
    v32  phase;
    cv32 status;
    cv32 randombit;
    v32  count;
};
} // namespace hw::rosc

#define ROSC_REGS       (*(hw::rosc::Regs*)(ROSC_BASE + 0x0000))
#define ROSC_REGS_XOR   (*(hw::rosc::Regs*)(ROSC_BASE + 0x1000))
#define ROSC_REGS_SET   (*(hw::rosc::Regs*)(ROSC_BASE + 0x2000))
#define ROSC_REGS_CLEAR (*(hw::rosc::Regs*)(ROSC_BASE + 0x3000))
