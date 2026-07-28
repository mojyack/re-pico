#pragma once
#include <noxx/int.hpp>

#include "address-map.hpp"

namespace hw::usbctrl {

struct BufCtrl {
    enum : u32 {
        LenMask   = 0b0000'0000'0000'0000'0000'0011'1111'1111,
        Avail     = 0b0000'0000'0000'0000'0000'0100'0000'0000,
        Stall     = 0b0000'0000'0000'0000'0000'1000'0000'0000,
        Sel       = 0b0000'0000'0000'0000'0001'0000'0000'0000,
        Data1Pid  = 0b0000'0000'0000'0000'0010'0000'0000'0000,
        Data0Pid  = 0b0000'0000'0000'0000'0000'0000'0000'0000,
        Last      = 0b0000'0000'0000'0000'0100'0000'0000'0000,
        Full      = 0b0000'0000'0000'0000'1000'0000'0000'0000,
    };
};

struct EpCtrl {
    enum : u32 {
        BufferTypeControl     = 0b0000'0000'0000'0000'0000'0000'0000'0000,
        BufferTypeIso         = 0b0000'0100'0000'0000'0000'0000'0000'0000,
        BufferTypeBulk        = 0b0000'1000'0000'0000'0000'0000'0000'0000,
        BufferTypeInterrupt   = 0b0000'1100'0000'0000'0000'0000'0000'0000,
        InterruptOnNak        = 0b0000'0000'0000'0001'0000'0000'0000'0000,
        InterruptOnStall      = 0b0000'0000'0000'0010'0000'0000'0000'0000,
        InterruptPerDoubleBuf = 0b0001'0000'0000'0000'0000'0000'0000'0000,
        InterruptPerBuffer    = 0b0010'0000'0000'0000'0000'0000'0000'0000,
        DoubleBuffered        = 0b0100'0000'0000'0000'0000'0000'0000'0000,
        Enable                = 0b1000'0000'0000'0000'0000'0000'0000'0000,
    };
};

struct Dpram {
    volatile u8 setup_packet[8];

    struct {
        v32 in;
        v32 out;
    } ep_ctrl[15];

    struct {
        v32 in;
        v32 out;
    } ep_buf_ctrl[16];

    u8 ep0_buf_a[0x40];
    u8 ep0_buf_b[0x40];

    u8 epx_data[4096 - 0x180];
};
} // namespace hw::usbctrl

#define USBCTRL_DPRAM (*(hw::usbctrl::Dpram*)(USBCTRL_DPRAM_BASE))
