#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::resets {
struct ResetNum {
    constexpr static auto ADC        = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto BusControl = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto DMA        = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto I2C0       = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto I2C1       = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto IOBank0    = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
    constexpr static auto IOQSPI     = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto JTAG       = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
    constexpr static auto PadsBank0  = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto PadsQSPI   = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
    constexpr static auto PIO0       = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto PIO1       = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
    constexpr static auto PLLSys     = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto PLLUSB     = FIELD(0b0000'0000'0000'0000'0010'0000'0000'0000);
    constexpr static auto PWM        = FIELD(0b0000'0000'0000'0000'0100'0000'0000'0000);
    constexpr static auto RTC        = FIELD(0b0000'0000'0000'0000'1000'0000'0000'0000);
    constexpr static auto SPI0       = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
    constexpr static auto SPI1       = FIELD(0b0000'0000'0000'0010'0000'0000'0000'0000);
    constexpr static auto SysConfig  = FIELD(0b0000'0000'0000'0100'0000'0000'0000'0000);
    constexpr static auto SysInfo    = FIELD(0b0000'0000'0000'1000'0000'0000'0000'0000);
    constexpr static auto TBMan      = FIELD(0b0000'0000'0001'0000'0000'0000'0000'0000);
    constexpr static auto Timer      = FIELD(0b0000'0000'0010'0000'0000'0000'0000'0000);
    constexpr static auto UART0      = FIELD(0b0000'0000'0100'0000'0000'0000'0000'0000);
    constexpr static auto UART1      = FIELD(0b0000'0000'1000'0000'0000'0000'0000'0000);
    constexpr static auto USBControl = FIELD(0b0000'0001'0000'0000'0000'0000'0000'0000);
};

struct Regs {
    v32  reset;
    v32  watchdog_select;
    cv32 reset_done;
};
} // namespace hw::resets

#define RESETS_REGS       (*(hw::resets::Regs*)(RESETS_BASE + 0x0000))
#define RESETS_REGS_XOR   (*(hw::resets::Regs*)(RESETS_BASE + 0x1000))
#define RESETS_REGS_SET   (*(hw::resets::Regs*)(RESETS_BASE + 0x2000))
#define RESETS_REGS_CLEAR (*(hw::resets::Regs*)(RESETS_BASE + 0x3000))
