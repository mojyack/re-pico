// usb device controller, under the core of src/usb/device.cpp
#include <hal/time.hpp>
#include <hal/usb.hpp>
#include <intrinsics.hpp>
#include <noxx/array.hpp>
#include <noxx/macros/join.hpp>
#include <noxx/math.hpp>
#include <noxx/platform.hpp>
#include <usb/port.hpp>

#include "../hw/m0plus.hpp"
#include "../hw/nvic.hpp"
#include "../hw/resets.hpp"
#include "../hw/usbctrl-dpram.hpp"
#include "../hw/usbctrl.hpp"
#include "../system.hpp"

namespace usb::port {
namespace {
constexpr auto usbctrl_irq = u32(hw::nvic::IRQ::UsbCtrl);
constexpr auto max_packet  = usize(64);
constexpr auto max_ep      = 4; // port.hpp

enum class Ep0State {
    Idle,
    TxData,   // in data stage, the status (out) is armed
    RxData,   // out data stage
    TxStatus, // status (in) of a request without in data
};

auto ep0_state = Ep0State::Idle;
auto dev_addr  = u8(0);

auto ep0_in_buf   = noxx::Span<const u8>();
auto ep0_in_zlp   = false;
auto ep0_in_data1 = true;
auto ep0_out_buf  = noxx::Span<u8>();
auto ep0_out_len  = usize(0);

// per endpoint number, data toggle of the next packet
auto in_data1  = noxx::Array<bool, max_ep + 1>();
auto out_data1 = noxx::Array<bool, max_ep + 1>();

// DPRAM::epx_data offset per ep:dir
constexpr auto ep_offset(const u32 ep, const bool in) -> u32 {
    return ((ep - 1) * 2 + (in ? 0 : 1)) * max_packet;
}

auto pid(const bool data1) -> u32 {
    return data1 ? hw::usbctrl::BufCtrl::Data1Pid : hw::usbctrl::BufCtrl::Data0Pid;
}

auto ep0_in_send(const noxx::Span<const u8> data) -> void {
    noxx::memcpy(USBCTRL_DPRAM.ep0_buf_a, data.data, data.size());
    USBCTRL_DPRAM.ep_buf_ctrl[0].in = COMBINE(hw::usbctrl::BufCtrl, ::Avail, ::Full) | pid(ep0_in_data1) | data.size();
    ep0_in_data1                    = !ep0_in_data1;
}

// the next packet of the in data stage, false when it is done
auto ep0_in_resume() -> bool {
    if(ep0_in_buf.size() > 0) {
        const auto len = noxx::min(ep0_in_buf.size(), max_packet);
        ep0_in_send(ep0_in_buf.subspan(0, len));
        ep0_in_buf = ep0_in_buf.subspan(len);
        return true;
    }
    if(ep0_in_zlp) {
        ep0_in_zlp = false;
        ep0_in_send({});
        return true;
    }
    return false;
}

auto ep0_out_arm(const bool data1) -> void {
    USBCTRL_DPRAM.ep_buf_ctrl[0].out = hw::usbctrl::BufCtrl::Avail | pid(data1) | max_packet;
}

auto ep_out_arm(const u32 n) -> void {
    USBCTRL_DPRAM.ep_buf_ctrl[n].out = hw::usbctrl::BufCtrl::Avail | pid(out_data1[n]) | max_packet;
    out_data1[n]                     = !out_data1[n];
}
} // namespace

auto init() -> void {
    unreset(hw::resets::ResetNum::USBControl);

    noxx::memset((void*)&USBCTRL_DPRAM, 0, sizeof(hw::usbctrl::DPRAM));

    USBCTRL_REGS.muxing = COMBINE(hw::usbctrl::Muxing, ::ToPhy, ::Softcon);
    USBCTRL_REGS.pwr    = COMBINE(hw::usbctrl::Pwr, ::VbusDetect, ::VbusDetectOverrideEn);

    USBCTRL_REGS.main_ctrl = hw::usbctrl::MainControl::ControllerEn;
    USBCTRL_REGS.sie_ctrl  = COMBINE(hw::usbctrl::SieCtrl, ::Ep0Int1Buf, ::PullupEn);

    USBCTRL_REGS.inte           = COMBINE(hw::usbctrl::Interrupts, ::BuffStatus, ::SetupReq, ::BusReset);
    M0PLUS_REGS.nvic_set_enable = 1 << usbctrl_irq;
}

auto deinit() -> void {
    M0PLUS_REGS.nvic_clear_enable = 1 << usbctrl_irq;
}

auto lock() -> void {
    __disable_irq();
}

auto unlock() -> void {
    __enable_irq();
}

auto ep0_reply(const noxx::Span<const u8> data, const bool zlp) -> void {
    ep0_state    = Ep0State::TxData;
    ep0_in_buf   = data;
    ep0_in_zlp   = zlp;
    ep0_in_data1 = true;
    ep0_in_resume();
    // the status stage, the host may end the data stage early
    ep0_out_arm(true);
}

auto ep0_receive(const noxx::Span<u8> buf) -> void {
    ep0_state   = Ep0State::RxData;
    ep0_out_buf = buf;
    ep0_out_len = 0;
    ep0_out_arm(true);
}

auto ep0_ack() -> void {
    ep0_state    = Ep0State::TxStatus;
    ep0_in_data1 = true;
    ep0_in_send({});
}

auto ep0_stall() -> void {
    USBCTRL_REGS.ep_stall_arm        = 0b11;
    USBCTRL_DPRAM.ep_buf_ctrl[0].in  = hw::usbctrl::BufCtrl::Stall;
    USBCTRL_DPRAM.ep_buf_ctrl[0].out = hw::usbctrl::BufCtrl::Stall;
    ep0_state                        = Ep0State::Idle;
}

auto set_address(const u8 address) -> void {
    dev_addr = address;
}

auto ep_open(const EndpointDescriptor& desc) -> void {
    constexpr auto epx_data_base = __builtin_offsetof(hw::usbctrl::DPRAM, epx_data);

    const auto n    = desc.bEndpointAddress & 0x0f;
    const auto in   = (desc.bEndpointAddress & 0x80) != 0;
    const auto ctrl = COMBINE(hw::usbctrl::EpCtrl, ::Enable, ::InterruptPerBuffer) |
                      (desc.bmAttributes == EndpointDescriptor::Attributes::Bulk ? hw::usbctrl::EpCtrl::BufferType.Bulk : hw::usbctrl::EpCtrl::BufferType.Interrupt) |
                      hw::usbctrl::EpCtrl::BufferOffset(epx_data_base + ep_offset(n, in));
    if(in) {
        in_data1[n]                     = false;
        USBCTRL_DPRAM.ep_ctrl[n - 1].in = ctrl;
    } else {
        out_data1[n]                     = false;
        USBCTRL_DPRAM.ep_ctrl[n - 1].out = ctrl;
        ep_out_arm(n);
    }
}

auto ep_write(const u8 address, const noxx::Span<const u8> data) -> void {
    const auto n = address & 0x0f;
    noxx::memcpy(&USBCTRL_DPRAM.epx_data[ep_offset(n, true)], data.data, data.size());
    USBCTRL_DPRAM.ep_buf_ctrl[n].in = COMBINE(hw::usbctrl::BufCtrl, ::Avail, ::Full) | pid(in_data1[n]) | data.size();
    in_data1[n]                     = !in_data1[n];
}

auto ep_read(const u8 address, const noxx::Span<u8> buf) -> usize {
    const auto n   = address & 0x0f;
    const auto len = noxx::min<usize>(USBCTRL_DPRAM.ep_buf_ctrl[n].out & hw::usbctrl::BufCtrl::LenMask, buf.size());
    noxx::memcpy(buf.data, &USBCTRL_DPRAM.epx_data[ep_offset(n, false)], len);
    ep_out_arm(n);
    return len;
}
} // namespace usb::port

