// the le baseband: advertising and the peripheral (slave) side of one connection.
// ported from the sdk's btctrler.a (RF_ble.c, ll_slave.c, link_layer.c), notes in var/BLE-NOTES.md.
// the radio must be up (bt_rf::init()). the link layer's control procedures, l2cap and above are not here:
// data channel pdus go in and out through queues, the instants of the connection update and the channel
// map update are applied by the event interrupt.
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

enum class State : u8 {
    idle,
    advertising,
    connected,
};

enum class Lost : u8 {
    none,
    supervision, // nothing received for the supervision timeout (or the first 6 events)
    instant,     // an update's instant had passed when it arrived
    local,       // disconnect() (after LL_TERMINATE_IND)
};

struct Stats {
    u32 events;
    u32 rx;      // good pdus
    u32 rx_bad;  // crc errors and the like
    u32 rx_drop; // rx queue full
    u32 missed;  // connection events listened to without a pdu received (skipped ones not counted)
    u32 tx;      // pdus acknowledged
    u32 scan_req;
    u32 connects;
    // debugging: good / bad pdus by the channel of the event (LASTCHMAP)
    u16 rx_ch[40];
    u16 bad_ch[40];
};

// the exchange memory, the descriptor and the interrupts (irq 38 rx, 39 event). addr: the static random
// address, lsb first
auto init(const u8 (&addr)[6]) -> void;
// stop everything, the interrupts off
auto deinit() -> void;

// connectable undirected advertising (ADV_IND) on 37-39 with a SCAN_RSP. interval in 625 us slots.
// a CONNECT_IND for the address ends it and the connection starts
auto adv_start(u32 interval_slots, const u8* adv, usize adv_len, const u8* scan_rsp, usize scan_rsp_len) -> void;
auto stop() -> void;

auto state() -> State;
// why the last connection ended (cleared by adv_start)
auto lost() -> Lost;
auto stats() -> Stats;
// the parameters of the current connection, the peer's address (lsb first) and its type (1 = random)
auto conn_params() -> ConnParams;
auto peer(u8 (&addr)[6]) -> u8;
// the event counter of the last connection event
auto event_counter() -> u16;

// the queues, from the tasks. the interrupts call time::wake() when they push or change the state
auto recv(Pdu& pdu) -> bool;
auto send(const Pdu& pdu) -> bool;
auto tx_pending() -> usize;

// LL_CONNECTION_UPDATE_IND (params: win_size .. timeout used) and LL_CHANNEL_MAP_IND from the central.
// false: the instant has passed (the connection is lost, state() becomes idle)
auto conn_update(const ConnParams& params, u16 instant) -> bool;
auto channel_map_update(const u8 (&channels)[5], u16 instant) -> bool;

// end the connection (after the LL_TERMINATE_IND was acknowledged, or on receiving one)
auto disconnect() -> void;
// debugging: a trace of the events of the last connection (kind 'c' start, 'e' event, 'r' rx, 'b' bad rx,
// 'u' update applied, 'm' map applied, 'l' latency: hold count and anchor 9, 'w' window widened: the widening added)
struct Trace {
    u32  t;
    char kind;
    u8   ch; // LASTCHMAP for 'r' / 'b'
    u16  a;
    u16  b;
};
constexpr auto trace_size = u32(512);
auto           trace_get(const Trace*& entries) -> u32;
} // namespace ble
