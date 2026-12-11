#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

// USART/UART/LPUART share this register layout
// note: LPUART baud_rate = 256 * clock / baud (20 bits), USART baud_rate = clock / baud
namespace hw::usart {
struct Control1 {
    constexpr static auto EnableUART     = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto EnableInStop   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto EnableRX       = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto EnableTX       = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto IdleInt        = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto RXNotEmptyInt  = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
    constexpr static auto TXCompleteInt  = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto TXEmptyInt     = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
    constexpr static auto ParityErrorInt = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto ParityOdd      = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
    constexpr static auto EnableParity   = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto WordLength0    = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000); // {M1,M0}: 00=8bit 01=9bit 10=7bit
    constexpr static auto EnableMute     = FIELD(0b0000'0000'0000'0000'0010'0000'0000'0000);
    constexpr static auto WordLength1    = FIELD(0b0001'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto EnableFIFO     = FIELD(0b0010'0000'0000'0000'0000'0000'0000'0000);
};

struct Status {
    constexpr static auto ParityError  = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto FramingError = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto NoiseError   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto OverrunError = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto Idle         = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto RXNotEmpty   = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
    constexpr static auto TXComplete   = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto TXEmpty      = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
    constexpr static auto Busy         = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
};

struct Regs {
    v32  control1;         // 0x00
    v32  control2;         // 0x04
    v32  control3;         // 0x08
    v32  baud_rate;        // 0x0C
    v32  guard_time;       // 0x10
    v32  receiver_timeout; // 0x14
    v32  request;          // 0x18
    cv32 status;           // 0x1C
    v32  int_clear;        // 0x20
    cv32 receive_data;     // 0x24
    v32  transmit_data;    // 0x28
    v32  prescaler;        // 0x2C
    v32  autonomous;       // 0x30
};
static_assert(sizeof(Regs) == 0x30 + 4);
} // namespace hw::usart

#define LPUART1_REGS (*(hw::usart::Regs*)(LPUART1_BASE))
