#pragma once
#include <noxx/macros/field.hpp>

#include "address-map.hpp"

namespace hw::usbctrl {

struct EpCtrl {
    constexpr static auto BufferOffset          = FIELD(0b0000'0000'0000'0000'1111'1111'1111'1111);
    constexpr static auto InterruptOnNak        = FIELD(0b0000'0000'0000'0001'0000'0000'0000'0000);
    constexpr static auto InterruptOnStall      = FIELD(0b0000'0000'0000'0010'0000'0000'0000'0000);
    constexpr static auto BufferType            = FIELD(0b0000'1100'0000'0000'0000'0000'0000'0000,
                                                        Control, 0b00,
                                                        Iso, 0b01,
                                                        Bulk, 0b10,
                                                        Interrupt, 0b11, );
    constexpr static auto InterruptPerDoubleBuf = FIELD(0b0001'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto InterruptPerBuffer    = FIELD(0b0010'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto DoubleBuffered        = FIELD(0b0100'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto Enable                = FIELD(0b1000'0000'0000'0000'0000'0000'0000'0000);
};

struct BufCtrl {
    constexpr static auto LenMask  = FIELD(0b0000'0000'0000'0000'0000'0011'1111'1111);
    constexpr static auto Avail    = FIELD(0b0000'0000'0000'0000'0000'0100'0000'0000);
    constexpr static auto Stall    = FIELD(0b0000'0000'0000'0000'0000'1000'0000'0000);
    constexpr static auto Sel      = FIELD(0b0000'0000'0000'0000'0001'0000'0000'0000);
    constexpr static auto Data1Pid = FIELD(0b0000'0000'0000'0000'0010'0000'0000'0000);
    constexpr static auto Data0Pid = FIELD(0b0000'0000'0000'0000'0000'0000'0000'0000);
    constexpr static auto Last     = FIELD(0b0000'0000'0000'0000'0100'0000'0000'0000);
    constexpr static auto Full     = FIELD(0b0000'0000'0000'0000'1000'0000'0000'0000);
};

struct DPRAM {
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
static_assert(sizeof(DPRAM) == 4096);
} // namespace hw::usbctrl

#define USBCTRL_DPRAM (*(hw::usbctrl::DPRAM*)(USBCTRL_DPRAM_BASE))
