#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::uart {
struct Data {
    constexpr static auto ReceivedData = FIELD(0b0000'0000'0000'0000'0000'0000'1111'1111);
    constexpr static auto FramingError = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto ParityError  = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
    constexpr static auto BreakError   = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto OverrunError = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
};

struct ReceiveStatusAndClear {
    constexpr static auto FramingError = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto ParityError  = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto BreakError   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto OverrunError = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
};

struct Flag {
    constexpr static auto ClearToSend       = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto DataSetReady      = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto DataCarrierDetect = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto Busy              = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto RXFIFOEmpty       = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto TXFIFOFull        = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
    constexpr static auto RXFIFOFull        = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto TXFIFOEmpty       = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
    constexpr static auto RingIndicator     = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
};

struct LineControl {
    constexpr static auto Break             = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto EnableParityBit   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto EvenParitySelect  = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto TwoStopBitsSelect = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto EnableFIFO        = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto WordLength        = FIELD(0b0000'0000'0000'0000'0000'0000'0110'0000); // 5+xbits
    constexpr static auto StickParitySelect = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
};

struct Control {
    constexpr static auto EnableUART        = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto EnableSIR         = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto SIRLowPowerMode   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto EnableLoopback    = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
    constexpr static auto EnableTX          = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto EnableRX          = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
    constexpr static auto DataTransmitReady = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto RequestToSend     = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
    constexpr static auto Out1              = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto Out2              = FIELD(0b0000'0000'0000'0000'0010'0000'0000'0000);
    constexpr static auto EnableRTS         = FIELD(0b0000'0000'0000'0000'0100'0000'0000'0000);
    constexpr static auto EnableCTS         = FIELD(0b0000'0000'0000'0000'1000'0000'0000'0000);
};

struct FIFOLevel {
    enum : u32 {
        _1o8 = 0,
        _1o4 = 1,
        _1o2 = 2,
        _3o4 = 3,
        _7o8 = 4,
    };
};

struct InterruptFifoLevelSelect {
    constexpr static auto TX = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0111); // FIFOLevel
    constexpr static auto RX = FIELD(0b0000'0000'0000'0000'0000'0000'0011'1000); // FIFOLevel
};

struct InterruptMask {
    constexpr static auto RingIndicator            = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto ClearToSend              = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto DataChannelCarrierDetect = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto DataSetReady             = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto RX                       = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto TX                       = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
    constexpr static auto ReceiveTimeout           = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto FramingError             = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
    constexpr static auto ParityError              = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto BreakError               = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
    constexpr static auto OverrunError             = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
};

struct DMAControl {
    constexpr static auto EnableRXDMA = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto EnableTXDMA = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto DMAOnError  = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
};

struct Regs {
    v32  data;
    v32  receive_status_and_clear;
    cv32 reserved1[4];
    cv32 flag;
    cv32 reserved2[1];
    v32  low_power_counter;
    v32  integer_baud_rate;
    v32  fractional_baud_rate;
    v32  line_control;
    v32  control;
    v32  interrupt_fifo_level_select;
    v32  interrupt_mask_set_clear; // InterruptMask
    cv32 raw_interrupt_status;     // InterruptMask
    cv32 masked_interrupt_status;  // InterruptMask
    v32  interrupt_clear;          // InterruptMask
    v32  dma_control;
    cv32 reserved3[997];
    cv32 peripheral_id[4];
    cv32 cell_id[4];
};
} // namespace hw::uart

#define UART0_REGS       (*(hw::uart::Regs*)(UART0_BASE + 0x0000))
#define UART0_REGS_XOR   (*(hw::uart::Regs*)(UART0_BASE + 0x1000))
#define UART0_REGS_SET   (*(hw::uart::Regs*)(UART0_BASE + 0x2000))
#define UART0_REGS_CLEAR (*(hw::uart::Regs*)(UART0_BASE + 0x3000))
#define UART1_REGS       (*(hw::uart::Regs*)(UART1_BASE + 0x0000))
#define UART1_REGS_XOR   (*(hw::uart::Regs*)(UART1_BASE + 0x1000))
#define UART1_REGS_SET   (*(hw::uart::Regs*)(UART1_BASE + 0x2000))
#define UART1_REGS_CLEAR (*(hw::uart::Regs*)(UART1_BASE + 0x3000))
