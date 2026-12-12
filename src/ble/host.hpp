// the le host of one peripheral connection on top of link.hpp: the ll control procedures (core 6.B 2.4.2)
// with the encryption start and pause, l2cap basic frames (att, signalling, smp), a gatt server on a table of
// attributes with 16 or 128-bit uuids and pairing (smp.cpp: le secure connections, just works, bonding).
// att mtu up to max_mtu, no data length extension. log lines with CONFIG_BLE_LOG.
#pragma once
#include <noxx/span.hpp>

#include "link.hpp"

namespace ble::host {
constexpr auto default_mtu = usize(23);
constexpr auto max_mtu     = usize(247);

struct Attr {
    enum Flags : u8 {
        Write  = 1 << 0, // write request / command of exactly len bytes into value (cccds)
        Secure = 1 << 1, // reads and writes need an encrypted link (insufficient authentication otherwise)
        Stream = 1 << 2, // writes of 1 to len bytes go to Config::on_data, not into value; reads give nothing
    };

    u16       type; // 0x2800 primary service, 0x2803 characteristic declaration, 0x2902 cccd, ...; 0: uuid128
    u8*       value;
    u16       len;
    u8        flags;
    const u8* uuid128 = nullptr; // the 128-bit type, lsb first (type 0)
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
    // the bytes written to a Stream attribute, from poll()
    void (*on_data)(u16 handle, const u8* data, usize len) = nullptr;
    // a pairing request: false refuses it (pairing not supported). null: always accepted
    bool (*allow_pairing)() = nullptr;
    // the link is encrypted (again, after a pause too); paired: with the keys of a pairing on this link
    void (*on_encrypted)(bool paired) = nullptr;
};

auto init(const Config& config) -> void;

// the received pdus, the end of terminate() and a slice of the pairing's p-256 work. call from the task when
// the link wakes it, now and then, and at once again (after a yield) while busy()
auto poll() -> void;
// p-256 work waits (~0.1 s at most in all): the key pair of the next pairing (after init() and each pairing),
// the dhkey of the running pairing
auto busy() -> bool;

// the link is encrypted
auto encrypted() -> bool;
// the att mtu of the connection
auto mtu() -> usize;

// the value of an attribute as a notification (at most mtu - 3 bytes of it). false: not connected or the
// link's queue is full
auto notify(u16 handle) -> bool;
auto notify(u16 handle, const u8* data, usize len) -> bool;
// a notification of len bytes fits the link's queue now
auto notify_space(usize len) -> bool;
// the security request (the central encrypts with its bond or pairs)
auto security_request() -> bool;
// the l2cap connection parameter update request (intervals in 1.25 ms, timeout in 10 ms)
auto request_conn_params(u16 interval_min, u16 interval_max, u16 latency, u16 timeout) -> bool;
// LL_TERMINATE_IND; the link is disconnected when it is acknowledged (or after 1 s)
auto terminate(u8 reason) -> void;
} // namespace ble::host
