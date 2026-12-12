// the le baseband: advertising and the peripheral (slave) side of one connection.
// ported from the sdk's btctrler.a (RF_ble.c, ll_slave.c, link_layer.c), notes in var/BLE-NOTES.md.
// the radio must be up (bt_rf::init()). the link layer's control procedures, l2cap and above are in src/ble
// (link.hpp, implemented here): data channel pdus go in and out through queues, the instants of the
// connection update and the channel map update are applied by the event interrupt.
#pragma once
#include "../../../ble/link.hpp"

namespace ble {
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
    mic,         // a pdu failed the decryption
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

// the exchange memory, the descriptor and the interrupts (irq 38 rx, 39 event). addr: our address, lsb
// first; random: a (static) random address, else a public one
auto init(const u8 (&addr)[6], bool random) -> void;
// another address from the next adv_start()
auto set_address(const u8 (&addr)[6], bool random) -> void;
// stop everything, the interrupts off
auto deinit() -> void;

// connectable undirected advertising (ADV_IND) on 37-39 with a SCAN_RSP. interval in 625 us slots.
// a CONNECT_IND for the address ends it and the connection starts
auto adv_start(u32 interval_slots, const u8* adv, usize adv_len, const u8* scan_rsp, usize scan_rsp_len) -> void;
auto stop() -> void;

// the interrupts call time::wake() when they queue a received pdu or change the state
auto state() -> State;
// received pdus wait in the queue (recv())
auto rx_pending() -> bool;
// why the last connection ended (cleared by adv_start)
auto lost() -> Lost;
auto stats() -> Stats;

// debugging: a trace of the events of the last connection (kind 'c' start, 'e' event, 'r' rx, 'b' bad rx,
// 'u' update applied, 'm' map applied, 'l' latency: hold count and anchor 9, 'w' window widened: the widening added, 'x' mic failure: the rx counter)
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
