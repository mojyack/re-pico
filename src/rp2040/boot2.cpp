#include "hw/m0plus.hpp"
#include "hw/spi-flash/w25q80.hpp"
#include "hw/ssi.hpp"
#include "noxx/bits.hpp"

extern "C" {
namespace {
inline auto wait_and_read(u8 count) -> u32 {
    while(!(SSI_REGS.status & hw::ssi::Status::TXFIFOEmpty) || SSI_REGS.status & hw::ssi::Status::SSIBusy) {
    }
    auto result = 0;
    while(count > 0) {
        result = SSI_REGS.data_register[0];
        count -= 1;
    }
    return result;
}

inline auto read_flash_sreg(const u8 status_command) -> u8 {
    SSI_REGS.data_register[0] = status_command;
    SSI_REGS.data_register[0] = status_command;
    return wait_and_read(2);
}
} // namespace

__attribute__((section(".boot2"))) auto boot_stage2() -> void {
    SSI_REGS.ssi_enable = 0;
    SSI_REGS.baud_rate  = 4;
    SSI_REGS.control0 =
        BF(hw::ssi::Control0::TransferMode, hw::ssi::Control0TransferMode::TXAndRX) |
        BF(hw::ssi::Control0::DataFrameSize32, 7);
    SSI_REGS.ssi_enable = 1;

    const auto st1 = read_flash_sreg(hw::flash::Instructions::ReadStatusRegister1);
    const auto st2 = read_flash_sreg(hw::flash::Instructions::ReadStatusRegister2);
    if(!(st2 & hw::flash::StatusRegister2::QE)) {
        SSI_REGS.data_register[0] = hw::flash::Instructions::WriteEnable;
        wait_and_read(1);
        SSI_REGS.data_register[0] = hw::flash::Instructions::WriteStatusRegister;
        SSI_REGS.data_register[0] = st1;
        SSI_REGS.data_register[0] = st2 | hw::flash::StatusRegister2::QE;
        SSI_REGS.data_register[0] = hw::flash::Instructions::WriteDisable;
        while((read_flash_sreg(hw::flash::Instructions::ReadStatusRegister1) & hw::flash::StatusRegister1::BUSY) != 0) {
        }
    }

    // dummy read
    SSI_REGS.ssi_enable = 0;
    SSI_REGS.control0 =
        BF(hw::ssi::Control0::TransferMode, hw::ssi::Control0TransferMode::EEPROMRead) |
        BF(hw::ssi::Control0::DataFrameSize32, 31) |
        BF(hw::ssi::Control0::SPIFrameFormat, hw::ssi::Control0SPIFrameFormat::Quad);
    SSI_REGS.spi_control0 =
        BF(hw::ssi::SPIControl0::AddressLength, 8 /*32-bits*/) |
        BF(hw::ssi::SPIControl0::InstructionLength, hw::ssi::SPIControl0InstructionLength::_8B) |
        BF(hw::ssi::SPIControl0::TransType, hw::ssi::SPIControl0TransType::_1C2A) |
        BF(hw::ssi::SPIControl0::WaitCycles, 4);
    SSI_REGS.ssi_enable = 1;

    SSI_REGS.data_register[0] = hw::flash::Instructions::FastReadQuadIO;
    SSI_REGS.data_register[0] = hw::flash::ReadMode::Continuous;
    wait_and_read(2);

    // configure
    SSI_REGS.ssi_enable = 0;
    SSI_REGS.spi_control0 =
        BF(hw::ssi::SPIControl0::XIPCommand, hw::flash::ReadMode::Continuous) |
        BF(hw::ssi::SPIControl0::AddressLength, 8 /*32-bits*/) |
        BF(hw::ssi::SPIControl0::WaitCycles, 4) |
        BF(hw::ssi::SPIControl0::InstructionLength, hw::ssi::SPIControl0InstructionLength::_None) |
        BF(hw::ssi::SPIControl0::TransType, hw::ssi::SPIControl0TransType::_2C2A);
    SSI_REGS.ssi_enable = 1;

    M0PLUS_REGS.vector_table_offset = XIP_BASE + 0x100;                     // set vector table offset
    asm("msr msp, %0" ::"r"(((void**)M0PLUS_REGS.vector_table_offset)[0])); // set stack pointer
    asm("bx %0" ::"r"(((void**)M0PLUS_REGS.vector_table_offset)[1]));       // jump to entry
}

__attribute__((section(".crc"))) u8 crc[4] = {'c', 'r', 'c', 'p'};
}
