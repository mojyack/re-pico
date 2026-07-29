#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::psm {
struct Blocks {
    constexpr static auto ROSC             = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto XOSC             = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto Clocks           = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto Resets           = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto BusFabric        = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto ROM              = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
    constexpr static auto SRAM0            = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto SRAM1            = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
    constexpr static auto SRAM2            = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto SRAM3            = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
    constexpr static auto SRAM4            = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto SRAM5            = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
    constexpr static auto XIP              = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto VRegAndChipReset = FIELD(0b0000'0000'0000'0000'0010'0000'0000'0000);
    constexpr static auto SIO              = FIELD(0b0000'0000'0000'0000'0100'0000'0000'0000);
    constexpr static auto Proc0            = FIELD(0b0000'0000'0000'0000'1000'0000'0000'0000);
    constexpr static auto Proc1            = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
};

struct Regs {
    v32  force_on;  // FRCE_ON
    v32  force_off; // FRCE_OFF
    v32  wdsel;
    cv32 done;
};
} // namespace hw::psm

#define PSM_REGS       (*(hw::psm::Regs*)(PSM_BASE + 0x0000))
#define PSM_REGS_XOR   (*(hw::psm::Regs*)(PSM_BASE + 0x1000))
#define PSM_REGS_SET   (*(hw::psm::Regs*)(PSM_BASE + 0x2000))
#define PSM_REGS_CLEAR (*(hw::psm::Regs*)(PSM_BASE + 0x3000))
