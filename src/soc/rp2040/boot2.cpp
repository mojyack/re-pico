#include "hw/m0plus.hpp"
#include "hw/spi-flash/w25q80.hpp"
#include "hw/ssi.hpp"

#include <noxx/array.hpp>
#include <noxx/macros/join.hpp>

extern "C" {
namespace {
INLINE auto wait_and_read(u8 count) -> u32 {
    while(!(SSI_REGS.status & hw::ssi::Status::TXFIFOEmpty) || SSI_REGS.status & hw::ssi::Status::SSIBusy) {
    }
    auto result = 0;
    while(count > 0) {
        result = SSI_REGS.data_register[0];
        count -= 1;
    }
    return result;
}

INLINE auto read_flash_sreg(const u8 status_command) -> u8 {
    SSI_REGS.data_register[0] = status_command;
    SSI_REGS.data_register[0] = status_command;
    return wait_and_read(2);
}
} // namespace

__attribute__((section(".boot2"))) auto boot_stage2() -> void {
    SSI_REGS.ssi_enable = 0;
    SSI_REGS.baud_rate  = 4;
    SSI_REGS.control0   = COMBINE(hw::ssi::Control0, ::TransferMode.TXAndRX, ::DataFrameSize32(7));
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
    SSI_REGS.ssi_enable   = 0;
    SSI_REGS.control0     = COMBINE(hw::ssi::Control0, ::TransferMode.EEPROMRead, ::DataFrameSize32(31), ::SPIFrameFormat.Quad);
    SSI_REGS.spi_control0 = COMBINE(hw::ssi::SPIControl0, ::AddressLength(8 /*32-bits*/), ::InstructionLength._8B, ::TransType._1C2A, ::WaitCycles(4));
    SSI_REGS.ssi_enable   = 1;

    SSI_REGS.data_register[0] = hw::flash::Instructions::FastReadQuadIO;
    SSI_REGS.data_register[0] = hw::flash::ReadMode::Continuous;
    wait_and_read(2);

    // configure
    SSI_REGS.ssi_enable   = 0;
    SSI_REGS.spi_control0 = COMBINE(hw::ssi::SPIControl0, ::XIPCommand(hw::flash::ReadMode::Continuous), ::AddressLength(8 /*32-bits*/), ::WaitCycles(4), ::InstructionLength._None, ::TransType._2C2A);
    SSI_REGS.ssi_enable   = 1;

    M0PLUS_REGS.vector_table_offset = XIP_BASE + 0x100;                     // set vector table offset
    asm("msr msp, %0" ::"r"(((void**)M0PLUS_REGS.vector_table_offset)[0])); // set stack pointer
    asm("bx %0" ::"r"(((void**)M0PLUS_REGS.vector_table_offset)[1]));       // jump to entry
}

__attribute__((used, section(".crc"))) auto crc = noxx::to_array<u8>({'c', 'r', 'c', 'p'});
}
