// the le host of one peripheral connection on top of link.hpp: the ll control procedures (core 6.B 2.4.2),
// l2cap basic frames (att, signalling, smp) and a gatt server on a table of attributes with 16-bit uuids.
// no encryption or pairing yet (smp answers "pairing not supported"), no data length extension.
// log lines with CONFIG_BLE_LOG.
#pragma once
#include <noxx/span.hpp>

#include "link.hpp"

namespace ble::host {
constexpr auto att_mtu = usize(23);

struct Attr {
    enum Flags : u8 {
        Write = 1 << 0, // write request / command of exactly len bytes (cccds)
    };

    u16 type; // 0x2800 primary service, 0x2803 characteristic declaration, 0x2902 cccd, ...
    u8* value;
    u8  len;
    u8  flags;
};

struct Config {
    noxx::Span<const Attr> attrs; // handle = index + 1
    // after a write to a writable attribute (the value is updated), from poll()
    void (*on_write)(u16 handle);
};

auto init(const Config& config) -> void;

// the received pdus and the end of terminate(). call from the task when the link wakes it and now and then
auto poll() -> void;

// the value of an attribute as a notification. false: not connected or the link's queue is full
auto notify(u16 handle) -> bool;
// the l2cap connection parameter update request (intervals in 1.25 ms, timeout in 10 ms)
auto request_conn_params(u16 interval_min, u16 interval_max, u16 latency, u16 timeout) -> bool;
// LL_TERMINATE_IND; the link is disconnected when it is acknowledged (or after 1 s)
auto terminate(u8 reason) -> void;
} // namespace ble::host
