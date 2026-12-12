#include <coop/ext-event.hpp>
#include <hal/usb.hpp>
#include <noxx/array.hpp>
#include <noxx/math.hpp>
#include <noxx/platform.hpp>

#include "cdc.hpp"
#include "desc.hpp"
#include "hid.hpp"
#include "port.hpp"

namespace usb {
namespace {
// endpoints, the same on every soc
namespace ep {
constexpr auto cdc_notify = u8(0x81);
constexpr auto cdc_out    = u8(0x02);
constexpr auto cdc_in     = u8(0x82);
constexpr auto hid_in     = u8(0x83);
} // namespace ep

constexpr auto ep0_size    = 64;
constexpr auto bulk_size   = 64;
constexpr auto notify_size = 8;
constexpr auto hid_size    = 64;

struct Interface {
    enum : u8 {
#if CONFIG_USB_CDC
        CdcControl,
        CdcData,
#endif
#if CONFIG_USB_HID
        Hid,
#endif
        Count,
    };
};

struct String {
    enum : u8 {
        Language,
        Manufacturer,
        Product,
        Serial,
    };
};

// descriptors
struct FullConfig {
    ConfigDescriptor config;
#if CONFIG_USB_CDC
    InterfaceAssociationDescriptor cdc_iad;
    InterfaceDescriptor            cdc_control;
    cdc::HeaderDescriptor          cdc_header;
    cdc::CallManagementDescriptor  cdc_call_mgmt;
    cdc::ACMDescriptor             cdc_acm;
    cdc::UnionDescriptor           cdc_union;
    EndpointDescriptor             cdc_notify;
    InterfaceDescriptor            cdc_data;
    EndpointDescriptor             cdc_out;
    EndpointDescriptor             cdc_in;
#endif
#if CONFIG_USB_HID
    InterfaceDescriptor hid;
    hid::HidDescriptor  hid_desc;
    EndpointDescriptor  hid_in;
#endif
} __attribute__((packed));

constexpr auto device_descriptor = DeviceDescriptor{
    .bLength            = sizeof(DeviceDescriptor),
    .bDescriptorType    = DescriptorType::Device,
    .bcdUSB             = 0x0110, // 1.1
    .bDeviceClass       = 0xef,   // miscellaneous: interface association descriptors
    .bDeviceSubClass    = 2,
    .bDeviceProtocol    = 1,
    .bMaxPacketSize0    = ep0_size,
    .idVendor           = CONFIG_USB_VID,
    .idProduct          = CONFIG_USB_PID,
    .bcdDevice          = 0x0100,
    .iManufacturer      = String::Manufacturer,
    .iProduct           = String::Product,
    .iSerialNumber      = CONFIG_USB_SERIAL ? String::Serial : 0,
    .bNumConfigurations = 1,
};

constexpr auto endpoint(const u8 address, const u8 attributes, const u16 max_packet, const u8 interval) -> EndpointDescriptor {
    return {
        .bLength          = sizeof(EndpointDescriptor),
        .bDescriptorType  = DescriptorType::Endpoint,
        .bEndpointAddress = address,
        .bmAttributes     = attributes,
        .wMaxPacketSize   = max_packet,
        .bInterval        = interval,
    };
}

constexpr auto attr_bulk      = u8(2);
constexpr auto attr_interrupt = u8(3);

// not const: the length of the hid report descriptor comes from the app
auto config_descriptor = FullConfig{
    .config = {
        .bLength             = sizeof(ConfigDescriptor),
        .bDescriptorType     = DescriptorType::Configuration,
        .wTotalLength        = sizeof(FullConfig),
        .bNumInterfaces      = Interface::Count,
        .bConfigurationValue = 1,
        .iConfiguration      = 0,
        .bmAttributes        = 0x80, // bus powered
        .bMaxPower           = 50,   // 100 mA
    },
#if CONFIG_USB_CDC
    .cdc_iad = {
        .bLength           = sizeof(InterfaceAssociationDescriptor),
        .bDescriptorType   = DescriptorType::IAD,
        .bFirstInterface   = Interface::CdcControl,
        .bInterfaceCount   = 2,
        .bFunctionClass    = 2, // CDC
        .bFunctionSubClass = 2, // ACM
        .bFunctionProtocol = 0,
        .iFunction         = 0,
    },
    .cdc_control = {
        .bLength            = sizeof(InterfaceDescriptor),
        .bDescriptorType    = DescriptorType::Interface,
        .bInterfaceNumber   = Interface::CdcControl,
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
        .bDataInterface     = Interface::CdcData,
    },
    .cdc_acm = {
        .bFunctionLength    = sizeof(cdc::ACMDescriptor),
        .bDescriptorType    = DescriptorType::CS_Interface,
        .bDescriptorSubtype = cdc::DescriptorSubtype::ACM,
        .bmCapabilities     = 2, // line coding and control line state requests
    },
    .cdc_union = {
        .bFunctionLength    = sizeof(cdc::UnionDescriptor),
        .bDescriptorType    = DescriptorType::CS_Interface,
        .bDescriptorSubtype = cdc::DescriptorSubtype::Union,
        .bMasterInterface   = Interface::CdcControl,
        .bSlaveInterface0   = Interface::CdcData,
    },
    .cdc_notify = endpoint(ep::cdc_notify, attr_interrupt, notify_size, 16),
    .cdc_data   = {
        .bLength            = sizeof(InterfaceDescriptor),
        .bDescriptorType    = DescriptorType::Interface,
        .bInterfaceNumber   = Interface::CdcData,
        .bAlternateSetting  = 0,
        .bNumEndpoints      = 2,
        .bInterfaceClass    = 10, // CDC Data
        .bInterfaceSubClass = 0,
        .bInterfaceProtocol = 0,
        .iInterface         = 0,
    },
    .cdc_out = endpoint(ep::cdc_out, attr_bulk, bulk_size, 0),
    .cdc_in  = endpoint(ep::cdc_in, attr_bulk, bulk_size, 0),
#endif
#if CONFIG_USB_HID
    .hid = {
        .bLength            = sizeof(InterfaceDescriptor),
        .bDescriptorType    = DescriptorType::Interface,
        .bInterfaceNumber   = Interface::Hid,
        .bAlternateSetting  = 0,
        .bNumEndpoints      = 1,
        .bInterfaceClass    = 3, // HID
        .bInterfaceSubClass = 0, // no boot interface
        .bInterfaceProtocol = 0,
        .iInterface         = 0,
    },
    .hid_desc = {
        .bLength               = sizeof(hid::HidDescriptor),
        .bDescriptorType       = hid::DescriptorType::Hid,
        .bcdHID                = 0x0111,
        .bCountryCode          = 0,
        .bNumDescriptors       = 1,
        .bReportDescriptorType = hid::DescriptorType::Report,
        .wDescriptorLength     = 0, // init()
    },
    .hid_in = endpoint(ep::hid_in, attr_interrupt, hid_size, 1),
#endif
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

constexpr auto string_language     = make_string_desc(u"\x0409"); // US English
constexpr auto string_manufacturer = make_string_desc(u"" CONFIG_USB_MANUFACTURER);
constexpr auto string_product      = make_string_desc(u"" CONFIG_USB_PRODUCT);
#if CONFIG_USB_SERIAL
// header + the app's string (init())
auto string_serial = noxx::Array<char16_t, 1 + serial_number_max>();
#endif

template <class T>
auto bytes(const T& obj) -> noxx::Span<const u8> {
    return {(const u8*)&obj, sizeof(T)};
}

// state
auto configured = u8(0);
auto event      = Event::None;

auto push_event(const Event e) -> void {
    event = e;
    control_event.notify();
}

// ep0
enum class Ep0Out : u8 {
    None,
    LineCoding,
    HidReport,
};

alignas(4) auto ep0_buf = noxx::Array<u8, ep0_size>();
auto ep0_out            = Ep0Out::None;
auto ep0_setup          = SetupPacket();

#if CONFIG_USB_CDC
// cdc
constexpr auto rx_buf_size = usize(512);
constexpr auto tx_buf_size = usize(512);

auto          rx_buf     = noxx::Array<u8, rx_buf_size>();
volatile auto rx_head    = usize(0); // written by the interrupt
volatile auto rx_tail    = usize(0);
volatile auto rx_pending = false; // a packet waits in the controller (no room in rx_buf)

auto          tx_buf       = noxx::Array<u8, tx_buf_size>();
volatile auto tx_head      = usize(0);
volatile auto tx_tail      = usize(0);
volatile auto tx_busy      = false;
volatile auto tx_last_full = false; // the last packet was full, the transfer needs a short one

// 115200 8N1, only reported back
auto line_coding = noxx::to_array<u8>({0x00, 0xc2, 0x01, 0x00, 0, 0, 8});

auto rx_free() -> usize {
    return rx_buf_size - 1 - (rx_head - rx_tail + rx_buf_size) % rx_buf_size;
}

// interrupt or locked
auto rx_take() -> void {
    if(rx_free() < bulk_size) {
        rx_pending = true;
        return;
    }
    rx_pending        = false;
    auto       packet = noxx::Array<u8, bulk_size>::uninit();
    const auto len    = port::ep_read(ep::cdc_out, {packet.data, packet.size()});
    auto       head   = usize(rx_head);
    for(auto i = usize(0); i < len; i += 1) {
        rx_buf[head] = packet[i];
        head         = (head + 1) % rx_buf_size;
    }
    rx_head = head;
    read_event.notify();
}

// interrupt or locked
auto tx_kick() -> void {
    if(tx_busy || configured == 0) {
        return;
    }
    auto packet = noxx::Array<u8, bulk_size>::uninit();
    auto len    = usize(0);
    while(tx_tail != tx_head && len < bulk_size) {
        packet[len] = tx_buf[tx_tail];
        tx_tail     = (tx_tail + 1) % tx_buf_size;
        len += 1;
    }
    if(len == 0 && !tx_last_full) {
        return;
    }
    // a transfer ends with a short packet: the host's cdc-acm reads in larger urbs and would keep a
    // full last packet until the next write
    port::ep_write(ep::cdc_in, {packet.data, len});
    tx_busy      = true;
    tx_last_full = len == bulk_size;
}
#endif

#if CONFIG_USB_HID
volatile auto hid_busy = false;
#endif

auto reset_functions() -> void {
#if CONFIG_USB_CDC
    rx_pending   = false;
    tx_busy      = false;
    tx_last_full = false;
#endif
#if CONFIG_USB_HID
    hid_busy = false;
#endif
}

auto reply(const noxx::Span<const u8> data) -> void {
    const auto len = noxx::min<usize>(data.size(), ep0_setup.wLength);
    if(ep0_setup.wLength == 0) {
        port::ep0_ack();
        return;
    }
    port::ep0_reply({data.data, len}, len < ep0_setup.wLength && len % ep0_size == 0);
}

auto receive(const Ep0Out out) -> void {
    if(ep0_setup.wLength == 0 || ep0_setup.wLength > ep0_size) {
        port::ep0_stall();
        return;
    }
    ep0_out = out;
    port::ep0_receive({ep0_buf.data, ep0_setup.wLength});
}

auto get_descriptor() -> noxx::Span<const u8> {
    const auto index = u8(ep0_setup.wValue & 0xff);
    switch(ep0_setup.wValue >> 8) {
    case DescriptorType::Device:
        return bytes(device_descriptor);
    case DescriptorType::Configuration:
        return bytes(config_descriptor);
    case DescriptorType::String:
        switch(index) {
        case String::Language:
            return bytes(string_language);
        case String::Manufacturer:
            return bytes(string_manufacturer);
        case String::Product:
            return bytes(string_product);
#if CONFIG_USB_SERIAL
        case String::Serial:
            return {(const u8*)string_serial.data, usize(string_serial[0] & 0xff)};
#endif
        }
        break;
#if CONFIG_USB_HID
    case hid::DescriptorType::Hid:
        return bytes(config_descriptor.hid_desc);
    case hid::DescriptorType::Report:
        return hid::report_descriptor();
#endif
    }
    return {};
}

auto set_configuration(const u8 value) -> bool {
    if(value > 1) {
        return false;
    }
    if(configured != 0) {
        configured = 0;
        push_event(Event::Deconfigured);
    }
    if(value == 0) {
        return true;
    }
    reset_functions();
#if CONFIG_USB_CDC
    port::ep_open(ep::cdc_notify, port::EpType::Interrupt, notify_size);
    port::ep_open(ep::cdc_out, port::EpType::Bulk, bulk_size);
    port::ep_open(ep::cdc_in, port::EpType::Bulk, bulk_size);
#endif
#if CONFIG_USB_HID
    port::ep_open(ep::hid_in, port::EpType::Interrupt, hid_size);
#endif
    configured = value;
    push_event(Event::Configured);
#if CONFIG_USB_CDC
    tx_kick();
    write_event.notify();
#endif
#if CONFIG_USB_HID
    hid::send_event.notify();
#endif
    return true;
}

auto standard_request() -> void {
    using Request = SetupPacket::Request;
    switch(ep0_setup.bRequest) {
    case Request::GetDescriptor: {
        const auto desc = get_descriptor();
        if(!desc.valid()) {
            port::ep0_stall();
            return;
        }
        reply(desc);
    } break;
    case Request::SetAddress:
        port::set_address(u8(ep0_setup.wValue & 0x7f));
        port::ep0_ack();
        break;
    case Request::SetConfiguration:
        if(!set_configuration(u8(ep0_setup.wValue & 0xff))) {
            port::ep0_stall();
            return;
        }
        port::ep0_ack();
        break;
    case Request::GetConfiguration:
        ep0_buf[0] = configured;
        reply({ep0_buf.data, 1});
        break;
    case Request::GetStatus:
        ep0_buf[0] = 0;
        ep0_buf[1] = 0;
        reply({ep0_buf.data, 2});
        break;
    case Request::GetInterface:
        ep0_buf[0] = 0;
        reply({ep0_buf.data, 1});
        break;
    case Request::SetInterface:
    case Request::ClearFeature:
    case Request::SetFeature:
        port::ep0_ack();
        break;
    default:
        port::ep0_stall();
        break;
    }
}

auto class_request() -> void {
    const auto interface = u8(ep0_setup.wIndex & 0xff);
#if CONFIG_USB_CDC
    if(interface == Interface::CdcControl) {
        switch(ep0_setup.bRequest) {
        case cdc::Request::SetLineCoding:
            receive(Ep0Out::LineCoding);
            return;
        case cdc::Request::GetLineCoding:
            reply({line_coding.data, line_coding.size()});
            return;
        case cdc::Request::SetControlLineState:
            port::ep0_ack();
            return;
        }
    }
#endif
#if CONFIG_USB_HID
    if(interface == Interface::Hid) {
        switch(ep0_setup.bRequest) {
        case hid::Request::GetReport: {
            const auto len = hid::get_report(u8(ep0_setup.wValue >> 8), u8(ep0_setup.wValue & 0xff), {ep0_buf.data, ep0_buf.size()});
            if(len == 0) {
                break;
            }
            reply({ep0_buf.data, len});
        }
            return;
        case hid::Request::SetReport:
            receive(Ep0Out::HidReport);
            return;
        case hid::Request::GetIdle:
            ep0_buf[0] = 0;
            reply({ep0_buf.data, 1});
            return;
        case hid::Request::GetProtocol:
            ep0_buf[0] = 1; // report protocol
            reply({ep0_buf.data, 1});
            return;
        case hid::Request::SetIdle:
        case hid::Request::SetProtocol:
            port::ep0_ack();
            return;
        }
    }
#endif
    (void)interface;
    port::ep0_stall();
}
} // namespace

// called by the driver
namespace core {
auto bus_reset() -> void {
    if(configured != 0) {
        configured = 0;
        push_event(Event::Deconfigured);
    }
    ep0_out = Ep0Out::None;
    reset_functions();
}

auto setup(const SetupPacket& packet) -> void {
    ep0_setup = packet;
    ep0_out   = Ep0Out::None;
    switch(packet.bmRequestType & SetupPacket::RequestType::TypeMask) {
    case SetupPacket::RequestType::TypeStandard:
        standard_request();
        break;
    case SetupPacket::RequestType::TypeClass:
        if((packet.bmRequestType & SetupPacket::RequestType::RecipientMask) == SetupPacket::RequestType::RecipientInterface) {
            class_request();
        } else {
            port::ep0_stall();
        }
        break;
    default:
        port::ep0_stall();
        break;
    }
}

auto ep0_received(const usize length) -> void {
    switch(noxx::exchange(ep0_out, Ep0Out::None)) {
#if CONFIG_USB_CDC
    case Ep0Out::LineCoding:
        noxx::memcpy(line_coding.data, ep0_buf.data, noxx::min(length, line_coding.size()));
        break;
#endif
#if CONFIG_USB_HID
    case Ep0Out::HidReport:
        hid::set_report(u8(ep0_setup.wValue >> 8), u8(ep0_setup.wValue & 0xff), {ep0_buf.data, length});
        break;
#endif
    default:
        break;
    }
    port::ep0_ack();
}

auto tx_done(const u8 address) -> void {
    switch(address) {
#if CONFIG_USB_CDC
    case ep::cdc_in:
        tx_busy = false;
        tx_kick();
        write_event.notify();
        break;
#endif
#if CONFIG_USB_HID
    case ep::hid_in:
        hid_busy = false;
        hid::send_event.notify();
        break;
#endif
    }
}

auto rx_ready(const u8 address) -> void {
    switch(address) {
#if CONFIG_USB_CDC
    case ep::cdc_out:
        rx_take();
        break;
#endif
    }
}
} // namespace core

auto init() -> void {
#if CONFIG_USB_SERIAL
    const auto serial = serial_number();
    auto       n      = usize(0);
    while(n < serial_number_max && serial[n] != '\0') {
        string_serial[1 + n] = char16_t(serial[n]);
        n += 1;
    }
    string_serial[0] = char16_t(u16(DescriptorType::String) << 8 | (1 + n) * 2);
#endif
#if CONFIG_USB_HID
    config_descriptor.hid_desc.wDescriptorLength = u16(hid::report_descriptor().size());
#endif
    port::init();
}

auto deinit() -> void {
    port::deinit();
    // configured and the functions as after a bus reset (a later init() starts over)
    core::bus_reset();
}

auto disconnect() -> void {
    port::disconnect();
}

auto current_config() -> u8 {
    return configured;
}

auto pop_event() -> Event {
    port::lock();
    const auto e = noxx::exchange(event, Event::None);
    port::unlock();
    return e;
}

auto event_available() -> bool {
    return event != Event::None;
}

#if CONFIG_USB_CDC
auto read(noxx::Span<u8> buf) -> usize {
    auto n    = usize(0);
    auto tail = usize(rx_tail);
    while(tail != rx_head && n < buf.size()) {
        buf[n] = rx_buf[tail];
        tail   = (tail + 1) % rx_buf_size;
        n += 1;
    }
    rx_tail = tail;
    if(rx_pending) {
        port::lock();
        if(rx_pending && configured != 0) {
            rx_take();
        }
        port::unlock();
    }
    return n;
}

auto write(noxx::Span<const u8> buf) -> usize {
    auto n = usize(0);
    port::lock();
    while(n < buf.size()) {
        const auto next = (tx_head + 1) % tx_buf_size;
        if(next == tx_tail) {
            break;
        }
        tx_buf[tx_head] = buf[n];
        tx_head         = next;
        n += 1;
    }
    tx_kick();
    port::unlock();
    return n;
}

auto read_available() -> bool {
    return rx_head != rx_tail;
}

auto write_available() -> bool {
    return configured != 0 && (tx_head + 1) % tx_buf_size != tx_tail;
}
#endif
} // namespace usb

#if CONFIG_USB_HID
namespace usb::hid {
auto send(const noxx::Span<const u8> report) -> bool {
    if(report.size() > hid_size) {
        return false;
    }
    port::lock();
    const auto ok = configured != 0 && !hid_busy;
    if(ok) {
        port::ep_write(ep::hid_in, report);
        hid_busy = true;
    }
    port::unlock();
    return ok;
}

auto send_available() -> bool {
    return configured != 0 && !hid_busy;
}
} // namespace usb::hid
#endif
