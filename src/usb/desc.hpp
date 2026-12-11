#pragma once
#include <noxx/int.hpp>

namespace usb {
struct DescriptorType {
    enum : u8 {
        Device        = 1,
        Configuration = 2,
        String        = 3,
        Interface     = 4,
        Endpoint      = 5,
        IAD           = 11,
        CS_Interface  = 0x24,
        CS_Endpoint   = 0x25,
    };
};

struct DeviceDescriptor {
    u8  bLength;
    u8  bDescriptorType; // DescriptorType
    u16 bcdUSB;
    u8  bDeviceClass;
    u8  bDeviceSubClass;
    u8  bDeviceProtocol;
    u8  bMaxPacketSize0;
    u16 idVendor;
    u16 idProduct;
    u16 bcdDevice;
    u8  iManufacturer;
    u8  iProduct;
    u8  iSerialNumber;
    u8  bNumConfigurations;
} __attribute__((packed));

struct ConfigDescriptor {
    u8  bLength;
    u8  bDescriptorType; // DescriptorType
    u16 wTotalLength;
    u8  bNumInterfaces;
    u8  bConfigurationValue;
    u8  iConfiguration;
    u8  bmAttributes;
    u8  bMaxPower;
} __attribute__((packed));

struct InterfaceDescriptor {
    u8 bLength;
    u8 bDescriptorType; // DescriptorType
    u8 bInterfaceNumber;
    u8 bAlternateSetting;
    u8 bNumEndpoints;
    u8 bInterfaceClass;
    u8 bInterfaceSubClass;
    u8 bInterfaceProtocol;
    u8 iInterface;
} __attribute__((packed));

struct InterfaceAssociationDescriptor {
    u8 bLength;
    u8 bDescriptorType; // DescriptorType
    u8 bFirstInterface;
    u8 bInterfaceCount;
    u8 bFunctionClass;
    u8 bFunctionSubClass;
    u8 bFunctionProtocol;
    u8 iFunction;
} __attribute__((packed));

struct EndpointDescriptor {
    u8  bLength;
    u8  bDescriptorType; // DescriptorType
    u8  bEndpointAddress;
    u8  bmAttributes;
    u16 wMaxPacketSize;
    u8  bInterval;
} __attribute__((packed));

struct SetupPacket {
    struct RequestType {
        enum : u8 {
            HostToDevice         = 0x00,
            DeviceToHost         = 0x80,
            HostToInterface      = 0x01,
            HostToClassInterface = 0x21,
            DeviceToInterface    = 0x81,
            // fields
            DirMask            = 0x80,
            TypeMask           = 0x60,
            TypeStandard       = 0x00,
            TypeClass          = 0x20,
            RecipientMask      = 0x1f,
            RecipientInterface = 0x01,
        };
    };

    struct Request {
        enum : u8 {
            GetStatus        = 0x00,
            ClearFeature     = 0x01,
            SetFeature       = 0x03,
            SetAddress       = 0x05,
            GetDescriptor    = 0x06,
            SetDescriptor    = 0x07,
            GetConfiguration = 0x08,
            SetConfiguration = 0x09,
            GetInterface     = 0x0A,
            SetInterface     = 0x0B,
            SynchFrame       = 0x0C,
        };
    };

    u8  bmRequestType; // RequestType
    u8  bRequest;      // Request
    u16 wValue;
    u16 wIndex;
    u16 wLength;
} __attribute__((packed));
} // namespace usb