// the pull-up off, then 100 ms for the host to notice the detach
auto usb::disconnect() -> void {
    USBCTRL_REGS_CLEAR.sie_ctrl = hw::usbctrl::SieCtrl::PullupEn;
    time::delay(100'000);
}

extern "C" auto usb_control_irq_handler() -> void {
    using namespace usb::port;
    const auto status = USBCTRL_REGS.ints;
    if(status & hw::usbctrl::Interrupts::BusReset) {
        USBCTRL_REGS_CLEAR.sie_status = hw::usbctrl::SieStatus::BusReset;
        dev_addr                      = 0;
        USBCTRL_REGS.dev_addr_ctrl    = 0;
        ep0_state                     = Ep0State::Idle;
        usb::core::bus_reset();
    }
    if(status & hw::usbctrl::Interrupts::SetupReq) {
        USBCTRL_REGS_CLEAR.sie_status = hw::usbctrl::SieStatus::SetupRec;
        auto packet                   = usb::SetupPacket();
        noxx::memcpy(&packet, (const void*)USBCTRL_DPRAM.setup_packet, sizeof(packet));
        ep0_state = Ep0State::Idle;
        usb::core::setup(packet);
    }
    if(status & hw::usbctrl::Interrupts::BuffStatus) {
        const auto buf_status         = USBCTRL_REGS.buf_status;
        USBCTRL_REGS_CLEAR.buf_status = buf_status;

        if(buf_status & (1 << 0)) { // EP0 IN
            if(dev_addr != 0) {
                USBCTRL_REGS.dev_addr_ctrl = dev_addr;
                dev_addr                   = 0;
            }
            if(ep0_state == Ep0State::TxData) {
                ep0_in_resume();
            } else if(ep0_state == Ep0State::TxStatus) {
                ep0_state = Ep0State::Idle;
            }
        }
        if(buf_status & (1 << 1)) { // EP0 OUT
            if(ep0_state == Ep0State::TxData) {
                // status of the in data stage
                ep0_state = Ep0State::Idle;
            } else if(ep0_state == Ep0State::RxData) {
                const auto len   = USBCTRL_DPRAM.ep_buf_ctrl[0].out & hw::usbctrl::BufCtrl::LenMask;
                const auto space = ep0_out_buf.size() - ep0_out_len;
                const auto n     = noxx::min<usize>(len, space);
                noxx::memcpy(ep0_out_buf.data + ep0_out_len, USBCTRL_DPRAM.ep0_buf_a, n);
                ep0_out_len += n;
                if(ep0_out_len == ep0_out_buf.size() || len < max_packet) {
                    usb::core::ep0_received(ep0_out_len);
                } else {
                    ep0_out_arm((ep0_out_len / max_packet) % 2 == 0);
                }
            }
        }
        for(auto n = 1u; n <= max_ep; n += 1) {
            if(buf_status & (1u << (n * 2))) {
                usb::core::tx_done(u8(0x80 | n));
            }
            if(buf_status & (1u << (n * 2 + 1))) {
                usb::core::rx_ready(u8(n));
            }
        }
    }
}
