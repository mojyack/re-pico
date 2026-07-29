#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::usbctrl {

struct MainControl {
    constexpr static auto ControllerEn = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto HostNDevice  = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
};

struct SieCtrl {
    constexpr static auto StartTrans    = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto SendSetup     = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto SendData      = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto ReceiveData   = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto StopTrans     = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto PreableEn     = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto SofSync       = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto SofEn         = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
    constexpr static auto KeepAliveEn   = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto VbusEn        = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
    constexpr static auto Resume        = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto ResetBus      = FIELD(0b0000'0000'0000'0000'0010'0000'0000'0000);
    constexpr static auto PulldownEn    = FIELD(0b0000'0000'0000'0000'1000'0000'0000'0000);
    constexpr static auto PullupEn      = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
    constexpr static auto RpuOpt        = FIELD(0b0000'0000'0000'0010'0000'0000'0000'0000);
    constexpr static auto TransceiverPd = FIELD(0b0000'0000'0000'0100'0000'0000'0000'0000);
    constexpr static auto DirectDm      = FIELD(0b0000'0001'0000'0000'0000'0000'0000'0000);
    constexpr static auto DirectDp      = FIELD(0b0000'0010'0000'0000'0000'0000'0000'0000);
    constexpr static auto DirectEn      = FIELD(0b0000'0100'0000'0000'0000'0000'0000'0000);
    constexpr static auto Ep0IntNak     = FIELD(0b0000'1000'0000'0000'0000'0000'0000'0000);
    constexpr static auto Ep0Int2Buf    = FIELD(0b0001'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto Ep0Int1Buf    = FIELD(0b0010'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto Ep0DoubleBuf  = FIELD(0b0100'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto Ep0IntStall   = FIELD(0b1000'0000'0000'0000'0000'0000'0000'0000);
};

struct SieStatus {
    constexpr static auto VbusDetected  = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto LineState     = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1100);
    constexpr static auto Suspended     = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto Speed         = FIELD(0b0000'0000'0000'0000'0000'0011'0000'0000);
    constexpr static auto VbusOverCurr  = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto Resume        = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
    constexpr static auto Connected     = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
    constexpr static auto SetupRec      = FIELD(0b0000'0000'0000'0010'0000'0000'0000'0000);
    constexpr static auto TransComplete = FIELD(0b0000'0000'0000'0100'0000'0000'0000'0000);
    constexpr static auto BusReset      = FIELD(0b0000'0000'0000'1000'0000'0000'0000'0000);
    constexpr static auto CrcError      = FIELD(0b0000'0001'0000'0000'0000'0000'0000'0000);
    constexpr static auto BitStuffError = FIELD(0b0000'0010'0000'0000'0000'0000'0000'0000);
    constexpr static auto RxOverflow    = FIELD(0b0000'0100'0000'0000'0000'0000'0000'0000);
    constexpr static auto RxTimeout     = FIELD(0b0000'1000'0000'0000'0000'0000'0000'0000);
    constexpr static auto NakRec        = FIELD(0b0001'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto StallRec      = FIELD(0b0010'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto AckRec        = FIELD(0b0100'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto DataSeqError  = FIELD(0b1000'0000'0000'0000'0000'0000'0000'0000);
};

struct Interrupts {
    constexpr static auto HostConnDis       = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto HostResume        = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto HostSof           = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto TransComplete     = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto BuffStatus        = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto ErrorDataSeq      = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
    constexpr static auto ErrorRxTimeout    = FIELD(0b0000'0000'0000'0000'0000'0000'0100'0000);
    constexpr static auto ErrorRxOverflow   = FIELD(0b0000'0000'0000'0000'0000'0000'1000'0000);
    constexpr static auto ErrorBitStuff     = FIELD(0b0000'0000'0000'0000'0000'0001'0000'0000);
    constexpr static auto ErrorCrc          = FIELD(0b0000'0000'0000'0000'0000'0010'0000'0000);
    constexpr static auto Stall             = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto VbusDetect        = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
    constexpr static auto BusReset          = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto DevConnDis        = FIELD(0b0000'0000'0000'0000'0010'0000'0000'0000);
    constexpr static auto DevSuspend        = FIELD(0b0000'0000'0000'0000'0100'0000'0000'0000);
    constexpr static auto DevResumeFromHost = FIELD(0b0000'0000'0000'0000'1000'0000'0000'0000);
    constexpr static auto SetupReq          = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
    constexpr static auto DevSof            = FIELD(0b0000'0000'0000'0010'0000'0000'0000'0000);
    constexpr static auto AbortDone         = FIELD(0b0000'0000'0000'0100'0000'0000'0000'0000);
    constexpr static auto EpStallNak        = FIELD(0b0000'0000'0000'1000'0000'0000'0000'0000);
};

struct Muxing {
    constexpr static auto ToPhy        = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto ToExtPhy     = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto ToDigitalPad = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto Softcon      = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
};

struct Pwr {
    constexpr static auto VbusEn               = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0001);
    constexpr static auto VbusEnOverrideEn     = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0010);
    constexpr static auto VbusDetect           = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0100);
    constexpr static auto VbusDetectOverrideEn = FIELD(0b0000'0000'0000'0000'0000'0000'0000'1000);
    constexpr static auto OvercurrDetect       = FIELD(0b0000'0000'0000'0000'0000'0000'0001'0000);
    constexpr static auto OvercurrDetectEn     = FIELD(0b0000'0000'0000'0000'0000'0000'0010'0000);
};

struct Regs {
    v32  dev_addr_ctrl;
    v32  int_ep_addr_ctrl[15];
    v32  main_ctrl;
    v32  sof_wr;
    cv32 sof_rd;
    v32  sie_ctrl;
    v32  sie_status;
    v32  int_ep_ctrl;
    v32  buf_status;
    cv32 buf_cpu_should_handle;
    v32  abort;
    v32  abort_done;
    v32  ep_stall_arm;
    v32  nak_poll;
    v32  ep_nak_stall_status;
    v32  muxing;
    v32  pwr;
    v32  phy_direct;
    v32  phy_direct_override;
    v32  phy_trim;
    u32  _pad0;
    cv32 intr;
    v32  inte;
    v32  intf;
    cv32 ints;
};
} // namespace hw::usbctrl

#define USBCTRL_REGS       (*(hw::usbctrl::Regs*)(USBCTRL_REGS_BASE + 0x0000))
#define USBCTRL_REGS_XOR   (*(hw::usbctrl::Regs*)(USBCTRL_REGS_BASE + 0x1000))
#define USBCTRL_REGS_SET   (*(hw::usbctrl::Regs*)(USBCTRL_REGS_BASE + 0x2000))
#define USBCTRL_REGS_CLEAR (*(hw::usbctrl::Regs*)(USBCTRL_REGS_BASE + 0x3000))
