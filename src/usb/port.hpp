// the boundary between the usb device core (device.cpp: descriptors, requests, cdc, hid) and the soc
// controller driver (src/soc/<soc>/hal/usb.cpp)
#pragma once
#include <noxx/span.hpp>

#include "desc.hpp"

namespace usb::port {
// implemented by the soc driver (it also implements usb::disconnect() of hal/usb.hpp).
// the core calls these from the driver's interrupt (through the core:: callbacks below) or with lock() held.
auto init() -> void; // controller on, attached
auto deinit() -> void;
// mask the usb interrupt (not nested)
auto lock() -> void;
auto unlock() -> void;

// answers to core::setup(), exactly one per setup packet:
// in data stage (data stays valid until the transfer ends), a zero length packet after it when zlp
auto ep0_reply(noxx::Span<const u8> data, bool zlp) -> void;
// out data stage into buf (up to 64 bytes), then core::ep0_received()
auto ep0_receive(noxx::Span<u8> buf) -> void;
// status stage of a request without data, or after ep0_receive
auto ep0_ack() -> void;
auto ep0_stall() -> void;
// set_address request: the address is taken after the status stage
auto set_address(u8 address) -> void;

// endpoints 1..4 (in: 0x80 | n), up to 64 bytes per packet. out endpoints receive one packet, then nak
// until ep_read() takes it.
// the endpoint of a descriptor (address, bulk or interrupt)
auto ep_open(const EndpointDescriptor& desc) -> void;
// one packet (may be empty) on an idle in endpoint, core::tx_done() when it is sent
auto ep_write(u8 address, noxx::Span<const u8> data) -> void;
// the packet that core::rx_ready() announced, the endpoint receives again
auto ep_read(u8 address, noxx::Span<u8> buf) -> usize;
} // namespace usb::port

namespace usb::core {
// implemented by the core, called from the driver's interrupt
auto bus_reset() -> void;
auto setup(const SetupPacket& packet) -> void;
auto ep0_received(usize length) -> void;
auto tx_done(u8 address) -> void;
auto rx_ready(u8 address) -> void;
} // namespace usb::core
