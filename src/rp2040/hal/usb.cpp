#include <coop/ext-event.hpp>
#include <hal/usb.hpp>
#include <intrinsics.hpp>
#include <noxx/array.hpp>
#include <noxx/bits.hpp>
#include <noxx/math.hpp>
#include <usb/cdc.hpp>
#include <usb/desc.hpp>

#include "../hw/m0plus.hpp"
#include "../hw/nvic.hpp"
#include "../hw/resets.hpp"
#include "../hw/usbctrl-dpram.hpp"
#include "../hw/usbctrl.hpp"
#include "../system.hpp"

#include <noxx/assert.hpp>

namespace usb {
namespace {
constexpr auto usbctrl_irq = u32(hw::nvic::IRQ::UsbCtrl);
constexpr auto rx_buf_size = usize(256);
constexpr auto tx_buf_size = usize(256);

auto          rx_buf  = noxx::Array<volatile u8, rx_buf_size>();
volatile auto rx_head = usize(0);
volatile auto rx_tail = usize(0);

auto          tx_buf  = noxx::Array<volatile u8, tx_buf_size>();
volatile auto tx_head = usize(0);
volatile auto tx_tail = usize(0);

auto configured = false;
auto dev_addr   = u32(0);

constexpr auto dpram_epx_base = u32(0x180);
constexpr auto ep1_in_offset  = u32(0x180);
constexpr auto ep2_in_offset  = u32(0x1C0);
constexpr auto ep2_out_offset = u32(0x200);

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
    for(auto i = usize(0); i < N - 1; ++i) {
        res[i + 1] = str[i];
    }
    return res;
}

constexpr auto string0             = make_string_desc(u"\x0409"); // Language ID: US English
constexpr auto string_manufacturer = make_string_desc(u"mojyack");
constexpr auto string_product      = make_string_desc(u"re-pico CDC");

auto ep0_tx(noxx::Span<const u8> buf, bool data1 = true) -> void {
    auto len = noxx::min<usize>(buf.size(), 64);
    for(auto i = usize(0); i < len; ++i) {
        USBCTRL_DPRAM.ep0_buf_a[i] = buf[i];
    }
    USBCTRL_DPRAM.ep_buf_ctrl[0].in = hw::usbctrl::BufCtrl::Avail | hw::usbctrl::BufCtrl::Full | (data1 ? hw::usbctrl::BufCtrl::Data1Pid : hw::usbctrl::BufCtrl::Data0Pid) | len;
}

auto ep0_stall() -> void {
    USBCTRL_DPRAM.ep_buf_ctrl[0].in  = hw::usbctrl::BufCtrl::Stall;
    USBCTRL_DPRAM.ep_buf_ctrl[0].out = hw::usbctrl::BufCtrl::Stall;
}

} // namespace

auto init() -> void {
    unreset(hw::resets::ResetNum::USBControl);

    for(auto i = 0u; i < sizeof(hw::usbctrl::Dpram); ++i) {
        ((volatile u8*)&USBCTRL_DPRAM)[i] = 0;
    }

    USBCTRL_REGS.muxing = hw::usbctrl::Muxing::ToPhy | hw::usbctrl::Muxing::Softcon;
    USBCTRL_REGS.pwr    = hw::usbctrl::Pwr::VbusEn | hw::usbctrl::Pwr::VbusDetect | hw::usbctrl::Pwr::OvercurrDetect;

    USBCTRL_REGS.main_ctrl = hw::usbctrl::MainControl::ControllerEn;
    USBCTRL_REGS.sie_ctrl  = hw::usbctrl::SieCtrl::Ep0Int1Buf | hw::usbctrl::SieCtrl::PullupEn;

    USBCTRL_REGS.inte           = hw::usbctrl::Interrupts::BuffStatus | hw::usbctrl::Interrupts::SetupReq | hw::usbctrl::Interrupts::BusReset;
    M0PLUS_REGS.nvic_set_enable = 1 << usbctrl_irq;
}

auto deinit() -> void {
    M0PLUS_REGS.nvic_clear_enable = 1 << usbctrl_irq;
}

