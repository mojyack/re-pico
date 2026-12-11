#pragma once
#include <noxx/macros/field.hpp>

namespace hw::iocommon {
struct GPIOStatus {
    constexpr static auto OutFromPeri   = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto OutToPad      = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
    constexpr static auto OutEnFromPeri = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto OutEnToPad    = FIELD(0b0000'0000'0000'0000'0010'0000'0000'0000);
    constexpr static auto InFromPad     = FIELD(0b0000'0000'0000'0010'0000'0000'0000'0000);
    constexpr static auto InToPeri      = FIELD(0b0000'0000'0000'1000'0000'0000'0000'0000);
    constexpr static auto IRQFromPad    = FIELD(0b0000'0001'0000'0000'0000'0000'0000'0000);
    constexpr static auto IRQToProc     = FIELD(0b0000'0100'0000'0000'0000'0000'0000'0000);
};

struct GPIOControl {
    constexpr static auto FuncSelect    = FIELD(0b0000'0000'0000'0000'0000'0000'0001'1111);
    constexpr static auto OutOverride   = FIELD(0b0000'0000'0000'0000'0000'0011'0000'0000,
                                                Normal, 0x0,
                                                Invert, 0x1,
                                                Low, 0x2,
                                                High, 0x3, );
    constexpr static auto OutEnOverride = FIELD(0b0000'0000'0000'0000'0011'0000'0000'0000,
                                                Normal, 0x0,
                                                Invert, 0x1,
                                                Disable, 0x2,
                                                Enable, 0x3, );
    constexpr static auto InOverride    = FIELD(0b0000'0000'0000'0011'0000'0000'0000'0000,
                                                Normal, 0x0,
                                                Invert, 0x1,
                                                Low, 0x2,
                                                High, 0x3, );
    constexpr static auto IRQOverride   = FIELD(0b0011'0000'0000'0000'0000'0000'0000'0000);
};
} // namespace hw::iocommon
