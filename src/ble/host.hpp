// the le host of one peripheral connection on top of link.hpp: the ll control procedures (core 6.B 2.4.2)
// with the encryption start and pause, l2cap basic frames (att, signalling, smp), a gatt server on a table of
// attributes with 16-bit uuids and pairing (smp.cpp: le secure connections, just works, bonding).
// no data length extension. log lines with CONFIG_BLE_LOG.
#pragma once
#include <noxx/span.hpp>

#include "link.hpp"

namespace ble::host {
constexpr auto att_mtu = usize(23);

struct Attr {
    enum Flags : u8 {
        Write  = 1 << 0, // write request / command of exactly len bytes (cccds)
        Secure = 1 << 1, // reads and writes need an encrypted link (insufficient authentication otherwise)
    };

    u16 type; // 0x2800 primary service, 0x2803 characteristic declaration, 0x2902 cccd, ...
    u8* value;
    u8  len;
    u8  flags;
};

// what a pairing leaves to keep (keys msb first, the address lsb first)
struct Bond {
    u8 ltk[16];
    u8 irk[16];   // the central's identity resolving key (all 0: none distributed)
    u8 addr_type; // the central's identity address (its connection address without an identity)
    u8 addr[6];
};

struct Config {
    noxx::Span<const Attr> attrs; // handle = index + 1
    // after a write to a writable attribute (the value is updated), from poll()
    void (*on_write)(u16 handle);
    // the long term key for an LL_ENC_REQ outside a pairing (rand and ediv 0 for secure connections keys).
    // false: none, the encryption is rejected
    bool (*get_ltk)(u64 rand, u16 ediv, u8 (&ltk)[16]);
    // a pairing ended with the keys distributed
    void (*on_bond)(const Bond& bond);
};

auto init(const Config& config) -> void;

// the received pdus and the end of terminate(). call from the task when the link wakes it and now and then
auto poll() -> void;

// the link is encrypted
auto encrypted() -> bool;

// the value of an attribute as a notification. false: not connected or the link's queue is full
auto notify(u16 handle) -> bool;
// the l2cap connection parameter update request (intervals in 1.25 ms, timeout in 10 ms)
auto request_conn_params(u16 interval_min, u16 interval_max, u16 latency, u16 timeout) -> bool;
// LL_TERMINATE_IND; the link is disconnected when it is acknowledged (or after 1 s)
auto terminate(u8 reason) -> void;
} // namespace ble::host
