#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::m0plus {
struct SystickControlAndStatus {
    constexpr static auto Enable        = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto TickInterrupt = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto ClockSource   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto CountFlag     = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
};

struct SystickCalibrationValue {
    constexpr static auto TenMS = FIELD(0b0000'0000'1111'1111'1111'1111'1111'1111);
    constexpr static auto Skew  = FIELD(0b0100'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto NoRef = FIELD(0b1000'0000'0000'0000'0000'0000'0000'0000);
};

struct CPUID {
    constexpr static auto Revision     = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1111);
    constexpr static auto PartNum      = FIELD(0b0000'0000'0000'0000'1111'1111'1111'0000);
    constexpr static auto Architecture = FIELD(0b0000'0000'0000'1111'0000'0000'0000'0000);
    constexpr static auto Variant      = FIELD(0b0000'0000'1111'0000'0000'0000'0000'0000);
    constexpr static auto Implementer  = FIELD(0b1111'1111'0000'0000'0000'0000'0000'0000);
};

struct IntControlAndState {
    constexpr static auto VECTActive     = FIELD(0b0000'0000'0000'0000'0000'0001'1111'1111);
    constexpr static auto VECTPending    = FIELD(0b0000'0000'0001'1111'1111'0000'0000'0000);
    constexpr static auto ISRPending     = FIELD(0b0000'0000'0100'0000'0000'0000'0000'0000);
    constexpr static auto ISRPreempt     = FIELD(0b0000'0000'1000'0000'0000'0000'0000'0000);
    constexpr static auto PendStateClear = FIELD(0b0000'0010'0000'0000'0000'0000'0000'0000);
    constexpr static auto PendStateSet   = FIELD(0b0000'0100'0000'0000'0000'0000'0000'0000);
    constexpr static auto PendSVClear    = FIELD(0b0000'1000'0000'0000'0000'0000'0000'0000);
    constexpr static auto PendSVSet      = FIELD(0b0001'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto NMIPendSet     = FIELD(0b1000'0000'0000'0000'0000'0000'0000'0000);
};

struct AppIntAndResetControl {
    constexpr static auto VECTClearActive = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto SysResetReq     = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto Endianess       = FIELD(0b0000'0000'0000'0000'1000'0000'0000'0000);
    constexpr static auto VECTKey         = FIELD(0b1111'1111'1111'1111'0000'0000'0000'0000);
};

struct SystemControl {
    constexpr static auto SleepOnExit     = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto SleepDeep       = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto SendEventOnPend = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
};

struct ConfigrationAndControl {
    constexpr static auto UNALIGN_TRP = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto STKALIGN    = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
};

struct MPUType {
    constexpr static auto Separate           = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto NumberOfRegions    = FIELD(0b0000'0000'0000'0000'1111'1111'0000'0000);
    constexpr static auto InstructionRegions = FIELD(0b0000'0000'1111'1111'0000'0000'0000'0000);
};

struct MPUControl {
    constexpr static auto ENABLE     = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto HFNMIENA   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto PRIVDEFENA = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
};

struct MPURegionBaseAddress {
    constexpr static auto Region = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1111);
    constexpr static auto Valid  = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto Addr   = FIELD(0b1111'1111'1111'1111'1111'1111'0000'0000);
};

struct MPURegionAttrAndSize {
    constexpr static auto Enable           = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto Size             = FIELD(0b0000'0000'0000'0000'0000'0000'0011'1110);
    constexpr static auto SubRegionDisable = FIELD(0b0000'0000'0000'0000'1111'1111'0000'0000);
    constexpr static auto Attrs            = FIELD(0b1111'1111'1111'1111'0000'0000'0000'0000);
};

struct Regs {
    cv32 reserved1[14340];                 //
    v32  systick_control_and_status;       // SystickControlAndStatus (SYST_CSR)
    v32  systick_reload_value;             // (SYST_RVR)
    v32  systick_current_value;            // (SYST_CVR)
    cv32 systick_calibration_value;        // SystickCalibrationValue (SYST_CALIB)
    cv32 reserved2[56];                    //
    v32  nvic_set_enable;                  // (NVIC_ISER)
    cv32 reserved3[31];                    //
    v32  nvic_clear_enable;                // (NVIC_ICER)
    cv32 reserved4[31];                    //
    v32  nvic_set_pending;                 // (NVIC_ISPR)
    cv32 reserved5[31];                    //
    v32  nvic_clear_pending;               // (NVIC_ICPR)
    cv32 reserved6[95];                    //
    v32  nvic_priority[8];                 // (NVIC_IPR0..7)
    cv32 reserved7[568];                   //
    cv32 cpuid;                            // CPUID
    v32  int_control_and_state;            // IntControlAndState (ICSR)
    v32  vector_table_offset;              // (VTOR)
    v32  app_int_and_reset_control;        // AppIntAndResetControl (AIRCR)
    v32  system_control;                   // SystemControl (SCR)
    v32  configration_and_control;         // ConfigrationAndControl (CCR)
    cv32 reserved8[1];                     //
    v32  system_handler_priority_2;        // (SHPR2)
    v32  system_handler_priority_3;        // (SHPR3)
    v32  system_handler_control_and_state; // (SHCSR)
    cv32 reserved9[26];                    //
    cv32 mpu_type;                         // MPUType (MPU_TYPE)
    v32  mpu_control;                      // MPUControl (MPU_CTRL)
    v32  mpu_region_number;                // (MPU_RNR)
    v32  mpu_region_base_address;          // MPURegionBaseAddress (MPU_RBAR)
    v32  mpu_region_attr_and_size;         // MPURegionAttrAndSize (MPU_RASR)
};
} // namespace hw::m0plus

#define M0PLUS_REGS (*(hw::m0plus::Regs*)(PPB_BASE))
