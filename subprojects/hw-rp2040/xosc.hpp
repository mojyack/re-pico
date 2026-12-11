#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::xosc {

struct Control {
    constexpr static auto FreqRange = FIELD(0b0000'0000'0000'0000'0000'1111'1111'1111,
                                            _1p15MHz, 0xaa0, );
    constexpr static auto Enable    = FIELD(0b0000'0000'1111'1111'1111'0000'0000'0000,
                                            Disable, 0xd1e,
                                            Enable, 0xfab, );
};

struct Status {
    constexpr static auto FreqRange = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0011,
                                            _1p15MHz, 0xaa0, );
    constexpr static auto Enabled   = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto BadWrite  = FIELD(0b0000'0001'0000'0000'0000'0000'0000'0000);
    constexpr static auto Stable    = FIELD(0b1000'0000'0000'0000'0000'0000'0000'0000);
};

struct Dormant {
    enum : u32 {
        Dormant_ = 0x636f6d61,
        Wake     = 0x77616b65,
    };
};

struct StartUp {
    constexpr static auto Delay = FIELD(0b0000'0000'0000'0000'0011'1111'1111'1111);
    constexpr static auto X4    = FIELD(0b0000'0000'0001'0000'0000'0000'0000'0000);
};

struct Regs {
    v32  control;
    cv32 status;
    v32  dormant;
    v32  startup;
    cv32 reserved1[3];
    v32  count;
};
} // namespace hw::xosc

#define XOSC_REGS       (*(hw::xosc::Regs*)(XOSC_BASE + 0x0000))
#define XOSC_REGS_XOR   (*(hw::xosc::Regs*)(XOSC_BASE + 0x1000))
#define XOSC_REGS_SET   (*(hw::xosc::Regs*)(XOSC_BASE + 0x2000))
#define XOSC_REGS_CLEAR (*(hw::xosc::Regs*)(XOSC_BASE + 0x3000))
