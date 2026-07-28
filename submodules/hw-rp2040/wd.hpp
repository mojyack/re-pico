#pragma once
#include <noxx/int.hpp>

#include "address-map.hpp"

namespace hw::wd {
struct Control {
    enum : u32 {
        Time        = 0b0000'0000'1111'1111'1111'1111'1111'1111,
        PauseJTAG   = 0b0000'0001'0000'0000'0000'0000'0000'0000,
        PauseDebug0 = 0b0000'0010'0000'0000'0000'0000'0000'0000,
        PauseDebug1 = 0b0000'0100'0000'0000'0000'0000'0000'0000,
        Enable      = 0b0100'0000'0000'0000'0000'0000'0000'0000,
        Trigger     = 0b1000'0000'0000'0000'0000'0000'0000'0000,
    };
};

struct Reason {
    enum : u32 {
        Timer = 0b0000'0000'0000'0000'0000'0000'0000'0001,
        Force = 0b0000'0000'0000'0000'0000'0000'0000'0010,
    };
};

struct Tick {
    enum : u32 {
        Cycles  = 0b0000'0000'0000'0000'0000'0001'1111'1111,
        Enable  = 0b0000'0000'0000'0000'0000'0010'0000'0000,
        Running = 0b0000'0000'0000'0000'0000'0100'0000'0000,
        Count   = 0b0000'0000'0000'1111'1111'1000'0000'0000,
    };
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
