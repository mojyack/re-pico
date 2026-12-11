#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::wd {
struct Control {
    constexpr static auto Time        = FIELD(0b0000'0000'1111'1111'1111'1111'1111'1111);
    constexpr static auto PauseJTAG   = FIELD(0b0000'0001'0000'0000'0000'0000'0000'0000);
    constexpr static auto PauseDebug0 = FIELD(0b0000'0010'0000'0000'0000'0000'0000'0000);
    constexpr static auto PauseDebug1 = FIELD(0b0000'0100'0000'0000'0000'0000'0000'0000);
    constexpr static auto Enable      = FIELD(0b0100'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto Trigger     = FIELD(0b1000'0000'0000'0000'0000'0000'0000'0000);
};

struct Reason {
    constexpr static auto Timer = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto Force = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
};

struct Tick {
    constexpr static auto Cycles  = FIELD(0b0000'0000'0000'0000'0000'0001'1111'1111);
    constexpr static auto Enable  = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
    constexpr static auto Running = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto Count   = FIELD(0b0000'0000'0000'1111'1111'1000'0000'0000);
};

struct Regs {
    v32 control;
    v32 load;
    v32 reason;
    v32 scratch[8];
    v32 tick;
};
} // namespace hw::wd

#define WATCHDOG_REGS       (*(hw::wd::Regs*)(WATCHDOG_BASE + 0x0000))
#define WATCHDOG_REGS_XOR   (*(hw::wd::Regs*)(WATCHDOG_BASE + 0x1000))
#define WATCHDOG_REGS_SET   (*(hw::wd::Regs*)(WATCHDOG_BASE + 0x2000))
#define WATCHDOG_REGS_CLEAR (*(hw::wd::Regs*)(WATCHDOG_BASE + 0x3000))
