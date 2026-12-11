#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::syscfg {
struct ProcConfig {
    constexpr static auto PROC0Halted        = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto PROC1Halted        = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto PROC0DAPInstanceID = FIELD(0b0000'1111'0000'0000'0000'0000'0000'0000);
    constexpr static auto PROC1DAPInstanceID = FIELD(0b1111'0000'0000'0000'0000'0000'0000'0000);
};

struct DebugForce {
    constexpr static auto PROC0SWDO   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto PROC0SWDI   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto PROC0SWCLK  = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto PROC0Attach = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto PROC1SWDO   = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto PROC1SWDI   = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
    constexpr static auto PROC1SWCLK  = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto PROC1Attach = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
};

struct MemPowerDown {
    constexpr static auto SRAM0 = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto SRAM1 = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto SRAM2 = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto SRAM3 = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto SRAM4 = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto SRAM5 = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
    constexpr static auto USB   = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto ROM   = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
};

struct Regs {
    v32 proc0_nmi_mask;
    v32 proc1_nmi_mask;
    v32 proc_config;
    v32 proc_input_sync_bypass;    // PROC_IN_SYNC_BYPASS
    v32 proc_input_sync_bypass_hi; // PROC_IN_SYNC_BYPASS_HI
    v32 debug_force;               // DBGFORCE
    v32 mem_power_down;            // MEMPOWERDOWN
};
} // namespace hw::syscfg

#define SYSCFG_REGS       (*(hw::syscfg::Regs*)(SYSCFG_BASE + 0x0000))
#define SYSCFG_REGS_XOR   (*(hw::syscfg::Regs*)(SYSCFG_BASE + 0x1000))
#define SYSCFG_REGS_SET   (*(hw::syscfg::Regs*)(SYSCFG_BASE + 0x2000))
#define SYSCFG_REGS_CLEAR (*(hw::syscfg::Regs*)(SYSCFG_BASE + 0x3000))
