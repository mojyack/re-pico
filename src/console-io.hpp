// attach the console to a device
#pragma once
#include <hal/uart.hpp>
#if CONFIG_USB_CDC
#include <hal/usb.hpp>
#endif

#include "console.hpp"

namespace console {
inline auto attach_uart(Console& con) -> void {
    con.read        = uart::read;
    con.write       = uart::write;
    con.read_event  = &uart::read_event;
    con.write_event = &uart::write_event;
}

#if CONFIG_USB_CDC
inline auto attach_usb(Console& con) -> void {
    con.read        = usb::read;
    con.write       = usb::write;
    con.read_event  = &usb::read_event;
    con.write_event = &usb::write_event;
}
#endif
} // namespace console
