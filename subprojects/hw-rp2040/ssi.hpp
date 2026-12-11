#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::ssi {
struct Control0 {
    constexpr static auto DataFrameSize           = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1111);
    constexpr static auto FrameFormat             = FIELD(0b0000'0000'0000'0000'0000'0000'0011'0000);
    constexpr static auto SerialClockPhase        = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto SerialClockPolarity     = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
    constexpr static auto TransferMode            = FIELD(0b0000'0000'0000'0000'0000'0011'0000'0000,
                                                          TXAndRX, 0,
                                                          TXOnly, 1,
                                                          RXOnly, 2,
                                                          EEPROMRead, 3, );
    constexpr static auto SlaveOutputEnable       = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto ShiftRegisterLoop       = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
    constexpr static auto ControlFrameSize        = FIELD(0b0000'0000'0000'0000'1111'0000'0000'0000);
    constexpr static auto DataFrameSize32         = FIELD(0b0000'0000'0001'1111'0000'0000'0000'0000);
    constexpr static auto SPIFrameFormat          = FIELD(0b0000'0000'0110'0000'0000'0000'0000'0000,
                                                          Std, 0,
                                                          Dual, 1,
                                                          Quad, 2, );
    constexpr static auto SlaveSelectToggleEnable = FIELD(0b0000'0001'0000'0000'0000'0000'0000'0000);
};

struct MicrowireControl {
    enum : u32 {
        TransferMode = 0,
        Control      = 1,
        Handshaking  = 2,
    };
};

struct Status {
    constexpr static auto SSIBusy            = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001); // ssi busy flag
    constexpr static auto TXFIFONotFull      = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010); // transmit fifo not full
    constexpr static auto TXFIFOEmpty        = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100); // transmit fifo empty
    constexpr static auto RXFIFONotFull      = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000); // receive fifo not full
    constexpr static auto RXFIFOFull         = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000); // receive fifo full
    constexpr static auto TXErorr            = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000); // transmission error
    constexpr static auto DataCollisionError = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000); // data collision error
};

// for interrupt_mask, interrupt_status, raw_intrerrupt_status
struct Interrupts {
    constexpr static auto TXFIFOEmpty           = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto TXFIFOOverflow        = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto RXFIFOUnderflow       = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto RXFIFOOverflow        = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto RXFIFOFull            = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto MultiMasterContention = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
};

struct DMAControl {
    constexpr static auto TXDMAEnable = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto RXDMAEnable = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
};

struct SPIControl0 {
    constexpr static auto TransType               = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0011,
                                                          _1C1A, 0,
                                                          _1C2A, 1,
                                                          _2C2A, 2, );
    constexpr static auto AddressLength           = FIELD(0b0000'0000'0000'0000'0000'0000'0011'1100);
    constexpr static auto InstructionLength       = FIELD(0b0000'0000'0000'0000'0000'0011'0000'0000,
                                                          _None, 0,
                                                          _4B, 1,
                                                          _8B, 2,
                                                          _16B, 3, );
    constexpr static auto WaitCycles              = FIELD(0b0000'0000'0000'0000'1111'1000'0000'0000);
    constexpr static auto SPIDDREnable            = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
    constexpr static auto InstructionDDREnable    = FIELD(0b0000'0000'0000'0010'0000'0000'0000'0000);
    constexpr static auto SPIReadDataStrobeEnable = FIELD(0b0000'0000'0000'0100'0000'0000'0000'0000);
    constexpr static auto XIPCommand              = FIELD(0b1111'1111'0000'0000'0000'0000'0000'0000);
};

struct Regs {
    v32  control0;                          // ctrlr0
    v32  control1;                          // ctrlr1
    v32  ssi_enable;                        // ssienr
    v32  microwire_control;                 // mwcr
    v32  slave_enable;                      // ser
    v32  baud_rate;                         // baudr
    v32  tx_fifo_threahold_level;           // txftlr
    v32  rx_fifo_threahold_level;           // rxftlr
    cv32 tx_fifo_level;                     // txflr
    cv32 rx_fifo_level;                     // rxflr
    cv32 status;                            // sr
    v32  interrupt_mask;                    // imr
    cv32 interrupt_status;                  // isr
    cv32 raw_intrerrupt_status;             // risr
    cv32 tx_fifo_overflow_interrupt_clear;  // txoicr
    cv32 rx_fifo_overflow_interrupt_clear;  // rxoicr
    cv32 rx_fifo_underflow_interrupt_clear; // rxuicr
    cv32 multi_master_interrupt_clear;      // msticr
    cv32 interrupt_clear;                   // icr
    v32  dma_control;                       // dmacr
    v32  dma_tx_data_level;                 // dmatdlr
    v32  dma_rx_data_level;                 // dmardlr
    cv32 identification;                    // idr
    cv32 version_id;                        // ssi_version_id
    v32  data_register[36];                 // dr0
    v32  rx_sample_delay;                   // rx_sample_dly
    v32  spi_control0;                      // spi_ctrlr0
    v32  tx_drive_edge;                     // txd_drive_edge
};
} // namespace hw::ssi

#define SSI_REGS (*(hw::ssi::Regs*)(XIP_SSI_BASE))