auto usb_control_irq_handler() -> void {
    const auto status = USBCTRL_REGS.ints;
    if(status & hw::usbctrl::Interrupts::BusReset) {
        USBCTRL_REGS_CLEAR.sie_status = hw::usbctrl::SieStatus::BusReset;
        dev_addr                      = 0;
        configured                    = false;
        USBCTRL_REGS.dev_addr_ctrl    = 0;
    }
    if(status & hw::usbctrl::Interrupts::SetupReq) {
        USBCTRL_REGS_CLEAR.sie_status = hw::usbctrl::SieStatus::SetupRec;
        const auto setup              = (const SetupPacket*)USBCTRL_DPRAM.setup_packet;

        if(setup->bmRequestType == SetupPacket::RequestType::DeviceToHost && setup->bRequest == (u8)SetupPacket::Request::GetDescriptor) {
            if((setup->wValue >> 8) == 1) { // Device
                auto len = noxx::min<u16>(sizeof(device_descriptor), setup->wLength);
                ep0_tx({(const u8*)&device_descriptor, (usize)len});
            } else if((setup->wValue >> 8) == 2) { // Config
                auto len = noxx::min<u16>(sizeof(config_descriptor), setup->wLength);
                ep0_tx({(const u8*)&config_descriptor, (usize)len});
            } else if((setup->wValue >> 8) == 3) { // String
                if((setup->wValue & 0xFF) == 0) {
                    ep0_tx({(const u8*)string0.data, noxx::min<usize>(sizeof(string0), setup->wLength)});
                } else if((setup->wValue & 0xFF) == 1) {
                    ep0_tx({(const u8*)string_manufacturer.data, noxx::min<usize>(sizeof(string_manufacturer), setup->wLength)});
                } else if((setup->wValue & 0xFF) == 2) {
                    ep0_tx({(const u8*)string_product.data, noxx::min<usize>(sizeof(string_product), setup->wLength)});
                } else {
                    ep0_stall();
                }
            } else {
                ep0_stall();
            }
        } else if(setup->bmRequestType == SetupPacket::RequestType::HostToDevice && setup->bRequest == (u8)SetupPacket::Request::SetAddress) {
            dev_addr = setup->wValue;
            ep0_tx({});
        } else if(setup->bmRequestType == SetupPacket::RequestType::HostToDevice && setup->bRequest == (u8)SetupPacket::Request::SetConfiguration) {
            configured = true;
            ep0_tx({});

            USBCTRL_REGS.int_ep_ctrl         = (1 << 1) | (1 << 2);
            USBCTRL_DPRAM.ep_ctrl[1 - 1].in  = hw::usbctrl::EpCtrl::Enable | hw::usbctrl::EpCtrl::InterruptPerBuffer | hw::usbctrl::EpCtrl::BufferTypeInterrupt | ep1_in_offset;
            USBCTRL_DPRAM.ep_ctrl[2 - 1].in  = hw::usbctrl::EpCtrl::Enable | hw::usbctrl::EpCtrl::InterruptPerBuffer | hw::usbctrl::EpCtrl::BufferTypeBulk | ep2_in_offset;
            USBCTRL_DPRAM.ep_ctrl[2 - 1].out = hw::usbctrl::EpCtrl::Enable | hw::usbctrl::EpCtrl::InterruptPerBuffer | hw::usbctrl::EpCtrl::BufferTypeBulk | ep2_out_offset;

            USBCTRL_DPRAM.ep_buf_ctrl[2].out = hw::usbctrl::BufCtrl::Avail | hw::usbctrl::BufCtrl::Data0Pid | 64;
        } else if(setup->bmRequestType == SetupPacket::RequestType::HostToClassInterface && setup->bRequest == (u8)cdc::Request::SetLineCoding) {
            ep0_tx({});
        } else if(setup->bmRequestType == SetupPacket::RequestType::HostToClassInterface && setup->bRequest == (u8)cdc::Request::SetControlLineState) {
            ep0_tx({});
        } else {
            ep0_tx({});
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
        }
        if(buf_status & (1 << 5)) { // EP2 OUT
            const auto len = USBCTRL_DPRAM.ep_buf_ctrl[2].out & hw::usbctrl::BufCtrl::LenMask;
            for(auto i = 0u; i < len; ++i) {
                const auto c    = USBCTRL_DPRAM.epx_data[ep2_out_offset - dpram_epx_base + i];
                const auto next = (rx_head + 1) % rx_buf_size;
                if(next != rx_tail) {
                    rx_buf[rx_head] = c;
                    rx_head         = next;
                }
            }
            const auto data1                 = (USBCTRL_DPRAM.ep_buf_ctrl[2].out & hw::usbctrl::BufCtrl::Data1Pid) != 0;
            USBCTRL_DPRAM.ep_buf_ctrl[2].out = hw::usbctrl::BufCtrl::Avail | (data1 ? hw::usbctrl::BufCtrl::Data0Pid : hw::usbctrl::BufCtrl::Data1Pid) | 64;
            read_event.notify();
        }
        if(buf_status & (1 << 4)) { // EP2 IN
            static auto data1 = false;
            auto        chunk = usize(0);
            while(tx_tail != tx_head && chunk < 64) {
                USBCTRL_DPRAM.epx_data[ep2_in_offset - dpram_epx_base + chunk] = tx_buf[tx_tail];
                tx_tail                                                        = (tx_tail + 1) % tx_buf_size;
                chunk += 1;
            }
            if(chunk > 0) {
                data1                           = !data1;
                USBCTRL_DPRAM.ep_buf_ctrl[2].in = hw::usbctrl::BufCtrl::Avail | hw::usbctrl::BufCtrl::Full | (data1 ? hw::usbctrl::BufCtrl::Data1Pid : hw::usbctrl::BufCtrl::Data0Pid) | chunk;
            }
            write_event.notify();
        }
    }
}

auto read(noxx::Span<u8> buf) -> usize {
    auto n = usize(0);
    while(rx_head != rx_tail && n < buf.size()) {
        __disable_irq();
        buf[n]  = rx_buf[rx_tail];
        rx_tail = (rx_tail + 1) % rx_buf_size;
        __enable_irq();
        n += 1;
    }
    return n;
}

auto write(noxx::Span<const u8> buf) -> usize {
    if(!configured) {
        return 0;
    }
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
        static auto data1 = false;
        auto        chunk = usize(0);
        while(tx_tail != tx_head && chunk < 64) {
            USBCTRL_DPRAM.epx_data[ep2_in_offset - dpram_epx_base + chunk] = tx_buf[tx_tail];
            tx_tail                                                        = (tx_tail + 1) % tx_buf_size;
            chunk += 1;
        }
        if(chunk > 0) {
            data1                           = !data1;
            USBCTRL_DPRAM.ep_buf_ctrl[2].in = hw::usbctrl::BufCtrl::Avail | hw::usbctrl::BufCtrl::Full | (data1 ? hw::usbctrl::BufCtrl::Data1Pid : hw::usbctrl::BufCtrl::Data0Pid) | chunk;
        }
    }
    __enable_irq();

    return n;
}

auto read_available() -> bool {
    return rx_head != rx_tail;
}

auto write_available() -> bool {
    if(!configured) return false;
    __disable_irq();
    const auto ready = ((tx_head + 1) % tx_buf_size) != tx_tail;
    __enable_irq();
    return ready;
}

auto is_configured() -> bool {
    return configured;
}
} // namespace usb
