#pragma once
#include <noxx/macros/field.hpp>

namespace hw::flash {
struct Instructions {
    enum : u32 {
        // standard
        WriteEnable              = 0x06,
        VolatileSRWriteEnable    = 0x50,
        WriteDisable             = 0x04,
        ReadStatusRegister1      = 0x05,
        ReadStatusRegister2      = 0x35,
        WriteStatusRegister      = 0x01,
        PageProgram              = 0x02,
        SectorErase4K            = 0x20,
        BlockErase32K            = 0x52,
        BlockErase64K            = 0xd8,
        ChipErase                = 0xc7,
        EraseProgramSuspend      = 0x75,
        EraseProgramResume       = 0x7a,
        PowerDown                = 0xb9,
        ReadData                 = 0x03,
        FastRead                 = 0x0b,
        ReleasePowerdown         = 0xab,
        Manufacture              = 0x90,
        JedecID                  = 0x9f,
        ReadUniqueID             = 0x4b,
        ReadSFDPRegister         = 0x5a,
        EraseSecurityRegisters   = 0x44,
        ProgramSecurityRegisters = 0x42,
        ReadSecurityRegisters    = 0x48,
        EnableReset              = 0x66,
        Reset                    = 0x99,
        // dual
        FastReadDualOutput  = 0x3b,
        FastReadDualIO      = 0xbb,
        ManufacturebyDualIO = 0x92,
        // quad
        QuadPageProgram     = 0x32,
        FastReadQuadOutput  = 0x6b,
        FastReadQuadIO      = 0xeb,
        SetBurstWithWrap    = 0x77,
        ManufactureByQuadIO = 0x94,
    };
};

struct StatusRegister1 {
    constexpr static auto BUSY = FIELD(0b0000'0001);
    constexpr static auto WEL  = FIELD(0b0000'0010); // write enable latch
    constexpr static auto BP   = FIELD(0b0001'1100); // block protect
    constexpr static auto TB   = FIELD(0b0010'0000); // top/bottom protect
    constexpr static auto SEC  = FIELD(0b0100'0000); // sector prortect
    constexpr static auto SRP0 = FIELD(0b1000'0000); // status register protect0
};

struct StatusRegister2 {
    constexpr static auto SRP1 = FIELD(0b0000'0001); // status register protect1
    constexpr static auto QE   = FIELD(0b0000'0010); // quad enabled
    constexpr static auto LB   = FIELD(0b0011'1000); // security register lock
    constexpr static auto CMP  = FIELD(0b0100'0000); // complement protect
    constexpr static auto SUS  = FIELD(0b1000'0000); // suspend status
};

struct ReadMode {
    enum : u32 {
        Continuous = 0xa0,
    };
};
} // namespace hw::flash
