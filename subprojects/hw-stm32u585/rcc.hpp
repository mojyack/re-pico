#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::rcc {
struct Control {
    constexpr static auto MSISOn     = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto MSIKEROn   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto MSISReady  = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto HSIOn      = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto HSIReady   = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto HSEOn      = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
    constexpr static auto HSEReady   = FIELD(0b0000'0000'0000'0010'0000'0000'0000'0000);
    constexpr static auto PLL1On     = FIELD(0b0000'0001'0000'0000'0000'0000'0000'0000);
    constexpr static auto PLL1Ready  = FIELD(0b0000'0010'0000'0000'0000'0000'0000'0000);
    constexpr static auto PLL2On     = FIELD(0b0000'0100'0000'0000'0000'0000'0000'0000);
    constexpr static auto PLL2Ready  = FIELD(0b0000'1000'0000'0000'0000'0000'0000'0000);
    constexpr static auto HSI48On    = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto HSI48Ready = FIELD(0b0000'0000'0000'0000'0010'0000'0000'0000);
    constexpr static auto PLL3On     = FIELD(0b0001'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto PLL3Ready  = FIELD(0b0010'0000'0000'0000'0000'0000'0000'0000);
};

struct Config1 {
    constexpr static auto SysClockSource = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0011,
                                                 MSIS, 0,
                                                 HSI16, 1,
                                                 HSE, 2,
                                                 PLL1R, 3, );                                // Config1SysClockSource
    constexpr static auto SysClockStatus = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1100); // Config1SysClockSource
};

struct PLL1Config {
    constexpr static auto Source     = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0011,
                                             None, 0,
                                             MSIS, 1,
                                             HSI16, 2,
                                             HSE, 3, ); // PLL1ConfigSource
    constexpr static auto InputRange = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1100,
                                             _4to8MHz, 0,
                                             _8to16MHz, 3, ); // PLL1ConfigInputRange
    constexpr static auto FracEnable = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto M          = FIELD(0b0000'0000'0000'0000'0000'1111'0000'0000); // M - 1
    constexpr static auto MBoost     = FIELD(0b0000'0000'0000'0000'1111'0000'0000'0000); // EPOD booster input divider, 0 = /1
    constexpr static auto PEnable    = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
    constexpr static auto QEnable    = FIELD(0b0000'0000'0000'0010'0000'0000'0000'0000);
    constexpr static auto REnable    = FIELD(0b0000'0000'0000'0100'0000'0000'0000'0000);
};

struct PLL1Dividers {
    constexpr static auto N = FIELD(0b0000'0000'0000'0000'0000'0001'1111'1111); // N - 1
    constexpr static auto P = FIELD(0b0000'0000'0000'0000'1111'1110'0000'0000); // P - 1
    constexpr static auto Q = FIELD(0b0000'0000'0111'1111'0000'0000'0000'0000); // Q - 1
    constexpr static auto R = FIELD(0b0111'1111'0000'0000'0000'0000'0000'0000); // R - 1
};

struct AHB2Enable1 {
    constexpr static auto GPIOA = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto GPIOB = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto GPIOC = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto GPIOD = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto GPIOE = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto GPIOF = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
    constexpr static auto GPIOG = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto GPIOH = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
    constexpr static auto GPIOI = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto HASH  = FIELD(0b0000'0000'0000'0010'0000'0000'0000'0000); // bit 17
    constexpr static auto RNG   = FIELD(0b0000'0000'0000'0100'0000'0000'0000'0000); // bit 18
};

struct AHB3Enable {
    constexpr static auto PWR = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
};

struct APB1Enable1 {
    constexpr static auto SPI2 = FIELD(0b0000'0000'0000'0000'0100'0000'0000'0000);
};

struct APB3Enable {
    constexpr static auto LPUART1 = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
};

struct ClockConfig1 {
    constexpr static auto SPI2Source = FIELD(0b0000'0000'0000'0011'0000'0000'0000'0000,
                                             PCLK1, 0,
                                             SysClk, 1,
                                             HSI16, 2,
                                             MSIK, 3, ); // ClockConfig1SPI2Source
};

struct ClockConfig3 {
    constexpr static auto LPUART1Source = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0111,
                                                PCLK3, 0,
                                                SysClk, 1,
                                                HSI16, 2,
                                                LSE, 3,
                                                MSIK, 4, ); // ClockConfig3LPUART1Source
};

struct Regs {
    v32  control;            // 0x00
    cv32 reserved0;          // 0x04
    v32  int_clock_control1; // 0x08
    v32  int_clock_control2; // 0x0C
    v32  int_clock_control3; // 0x10
    v32  recovery_control;   // 0x14
    cv32 reserved1;          // 0x18
    v32  config1;            // 0x1C
    v32  config2;            // 0x20
    v32  config3;            // 0x24
    v32  pll1_config;        // 0x28
    v32  pll2_config;        // 0x2C
    v32  pll3_config;        // 0x30
    v32  pll1_dividers;      // 0x34
    v32  pll1_frac;          // 0x38
    v32  pll2_dividers;      // 0x3C
    v32  pll2_frac;          // 0x40
    v32  pll3_dividers;      // 0x44
    v32  pll3_frac;          // 0x48
    cv32 reserved2;          // 0x4C
    v32  int_enable;         // 0x50
    cv32 int_flag;           // 0x54
    v32  int_clear;          // 0x58
    cv32 reserved3;          // 0x5C
    v32  ahb1_reset;         // 0x60
    v32  ahb2_reset1;        // 0x64
    v32  ahb2_reset2;        // 0x68
    v32  ahb3_reset;         // 0x6C
    cv32 reserved4;          // 0x70
    v32  apb1_reset1;        // 0x74
    v32  apb1_reset2;        // 0x78
    v32  apb2_reset;         // 0x7C
    v32  apb3_reset;         // 0x80
    cv32 reserved5;          // 0x84
    v32  ahb1_enable;        // 0x88
    v32  ahb2_enable1;       // 0x8C
    v32  ahb2_enable2;       // 0x90
    v32  ahb3_enable;        // 0x94
    cv32 reserved6;          // 0x98
    v32  apb1_enable1;       // 0x9C
    v32  apb1_enable2;       // 0xA0
    v32  apb2_enable;        // 0xA4
    v32  apb3_enable;        // 0xA8
    cv32 reserved7;          // 0xAC
    v32  ahb1_sleep_enable;  // 0xB0
    v32  ahb2_sleep_enable1; // 0xB4
    v32  ahb2_sleep_enable2; // 0xB8
    v32  ahb3_sleep_enable;  // 0xBC
    cv32 reserved8;          // 0xC0
    v32  apb1_sleep_enable1; // 0xC4
    v32  apb1_sleep_enable2; // 0xC8
    v32  apb2_sleep_enable;  // 0xCC
    v32  apb3_sleep_enable;  // 0xD0
    cv32 reserved9;          // 0xD4
    v32  srd_autonomous;     // 0xD8
    cv32 reserved10;         // 0xDC
    v32  clock_config1;      // 0xE0
    v32  clock_config2;      // 0xE4
    v32  clock_config3;      // 0xE8
    cv32 reserved11;         // 0xEC
    v32  backup_control;     // 0xF0
    v32  control_and_status; // 0xF4
    cv32 reserved12[6];      // 0xF8
    v32  secure_config;      // 0x110
    v32  privilege_config;   // 0x114
};
static_assert(sizeof(Regs) == 0x114 + 4);
} // namespace hw::rcc

#define RCC_REGS (*(hw::rcc::Regs*)(RCC_BASE))
