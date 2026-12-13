// per-interface l3 state and the coroutine datapath
#pragma once
#include <coop/promise.hpp>

#include "arp.hpp"
#include "ip.hpp"
#include "netif.hpp"
#include "tcp.hpp"
#include "udp.hpp"

namespace net {
struct Stack {
    NetIf*   netif = nullptr;
    IPv4Addr addr;
    IPv4Addr netmask;
    IPv4Addr gateway;
    u64      now_ms = 0; // last tick() time, for protocol timers

    noxx::Array<arp::Entry, arp::table_size>   arp_entries = {};
    noxx::Array<udp::Socket*, udp::table_size> udp_sockets = {};
    noxx::Array<tcp::Conn*, tcp::table_size>   tcp_conns   = {};

    // application hook: an icmp echo reply arrived (payload is after the icmp
    // header). used by ping.
    auto (*on_icmp_echo_reply)(Stack& self, IPv4Addr src, u16 id, u16 seq, noxx::Span<const u8> data) -> void = nullptr;

    // attach to an interface, installing the rx delivery hook
    auto init(NetIf& netif) -> void;
    // protocol-timer loop: calls tick() on a fixed period. push onto the Runner.
    auto timer_task() -> coop::Async<void>;
    // drive protocol timers; now_ms is a monotonic milliseconds clock
    auto tick(u64 now_ms) -> coop::Async<void>;
    // prepend an ethernet header and transmit through the attached interface
    auto eth_send(MacAddrRef dst, u16 ethertype, AutoPacket packet) -> coop::Async<bool>;
};
} // namespace net
