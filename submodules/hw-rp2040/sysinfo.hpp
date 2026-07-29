#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::sysinfo {
struct ChipID {
    constexpr static auto Manufacture = FIELD(0b0000'0000'0000'0000'0000'1111'1111'1111);
    constexpr static auto Part        = FIELD(0b0000'1111'1111'1111'1111'0000'0000'0000);
    constexpr static auto Revision    = FIELD(0b1111'0000'0000'0000'0000'0000'0000'0000);
};

struct Platform {
    constexpr static auto FPGA = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto ASIC = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
};

struct Regs {
    cv32 chip_id;
    cv32 platform;
    cv32 reserved1[14];
    cv32 gitref_rp2040;
};
} // namespace hw::sysinfo

#define SYSINFO_REGS       (*(sysnifo::Regs*)(SYSINFO_BASE + 0x0000))
#define SYSINFO_REGS_XOR   (*(sysnifo::Regs*)(SYSINFO_BASE + 0x1000))
#define SYSINFO_REGS_SET   (*(sysnifo::Regs*)(SYSINFO_BASE + 0x2000))
#define SYSINFO_REGS_CLEAR (*(sysnifo::Regs*)(SYSINFO_BASE + 0x3000))
