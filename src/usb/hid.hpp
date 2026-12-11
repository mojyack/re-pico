#pragma once
#include <noxx/int.hpp>

namespace usb::hid {
struct DescriptorType {
    enum : u8 {
        Hid    = 0x21,
        Report = 0x22,
    };
};

struct HidDescriptor {
    u8  bLength;
    u8  bDescriptorType; // DescriptorType::Hid
    u16 bcdHID;
    u8  bCountryCode;
    u8  bNumDescriptors;
    u8  bReportDescriptorType; // DescriptorType::Report
    u16 wDescriptorLength;
} __attribute__((packed));

struct Request {
    enum : u8 {
        GetReport   = 0x01,
        GetIdle     = 0x02,
        GetProtocol = 0x03,
        SetReport   = 0x09,
        SetIdle     = 0x0a,
        SetProtocol = 0x0b,
    };
};

struct ReportType {
    enum : u8 {
        Input   = 1,
        Output  = 2,
        Feature = 3,
    };
};
} // namespace usb::hid
