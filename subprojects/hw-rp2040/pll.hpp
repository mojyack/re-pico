#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::pll {
struct ControlAndStatus {
    constexpr static auto RefDiv = FIELD(0b0000'0000'0000'0000'0000'0000'0011'1111);
    constexpr static auto Bypass = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto Lock   = FIELD(0b1000'0000'0000'0000'0000'0000'0000'0000);
};

struct PowerDown {
    constexpr static auto Core    = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto DSM     = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto Postdiv = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto VCO     = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
};

struct Primary {
    constexpr static auto Postdiv1 = FIELD(0b0000'0000'0000'0000'0111'0000'0000'0000);
    constexpr static auto Postdiv2 = FIELD(0b0000'0000'0000'0111'0000'0000'0000'0000);
};

struct Regs {
    v32 control_and_status; // CS
    v32 power_down;         // PWR
    v32 feedback_div;       // FBDIV_INT
    v32 primary;            // PRIM
};
} // namespace hw::pll

#define PLL_SYS_REGS       (*(hw::pll::Regs*)(PLL_SYS_BASE + 0x0000))
#define PLL_SYS_REGS_XOR   (*(hw::pll::Regs*)(PLL_SYS_BASE + 0x1000))
#define PLL_SYS_REGS_SET   (*(hw::pll::Regs*)(PLL_SYS_BASE + 0x2000))
#define PLL_SYS_REGS_CLEAR (*(hw::pll::Regs*)(PLL_SYS_BASE + 0x3000))
#define PLL_USB_REGS       (*(hw::pll::Regs*)(PLL_USB_BASE + 0x0000))
#define PLL_USB_REGS_XOR   (*(hw::pll::Regs*)(PLL_USB_BASE + 0x1000))
#define PLL_USB_REGS_SET   (*(hw::pll::Regs*)(PLL_USB_BASE + 0x2000))
#define PLL_USB_REGS_CLEAR (*(hw::pll::Regs*)(PLL_USB_BASE + 0x3000))
