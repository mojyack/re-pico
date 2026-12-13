#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::iobank0 {
struct GPIOStatus {
    constexpr static auto OutFromPeri   = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto OutToPad      = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
    constexpr static auto OutEnFromPeri = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto OutEnToPad    = FIELD(0b0000'0000'0000'0000'0010'0000'0000'0000);
    constexpr static auto InFromPad     = FIELD(0b0000'0000'0000'0010'0000'0000'0000'0000);
    constexpr static auto InToPeri      = FIELD(0b0000'0000'0000'1000'0000'0000'0000'0000);
    constexpr static auto IRQFromPad    = FIELD(0b0000'0001'0000'0000'0000'0000'0000'0000);
    constexpr static auto IRQToProc     = FIELD(0b0000'0100'0000'0000'0000'0000'0000'0000);
};

struct GPIOControl {
    constexpr static auto FuncSelect    = FIELD(0b0000'0000'0000'0000'0000'0000'0001'1111);
    constexpr static auto OutOverride   = FIELD(0b0000'0000'0000'0000'0000'0011'0000'0000,
                                                Normal, 0x0,
                                                Invert, 0x1,
                                                Low, 0x2,
                                                High, 0x3, );
    constexpr static auto OutEnOverride = FIELD(0b0000'0000'0000'0000'0011'0000'0000'0000,
                                                Normal, 0x0,
                                                Invert, 0x1,
                                                Disable, 0x2,
                                                Enable, 0x3, );
    constexpr static auto InOverride    = FIELD(0b0000'0000'0000'0011'0000'0000'0000'0000,
                                                Normal, 0x0,
                                                Invert, 0x1,
                                                Low, 0x2,
                                                High, 0x3, );
    constexpr static auto IRQOverride   = FIELD(0b0011'0000'0000'0000'0000'0000'0000'0000);
};

struct GPIOControlFuncSelect {
    enum : u32 {
        SPI     = 1,
        UART    = 2,
        I2C     = 3,
        PWM     = 4,
        SIO     = 5,
        PIO0    = 6,
        PIO1    = 7,
        GPClock = 8,
        USB     = 9,
        Null    = 31,
    };
};

struct IRQControl {
    v32  enable[4];
    v32  force[4];
    cv32 status[4];
};

struct Regs {
    struct {
        cv32 status;
        v32  control;
    } status_control[30];
    v32        int_raw[4];
    IRQControl proc0_irq_control;
    IRQControl proc1_irq_control;
    IRQControl dormant_wake_irq_control;
};
} // namespace hw::iobank0

#define IO_BANK0_REGS       (*(hw::iobank0::Regs*)(IO_BANK0_BASE + 0x0000))
#define IO_BANK0_REGS_XOR   (*(hw::iobank0::Regs*)(IO_BANK0_BASE + 0x1000))
#define IO_BANK0_REGS_SET   (*(hw::iobank0::Regs*)(IO_BANK0_BASE + 0x2000))
#define IO_BANK0_REGS_CLEAR (*(hw::iobank0::Regs*)(IO_BANK0_BASE + 0x3000))
