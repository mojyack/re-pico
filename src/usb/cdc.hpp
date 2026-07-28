#pragma once
#include <noxx/int.hpp>

namespace usb::cdc {
struct DescriptorSubtype {
    enum : u8 {
        Header         = 0x00,
        CallManagement = 0x01,
        ACM            = 0x02,
        Union          = 0x06,
    };
};

struct HeaderDescriptor {
    u8  bFunctionLength;
    u8  bDescriptorType;    // DescriptorType
    u8  bDescriptorSubtype; // DescriptorSubtype
    u16 bcdCDC;
} __attribute__((packed));

struct CallManagementDescriptor {
    u8 bFunctionLength;
    u8 bDescriptorType;    // DescriptorType
    u8 bDescriptorSubtype; // DescriptorSubtype
    u8 bmCapabilities;
    u8 bDataInterface;
} __attribute__((packed));

struct ACMDescriptor {
    u8 bFunctionLength;
    u8 bDescriptorType;    // DescriptorType
    u8 bDescriptorSubtype; // DescriptorSubtype
    u8 bmCapabilities;
} __attribute__((packed));

struct UnionDescriptor {
    u8 bFunctionLength;
    u8 bDescriptorType;    // DescriptorType
    u8 bDescriptorSubtype; // DescriptorSubtype
    u8 bMasterInterface;
    u8 bSlaveInterface0;
} __attribute__((packed));

struct Request {
    enum u8 {
        SetLineCoding       = 0x20,
        GetLineCoding       = 0x21,
        SetControlLineState = 0x22,
    };
};
} // namespace usb::cdc
