#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::clocks {
// gpio clock
struct GPIOClockAuxSource {
    enum : u32 {
        PLLSys = 0x0,
        GPIn0  = 0x1,
        GPIn1  = 0x2,
        PLLUSB = 0x3,
        ROSCPh = 0x4,
        XOSC   = 0x5,
        Sys    = 0x6,
        USB    = 0x7,
        ADC    = 0x8,
        RTC    = 0x9,
        Ref    = 0xa,
    };
};

struct GPIOClockControl {
    constexpr static auto AuxSource = FIELD(0b0000'0000'0000'0000'0000'0001'1110'0000);
    constexpr static auto Kill      = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto Enable    = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
    constexpr static auto DC50      = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto Phase     = FIELD(0b0000'0000'0000'0011'0000'0000'0000'0000);
    constexpr static auto Nudge     = FIELD(0b0000'0000'0001'0000'0000'0000'0000'0000);
};

struct GPIOClockDiv {
    constexpr static auto Fractional = FIELD(0b0000'0000'0000'0000'0000'0000'1111'1111);
    constexpr static auto Integer    = FIELD(0b1111'1111'1111'1111'1111'1111'0000'0000);
};

// ref clock
struct RefClockSource {
    enum : u32 {
        ROSCPh = 0x0,
        Aux    = 0x1,
        XOSC   = 0x2,
    };
};

struct RefClockAuxSource {
    enum : u32 {
        PLLUSB = 0x0,
        GPIn0  = 0x1,
        GPIn1  = 0x2,
    };
};

struct RefClockControl {
    constexpr static auto Source    = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0011);
    constexpr static auto AuxSource = FIELD(0b0000'0000'0000'0000'0000'0000'0110'0000);
};

struct RefClockDiv {
    constexpr static auto Integer = FIELD(0b0000'0000'0000'0000'0000'0011'0000'0000);
};

// sys clock
struct SysClockSource {
    enum : u32 {
        Ref = 0x0,
        Aux = 0x1,
    };
};

struct SysClockAuxSource {
    enum : u32 {
        PLLSys = 0x0,
        PLLUSB = 0x1,
        ROSCPh = 0x2,
        XOSC   = 0x3,
        GPIn0  = 0x4,
        GPIn1  = 0x5,
    };
};

struct SysClockControl {
    constexpr static auto Source    = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto AuxSource = FIELD(0b0000'0000'0000'0000'0000'0000'1110'0000);
};

struct SysClockDiv {
    constexpr static auto Fractional = FIELD(0b0000'0000'0000'0000'0000'0000'1111'1111);
    constexpr static auto Integer    = FIELD(0b1111'1111'1111'1111'1111'1111'0000'0000);
};

// peripheral clock
struct PeriClockAuxSource {
    enum : u32 {
        Sys    = 0x0,
        PLLSys = 0x1,
        PLLUSB = 0x2,
        ROSCPh = 0x3,
        XOSC   = 0x4,
        GPIn0  = 0x5,
        GPIn1  = 0x6,
    };
};

struct PeriClockControl {
    constexpr static auto AuxSource = FIELD(0b0000'0000'0000'0000'0000'0000'1110'0000);
    constexpr static auto Kill      = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto Enable    = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
};

// usb clock
struct USBClockAuxSource {
    enum : u32 {
        PLLUSB = 0x0,
        PLLSys = 0x1,
        ROSCPh = 0x2,
        XOSC   = 0x3,
        GPIn0  = 0x4,
        GPIn1  = 0x5,
    };
};

struct USBClockControl {
    constexpr static auto AuxSource = FIELD(0b0000'0000'0000'0000'0000'0000'1110'0000);
    constexpr static auto Kill      = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto Enable    = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
    constexpr static auto Phase     = FIELD(0b0000'0000'0000'0011'0000'0000'0000'0000);
    constexpr static auto Nudge     = FIELD(0b0000'0000'0001'0000'0000'0000'0000'0000);
};

struct USBClockDiv {
    constexpr static auto Integer = FIELD(0b0000'0000'0000'0000'0000'0011'0000'0000);
};

// adc clock
using ADCClockAuxSource = USBClockAuxSource;
using ADCClockControl   = USBClockControl;
using ADCClockDiv       = USBClockDiv;

// rtc clock
using RTCClockAuxSource = USBClockAuxSource;
using RTCClockControl   = USBClockControl;
using RTCClockDiv       = SysClockDiv;

// resus
struct ResusControl {
    constexpr static auto Timeout = FIELD(0b0000'0000'0000'0000'0000'0000'1111'1111);
    constexpr static auto Enable  = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto Force   = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto Clear   = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
};

struct ResusStatus {
    constexpr static auto Resussed = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
};

// frequency counter
struct FC0Source {
    enum : u32 {
        Null   = 0x00,
        PLLSys = 0x01,
        PLLUSB = 0x02,
        ROSC   = 0x03,
        ROSCPh = 0x04,
        XOSC   = 0x05,
        GPIn0  = 0x06,
        GPIn1  = 0x07,
        Ref    = 0x08,
        Sys    = 0x09,
        Peri   = 0x0a,
        USB    = 0x0b,
        ADC    = 0x0c,
        RTC    = 0x0d,
    };
};

struct FC0Status {
    constexpr static auto Pass    = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto Done    = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto Running = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto Waiting = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto Fail    = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
    constexpr static auto Slow    = FIELD(0b0000'0000'0001'0000'0000'0000'0000'0000);
    constexpr static auto Fast    = FIELD(0b0000'0001'0000'0000'0000'0000'0000'0000);
    constexpr static auto Died    = FIELD(0b0001'0000'0000'0000'0000'0000'0000'0000);
};

struct FC0Result {
    constexpr static auto Fractional = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1111);
    constexpr static auto KHz        = FIELD(0b0011'1111'1111'1111'1111'1111'1111'0000);
};

struct ClockRegs {
    v32  control;  // CLK_?_CTRL
    v32  div;      // CLK_?_DIV
    cv32 selected; // CLK_?_selected
};

// wake/sleep
struct WakeSleepClocks1 {
    constexpr static auto SysClocks           = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto ADCADC              = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto SysADC              = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto SysBusControl       = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto SysBusFabric        = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto SysDMA              = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
    constexpr static auto SysI2C0             = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto SysI2C1             = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
    constexpr static auto SysIO               = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto SysJTAG             = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
    constexpr static auto SysVregAndChipReset = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto SysPads             = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
    constexpr static auto SysPIO0             = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto SysPIO1             = FIELD(0b0000'0000'0000'0000'0010'0000'0000'0000);
    constexpr static auto SysPLLSys           = FIELD(0b0000'0000'0000'0000'0100'0000'0000'0000);
    constexpr static auto SysPLLUSB           = FIELD(0b0000'0000'0000'0000'1000'0000'0000'0000);
    constexpr static auto SysPSM              = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
    constexpr static auto SysPWM              = FIELD(0b0000'0000'0000'0010'0000'0000'0000'0000);
    constexpr static auto SysResets           = FIELD(0b0000'0000'0000'0100'0000'0000'0000'0000);
    constexpr static auto SysROM              = FIELD(0b0000'0000'0000'1000'0000'0000'0000'0000);
    constexpr static auto SysROSC             = FIELD(0b0000'0000'0001'0000'0000'0000'0000'0000);
    constexpr static auto RTCRTC              = FIELD(0b0000'0000'0010'0000'0000'0000'0000'0000);
    constexpr static auto SysRTC              = FIELD(0b0000'0000'0100'0000'0000'0000'0000'0000);
    constexpr static auto SysSIO              = FIELD(0b0000'0000'1000'0000'0000'0000'0000'0000);
    constexpr static auto PeriSPI0            = FIELD(0b0000'0001'0000'0000'0000'0000'0000'0000);
    constexpr static auto SysSPI0             = FIELD(0b0000'0010'0000'0000'0000'0000'0000'0000);
    constexpr static auto PeriSPI1            = FIELD(0b0000'0100'0000'0000'0000'0000'0000'0000);
    constexpr static auto SysSPI1             = FIELD(0b0000'1000'0000'0000'0000'0000'0000'0000);
    constexpr static auto SysSRAM0            = FIELD(0b0001'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto SysSRAM1            = FIELD(0b0010'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto SysSRAM2            = FIELD(0b0100'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto SysSRAM3            = FIELD(0b1000'0000'0000'0000'0000'0000'0000'0000);
};

struct WakeSleepClocks2 {
    constexpr static auto SysSRAM4      = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto SysSRAM5      = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto SysSysConfig  = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto SysSysInfo    = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto SysTBMan      = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto SysTimer      = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
    constexpr static auto PeriUART0     = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto SysUART0      = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
    constexpr static auto PeriUART1     = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto SysUART1      = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
    constexpr static auto SysUSBControl = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto USBUSBControl = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
    constexpr static auto SysWatchDog   = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto SysXIP        = FIELD(0b0000'0000'0000'0000'0010'0000'0000'0000);
    constexpr static auto SysXOSC       = FIELD(0b0000'0000'0000'0000'0100'0000'0000'0000);
};

// interrupts
struct Interrupts {
    constexpr static auto SysResus = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
};

struct Regs {
    ClockRegs clock_gpout0;
    ClockRegs clock_gpout1;
    ClockRegs clock_gpout2;
    ClockRegs clock_gpout3;
    ClockRegs clock_ref;
    ClockRegs clock_sys;
    ClockRegs clock_peri;
    ClockRegs clock_usb;
    ClockRegs clock_adc;
    ClockRegs clock_rtc;
    v32       clock_sys_resus_control;
    v32       clock_sys_resus_status;
    v32       fc0_ref_khz;
    v32       fc0_min_khz;
    v32       fc0_max_khz;
    v32       fc0_delay;
    v32       fc0_internal;
    v32       fc0_source;
    cv32      fc0_status;
    cv32      fc0_result;
    v32       wake_en0;
    v32       wake_en1;
    v32       sleep_en0;
    v32       sleep_en1;
    cv32      enabled0;
    cv32      enabled1;
    cv32      raw_interrupts;   // INTR
    v32       interrupt_enable; // INTE
    v32       interrupt_force;  // INTF
    cv32      interrupt_status; // INTS
};
} // namespace hw::clocks

#define CLOCKS_REGS       (*(hw::clocks::Regs*)(CLOCKS_BASE + 0x0000))
#define CLOCKS_REGS_XOR   (*(hw::clocks::Regs*)(CLOCKS_BASE + 0x1000))
#define CLOCKS_REGS_SET   (*(hw::clocks::Regs*)(CLOCKS_BASE + 0x2000))
#define CLOCKS_REGS_CLEAR (*(hw::clocks::Regs*)(CLOCKS_BASE + 0x3000))
