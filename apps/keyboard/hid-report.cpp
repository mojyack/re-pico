// the hid report map of the freex keyboard (report ids and layouts: src/freex/hid.hpp)
#include <hal/usb.hpp>
#include <noxx/array.hpp>

namespace {
constexpr auto report_desc = noxx::to_array<u8>({
    0x05,
    0x01, // usage page: generic desktop
    0x09,
    0x06, // usage: keyboard
    0xa1,
    0x01, // collection: application
    0x85,
    0x01, //   report id 1
    0x05,
    0x07, //   usage page: keyboard
    0x19,
    0xe0, //   usage min: left control
    0x29,
    0xe7, //   usage max: right gui
    0x15,
    0x00, //   logical min 0
    0x25,
    0x01, //   logical max 1
    0x75,
    0x01, //   report size 1
    0x95,
    0x08, //   report count 8
    0x81,
    0x02, //   input: data, variable, absolute (modifiers)
    0x95,
    0x01, //   report count 1
    0x75,
    0x08, //   report size 8
    0x81,
    0x01, //   input: constant (reserved)
    0x95,
    0x05, //   report count 5
    0x75,
    0x01, //   report size 1
    0x05,
    0x08, //   usage page: leds
    0x19,
    0x01, //   usage min: num lock
    0x29,
    0x05, //   usage max: kana
    0x91,
    0x02, //   output: data, variable, absolute
    0x95,
    0x01, //   report count 1
    0x75,
    0x03, //   report size 3
    0x91,
    0x01, //   output: constant
    0x95,
    0x06, //   report count 6
    0x75,
    0x08, //   report size 8
    0x15,
    0x00, //   logical min 0
    0x26,
    0xff,
    0x00, //   logical max 255
    0x05,
    0x07, //   usage page: keyboard
    0x19,
    0x00, //   usage min 0
    0x2a,
    0xff,
    0x00, //   usage max 255
    0x81,
    0x00, //   input: data, array
    0xc0, // end collection

    0x05,
    0x0c, // usage page: consumer
    0x09,
    0x01, // usage: consumer control
    0xa1,
    0x01, // collection: application
    0x85,
    0x02, //   report id 2
    0x15,
    0x00, //   logical min 0
    0x26,
    0xff,
    0x0f, //   logical max 0xfff
    0x19,
    0x00, //   usage min 0
    0x2a,
    0xff,
    0x0f, //   usage max 0xfff
    0x75,
    0x10, //   report size 16
    0x95,
    0x01, //   report count 1
    0x81,
    0x00, //   input: data, array
    0xc0, // end collection

    0x05,
    0x01, // usage page: generic desktop
    0x09,
    0x02, // usage: mouse
    0xa1,
    0x01, // collection: application
    0x85,
    0x03, //   report id 3
    0x09,
    0x01, //   usage: pointer
    0xa1,
    0x00, //   collection: physical
    0x05,
    0x09, //     usage page: buttons
    0x19,
    0x01, //     usage min 1
    0x29,
    0x05, //     usage max 5
    0x15,
    0x00, //     logical min 0
    0x25,
    0x01, //     logical max 1
    0x75,
    0x01, //     report size 1
    0x95,
    0x05, //     report count 5
    0x81,
    0x02, //     input: data, variable, absolute
    0x75,
    0x03, //     report size 3
    0x95,
    0x01, //     report count 1
    0x81,
    0x01, //     input: constant
    0x05,
    0x01, //     usage page: generic desktop
    0x09,
    0x30, //     usage: x
    0x09,
    0x31, //     usage: y
    0x16,
    0x01,
    0x80, //     logical min -32767
    0x26,
    0xff,
    0x7f, //     logical max 32767
    0x75,
    0x10, //     report size 16
    0x95,
    0x02, //     report count 2
    0x81,
    0x06, //     input: data, variable, relative
    0x09,
    0x38, //     usage: wheel
    0x15,
    0x81, //     logical min -127
    0x25,
    0x7f, //     logical max 127
    0x75,
    0x08, //     report size 8
    0x95,
    0x01, //     report count 1
    0x81,
    0x06, //     input: data, variable, relative
    0x05,
    0x0c, //     usage page: consumer
    0x0a,
    0x38,
    0x02, //     usage: ac pan
    0x95,
    0x01, //     report count 1
    0x81,
    0x06, //     input: data, variable, relative
    0xc0, //   end collection
    0xc0, // end collection

    0x05,
    0x01, // usage page: generic desktop
    0x09,
    0x02, // usage: mouse
    0xa1,
    0x01, // collection: application
    0x85,
    0x04, //   report id 4
    0x09,
    0x01, //   usage: pointer
    0xa1,
    0x00, //   collection: physical
    0x05,
    0x09, //     usage page: buttons
    0x19,
    0x01, //     usage min 1
    0x29,
    0x05, //     usage max 5
    0x15,
    0x00, //     logical min 0
    0x25,
    0x01, //     logical max 1
    0x75,
    0x01, //     report size 1
    0x95,
    0x05, //     report count 5
    0x81,
    0x02, //     input: data, variable, absolute
    0x75,
    0x03, //     report size 3
    0x95,
    0x01, //     report count 1
    0x81,
    0x01, //     input: constant
    0x05,
    0x01, //     usage page: generic desktop
    0x09,
    0x30, //     usage: x
    0x09,
    0x31, //     usage: y
    0x15,
    0x00, //     logical min 0
    0x26,
    0xff,
    0x7f, //     logical max 32767
    0x75,
    0x10, //     report size 16
    0x95,
    0x02, //     report count 2
    0x81,
    0x02, //     input: data, variable, absolute
    0xc0, //   end collection
    0xc0, // end collection

    0x05,
    0x0d, // usage page: digitizer
    0x09,
    0x04, // usage: touch screen
    0xa1,
    0x01, // collection: application
    0x85,
    0x05, //   report id 5
    0x09,
    0x22, //   usage: finger
    0xa1,
    0x02, //   collection: logical
    0x09,
    0x42, //     usage: tip switch
    0x15,
    0x00, //     logical min 0
    0x25,
    0x01, //     logical max 1
    0x75,
    0x01, //     report size 1
    0x95,
    0x01, //     report count 1
    0x81,
    0x02, //     input: data, variable, absolute
    0x95,
    0x07, //     report count 7
    0x81,
    0x03, //     input: constant
    0x09,
    0x51, //     usage: contact identifier
    0x25,
    0x7f, //     logical max 127
    0x75,
    0x08, //     report size 8
    0x95,
    0x01, //     report count 1
    0x81,
    0x02, //     input: data, variable, absolute
    0x05,
    0x01, //     usage page: generic desktop
    0x09,
    0x30, //     usage: x
    0x09,
    0x31, //     usage: y
    0x26,
    0xff,
    0x7f, //     logical max 32767
    0x75,
    0x10, //     report size 16
    0x95,
    0x02, //     report count 2
    0x81,
    0x02, //     input: data, variable, absolute
    0xc0, //   end collection
    0x05,
    0x0d, //   usage page: digitizer
    0x09,
    0x54, //   usage: contact count
    0x25,
    0x7f, //   logical max 127
    0x75,
    0x08, //   report size 8
    0x95,
    0x01, //   report count 1
    0x81,
    0x02, //   input: data, variable, absolute
    0x09,
    0x55, //   usage: contact count maximum
    0x25,
    0x01, //   logical max 1
    0xb1,
    0x02, //   feature: data, variable, absolute
    0xc0, // end collection
});

auto keyboard_leds = u8(0);
} // namespace

namespace usb::hid {
auto report_descriptor() -> noxx::Span<const u8> {
    return {report_desc.data, report_desc.size()};
}

auto get_report(const u8 type, const u8 id, const noxx::Span<u8> buf) -> usize {
    // feature 5: contact count maximum (hid-multitouch reads it at probe)
    if(type == 3 && id == 5 && buf.size() >= 2) {
        buf[0] = 5;
        buf[1] = 1;
        return 2;
    }
    return 0;
}

auto set_report(const u8 type, const u8 id, const noxx::Span<const u8> data) -> void {
    // output 1: keyboard leds (report id first)
    if(type == 2 && id == 1 && data.size() >= 2) {
        keyboard_leds = data[1];
    }
}
} // namespace usb::hid
