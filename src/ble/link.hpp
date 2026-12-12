// the boundary between the le host (host.cpp: ll control procedures, l2cap, att) and the soc's link layer
// controller (src/soc/<soc>/hal/ble.cpp): data channel pdus of one connection as the peripheral.
#pragma once
#include <noxx/int.hpp>

namespace ble {
constexpr auto max_payload = usize(27); // no data length extension

// a data channel pdu: llid 1 = continuation / empty, 2 = l2cap start, 3 = ll control
struct Pdu {
    u8 llid;
    u8 len;
    u8 data[max_payload];
};

// the LLData of CONNECT_IND
struct [[gnu::packed]] ConnParams {
    u8  aa[4];
    u8  crc_init[3];
    u8  win_size;   // 1.25 ms
    u16 win_offset; // 1.25 ms
    u16 interval;   // 1.25 ms
    u16 latency;
    u16 timeout; // 10 ms
    u8  channels[5];
    u8  hop_sca; // hop: bits 0-4, sca: bits 5-7
};
static_assert(sizeof(ConnParams) == 22);

// implemented by the soc driver, called from the tasks
auto connected() -> bool;
// the next received pdu (llid 1 with data, 2, 3; empty ones are not queued)
auto recv(Pdu& pdu) -> bool;
// the parameters of the current connection
auto conn_params() -> ConnParams;
// the central's address (lsb first) and its type (1 = random), and ours
auto peer(u8 (&addr)[6]) -> u8;
auto local(u8 (&addr)[6]) -> u8;
// the event counter of the last connection event
auto event_counter() -> u16;
// queue a pdu; false: not connected or the queue is full
auto send(const Pdu& pdu) -> bool;
// queued and unacknowledged pdus
auto tx_pending() -> usize;
// pdus that send() takes now
auto tx_free() -> usize;
// LL_CONNECTION_UPDATE_IND (params: win_size .. timeout used) and LL_CHANNEL_MAP_IND from the central.
// false: the instant has passed (the connection is lost)
auto conn_update(const ConnParams& params, u16 instant) -> bool;
auto channel_map_update(const u8 (&channels)[5], u16 instant) -> bool;
// the link layer's encryption: the session key (msb first) and the iv (ivm then ivs, lsb first)
auto set_session_key(const u8 (&sk)[16], const u8 (&iv)[8]) -> void;
// the pdus received from now on are decrypted (from packet counter 0), a mic failure ends the connection
auto set_rx_encryption(bool on) -> void;
// the pdus sent from now on are encrypted (from packet counter 0)
auto set_tx_encryption(bool on) -> void;
// end the connection (after the LL_TERMINATE_IND was acknowledged, or on receiving one)
auto disconnect() -> void;
} // namespace ble
