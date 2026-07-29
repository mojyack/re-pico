#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::pads {
struct VoltageSelect {
    enum : u32 {
        _3p3 = 0,
        _1p8 = 1,
    };
};

struct GPIODrive {
    enum : u32 {
        _2mA  = 0,
        _4mA  = 1,
        _8mA  = 2,
        _12mA = 3,
    };
};

struct Control {
    constexpr static auto SlewRateFast   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto SchmittTrigger = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto PullDownEnable = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto PullUpEnable   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto Drive          = FIELD(0b0000'0000'0000'0000'0000'0000'0011'0000);
    constexpr static auto InputEnable    = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto OutputDisable  = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
};

struct Reg {
    constexpr static auto MASK = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0000);
};

struct Bank0Regs {
    v32 voltage_select;
    v32 control[32]; // gpio0..29, swclk, swd
};

struct QSPIRegs {
    v32 voltage_select;
    v32 control[6]; // sclk, sd0..3, ss
};
} // namespace hw::pads

#define PADS_BANK0_REGS       (*(hw::pads::Bank0Regs*)(PADS_BANK0_BASE + 0x0000))
#define PADS_BANK0_REGS_XOR   (*(hw::pads::Bank0Regs*)(PADS_BANK0_BASE + 0x1000))
#define PADS_BANK0_REGS_SET   (*(hw::pads::Bank0Regs*)(PADS_BANK0_BASE + 0x2000))
#define PADS_BANK0_REGS_CLEAR (*(hw::pads::Bank0Regs*)(PADS_BANK0_BASE + 0x3000))
#define PADS_QSPI_REGS        (*(hw::pads::QSPIRegs*)(PADS_QSPI_BASE + 0x0000))
#define PADS_QSPI_REGS_XOR    (*(hw::pads::QSPIRegs*)(PADS_QSPI_BASE + 0x1000))
#define PADS_QSPI_REGS_SET    (*(hw::pads::QSPIRegs*)(PADS_QSPI_BASE + 0x2000))
#define PADS_QSPI_REGS_CLEAR  (*(hw::pads::QSPIRegs*)(PADS_QSPI_BASE + 0x3000))
