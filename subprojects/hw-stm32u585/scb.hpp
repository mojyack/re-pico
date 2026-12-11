#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::scb {
struct IntControlState {
    constexpr static auto PendSTClr = FIELD(0b0000'0010'0000'0000'0000'0000'0000'0000);
    constexpr static auto PendSTSet = FIELD(0b0000'0100'0000'0000'0000'0000'0000'0000);
};

struct AppIntControl {
    constexpr static auto VectActive   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto SysResetReq  = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto SysResetReqS = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto PriGroup     = FIELD(0b0000'0000'0000'0000'0000'0111'0000'0000);
    constexpr static auto BfHfNMINS    = FIELD(0b0000'0000'0000'0000'0010'0000'0000'0000);
    constexpr static auto Pris         = FIELD(0b0000'0000'0000'0000'0100'0000'0000'0000);
    constexpr static auto Endianness   = FIELD(0b0000'0000'0000'0000'1000'0000'0000'0000);
    constexpr static auto VectKey      = FIELD(0b1111'1111'1111'1111'0000'0000'0000'0000,
                                               Key, 0x05FA, );
};

struct Regs {
    cv32 cpuid;                  // 0x00
    v32  int_control_state;      // 0x04
    v32  vector_table_offset;    // 0x08
    v32  app_int_control;        // 0x0C
    v32  system_control;         // 0x10
    v32  config_control;         // 0x14
    v32  system_priority[3];     // 0x18
    v32  system_handler_control; // 0x24
    v32  fault_status;           // 0x28
    v32  hard_fault_status;      // 0x2C
};
static_assert(sizeof(Regs) == 0x2C + 4);
} // namespace hw::scb

#define SCB_REGS (*(hw::scb::Regs*)SCB_BASE)
