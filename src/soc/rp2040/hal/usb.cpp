#include <coop/ext-event.hpp>
#include <hal/usb.hpp>
#include <intrinsics.hpp>
#include <noxx/array.hpp>
#include <noxx/bits.hpp>
#include <noxx/macros/join.hpp>
#include <noxx/math.hpp>
#include <noxx/platform.hpp>
#include <usb/cdc.hpp>
#include <usb/desc.hpp>

#include "../hw/m0plus.hpp"
#include "../hw/nvic.hpp"
#include "../hw/resets.hpp"
#include "../hw/usbctrl-dpram.hpp"
#include "../hw/usbctrl.hpp"
#include "../system.hpp"
#include "usb.hpp"

#include <noxx/assert.hpp>

namespace usb {
namespace {
constexpr auto usbctrl_irq = u32(hw::nvic::IRQ::UsbCtrl);

enum class EP0State {
    Ready,
    ExpectTxDataStatusComp,
    ExpectTxDataComp,
    ExpectTxStatusComp,
    ExpectRxDataComp,
    ExpectRxStatusComp,
};

auto ep0_state  = EP0State::Ready;
auto configured = u8(0);
auto dev_addr   = u32(0);

auto event = Event::None;

auto push_event(const Event e) -> void {
    event = e;
    control_event.notify();
}

// DPRAM::epx_data offset per ep:dir
constexpr auto ep_offset(u32 ep, bool in) -> u32 {
    return ((ep - 1) * 2 + (in ? 0 : 1)) * 64;
}

// Descriptors
struct FullConfig {
    ConfigDescriptor              config;
    InterfaceDescriptor           intf0;
    cdc::HeaderDescriptor         cdc_header;
    cdc::CallManagementDescriptor cdc_call_mgmt;
    cdc::ACMDescriptor            cdc_acm;
    cdc::UnionDescriptor          cdc_union;
    EndpointDescriptor            ep1_in;
    InterfaceDescriptor           intf1;
    EndpointDescriptor            ep2_out;
    EndpointDescriptor            ep2_in;
} __attribute__((packed));

constexpr auto device_descriptor = DeviceDescriptor{
    .bLength            = sizeof(DeviceDescriptor),
    .bDescriptorType    = DescriptorType::Device,
    .bcdUSB             = 0x0110, // 1.1
    .bDeviceClass       = 2,      // CDC
    .bDeviceSubClass    = 0,
    .bDeviceProtocol    = 0,
    .bMaxPacketSize0    = 64,
    .idVendor           = 0x2E8A, // Raspberry Pi
    .idProduct          = 0x000A, // Pico CDC
    .bcdDevice          = 0x0100,
    .iManufacturer      = 1,
    .iProduct           = 2,
    .iSerialNumber      = 0,
    .bNumConfigurations = 1,
};

constexpr auto config_descriptor = FullConfig{
    .config = {
        .bLength             = sizeof(ConfigDescriptor),
        .bDescriptorType     = DescriptorType::Configuration,
        .wTotalLength        = sizeof(FullConfig),
        .bNumInterfaces      = 2,
        .bConfigurationValue = 1,
        .iConfiguration      = 0,
        .bmAttributes        = 0x80,
        .bMaxPower           = 250,
    },
    .intf0 = {
        .bLength            = sizeof(InterfaceDescriptor),
        .bDescriptorType    = DescriptorType::Interface,
        .bInterfaceNumber   = 0,
        .bAlternateSetting  = 0,
        .bNumEndpoints      = 1,
        .bInterfaceClass    = 2, // CDC Control
        .bInterfaceSubClass = 2, // ACM
        .bInterfaceProtocol = 0,
        .iInterface         = 0,
    },
    .cdc_header = {
        .bFunctionLength    = sizeof(cdc::HeaderDescriptor),
        .bDescriptorType    = DescriptorType::CS_Interface,
        .bDescriptorSubtype = cdc::DescriptorSubtype::Header,
        .bcdCDC             = 0x0110,
    },
    .cdc_call_mgmt = {
        .bFunctionLength    = sizeof(cdc::CallManagementDescriptor),
        .bDescriptorType    = DescriptorType::CS_Interface,
        .bDescriptorSubtype = cdc::DescriptorSubtype::CallManagement,
        .bmCapabilities     = 0,
        .bDataInterface     = 1,
    },
    .cdc_acm = {
        .bFunctionLength    = sizeof(cdc::ACMDescriptor),
        .bDescriptorType    = DescriptorType::CS_Interface,
        .bDescriptorSubtype = cdc::DescriptorSubtype::ACM,
        .bmCapabilities     = 0,
    },
    .cdc_union = {
        .bFunctionLength    = sizeof(cdc::UnionDescriptor),
        .bDescriptorType    = DescriptorType::CS_Interface,
        .bDescriptorSubtype = cdc::DescriptorSubtype::Union,
        .bMasterInterface   = 0,
        .bSlaveInterface0   = 1,
    },
    .ep1_in = {
        .bLength          = sizeof(EndpointDescriptor),
        .bDescriptorType  = DescriptorType::Endpoint,
        .bEndpointAddress = 0x81,
        .bmAttributes     = 3, // Interrupt
        .wMaxPacketSize   = 8,
        .bInterval        = 16,
    },
    .intf1 = {
        .bLength            = sizeof(InterfaceDescriptor),
        .bDescriptorType    = DescriptorType::Interface,
        .bInterfaceNumber   = 1,
        .bAlternateSetting  = 0,
        .bNumEndpoints      = 2,
        .bInterfaceClass    = 10, // CDC Data
        .bInterfaceSubClass = 0,
        .bInterfaceProtocol = 0,
        .iInterface         = 0,
    },
    .ep2_out = {
        .bLength          = sizeof(EndpointDescriptor),
        .bDescriptorType  = DescriptorType::Endpoint,
        .bEndpointAddress = 0x02,
        .bmAttributes     = 2, // Bulk
        .wMaxPacketSize   = 64,
        .bInterval        = 0,
    },
    .ep2_in = {
        .bLength          = sizeof(EndpointDescriptor),
        .bDescriptorType  = DescriptorType::Endpoint,
        .bEndpointAddress = 0x82,
        .bmAttributes     = 2, // Bulk
        .wMaxPacketSize   = 64,
        .bInterval        = 0,
    },
};

template <usize N>
constexpr auto make_string_desc(const char16_t (&str)[N]) -> noxx::Array<char16_t, N> {
    auto res = noxx::Array<char16_t, N>();
    res[0]   = (char16_t)(((u8)DescriptorType::String << 8) | (N * 2));
    for(auto i = usize(0); i < N - 1; i += 1) {
        res[i + 1] = str[i];
    }
    return res;
}

constexpr auto string0             = make_string_desc(u"\x0409"); // Language ID: US English
constexpr auto string_manufacturer = make_string_desc(u"mojyack");
constexpr auto string_product      = make_string_desc(u"re-pico CDC");

auto pid(const bool data1) -> u32 {
    return data1 ? hw::usbctrl::BufCtrl::Data1Pid : hw::usbctrl::BufCtrl::Data0Pid;
}

auto ep0_in_buf   = noxx::Span<const u8>{};
auto ep0_in_data1 = true;

auto ep0_in_resume() -> void {
    auto len = noxx::min<usize>(ep0_in_buf.size(), 64);
    noxx::memcpy(USBCTRL_DPRAM.ep0_buf_a, ep0_in_buf.data, len);
    USBCTRL_DPRAM.ep_buf_ctrl[0].in = COMBINE(hw::usbctrl::BufCtrl, ::Avail, ::Full) | pid(ep0_in_data1) | len;
    ep0_in_buf                      = ep0_in_buf.subspan(len);
    ep0_in_data1                    = !ep0_in_data1;
}

auto ep0_tx(const noxx::Span<const u8> buf, const bool data1 = true) -> void {
    ep0_in_buf   = buf;
    ep0_in_data1 = data1;
    ep0_in_resume();
}

auto ep0_stall() -> void {
    USBCTRL_DPRAM.ep_buf_ctrl[0].in  = hw::usbctrl::BufCtrl::Stall;
    USBCTRL_DPRAM.ep_buf_ctrl[0].out = hw::usbctrl::BufCtrl::Stall;
    ep0_state                        = EP0State::Ready;
}

// ep2
constexpr auto rx_buf_size = usize(256);
constexpr auto tx_buf_size = usize(256);

auto          rx_buf  = noxx::Array<volatile u8, rx_buf_size>();
volatile auto rx_head = usize(0);
volatile auto rx_tail = usize(0);

auto          tx_buf  = noxx::Array<volatile u8, tx_buf_size>();
volatile auto tx_head = usize(0);
volatile auto tx_tail = usize(0);

auto ep2_in_data1  = false;
auto ep2_out_data1 = false;
auto ep2_out_armed = false; // a rx buffer is given to the controller

// receive the next packet only when rx_buf can hold it, the host is NAKed meanwhile
auto ep2_out_rearm() -> void {
    const auto used = (rx_head - rx_tail + rx_buf_size) % rx_buf_size;
    if(ep2_out_armed || rx_buf_size - 1 - used < 64) {
        return;
    }
    USBCTRL_DPRAM.ep_buf_ctrl[2].out = hw::usbctrl::BufCtrl::Avail | pid(ep2_out_data1) | 64;
    ep2_out_data1                    = !ep2_out_data1;
    ep2_out_armed                    = true;
}

auto ep2_in_resume() -> void {
    auto chunk = usize(0);
    while(tx_tail != tx_head && chunk < 64) {
        USBCTRL_DPRAM.epx_data[ep_offset(2, true) + chunk] = tx_buf[tx_tail];
        tx_tail                                            = (tx_tail + 1) % tx_buf_size;
        chunk += 1;
    }
    if(chunk > 0) {
        USBCTRL_DPRAM.ep_buf_ctrl[2].in = COMBINE(hw::usbctrl::BufCtrl, ::Avail, ::Full) | pid(ep2_in_data1) | chunk;
        ep2_in_data1                    = !ep2_in_data1;
    }
    write_event.notify();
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
} // namespace usb

auto usb_control_irq_handler() -> void {
    using namespace usb;
    const auto status = USBCTRL_REGS.ints;
    if(status & hw::usbctrl::Interrupts::BusReset) {
        USBCTRL_REGS_CLEAR.sie_status = hw::usbctrl::SieStatus::BusReset;
        if(configured != 0) {
            push_event(Event::Deconfigured);
        }
        dev_addr                   = 0;
        configured                 = 0;
        USBCTRL_REGS.dev_addr_ctrl = 0;
    }
    if(status & hw::usbctrl::Interrupts::SetupReq) {
        USBCTRL_REGS_CLEAR.sie_status = hw::usbctrl::SieStatus::SetupRec;
        const auto setup              = (const SetupPacket*)USBCTRL_DPRAM.setup_packet;
        ep0_state                     = EP0State::Ready;

        if(setup->bmRequestType == SetupPacket::RequestType::DeviceToHost && setup->bRequest == (u8)SetupPacket::Request::GetDescriptor) {
            auto desc = noxx::Span<const u8>();
            switch(setup->wValue >> 8) {
            case usb::DescriptorType::Device:
                desc = noxx::as_span(device_descriptor);
                break;
            case usb::DescriptorType::Configuration:
                desc = noxx::as_span(config_descriptor);
                break;
            case usb::DescriptorType::String:
                switch(setup->wValue & 0xFF) {
                case 0:
                    desc = noxx::as_span(string0);
                    break;
                case 1:
                    desc = noxx::as_span(string_manufacturer);
                    break;
                case 2:
                    desc = noxx::as_span(string_product);
                    break;
                }
                break;
            }
            if(!desc.valid()) {
                ep0_stall();
                return;
            }
            ep0_tx({desc.data, noxx::min<usize>(desc.size(), setup->wLength)});
            // Queue OUT buffer for Status Stage
            USBCTRL_DPRAM.ep_buf_ctrl[0].out = COMBINE(hw::usbctrl::BufCtrl, ::Avail, ::Data1Pid) | 64;
            ep0_state                        = EP0State::ExpectTxDataStatusComp;
        } else if(setup->bmRequestType == SetupPacket::RequestType::HostToDevice && setup->bRequest == (u8)SetupPacket::Request::SetAddress) {
            dev_addr = setup->wValue;
            ep0_tx({});
            ep0_state = EP0State::ExpectRxStatusComp;
        } else if(setup->bmRequestType == SetupPacket::RequestType::HostToDevice && setup->bRequest == (u8)SetupPacket::Request::SetConfiguration) {
            const auto new_config = setup->wValue & 0xFF;
            if(configured != 0) {
                // finish previous config
                configured = 0;
                push_event(Event::Deconfigured);
            }
            if(new_config != 0) {
                if(new_config != 1) {
                    // we have only one config
                    ep0_stall();
                    return;
                }

                // setup endpoints
                ep2_in_data1  = false;
                ep2_out_data1 = false;

                constexpr auto epx_data_base = __builtin_offsetof(hw::usbctrl::DPRAM, epx_data);

                USBCTRL_REGS.int_ep_ctrl         = (1 << 1) | (1 << 2);
                USBCTRL_DPRAM.ep_ctrl[1 - 1].in  = COMBINE(hw::usbctrl::EpCtrl, ::Enable, ::InterruptPerBuffer, ::BufferType.Interrupt, ::BufferOffset(epx_data_base + ep_offset(1, true)));
                USBCTRL_DPRAM.ep_ctrl[2 - 1].in  = COMBINE(hw::usbctrl::EpCtrl, ::Enable, ::InterruptPerBuffer, ::BufferType.Bulk, ::BufferOffset(epx_data_base + ep_offset(2, true)));
                USBCTRL_DPRAM.ep_ctrl[2 - 1].out = COMBINE(hw::usbctrl::EpCtrl, ::Enable, ::InterruptPerBuffer, ::BufferType.Bulk, ::BufferOffset(epx_data_base + ep_offset(2, false)));

                ep2_out_armed = false;
                ep2_out_rearm();

                // notify user
                configured = new_config;
                push_event(Event::Configured);
            }
            ep0_tx({});
            ep0_state = EP0State::ExpectRxStatusComp;
        } else if(setup->bmRequestType == SetupPacket::RequestType::HostToClassInterface && setup->bRequest == (u8)cdc::Request::SetLineCoding) {
            // Queue OUT buffer for Data Stage
            USBCTRL_DPRAM.ep_buf_ctrl[0].out = COMBINE(hw::usbctrl::BufCtrl, ::Avail, ::Data1Pid) | 64;
            ep0_state                        = EP0State::ExpectRxDataComp;
        } else if(setup->bmRequestType == SetupPacket::RequestType::HostToClassInterface && setup->bRequest == (u8)cdc::Request::SetControlLineState) {
            ep0_tx({});
            ep0_state = EP0State::ExpectRxStatusComp;
        } else {
            ep0_tx({});
            ep0_state = EP0State::ExpectRxStatusComp;
        }
    }
    if(status & hw::usbctrl::Interrupts::BuffStatus) {
        const auto buf_status         = USBCTRL_REGS.buf_status;
        USBCTRL_REGS_CLEAR.buf_status = buf_status;

        if(buf_status & (1 << 0)) { // EP0 IN
            if(dev_addr != 0) {
                USBCTRL_REGS.dev_addr_ctrl = dev_addr;
                dev_addr                   = 0;
            }
            if(ep0_in_buf.size() > 0) {
                ep0_in_resume();
            } else {
                if(ep0_state == EP0State::ExpectTxDataStatusComp) {
                    ep0_state = EP0State::ExpectTxStatusComp;
                } else if(ep0_state == EP0State::ExpectTxDataComp) {
                    ep0_state = EP0State::Ready;
                } else if(ep0_state == EP0State::ExpectRxStatusComp) {
                    ep0_state = EP0State::Ready;
                }
            }
        }
        if(buf_status & (1 << 1)) { // EP0 OUT
            if(ep0_state == EP0State::ExpectTxDataStatusComp) {
                ep0_state = EP0State::ExpectTxDataComp;
            } else if(ep0_state == EP0State::ExpectTxStatusComp) {
                ep0_state = EP0State::Ready;
            } else if(ep0_state == EP0State::ExpectRxDataComp) {
                ep0_tx({}); // Queue IN buffer for Status Stage
                ep0_state = EP0State::ExpectRxStatusComp;
            }
        }
        if(buf_status & (1 << 5)) { // EP2 OUT
            const auto len = USBCTRL_DPRAM.ep_buf_ctrl[2].out & hw::usbctrl::BufCtrl::LenMask;
            // ep2_out_rearm() made sure the packet fits
            for(auto i = 0u; i < len; i += 1) {
                rx_buf[rx_head] = USBCTRL_DPRAM.epx_data[ep_offset(2, false) + i];
                rx_head         = (rx_head + 1) % rx_buf_size;
            }
            ep2_out_armed = false;
            ep2_out_rearm();
            read_event.notify();
        }
        if(buf_status & (1 << 4)) { // EP2 IN
            ep2_in_resume();
        }
    }
}

namespace usb {

auto read(noxx::Span<u8> buf) -> usize {
    auto n = usize(0);
    while(rx_head != rx_tail && n < buf.size()) {
        __disable_irq();
        buf[n]  = rx_buf[rx_tail];
        rx_tail = (rx_tail + 1) % rx_buf_size;
        __enable_irq();
        n += 1;
    }
    if(n > 0 && configured != 0) {
        __disable_irq();
        ep2_out_rearm();
        __enable_irq();
    }
    return n;
}

auto write(noxx::Span<const u8> buf) -> usize {
    auto n = usize(0);
    while(n < buf.size()) {
        __disable_irq();
        const auto next = (tx_head + 1) % tx_buf_size;
        if(next == tx_tail) {
            __enable_irq();
            break;
        }
        tx_buf[tx_head] = buf[n];
        tx_head         = next;
        n += 1;
        __enable_irq();
    }

    __disable_irq();
    if(configured && !(USBCTRL_DPRAM.ep_buf_ctrl[2].in & hw::usbctrl::BufCtrl::Full)) {
        ep2_in_resume();
    }
    __enable_irq();

    return n;
}

auto current_config() -> u8 {
    return configured;
}

auto disconnect() -> void {
    USBCTRL_REGS_CLEAR.sie_ctrl = hw::usbctrl::SieCtrl::PullupEn;
}

auto read_available() -> bool {
    return rx_head != rx_tail;
}

auto write_available() -> bool {
    if(!configured) {
        return false;
    }
    __disable_irq();
    const auto ready = ((tx_head + 1) % tx_buf_size) != tx_tail;
    __enable_irq();
    return ready;
}

auto event_available() -> bool {
    return event != Event::None;
}

auto pop_event() -> Event {
    return noxx::exchange(event, Event::None);
}
} // namespace usb
